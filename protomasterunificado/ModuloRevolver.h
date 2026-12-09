#pragma once
#include <Arduino.h>
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "Modulo.h"

// Minirevolver (protominirevolver). Valores copiados de su Protocolo.h, version 2: mantenerlos iguales.
namespace rev {
constexpr uint8_t DIRECCION = 0x30;
constexpr uint8_t VERSION = 2;
constexpr uint8_t TAM_ESTADO = 22;
enum Operacion : uint8_t { MOVER = 1, HOME = 2, PARAR = 3, AJUSTAR_RTC = 4, PROBAR_SD = 5,
  AJUSTAR_FECHA = 6, AJUSTAR_HORA = 7 };
constexpr uint8_t FLAG_MOVIENDO = 1, FLAG_HOME = 2, FLAG_REFERENCIADO = 4, FLAG_SWITCH = 8,
  FLAG_RTC = 16, FLAG_HORA_VALIDA = 32, FLAG_SD = 64, FLAG_ERROR_SD = 128;
constexpr uint32_t UNIX_MIN = 946684800UL;  // 2000-01-01 UTC.
constexpr uint32_t UNIX_MAX = 4102444799UL; // 2099-12-31 UTC.
constexpr int32_t MAX_POSICION = 2000;

inline bool fechaPermitida(uint32_t fecha) {
  uint32_t anio = fecha / 10000, mes = (fecha / 100) % 100, dia = fecha % 100;
  if (anio < 2000 || anio > 2099 || mes < 1 || mes > 12 || dia < 1) return false;
  const uint8_t dias[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return dia <= unsigned(dias[mes - 1] + (mes == 2 && anio % 4 == 0));
}

// fDD/MM/AAAA -> AAAAMMDD
inline bool parsearFecha(const char *s, uint32_t &fecha) {
  if (strlen(s) != 11 || (s[0] != 'f' && s[0] != 'F') || s[3] != '/' || s[6] != '/') return false;
  for (uint8_t i = 1; i < 11; ++i)
    if (i != 3 && i != 6 && (s[i] < '0' || s[i] > '9')) return false;
  uint32_t dia = (s[1] - '0') * 10 + s[2] - '0';
  uint32_t mes = (s[4] - '0') * 10 + s[5] - '0';
  uint32_t anio = (s[7] - '0') * 1000 + (s[8] - '0') * 100 + (s[9] - '0') * 10 + s[10] - '0';
  fecha = anio * 10000 + mes * 100 + dia;
  return fechaPermitida(fecha);
}

// hHH:MM:SS -> segundos desde medianoche
inline bool parsearHora(const char *s, uint32_t &segundos) {
  if (strlen(s) != 9 || (s[0] != 'h' && s[0] != 'H') || s[3] != ':' || s[6] != ':') return false;
  for (uint8_t i = 1; i < 9; ++i)
    if (i != 3 && i != 6 && (s[i] < '0' || s[i] > '9')) return false;
  uint32_t hh = (s[1] - '0') * 10 + s[2] - '0';
  uint32_t mm = (s[4] - '0') * 10 + s[5] - '0';
  uint32_t ss = (s[7] - '0') * 10 + s[8] - '0';
  segundos = hh * 3600 + mm * 60 + ss;
  return hh < 24 && mm < 60 && ss < 60;
}

inline bool ocupado(const uint8_t *p) { return p[2] & (FLAG_MOVIENDO | FLAG_HOME); }

inline void mostrarEstado(const uint8_t *p) {
  if (p[2] & FLAG_HORA_VALIDA) {
    // Aritmetica uint32: funciona despues de 2038.
    uint32_t epoch = bus::leerUint32(p + 13);
    uint32_t dias = (epoch - UNIX_MIN) / 86400;
    unsigned anio = 2000, mes = 1;
    while (dias >= unsigned(anio % 4 == 0 ? 366 : 365)) {
      dias -= anio % 4 == 0 ? 366 : 365;
      ++anio;
    }
    const uint8_t diasMes[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    while (mes < 12) {
      unsigned limite = diasMes[mes - 1] + (mes == 2 && anio % 4 == 0);
      if (dias < limite) break;
      dias -= limite;
      ++mes;
    }
    Serial.printf("fecha=%02u/%02u/%04u hora=%02u:%02u:%02u UTC ", unsigned(dias + 1), mes, anio,
                  unsigned((epoch / 3600) % 24), unsigned((epoch / 60) % 60), unsigned(epoch % 60));
  } else Serial.print("fecha=--/--/---- hora=--:--:-- ");
  Serial.printf("pos=%ld destino=%ld moviendo=%u homing=%u origen=%u switch=%u RTC=%u horaValida=%u SD=%u errorSD=%u logsPerdidos=%lu",
                long(bus::leerInt32(p + 5)), long(bus::leerInt32(p + 9)),
                unsigned(bool(p[2] & FLAG_MOVIENDO)), unsigned(bool(p[2] & FLAG_HOME)),
                unsigned(bool(p[2] & FLAG_REFERENCIADO)), unsigned(bool(p[2] & FLAG_SWITCH)),
                unsigned(bool(p[2] & FLAG_RTC)), unsigned(bool(p[2] & FLAG_HORA_VALIDA)),
                unsigned(bool(p[2] & FLAG_SD)), unsigned(bool(p[2] & FLAG_ERROR_SD)),
                static_cast<unsigned long>(bus::leerUint32(p + 17)));
}

inline void ayuda() {
  Serial.println("  rev home          buscar origen");
  Serial.println("  rev 1 / 2 / 3     ir a 150 / 350 / 550 pasos absolutos");
  Serial.println("  rev m 800         ir a 800 pasos absolutos (0..2000)");
  Serial.println("  rev f09/11/2026   fecha DD/MM/AAAA | rev h11:11:11 = hora HH:MM:SS UTC");
  Serial.println("  rev rtc 1794222000  ajustar hora Unix UTC | rev rtc = estado");
  Serial.println("  rev sd            remontar y probar la SD");
  Serial.println("  rev s / rev e     parar / estado");
}

// args llega en mayusculas, sin espacios al inicio ni al final.
inline bool comando(Modulo &m, char *s) {
  if (!strcmp(s, "HOME")) enviar(m, HOME, 0);
  else if (!strcmp(s, "SD")) enviar(m, PROBAR_SD, 0);
  else if (!strcmp(s, "RTC")) mostrarAhora(m);
  else if (strlen(s) == 1 && s[0] >= '1' && s[0] <= '3') {
    const int32_t posiciones[] = {150, 350, 550};
    enviar(m, MOVER, uint32_t(posiciones[s[0] - '1']));
  } else if (!strncmp(s, "M ", 2)) {
    char *fin;
    errno = 0;
    long pasos = strtol(s + 2, &fin, 10);
    if (fin != s + 2 && *fin == '\0' && errno != ERANGE && pasos >= 0 && pasos <= MAX_POSICION)
      enviar(m, MOVER, uint32_t(pasos));
    else { prefijo(m); Serial.println("Usar rev m pasos, entre 0 y 2000."); }
  } else if (!strncmp(s, "RTC ", 4)) {
    char *inicio = s + 4;
    while (isspace(static_cast<unsigned char>(*inicio))) ++inicio;
    char *fin;
    errno = 0;
    unsigned long epoch = strtoul(inicio, &fin, 10);
    if (*inicio >= '0' && *inicio <= '9' && fin != inicio && *fin == '\0' &&
        errno != ERANGE && epoch >= UNIX_MIN && epoch <= UNIX_MAX)
      enviar(m, AJUSTAR_RTC, uint32_t(epoch));
    else { prefijo(m); Serial.println("Usar rev rtc unixUTC, entre 946684800 y 4102444799."); }
  } else if (s[0] == 'F') {
    uint32_t fecha;
    if (parsearFecha(s, fecha)) enviar(m, AJUSTAR_FECHA, fecha);
    else { prefijo(m); Serial.println("Fecha invalida: usar fDD/MM/AAAA (2000..2099)."); }
  } else if (s[0] == 'H' && strlen(s) > 1) {
    uint32_t segundos;
    if (parsearHora(s, segundos)) enviar(m, AJUSTAR_HORA, segundos);
    else { prefijo(m); Serial.println("Hora invalida: usar hHH:MM:SS (00:00:00..23:59:59)."); }
  } else return false;
  return true;
}
} // namespace rev
