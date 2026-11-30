# Maestro unificado de prueba

[protomasterunificado.ino](protomasterunificado.ino) se carga en **un ESP32-S3** y controla desde una sola consola USB todos los módulos slave del I2C de módulos. Hoy maneja:

| Nombre en consola | Dirección | Módulo | Protocolo |
| --- | --- | --- | --- |
| `rev` | `0x30` | [protominirevolver](../protominirevolver/README.md) | versión 2, estado de 22 bytes |
| `step` | `0x31` | [protoministepper](../protoministepper/README.md) | versión 1, estado de 14 bytes |

Reemplaza el uso conjunto de [protominirevolvermaster](../protominirevolvermaster/README.md) y [protoministeppermaster](../protoministeppermaster/README.md), que se conservan como pruebas individuales. Los slaves no cambian. Solo usa `Wire`; no necesita bibliotecas externas.

## Cableado

Los dos slaves y el maestro van **en paralelo** en el mismo bus: SDA con SDA, SCL con SCL y GND común.

| Maestro | Minirevolver | Ministepper | Función |
| --- | --- | --- | --- |
| GPIO6 / POGO.4 | POGO.4 / GPIO6 | POGO.4 / GPIO6 | SDA |
| GPIO7 / POGO.3 | POGO.3 / GPIO7 | POGO.3 / GPIO7 | SCL |
| GND / POGO.2 | POGO.2 / GND | POGO.2 / GND | Masa común |

Un solo par de pull-ups a **3,3 V** en el bus (4,7 kΩ como punto de partida); las pull-ups de varias placas se suman en paralelo. 100 kHz. Dejar POGO.1 (12 V) desconectado del maestro si es una placa de desarrollo. `SDA_PIN` y `SCL_PIN` se cambian en el `.ino`.

## Comandos

Abrir el `.ino` con los cinco archivos de la carpeta, seleccionar ESP32-S3 y, con USB nativo, activar **USB CDC On Boot**. Monitor a **115200** con **Nueva línea** o **Ambos NL y CR**. Mayúsculas o minúsculas indistintas. Al arrancar muestra la ayuda y escanea el bus; no envía órdenes.

Formato: **`<modulo> <orden>`**.

| Comando | Acción |
| --- | --- |
| `h` / `?` | Ayuda de todos los módulos |
| `e` | Estado de todos los módulos |
| `s` | Parar todos los módulos |
| `scan` | Listar direcciones que responden en 0x08..0x77 |
| `<modulo> e` o solo `<modulo>` | Estado de ese módulo |
| `<modulo> s` | Parar ese módulo |
| `<modulo> h` | Ayuda de ese módulo |

Propios del minirevolver (mismos que `protominirevolvermaster`, con prefijo `rev`):

| Comando | Acción |
| --- | --- |
| `rev home` | Buscar origen |
| `rev 1` / `rev 2` / `rev 3` | Ir a 150 / 350 / 550 pasos absolutos |
| `rev m 800` | Ir a 800 pasos absolutos (0..2000) |
| `rev f09/11/2026` | Fijar fecha DD/MM/AAAA |
| `rev h11:11:11` | Fijar hora HH:MM:SS UTC |
| `rev rtc` | Estado (incluye fecha y hora) |
| `rev rtc 1794222000` | Ajustar hora Unix UTC |
| `rev sd` | Remontar y probar la SD |

Propios del ministepper:

| Comando | Acción |
| --- | --- |
| `step a1500` | Avanzar 1500 ms (1..600000) |
| `step r800` | Retroceder 800 ms |

Mensajes, siempre con el nombre del módulo delante:

| Mensaje | Significado |
| --- | --- |
| `[step] Orden 1 enviada, secuencia 4` | Trama escrita en el bus. |
| `[step] Orden procesada: OK` | El slave publicó esa secuencia y su resultado. El movimiento puede seguir. |
| `[step] FIN mov=no pos=500 ...` | El módulo pasó de ocupado a libre. |
| `[rev] 0x30 respondiendo.` / `sin respuesta valida.` | Cambio en la comunicación con ese módulo. |
| `[rev] Esperando confirmacion ...` | Ya hay una orden sin confirmar en ese módulo; `s` sigue permitido. |
| `[rev] Sin confirmacion: ejecucion incierta.` | 2 s sin ver la secuencia enviada; no se reenvía. |

El maestro consulta un módulo cada 50 ms, por turnos (con dos módulos, cada uno cada 100 ms).

## Estándar de módulos

Reglas para que cualquier módulo nuevo funcione con este maestro, y más adelante con la central, sin cambiar el código común. `protominirevolver` y `protoministepper` ya las cumplen.

