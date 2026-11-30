// Prototipo ministepper: slave I2C 0x31 con motor unipolar (p. ej. 28BYJ-48) y driver ULN2003.
// Recibe ordenes por el I2C de modulos (POGO, igual que protominirevolver) y por consola USB:
//   aN = avanzar durante N ms      rN = retroceder durante N ms
//   s  = parar                     e  = estado      h / ? = ayuda
#include <Arduino.h>
#include <Wire.h>
#include <ctype.h>
#include <string.h>
#include "Protocolo.h"

#if !defined(CONFIG_IDF_TARGET_ESP32S3)
#error "Selecciona ESP32-S3: este sketch usa los GPIO del prototipo."
#endif

// Driver ULN2003: IN1..IN4.
constexpr uint8_t IN1_PIN = 10, IN2_PIN = 11, IN3_PIN = 12, IN4_PIN = 13;
constexpr uint8_t BOBINAS[4] = {IN1_PIN, IN2_PIN, IN3_PIN, IN4_PIN};
// I2C de modulos (slave), mismos pines que protominirevolver: POGO.4 SDA, POGO.3 SCL.
constexpr int SDA_PIN = 6, SCL_PIN = 7;

// Paso completo con dos bobinas: mas par que la secuencia de onda.
constexpr uint8_t SECUENCIA[4][4] = {
  {1, 1, 0, 0},
  {0, 1, 1, 0},
  {0, 0, 1, 1},
  {1, 0, 0, 1},
};
constexpr uint32_t PERIODO_PASO_US = 2000; // 500 pasos/s; bajar con cuidado.

int8_t sentido = 0;       // +1 avanza, -1 retrocede, 0 detenido.
uint8_t fase = 0;
int32_t posicion = 0;     // Pasos acumulados; sin encoder.
uint32_t inicioMs = 0, duracionMs = 0, ultimoPasoUs = 0;

// Buzon I2C: los callbacks solo copian; la orden se ejecuta en loop().
portMUX_TYPE buzonMux = portMUX_INITIALIZER_UNLOCKED;
uint8_t buzon[TAM_ORDEN];
bool pendiente = false, tramaMala = false;
uint8_t estadoPublicado[TAM_ESTADO] = {};
uint8_t resultado = RESULTADO_OK, ultimaSecuencia = 0;
bool pogo = false; // Controlador I2C iniciado; no indica conexion fisica al maestro.

char linea[32];
size_t largoLinea = 0;
bool lineaLarga = false;

void escribirFase(uint8_t f) {
  for (uint8_t i = 0; i < 4; ++i) digitalWrite(BOBINAS[i], SECUENCIA[f][i]);
}

void apagarBobinas() {
  for (uint8_t i = 0; i < 4; ++i) digitalWrite(BOBINAS[i], LOW);
}

void parar() {
  sentido = 0;
  apagarBobinas(); // Evita calentar motor y ULN2003 en reposo.
}

void iniciar(int8_t dir, uint32_t ms) {
  sentido = dir;
  duracionMs = ms;
  inicioMs = millis();
  ultimoPasoUs = micros() - PERIODO_PASO_US; // Primer paso inmediato.
  escribirFase(fase);
}

uint32_t restanteMs() {
  if (!sentido) return 0;
  uint32_t pasado = millis() - inicioMs;
  return pasado < duracionMs ? duracionMs - pasado : 0;
}

// Comun a I2C y consola. Una orden nueva reemplaza la que esta en curso.
uint8_t aplicar(uint8_t op, uint32_t ms) {
  switch (op) {
    case PARAR: parar(); return RESULTADO_OK;
    case AVANZAR:
    case RETROCEDER:
      if (ms < 1 || ms > TIEMPO_MAX_MS) return FUERA_RANGO;
      iniciar(op == AVANZAR ? 1 : -1, ms);
      return RESULTADO_OK;
    default: return OPERACION_INVALIDA;
  }
}

// Devuelve true en la vuelta en que termina el tiempo de movimiento.
bool servirMotor() {
  if (!sentido) return false;
  if (uint32_t(millis() - inicioMs) >= duracionMs) {
    parar();
    return true;
  }
  uint32_t ahora = micros();
  if (uint32_t(ahora - ultimoPasoUs) < PERIODO_PASO_US) return false;
  ultimoPasoUs += PERIODO_PASO_US;
  if (uint32_t(ahora - ultimoPasoUs) >= PERIODO_PASO_US) ultimoPasoUs = ahora; // Sin rafagas.
  fase = (fase + (sentido > 0 ? 1 : 3)) & 3;
  posicion += sentido;
  escribirFase(fase);
  return false;
}

void publicarEstado() {
  uint8_t p[TAM_ESTADO] = {0x5A, VERSION_PROTOCOLO};
  if (sentido) p[2] |= FLAG_MOVIENDO;
  if (sentido < 0) p[2] |= FLAG_RETROCESO;
  p[3] = resultado;
  p[4] = ultimaSecuencia;
  ponerInt32(p + 5, posicion);
  ponerUint32(p + 9, restanteMs());
  p[TAM_ESTADO - 1] = crc8(p, TAM_ESTADO - 1);
  portENTER_CRITICAL(&buzonMux);
  memcpy(estadoPublicado, p, TAM_ESTADO);
  portEXIT_CRITICAL(&buzonMux);
}

