# Lector GPS con ESP32 — parser NMEA en C con FreeRTOS

🇦🇷 **Español** · 🇬🇧 [English below](#english)

Firmware para **ESP32** escrito en **C** con **ESP-IDF / FreeRTOS**. Lee un módulo GPS por UART, valida las tramas **NMEA 0183** y responde a comandos que se escriben por consola serie (USB). Es el proyecto final de **Organización de Computadoras** de Ingeniería en Informática (FICH – UNL).

**Autores:** Manuel Cornalis y Alvaro Caffaro.

## Qué hace

Por la consola el usuario manda un comando y el sistema busca el dato en el flujo del GPS:

| Comando | Dato | Sentencia NMEA |
|---|---|---|
| `c` | Latitud y longitud | `$GPGGA` / `$GNGGA` |
| `a` | Altitud (m) | `$GPGGA` / `$GNGGA` |
| `v` | Velocidad (nudos) | `$GPRMC` / `$GNRMC` |

Tres **LEDs de estado** muestran el avance de cada pedido: *solicitud recibida*, *buscando* y *dato encontrado*.

## Detalles técnicos

- **Dos UART**: UART1 dedicada al GPS a 9600 baudios (solo RX) y UART0 como consola USB.
- **Lectura no bloqueante** de la consola con `uart_read_bytes` y timeouts, con pausas de `vTaskDelay` para no ocupar la CPU.
- **Validación de checksum NMEA**: XOR de los bytes entre `$` y `*`, comparado con los dos dígitos hexadecimales que trae la trama. Las tramas corruptas se descartan.
- **Parser por campos** separado por comas, que tiene en cuenta si hay *fix*: descarta datos cuando el estado RMC no es `A` o la calidad de fix GGA es `0`.
- Protección contra *buffer overflow* y límite de intentos para no quedar en un bucle infinito si el GPS no envía datos.
- Manejo de **GPIO** con LEDs *active-low*.

## Estructura

```
main/gps.c          Firmware completo (UART, parser NMEA, LEDs, bucle principal)
CMakeLists.txt      Proyecto ESP-IDF
.devcontainer/      Entorno de desarrollo reproducible (Docker + ESP-IDF)
```

## Cómo compilar y flashear

```bash
idf.py set-target esp32c3     # o el chip que uses
idf.py build
idf.py -p PUERTO flash monitor
```

Conexión: TX del módulo GPS → GPIO6 del ESP32. LEDs en GPIO5, GPIO8 y GPIO4.

## Tecnologías

`C` · `ESP32` · `ESP-IDF` · `FreeRTOS` · `UART` · `GPIO` · `NMEA 0183` · `Sistemas embebidos`

---

<a id="english"></a>
## 🇬🇧 English

ESP32 firmware written in **C** with **ESP-IDF / FreeRTOS** that reads a GPS module over UART and answers serial-console commands: `c` for coordinates, `a` for altitude and `v` for speed. It was the final project for *Computer Organization* (FICH – UNL).

**Highlights:** two UARTs (GPS on UART1 at 9600 baud, USB console on UART0), non-blocking console input, **NMEA checksum validation** (XOR between `$` and `*`), a field parser that checks GPS fix status, overflow protection and three active-low status LEDs.

**Build:** `idf.py set-target <chip> && idf.py build && idf.py -p PORT flash monitor`.

**Authors:** Manuel Cornalis and Alvaro Caffaro.