### 1. Bus y dirección

- Cada módulo es **slave** del I2C de módulos, 100 kHz, 3,3 V, con **dirección propia** registrada en la tabla de direcciones del [README raíz](../README.md#2-los-dos-buses-i2c).
- Los callbacks `onReceive`/`onRequest` solo copian tramas; la orden se ejecuta en `loop()`. El estado se publica ya armado para que `onRequest` responda sin calcular.
- El módulo arranca sin moverse ni actuar hasta recibir una orden.

### 2. Orden: siempre 10 bytes

| Byte | Contenido |
| --- | --- |
| 0 | `0xA5` |
| 1 | Versión del protocolo **del módulo** |
| 2 | Operación |
| 3 | Secuencia, la elige el maestro |
| 4..7 | Argumento `uint32` little endian (los `int32` en complemento a dos) |
| 8 | `0` |
| 9 | CRC8 de 0..8: polinomio `0x31`, inicio `0`, sin reflejar |

**Operación 3 = PARAR en todos los módulos.** Las demás operaciones son propias de cada módulo.

### 3. Estado: cabecera común, cuerpo propio

| Byte | Contenido |
| --- | --- |
| 0 | `0x5A` |
| 1 | Versión del protocolo del módulo |
| 2 | Flags. **bit0 = ocupado** (moviendo o trabajando) en todos; bits 1..7 propios |
| 3 | Resultado de la última orden I2C (tabla común) |
| 4 | Secuencia de la última orden I2C procesada |
| 5..N-2 | Campos propios del módulo |
| N-1 | CRC8 de 0..N-2 |

Largo total entre 6 y 32 bytes, fijo para cada versión.

### 4. Resultados: numeración global

| Código | Nombre | Código | Nombre |
| --- | --- | --- | --- |
| 0 | OK | 5 | OPERACION_INVALIDA |
| 1 | OCUPADO | 6 | TRAMA_INVALIDA |
| 2 | FUERA_RANGO | 7 | RTC_NO_DISPONIBLE |
| 3 | SIN_ORIGEN | 8 | ERROR_SD |
| 4 | HOME_NO_ENCONTRADO | 9 | FECHA_NO_VALIDA |

Un módulo usa solo los códigos que necesita, sin renumerarlos. Un código nuevo se agrega al final aquí y en [ProtocoloComun.h](ProtocoloComun.h).

### 5. Confirmación

- Una orden aceptada se confirma publicando su secuencia en el byte 4. Confirmar **no** significa que terminó: el maestro mira bit0.
- El maestro mantiene **una orden pendiente por módulo**; PARAR se puede enviar siempre.
- Antes de la primera orden el maestro lee la secuencia actual del módulo para no repetirla tras reiniciarse.
- Sin confirmación en 2 s: ejecución incierta, sin reenvío automático.
- Las órdenes por la consola USB propia del módulo no cambian secuencia ni resultado I2C.

### 6. Consola

- Cada módulo tiene un **nombre corto** que se usa como prefijo: `rev`, `step`.
- Todo módulo acepta `e` (estado), `s` (parar) y `h` (ayuda); el maestro los resuelve de forma común.

### Cómo agregar un módulo al maestro

1. Escribir el slave siguiendo las reglas 1 a 4, con su `Protocolo.h` propio.
2. Crear `ModuloXxx.h` en esta carpeta, en un `namespace` propio, con `DIRECCION`, `VERSION`, `TAM_ESTADO`, sus operaciones y flags copiados del `Protocolo.h` del slave, y cuatro funciones:
   - `bool ocupado(const uint8_t *estado)`
   - `void mostrarEstado(const uint8_t *estado)`: imprime los campos propios en una línea, sin salto final.
   - `void ayuda()`
   - `bool comando(Modulo &m, char *args)`: recibe la orden en mayúsculas y llama a `enviar(m, operacion, argumento)`; devuelve `false` si no la reconoce.
3. Incluirlo en el `.ino` y agregar una fila a `MODULOS`.

Las funciones y tipos que usan `Modulo` van en headers, no en el `.ino`: el IDE de Arduino genera prototipos solo del `.ino` y fallaría con un tipo propio (el error `'Linea' was not declared` del ministepper).

Los valores copiados en `ModuloRevolver.h` y `ModuloMinistepper.h` deben coincidir con el `Protocolo.h` de cada slave. Si un slave cambia de versión, actualizar también su archivo aquí.

## Estado

Pendiente de compilación y prueba en hardware por el usuario. No hay indicador NeoPixel en este maestro.