// Callbacks cortos: no mover el motor, imprimir ni esperar aqui.
void recibir(int cantidad) {
  uint8_t p[TAM_ORDEN];
  size_t n = 0;
  while (Wire.available()) {
    int dato = Wire.read();
    if (n < TAM_ORDEN) p[n] = uint8_t(dato);
    ++n;
  }
  bool valida = cantidad == int(TAM_ORDEN) && n == TAM_ORDEN;
  if (valida) valida = p[0] == 0xA5 && p[1] == VERSION_PROTOCOLO &&
                      p[8] == 0 && crc8(p, 9) == p[9];
  portENTER_CRITICAL(&buzonMux);
  if (!valida) tramaMala = true;
  else {
    memcpy(buzon, p, TAM_ORDEN); // La ultima orden valida reemplaza a una pendiente.
    pendiente = true;
  }
  portEXIT_CRITICAL(&buzonMux);
}

void responder() {
  uint8_t p[TAM_ESTADO];
  portENTER_CRITICAL(&buzonMux);
  memcpy(p, estadoPublicado, TAM_ESTADO);
  portEXIT_CRITICAL(&buzonMux);
  Wire.write(p, TAM_ESTADO);
}

void ayuda() {
  Serial.println("aN = avanzar N ms | rN = retroceder N ms (1..600000). Ejemplo: a1500");
  Serial.println("s = parar | e = estado | h / ? = ayuda");
}

void estado() {
  Serial.printf("[estado] I2C_iniciado=%u mov=%s pos=%ld restante_ms=%lu ultima_seq_I2C=%u resultado_I2C=%s\n",
                unsigned(pogo), sentido > 0 ? "avance" : (sentido < 0 ? "retroceso" : "no"),
                long(posicion), static_cast<unsigned long>(restanteMs()),
                unsigned(ultimaSecuencia), nombreResultado(resultado));
}

// Consola USB: no altera la secuencia ni el resultado que ve el maestro I2C.
void comandoConsola(char *s) {
  while (isspace(static_cast<unsigned char>(*s))) ++s;
  size_t n = strlen(s);
  while (n && isspace(static_cast<unsigned char>(s[n - 1]))) s[--n] = 0;
  if (!n) return;
  char c = tolower(static_cast<unsigned char>(s[0]));
  uint8_t op;
  uint32_t ms;
  if (c == 'a' || c == 'r') {
    if (!parsearTiempo(s, op, ms)) {
      Serial.println("ERROR: usar aN o rN con N en ms (1..600000)");
      return;
    }
    aplicar(op, ms);
    Serial.printf("OK %s %lu ms\n", op == AVANZAR ? "avance" : "retroceso", static_cast<unsigned long>(ms));
  } else if (n == 1 && c == 's') {
    aplicar(PARAR, 0);
    Serial.printf("OK parado pos=%ld\n", long(posicion));
  } else if (n == 1 && c == 'e') estado();
  else if (n == 1 && (c == 'h' || c == '?')) ayuda();
  else Serial.println("ERROR: comando desconocido. Escribe h");
}

void atenderConsola() {
  while (Serial.available()) {
    char c = char(Serial.read());
    if (c == '\n' || c == '\r') {
      if (lineaLarga) Serial.println("ERROR: linea demasiado larga");
      else if (largoLinea) {
        linea[largoLinea] = 0;
        comandoConsola(linea);
      }
      largoLinea = 0;
      lineaLarga = false;
    } else if (largoLinea < sizeof(linea) - 1) linea[largoLinea++] = c;
    else lineaLarga = true;
  }
}

void setup() {
  for (uint8_t i = 0; i < 4; ++i) pinMode(BOBINAS[i], OUTPUT);
  apagarBobinas();
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0); // No frenar los pasos si no hay monitor USB abierto.
#endif
  publicarEstado();
  Wire.onReceive(recibir);
  Wire.onRequest(responder);
  pogo = Wire.begin(uint8_t(DIRECCION_MINISTEPPER), SDA_PIN, SCL_PIN, uint32_t(100000));
  if (!pogo) Serial.println("No se pudo iniciar I2C POGO; solo consola USB.");
  Serial.println("Prototipo ministepper slave 0x31: POGO SDA=6 SCL=7; ULN2003 IN1..IN4 = 10/11/12/13.");
  ayuda();
}

void loop() {
  uint8_t p[TAM_ORDEN];
  portENTER_CRITICAL(&buzonMux);
  bool hayOrden = pendiente;
  if (hayOrden) { memcpy(p, buzon, TAM_ORDEN); pendiente = false; }
  bool mala = tramaMala;
  tramaMala = false;
  portEXIT_CRITICAL(&buzonMux);
  if (mala) resultado = TRAMA_INVALIDA;
  if (hayOrden) {
    ultimaSecuencia = p[3];
    resultado = aplicar(p[2], leerUint32(p + 4));
  }
  atenderConsola();
  if (servirMotor()) Serial.printf("FIN pos=%ld\n", long(posicion));
  publicarEstado();
}
