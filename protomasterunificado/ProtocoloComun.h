#pragma once
#include <Arduino.h>

// Parte comun del estandar de modulos (ver README.md, "Estandar de modulos").
// Todo modulo slave del I2C de modulos respeta este formato:
//
// Orden, siempre 10 bytes:
//   0=0xA5 1=version 2=operacion 3=secuencia 4..7=argumento uint32 LE 8=0 9=CRC8(0..8)
// Estado, largo propio de cada modulo (minimo 6 bytes):
//   0=0x5A 1=version 2=flags 3=resultado 4=ultima secuencia ... ultimo=CRC8(resto)
//   flags bit0 = ocupado/moviendo en todos los modulos.
namespace bus {
constexpr uint8_t CABECERA_ORDEN = 0xA5;
constexpr uint8_t CABECERA_ESTADO = 0x5A;
constexpr size_t TAM_ORDEN = 10;
constexpr size_t TAM_ESTADO_MIN = 6;
constexpr size_t TAM_ESTADO_MAX = 32;
constexpr uint8_t OP_PARAR = 3;        // Igual en todos los modulos.
constexpr uint8_t FLAG_OCUPADO = 1;    // bit0 comun.

// Codigos de resultado globales: un modulo usa solo los que necesita, sin cambiar su numero.
enum Resultado : uint8_t { RESULTADO_OK = 0, OCUPADO = 1, FUERA_RANGO = 2, SIN_ORIGEN = 3,
  HOME_NO_ENCONTRADO = 4, OPERACION_INVALIDA = 5, TRAMA_INVALIDA = 6, RTC_NO_DISPONIBLE = 7,
  ERROR_SD = 8, FECHA_NO_VALIDA = 9 };

inline const char *nombreResultado(uint8_t r) {
  switch (r) {
    case RESULTADO_OK: return "OK";
    case OCUPADO: return "OCUPADO";
    case FUERA_RANGO: return "FUERA_RANGO";
    case SIN_ORIGEN: return "SIN_ORIGEN: ejecutar HOME";
    case HOME_NO_ENCONTRADO: return "HOME_NO_ENCONTRADO";
    case OPERACION_INVALIDA: return "OPERACION_INVALIDA";
    case TRAMA_INVALIDA: return "TRAMA_INVALIDA";
    case RTC_NO_DISPONIBLE: return "RTC_NO_DISPONIBLE";
    case ERROR_SD: return "ERROR_SD";
    case FECHA_NO_VALIDA: return "FECHA_NO_VALIDA: enviar fDD/MM/AAAA y luego hHH:MM:SS";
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
inline int32_t leerInt32(const uint8_t *p) {
  uint32_t v = leerUint32(p);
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
} // namespace bus
