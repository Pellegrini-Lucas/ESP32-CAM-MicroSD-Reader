# ESP32-CAM MicroSD Reader

Convierte un **Seeed Studio XIAO ESP32-S3 Sense** en un lector de tarjetas microSD USB de solo lectura. Permite acceder a los archivos de una tarjeta desde la computadora sin comprar un adaptador dedicado.

## Características

- Usa USB Mass Storage Class (MSC) con el USB nativo del ESP32-S3.
- Lee sectores de la microSD por SPI mediante las bibliotecas de Espressif.
- No monta ni formatea la tarjeta en el ESP32.
- Rechaza las escrituras del sistema operativo para proteger los archivos existentes.
- No requiere Wi-Fi, un servidor ni hardware adicional aparte de la placa, su expansión Sense y el cable USB de datos.

## Hardware compatible

Probado en un **XIAO ESP32-S3 Sense** con ranura microSD de la placa de expansión y una PC con Windows. No es directamente compatible con el ESP32-CAM clásico basado en ESP32 sin USB nativo. Otras placas ESP32-S3 pueden requerir cambios de pines y configuración.

| Señal microSD (SPI) | GPIO |
| --- | --- |
| CS | 21 |
| SCK | 7 |
| MISO | 8 |
| MOSI | 9 |

## Instalación

1. Instalá [Arduino IDE](https://www.arduino.cc/en/software).
2. En **File > Preferences**, agregá la URL al gestor de placas: `https://espressif.github.io/arduino-esp32/package_esp32_index.json`.
3. En Boards Manager, instalá **esp32 by Espressif Systems**. El firmware se probó con la versión **3.3.13** y Arduino IDE **2.3.11**.
4. Descargá el repositorio y abrí [XIAO_SD_Reader.ino](XIAO_SD_Reader/XIAO_SD_Reader.ino) dentro de su carpeta `XIAO_SD_Reader`.
5. Seleccioná la placa **XIAO_ESP32S3** y el puerto serie correspondiente.
6. En **Tools**, configurá:

| Opción | Valor |
| --- | --- |
| USB Mode | USB-OTG (TinyUSB) |
| USB CDC On Boot | Enabled |
| USB Firmware MSC On Boot | Disabled |
| USB DFU On Boot | Disabled |
| PSRAM | OPI PSRAM |
| Upload Mode | UART0 / Hardware CDC (carga inicial) |
| Erase All Flash Before Sketch Upload | Disabled |

7. Insertá la microSD con la placa desconectada, conectala por USB y cargá el sketch. La carga reemplaza el programa que estuviera en el ESP32.
8. Después del reinicio, Windows debería reconocer una nueva unidad extraíble. El puerto COM puede cambiar.

## Uso

Abrí el Explorador de archivos y buscá la unidad USB nueva en **Este equipo**. Podés explorar las carpetas y copiar archivos a la computadora, pero el firmware no permite editar ni borrar archivos de la tarjeta.

Expulsá la unidad desde el sistema operativo antes de desconectarla. Para cambiar de tarjeta, desconectá el USB, insertá la otra tarjeta y volvé a conectar.

Si Windows pide formatear la tarjeta, cancelá: puede que el sistema de archivos no sea compatible o esté dañado. El firmware no intenta recuperarlo ni repararlo.

## Funcionamiento

El controlador SDSPI inicializa la tarjeta, obtiene su capacidad y lee sectores de 512 bytes. TinyUSB presenta esos sectores al host a través de USB MSC. Las peticiones se gestionan con un búfer DMA de hasta 8 sectores, validación de límites y soporte de lecturas parciales. La frecuencia SPI se fija en 10 MHz de forma conservadora. El controlador informa que el medio no es escribible y rechaza todas las solicitudes de escritura.

## Estado y limitaciones

- Compilación, carga y acceso a las carpetas de una microSD verificados en Windows con el hardware indicado.
- No se han medido tasas de transferencia ni probado otros sistemas operativos de forma sistemática.
- Solo lectura; no es un lector/grabador ni cuenta con soporte de intercambio en caliente.
- Para futuras cargas, si Arduino no puede entrar automáticamente en modo de programación, mantené BOOT presionado, pulsá RESET y luego soltá BOOT para seleccionar el puerto de descarga que aparezca.

