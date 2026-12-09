// Maestro de prueba ESP32-S3: recibe comandos por USB y los envia por I2C al ministepper 0x31.
//   aN = avanzar N ms      rN = retroceder N ms      s = parar
//   e  = estado del slave  h / ? = ayuda
#include <Arduino.h>
#include <Wire.h>
#include <ctype.h>
#include <string.h>
#include "Protocolo.h"

#if !defined(CONFIG_IDF_TARGET_ESP32S3)
#error "Selecciona ESP32-S3 para este maestro de prueba."
#endif

// Si se usa un PCB revolver como maestro, corresponden a su POGO.
constexpr int SDA_PIN = 6, SCL_PIN = 7;
constexpr uint32_t CONSULTA_MS = 100, TIMEOUT_CONFIRMACION_MS = 2000;

uint8_t secuencia = 0, secuenciaPendiente = 0;
bool esperando = false, secuenciaInicializada = false;
bool moviendoAnterior = false, slaveRespondia = false;
uint32_t envioMs = 0, consultaMs = 0;
char linea[32];
size_t longitud = 0;
bool desbordada = false;

bool consultar(uint8_t *p) {
  if (Wire.requestFrom(uint8_t(DIRECCION_MINISTEPPER), size_t(TAM_ESTADO), true) != TAM_ESTADO) {
    while (Wire.available()) Wire.read();
    return false;
  }
  for (size_t i = 0; i < TAM_ESTADO; ++i) p[i] = Wire.read();
  return p[0] == 0x5A && p[1] == VERSION_PROTOCOLO && crc8(p, TAM_ESTADO - 1) == p[TAM_ESTADO - 1];
}

void mostrarEstado(const uint8_t *p) {
  const char *mov = !(p[2] & FLAG_MOVIENDO) ? "no" : ((p[2] & FLAG_RETROCESO) ? "retroceso" : "avance");
  Serial.printf("[estado] mov=%s pos=%ld restante_ms=%lu seq=%u resultado=%s\n", mov,
                long(leerInt32(p + 5)), static_cast<unsigned long>(leerUint32(p + 9)),
                unsigned(p[4]), nombreResultado(p[3]));
}

void enviar(uint8_t operacion, uint32_t ms) {
  // Leer antes de enviar evita reutilizar la ultima secuencia si el maestro reinicia.
  uint8_t estado[TAM_ESTADO];
  if (!consultar(estado)) {
    Serial.println("Slave 0x31 sin respuesta valida; orden no enviada.");
    return;
  }
  if (!secuenciaInicializada) {
    secuencia = estado[4];
    secuenciaInicializada = true;
  }
  uint8_t p[TAM_ORDEN] = {0xA5, VERSION_PROTOCOLO, operacion};
  p[3] = ++secuencia;
  ponerUint32(p + 4, ms);
  p[8] = 0;
  p[9] = crc8(p, 9);
  Wire.beginTransmission(DIRECCION_MINISTEPPER);
  Wire.write(p, TAM_ORDEN);
  uint8_t error = Wire.endTransmission();
  if (error) {
    Serial.printf("Error I2C %u: ejecucion incierta; consultar e antes de repetir.\n", unsigned(error));
    return;
  }
  // Una orden nueva reemplaza a la anterior; solo se espera la ultima.
  secuenciaPendiente = p[3];
  esperando = true;
  envioMs = millis();
  if (operacion == PARAR) Serial.printf("Enviado: parar (seq %u)\n", unsigned(p[3]));
  else Serial.printf("Enviado: %s %lu ms (seq %u)\n", operacion == AVANZAR ? "avance" : "retroceso",
                     static_cast<unsigned long>(ms), unsigned(p[3]));
}

void ayuda() {
  Serial.println("aN = avanzar N ms | rN = retroceder N ms (1..600000). Ejemplo: a1500");
  Serial.println("s = parar | e = estado del slave | h / ? = ayuda. Enviar con Nueva linea.");
}

void comando(char *s) {
  while (isspace(static_cast<unsigned char>(*s))) ++s;
  size_t n = strlen(s);
  while (n && isspace(static_cast<unsigned char>(s[n - 1]))) s[--n] = 0;
  if (!n) return;
  char c = tolower(static_cast<unsigned char>(s[0]));
  uint8_t op;
  uint32_t ms;
  if (c == 'a' || c == 'r') {
    if (parsearTiempo(s, op, ms)) enviar(op, ms);
    else Serial.println("ERROR: usar aN o rN con N en ms (1..600000)");
  } else if (n == 1 && c == 's') enviar(PARAR, 0);
  else if (n == 1 && c == 'e') {
    uint8_t estado[TAM_ESTADO];
    if (consultar(estado)) mostrarEstado(estado);
    else Serial.println("Slave 0x31 sin respuesta valida.");
  } else if (n == 1 && (c == 'h' || c == '?')) ayuda();
  else Serial.println("ERROR: comando desconocido. Escribe h");
}

void atenderSerial() {
  for (uint8_t i = 0; i < 64 && Serial.available(); ++i) {
    char c = char(Serial.read());
    if (c == '\n' || c == '\r') {
      if (desbordada) Serial.println("ERROR: linea demasiado larga");
      else if (longitud) { linea[longitud] = 0; comando(linea); }
      longitud = 0;
      desbordada = false;
    } else if (longitud < sizeof(linea) - 1) linea[longitud++] = c;
    else desbordada = true;
  }
}

void setup() {
  Serial.begin(115200);
  if (!Wire.begin(SDA_PIN, SCL_PIN, uint32_t(100000))) {
    Serial.println("No se pudo iniciar I2C master.");
    while (true) delay(1000);
  }
  Wire.setTimeOut(100);
  delay(1000);
  Serial.println("Master ministepper: SDA=6 SCL=7; slave=0x31. Sin ordenes automaticas al arrancar.");
  ayuda();
}

void loop() {
  atenderSerial();
  if (millis() - consultaMs >= CONSULTA_MS) {
    consultaMs = millis();
    uint8_t estado[TAM_ESTADO];
    bool valida = consultar(estado);
    if (valida != slaveRespondia) {
      slaveRespondia = valida;
      Serial.println(valida ? "Slave 0x31 respondiendo." : "Slave 0x31 sin respuesta valida.");
    }
    if (valida) {
      if (esperando && estado[4] == secuenciaPendiente) {
        esperando = false;
        Serial.printf("Orden procesada: %s\n", nombreResultado(estado[3]));
      }
      bool moviendo = estado[2] & FLAG_MOVIENDO;
      if (moviendoAnterior && !moviendo) Serial.printf("FIN pos=%ld\n", long(leerInt32(estado + 5)));
      moviendoAnterior = moviendo;
    }
  }
  if (esperando && millis() - envioMs >= TIMEOUT_CONFIRMACION_MS) {
    esperando = false;
    Serial.println("Sin confirmacion: ejecucion incierta. Consultar e; no se reenvia.");
  }
  delay(1);
}
