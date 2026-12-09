#pragma once
#include <Arduino.h>
#include <string.h>
#include "Modulo.h"

// Ministepper (protoministepper). Valores copiados de su Protocolo.h, version 1: mantenerlos iguales.
namespace step {
constexpr uint8_t DIRECCION = 0x31;
constexpr uint8_t VERSION = 1;
constexpr uint8_t TAM_ESTADO = 14;
enum Operacion : uint8_t { AVANZAR = 1, RETROCEDER = 2, PARAR = 3 };
constexpr uint8_t FLAG_MOVIENDO = 1, FLAG_RETROCESO = 2;
constexpr uint32_t TIEMPO_MAX_MS = 600000;

// "A1500", "A 1500", "R800" -> operacion y ms (1..600000).
inline bool parsearTiempo(const char *s, uint8_t &op, uint32_t &ms) {
  if (s[0] == 'a' || s[0] == 'A') op = AVANZAR;
  else if (s[0] == 'r' || s[0] == 'R') op = RETROCEDER;
  else return false;
  ++s;
  while (*s == ' ') ++s;
  if (!*s) return false;
  uint32_t n = 0;
  for (; *s; ++s) {
    if (*s < '0' || *s > '9') return false;
    n = n * 10 + uint32_t(*s - '0');
    if (n > TIEMPO_MAX_MS) return false;
  }
  if (n < 1) return false;
  ms = n;
  return true;
}

inline bool ocupado(const uint8_t *p) { return p[2] & FLAG_MOVIENDO; }

inline void mostrarEstado(const uint8_t *p) {
  const char *mov = !(p[2] & FLAG_MOVIENDO) ? "no" : ((p[2] & FLAG_RETROCESO) ? "retroceso" : "avance");
  Serial.printf("mov=%s pos=%ld restante_ms=%lu", mov, long(bus::leerInt32(p + 5)),
                static_cast<unsigned long>(bus::leerUint32(p + 9)));
}

inline void ayuda() {
  Serial.println("  step a1500        avanzar 1500 ms (1..600000)");
  Serial.println("  step r800         retroceder 800 ms");
  Serial.println("  step s / step e   parar / estado");
}

inline bool comando(Modulo &m, char *s) {
  uint8_t op;
  uint32_t ms;
  if (s[0] != 'A' && s[0] != 'R') return false;
  if (parsearTiempo(s, op, ms)) enviar(m, op, ms);
  else { prefijo(m); Serial.println("Usar step aN o step rN con N en ms (1..600000)."); }
  return true;
}
} // namespace step
