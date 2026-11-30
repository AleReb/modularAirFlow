# Maestro I2C sencillo para probar el ministepper

[protoministeppermaster.ino](protoministeppermaster.ino) se carga en **otro ESP32-S3**. Recibe comandos por el monitor serie USB y los envía por I2C al [prototipo ministepper](../protoministepper/README.md), dirección `0x31`. Solo usa `Wire` y el `Protocolo.h` incluido; no controla un motor local.

## Cableado

Por defecto, **SDA=GPIO6** y **SCL=GPIO7**, como `protominirevolvermaster`. Si también es un PCB revolver, corresponden a su POGO. Se pueden cambiar `SDA_PIN` y `SCL_PIN`.

| Maestro | Slave ministepper | Función |
| --- | --- | --- |
| GPIO6 / POGO.4 | POGO.4 / GPIO6 | SDA |
| GPIO7 / POGO.3 | POGO.3 / GPIO7 | SCL |
| GND / POGO.2 | POGO.2 / GND | Masa común |

Pull-ups de SDA y SCL a **3,3 V** (4,7 kΩ por línea como punto de partida si no existen ya). 100 kHz. No cruzar SDA y SCL. Dejar POGO.1 (12 V) desconectado si se usan cables hacia una placa de desarrollo.

## Comandos

Abrir el `.ino`, seleccionar ESP32-S3 y mantener `Protocolo.h` junto al sketch. Si se usa USB nativo, activar **USB CDC On Boot**. Monitor a **115200**, con **Nueva línea** o **Ambos NL y CR**.

| Comando | Acción |
| --- | --- |
| `aN` | Pedir avance durante N ms (1..600000). Ejemplo: `a1500` |
| `rN` | Pedir retroceso durante N ms. Ejemplo: `r800` |
| `s` | Pedir parada |
| `e` | Consultar y mostrar el estado del slave |
| `h` / `?` | Ayuda |

Mensajes:

| Mensaje | Significado |
| --- | --- |
| `Enviado: avance 1500 ms (seq 4)` | Trama escrita en el bus. |
| `Orden procesada: OK` | El slave publicó esa secuencia con su resultado. El movimiento puede seguir en curso. |
| `FIN pos=750` | El slave dejó de moverse (el maestro consulta cada 100 ms). |
| `[estado] mov=avance pos=300 restante_ms=900 seq=4 resultado=OK` | Respuesta a `e`. |
| `Slave 0x31 respondiendo.` / `sin respuesta valida.` | Cambio en la comunicación. |
| `Sin confirmacion: ejecucion incierta.` | Pasaron 2 s sin ver la secuencia enviada; no se reenvía. Consultar `e`. |

Antes de cada orden se lee el estado del slave; al arrancar, el maestro toma su secuencia para no reutilizar una antigua. Se puede mandar una orden nueva sin esperar la anterior: el slave la reemplaza. No se envía ninguna orden al arrancar.

Pendiente de compilación y prueba en hardware por el usuario.
