# Prototipo ministepper: slave I2C 0x31

Firmware para un motor paso a paso unipolar pequeño (por ejemplo 28BYJ-48) con driver **ULN2003**, controlado por un **ESP32-S3**. Igual que [protominirevolver](../protominirevolver/README.md), funciona como **slave del I2C de módulos** por el POGO y además acepta los mismos comandos por la consola USB. Para probarlo desde otra placa usar el [maestro de prueba](../protoministeppermaster/README.md).

## Pines

| Función | GPIO ESP32-S3 | Conexión |
| --- | --- | --- |
| ULN2003 IN1 | 10 | |
| ULN2003 IN2 | 11 | |
| ULN2003 IN3 | 12 | |
| ULN2003 IN4 | 13 | |
| SDA del slave | 6 | POGO.4 |
| SCL del slave | 7 | POGO.3 |
| GND | GND | POGO.2, masa común con el maestro |

- **Dirección I2C `0x31`**, 100 kHz, señales de 3,3 V. Pull-ups de SDA/SCL a 3,3 V (4,7 kΩ como punto de partida si no existen en el bus).
- Alimentar el ULN2003 y el motor desde 5 V con GND común; no desde un GPIO.
- Si el motor vibra sin girar o gira a tirones, el orden IN1..IN4 no coincide con el cableado: revisar `IN1_PIN … IN4_PIN`.

## Comandos

Los mismos comandos sirven en la consola USB de este módulo y en la del [maestro](../protoministeppermaster/README.md), que los convierte en tramas I2C. Monitor a **115200**, cada comando terminado en Enter (LF, CR o CRLF). Acepta mayúsculas o minúsculas.

| Comando | Acción | Ejemplo |
| --- | --- | --- |
| `aN` | Avanzar durante N milisegundos. | `a1500` avanza 1,5 s |
| `rN` | Retroceder durante N milisegundos. | `r800` retrocede 0,8 s |
| `s` | Parar y apagar bobinas. | `s` |
| `e` | Estado: sentido, pasos acumulados y ms restantes. | `e` |
| `h` / `?` | Ayuda. | `h` |

- N va de **1 a 600000 ms** (10 min). También se acepta un espacio: `a 1500`.
- Una orden nueva reemplaza la que está en curso, venga por I2C o por USB.
- A 500 pasos/s, `a1000` da unos 500 pasos: aproximadamente 1/4 de vuelta en un 28BYJ-48 (2048 pasos por vuelta en paso completo).

Respuestas en la consola USB del slave: `OK avance 1500 ms`, `OK parado pos=...`, `[estado] ...` y, al terminar el tiempo, `FIN pos=...` (también cuando la orden llegó por I2C). Los errores empiezan por `ERROR:`.

## Protocolo I2C (versión 1 del ministepper)

Definido en [Protocolo.h](Protocolo.h); mantener idéntica la copia del maestro. No es compatible con el protocolo del minirevolver (dirección, operaciones y tamaño de estado distintos). Enteros little endian.

**Orden, 10 bytes** (escritura del maestro):

| Byte | Contenido |
| --- | --- |
| 0 | `0xA5` |
| 1 | Versión `1` |
| 2 | Operación: `1` AVANZAR, `2` RETROCEDER, `3` PARAR |
| 3 | Secuencia |
| 4..7 | Tiempo en ms (uint32); se ignora en PARAR |
| 8 | `0` |
| 9 | CRC8 de los bytes 0..8 (polinomio 0x31, inicio 0) |

**Estado, 14 bytes** (lectura del maestro):

| Byte | Contenido |
| --- | --- |
| 0 | `0x5A` |
| 1 | Versión `1` |
| 2 | Flags: bit0 `FLAG_MOVIENDO`, bit1 `FLAG_RETROCESO` |
| 3 | Resultado de la última orden I2C: `0` OK, `2` FUERA_RANGO, `5` OPERACION_INVALIDA, `6` TRAMA_INVALIDA |
| 4 | Secuencia de la última orden I2C procesada |
| 5..8 | Posición en pasos (int32) |
| 9..12 | ms restantes (uint32) |
| 13 | CRC8 de los bytes 0..12 |

Los callbacks I2C solo copian la trama; la orden se ejecuta en `loop()`. La última orden válida reemplaza a una pendiente. Una respuesta OK significa que la orden se aceptó, no que el movimiento terminó: observar `FLAG_MOVIENDO`. Las órdenes de la consola USB no cambian la secuencia ni el resultado que ve el maestro. Si se pierde I2C, el movimiento aceptado sigue hasta cumplir su tiempo.

## Comportamiento

- Secuencia de paso completo con dos bobinas, un paso cada **2 ms** (`PERIODO_PASO_US`, 500 pasos/s). Si el motor pierde pasos o vibra sin girar, subir ese valor.
- Movimiento no bloqueante en `loop()` con `micros()`; I2C y USB se atienden durante el movimiento.
- Al terminar o con `s` se apagan las bobinas (sin par de retención, sin calentamiento).
- Arranca detenido, sin movimiento automático. `pos` cuenta pasos enviados; no hay encoder ni final de carrera.

## Carga

Seleccionar ESP32-S3 en Arduino. Mantener `Protocolo.h` junto al `.ino`. Para la consola por USB nativo activar **USB CDC On Boot**. No requiere bibliotecas externas.

El sketch no define tipos propios (`struct`) como parámetros: el IDE de Arduino inserta prototipos de funciones al inicio del `.ino` y fallaría con `'Linea' was not declared in this scope`. Si aparece ese error, se está compilando una copia antigua.

Pendiente de compilación y prueba en hardware por el usuario.
