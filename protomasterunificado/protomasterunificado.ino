// Maestro unificado de prueba ESP32-S3: una consola USB para todos los modulos del I2C de modulos.
// Comandos: "<modulo> <orden>" (rev home, step a1500) y globales (e, s, scan, h).
// Agregar un modulo: crear ModuloXxx.h siguiendo el estandar del README y sumar una fila a MODULOS.
#include <Arduino.h>
#include <Wire.h>
#include <ctype.h>
#include <string.h>
#include <strings.h>
#include "ProtocoloComun.h"
#include "Modulo.h"
#include "ModuloRevolver.h"
#include "ModuloMinistepper.h"

#if !defined(CONFIG_IDF_TARGET_ESP32S3)
#error "Selecciona ESP32-S3 para este maestro de prueba."
#endif

// I2C de modulos. Si se usa un PCB revolver como maestro, corresponden a su POGO.
constexpr int SDA_PIN = 6, SCL_PIN = 7;
constexpr uint32_t CONSULTA_MS = 50; // Un modulo por turno: cada uno se consulta cada 50 ms x N.

// Tabla de modulos: nombre, descripcion, direccion, version, largo de estado y funciones propias.
// Los campos de comunicacion que siguen quedan en cero.
Modulo MODULOS[] = {
  {"rev", "minirevolver (protominirevolver)", rev::DIRECCION, rev::VERSION, rev::TAM_ESTADO,
   rev::ocupado, rev::mostrarEstado, rev::ayuda, rev::comando},
  {"step", "ministepper (protoministepper)", step::DIRECCION, step::VERSION, step::TAM_ESTADO,
   step::ocupado, step::mostrarEstado, step::ayuda, step::comando},
};
constexpr size_t NUM_MODULOS = sizeof(MODULOS) / sizeof(MODULOS[0]);

char linea[48];
size_t longitud = 0;
bool desbordada = false;
uint32_t consultaMs = 0;
size_t turno = 0;

void ayudaGeneral() {
  Serial.println("Comandos: <modulo> <orden>. Monitor a 115200 con Nueva linea.");
  for (size_t i = 0; i < NUM_MODULOS; ++i) {
    Serial.printf("%s = 0x%02X %s\n", MODULOS[i].nombre, MODULOS[i].direccion, MODULOS[i].descripcion);
    MODULOS[i].ayuda();
  }
  Serial.println("Globales: e = estado de todos | s = parar todos | scan = buscar direcciones I2C | h / ? = ayuda");
  Serial.println("Comunes a cada modulo: <modulo> e = estado | <modulo> s = parar | <modulo> h = ayuda");
}

void escanear() {
  Serial.println("Escaneando 0x08..0x77:");
  uint8_t encontrados = 0;
  for (uint8_t a = 0x08; a <= 0x77; ++a) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() != 0) continue;
    ++encontrados;
    const char *nombre = "desconocido";
    for (size_t i = 0; i < NUM_MODULOS; ++i) if (MODULOS[i].direccion == a) nombre = MODULOS[i].nombre;
    Serial.printf("  0x%02X %s\n", a, nombre);
  }
  if (!encontrados) Serial.println("  ninguno: revisar SDA/SCL, GND y pull-ups.");
}

// Comandos comunes del estandar; el resto lo resuelve el modulo.
void comandoModulo(size_t i, char *args) {
  Modulo &m = MODULOS[i];
  if (!*args || !strcmp(args, "E")) mostrarAhora(m);
  else if (!strcmp(args, "S") || !strcmp(args, "STOP")) enviar(m, bus::OP_PARAR, 0);
  else if (!strcmp(args, "H") || !strcmp(args, "?")) m.ayuda();
  else if (!m.comando(m, args)) {
    prefijo(m);
    Serial.printf("Comando invalido. Escribe %s h\n", m.nombre);
  }
}

void comando(char *s) {
  while (isspace(static_cast<unsigned char>(*s))) ++s;
  size_t n = strlen(s);
  while (n && isspace(static_cast<unsigned char>(s[n - 1]))) s[--n] = 0;
  if (!n) return;
  for (size_t i = 0; i < n; ++i) s[i] = toupper(static_cast<unsigned char>(s[i]));
  // Separar primera palabra.
  char *args = s;
  while (*args && *args != ' ') ++args;
  if (*args) { *args++ = 0; while (*args == ' ') ++args; }
  for (size_t i = 0; i < NUM_MODULOS; ++i) {
    if (!strcasecmp(s, MODULOS[i].nombre)) { comandoModulo(i, args); return; }
  }
  if (*args) { Serial.println("Modulo desconocido. Escribe h."); return; }
  if (!strcmp(s, "H") || !strcmp(s, "?")) ayudaGeneral();
  else if (!strcmp(s, "E")) for (size_t i = 0; i < NUM_MODULOS; ++i) mostrarAhora(MODULOS[i]);
  else if (!strcmp(s, "S") || !strcmp(s, "STOP"))
    for (size_t i = 0; i < NUM_MODULOS; ++i) enviar(MODULOS[i], bus::OP_PARAR, 0);
  else if (!strcmp(s, "SCAN")) escanear();
  else Serial.println("Comando invalido. Escribe h.");
}

void atenderSerial() {
  // Presupuesto por vuelta para seguir consultando los modulos durante la entrada.
  for (uint8_t i = 0; i < 64 && Serial.available(); ++i) {
    char c = char(Serial.read());
    if (c == '\n' || c == '\r') {
      if (desbordada) Serial.println("Comando demasiado largo; descartado.");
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
  Serial.println("Maestro unificado: SDA=6 SCL=7, 100 kHz. Sin ordenes automaticas al arrancar.");
  ayudaGeneral();
  escanear();
}

void loop() {
  atenderSerial();
  if (millis() - consultaMs >= CONSULTA_MS) {
    consultaMs = millis();
    atenderModulo(MODULOS[turno]);
    turno = (turno + 1) % NUM_MODULOS;
  }
  delay(1);
}
