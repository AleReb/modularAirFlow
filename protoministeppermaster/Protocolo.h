#pragma once
#include <Arduino.h>

// Protocolo I2C del ministepper. Mantener identico en protoministepper y protoministeppermaster.
// Bytes explicitos, sin enviar structs. Enteros little endian.
//
// Orden (10 bytes):  0=0xA5 1=version 2=operacion 3=secuencia 4..7=ms (uint32) 8=0 9=CRC8(0..8)
// Estado (14 bytes): 0=0x5A 1=version 2=flags 3=resultado 4=ultima secuencia
//                    5..8=posicion en pasos (int32) 9..12=ms restantes (uint32) 13=CRC8(0..12)
constexpr uint8_t DIRECCION_MINISTEPPER = 0x31;
constexpr uint8_t VERSION_PROTOCOLO = 1;
constexpr size_t TAM_ORDEN = 10;
constexpr size_t TAM_ESTADO = 14;
constexpr uint32_t TIEMPO_MAX_MS = 600000; // 10 min por orden.

enum Operacion : uint8_t { AVANZAR = 1, RETROCEDER = 2, PARAR = 3 };
enum Resultado : uint8_t { RESULTADO_OK = 0, FUERA_RANGO = 2, OPERACION_INVALIDA = 5,
  TRAMA_INVALIDA = 6 };
constexpr uint8_t FLAG_MOVIENDO = 1;
constexpr uint8_t FLAG_RETROCESO = 2; // Valido solo con FLAG_MOVIENDO.

inline const char *nombreResultado(uint8_t r) {
  switch (r) {
    case RESULTADO_OK: return "OK";
    case FUERA_RANGO: return "FUERA_RANGO: ms entre 1 y 600000";
    case OPERACION_INVALIDA: return "OPERACION_INVALIDA";
    case TRAMA_INVALIDA: return "TRAMA_INVALIDA";
    default: return "DESCONOCIDO";
  }
}

inline void ponerUint32(uint8_t *p, uint32_t v) {
  for (uint8_t i = 0; i < 4; ++i) p[i] = uint8_t(v >> (8 * i));
}
inline uint32_t leerUint32(const uint8_t *p) {
  uint32_t v = 0;
  for (uint8_t i = 0; i < 4; ++i) v |= uint32_t(p[i]) << (8 * i);
  return v;
}
inline void ponerInt32(uint8_t *p, int32_t valor) { ponerUint32(p, static_cast<uint32_t>(valor)); }
inline int32_t leerInt32(const uint8_t *p) {
  uint32_t v = leerUint32(p);
  // Conversion explicita de complemento a dos.
  return (v & 0x80000000UL) ? int32_t(int64_t(v) - 0x100000000LL) : int32_t(v);
}

inline uint8_t crc8(const uint8_t *datos, size_t n) {
  uint8_t crc = 0;
  for (size_t i = 0; i < n; ++i) {
    crc ^= datos[i];
    for (uint8_t b = 0; b < 8; ++b)
      crc = (crc & 0x80) ? uint8_t((crc << 1) ^ 0x31) : uint8_t(crc << 1);
  }
  return crc;
}

// Acepta "a1500", "A 1500", "r800". Devuelve false si no es aN/rN valido.
inline bool parsearTiempo(const char *s, uint8_t &op, uint32_t &ms) {
  char c = s[0];
  if (c == 'a' || c == 'A') op = AVANZAR;
  else if (c == 'r' || c == 'R') op = RETROCEDER;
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
