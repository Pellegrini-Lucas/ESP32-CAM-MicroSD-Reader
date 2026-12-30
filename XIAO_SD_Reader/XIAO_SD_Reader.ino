// XIAO ESP32-S3 Sense: lector/grabador microSD USB.
// Arduino-ESP32 3.x; USB Mode = USB-OTG (TinyUSB).
// Sin montaje FAT ni formateo automático; el host controla el sistema de archivos.
#include <Arduino.h>
#include <USB.h>
#include <USBMSC.h>
#include <driver/spi_master.h>
#include <driver/sdspi_host.h>
#include <sdmmc_cmd.h>
#include <esp_attr.h>
#include <esp_err.h>
#include <cstring>

constexpr gpio_num_t SD_CS = GPIO_NUM_21;
constexpr int SD_SCK = 7;
constexpr int SD_MISO = 8;
constexpr int SD_MOSI = 9;
constexpr uint32_t BLOCK_BYTES = 512;
constexpr uint32_t CHUNK_BLOCKS = 8;

USBMSC msc;
sdmmc_card_t card = {};
uint32_t sectorCount = 0;
bool ready = false;
DMA_ATTR static uint8_t scratch[BLOCK_BYTES * CHUNK_BLOCKS];

static bool check(esp_err_t result, const char *step) {
  if (result == ESP_OK) return true;
  Serial.printf("%s: %s\n", step, esp_err_to_name(result));
  return false;
}

static bool initCard() {
  sdmmc_host_t host = SDSPI_HOST_DEFAULT();
  host.max_freq_khz = 10000; // Conservador para empezar.
  const spi_host_device_t bus = static_cast<spi_host_device_t>(host.slot);
  spi_bus_config_t busConfig = {};
  busConfig.mosi_io_num = SD_MOSI;
  busConfig.miso_io_num = SD_MISO;
  busConfig.sclk_io_num = SD_SCK;
  busConfig.quadwp_io_num = -1;
  busConfig.quadhd_io_num = -1;
  busConfig.max_transfer_sz = sizeof(scratch);
  if (!check(spi_bus_initialize(bus, &busConfig, SPI_DMA_CH_AUTO), "SPI")) return false;
  if (!check(sdspi_host_init(), "SDSPI")) return false;

  sdspi_device_config_t device = SDSPI_DEVICE_CONFIG_DEFAULT();
  device.host_id = bus;
  device.gpio_cs = SD_CS;
  sdspi_dev_handle_t handle;
  if (!check(sdspi_host_init_device(&device, &handle), "SD device")) return false;
  host.slot = handle;
  if (!check(sdmmc_card_init(&host, &card), "SD init")) return false;

  if (card.csd.sector_size != BLOCK_BYTES ||
      card.csd.capacity == 0 ||
      static_cast<uint64_t>(card.csd.capacity) > UINT32_MAX) {
    Serial.println("Capacidad o sector no compatible.");
    return false;
  }
  sectorCount = static_cast<uint32_t>(card.csd.capacity);
  Serial.printf("Tarjeta: %llu MiB, %lu sectores.\n",
                static_cast<unsigned long long>(uint64_t(sectorCount) * BLOCK_BYTES / 1048576),
                static_cast<unsigned long>(sectorCount));
  return true;
}

static int32_t readBlocks(uint32_t lba, uint32_t offset, void *buffer, uint32_t size) {
  if (!ready || size > INT32_MAX) return -1;
  uint64_t pos = uint64_t(lba) * BLOCK_BYTES + offset;
  const uint64_t limit = uint64_t(sectorCount) * BLOCK_BYTES;
  if (pos > limit || size > limit - pos) return -1;
  uint8_t *out = static_cast<uint8_t *>(buffer);
  uint32_t remaining = size;

  while (remaining) {
    const uint32_t sector = static_cast<uint32_t>(pos / BLOCK_BYTES);
    const uint32_t skip = static_cast<uint32_t>(pos % BLOCK_BYTES);
    uint32_t blocks = 1;
    if (skip == 0 && remaining >= BLOCK_BYTES) {
      blocks = remaining / BLOCK_BYTES;
      if (blocks > CHUNK_BLOCKS) blocks = CHUNK_BLOCKS;
    }
    if (sdmmc_read_sectors(&card, scratch, sector, blocks) != ESP_OK) return -1;
    uint32_t take = blocks * BLOCK_BYTES - skip;
    if (take > remaining) take = remaining;
    memcpy(out, scratch + skip, take);
    out += take;
    pos += take;
    remaining -= take;
  }
  return static_cast<int32_t>(size);
}

// Las escrituras parciales conservan los bytes vecinos del sector.
static int32_t writeBlocks(uint32_t lba, uint32_t offset, uint8_t *buffer, uint32_t size) {
  if (!ready || size > INT32_MAX) return -1;
  uint64_t pos = uint64_t(lba) * BLOCK_BYTES + offset;
  const uint64_t limit = uint64_t(sectorCount) * BLOCK_BYTES;
  if (pos > limit || size > limit - pos) return -1;
  const uint8_t *in = buffer;
  uint32_t remaining = size;

  while (remaining) {
    const uint32_t sector = static_cast<uint32_t>(pos / BLOCK_BYTES);
    const uint32_t skip = static_cast<uint32_t>(pos % BLOCK_BYTES);
    uint32_t blocks = 1;
    if (skip == 0 && remaining >= BLOCK_BYTES) {
      blocks = remaining / BLOCK_BYTES;
      if (blocks > CHUNK_BLOCKS) blocks = CHUNK_BLOCKS;
    }
    uint32_t take = blocks * BLOCK_BYTES - skip;
    if (take > remaining) take = remaining;
    if (skip != 0 || take != blocks * BLOCK_BYTES) {
      if (sdmmc_read_sectors(&card, scratch, sector, blocks) != ESP_OK) return -1;
    }
    memcpy(scratch + skip, in, take);
    if (sdmmc_write_sectors(&card, scratch, sector, blocks) != ESP_OK) return -1;
    in += take;
    pos += take;
    remaining -= take;
  }
  return static_cast<int32_t>(size);
}

static bool startStop(uint8_t, bool start, bool loadEject) {
  if (loadEject && !start) {
    ready = false;
    msc.mediaPresent(false);
  }
  // No permitir cambiar la tarjeta en caliente; reconectar el USB.
  return true;
}

void setup() {
  Serial.begin(115200);
  delay(500);

  ready = initCard();
  msc.vendorID("Seeed");
  msc.productID("XIAO SD Reader");
  msc.productRevision("1.1");
  msc.onRead(readBlocks);
  msc.onWrite(writeBlocks);
  msc.onStartStop(startStop);
  msc.isWritable(true);
  msc.mediaPresent(ready);
  // Si falla la SD, exponer un lector sin medio, nunca un disco ficticio.
  if (!msc.begin(ready ? sectorCount : 1, BLOCK_BYTES)) {
    ready = false;
    msc.mediaPresent(false);
    Serial.println("No se pudo iniciar USB MSC.");
  }
  USB.begin();
  Serial.println(ready ? "USB MSC listo (lectura y escritura)." : "SD no disponible. No formatear.");
}

void loop() {
  delay(100);
}

