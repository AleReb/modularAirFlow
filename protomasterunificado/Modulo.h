#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <string.h>
#include "ProtocoloComun.h"

// Descriptor de un modulo slave. Agregar un modulo = crear su ModuloXxx.h y una fila en la tabla del .ino.
// Los tipos y funciones con Modulo viven en headers: el IDE de Arduino solo genera prototipos del .ino.
struct Modulo {
  // Configuracion (fija).
  const char *nombre;        // Prefijo en la consola: "rev a...", "step a...".
  const char *descripcion;
  uint8_t direccion, version, tamEstado;
  bool (*ocupado)(const uint8_t *estado);          // true mientras se mueve o trabaja.
  void (*mostrarEstado)(const uint8_t *estado);    // Imprime campos propios (sin salto final).
  void (*ayuda)();
  bool (*comando)(Modulo &m, char *args);          // Comandos propios; false si no lo reconoce.
  // Estado de comunicacion (se inicia en cero).
  uint8_t secuencia, secuenciaPendiente;
  bool secuenciaLista, esperando, respondia, ocupadoAnterior;
  uint32_t envioMs;
};

constexpr uint32_t TIMEOUT_CONFIRMACION_MS = 2000;

inline void prefijo(const Modulo &m) {
  Serial.print('['); Serial.print(m.nombre); Serial.print("] ");
}

inline bool consultar(Modulo &m, uint8_t *p) {
  if (m.tamEstado < bus::TAM_ESTADO_MIN || m.tamEstado > bus::TAM_ESTADO_MAX) return false;
  if (Wire.requestFrom(uint8_t(m.direccion), size_t(m.tamEstado), true) != m.tamEstado) {
    while (Wire.available()) Wire.read();
    return false;
  }
  for (size_t i = 0; i < m.tamEstado; ++i) p[i] = Wire.read();
  return p[0] == bus::CABECERA_ESTADO && p[1] == m.version &&
         bus::crc8(p, m.tamEstado - 1) == p[m.tamEstado - 1];
}

inline void imprimirEstado(Modulo &m, const uint8_t *p) {
  prefijo(m);
  m.mostrarEstado(p);
  Serial.print(" seq="); Serial.print(p[4]);
  Serial.print(" resultado="); Serial.println(bus::nombreResultado(p[3]));
}

inline void mostrarAhora(Modulo &m) {
  uint8_t p[bus::TAM_ESTADO_MAX];
  if (consultar(m, p)) imprimirEstado(m, p);
  else { prefijo(m); Serial.printf("0x%02X sin respuesta valida.\n", m.direccion); }
}

// Una orden pendiente por modulo; PARAR siempre se permite.
inline bool enviar(Modulo &m, uint8_t operacion, uint32_t argumento) {
  if (m.esperando && operacion != bus::OP_PARAR) {
    prefijo(m); Serial.println("Esperando confirmacion de la orden anterior. s sigue disponible.");
    return false;
  }
  // Leer antes de enviar evita reutilizar una secuencia si el maestro reinicia.
  uint8_t estado[bus::TAM_ESTADO_MAX];
  if (!consultar(m, estado)) {
    prefijo(m); Serial.printf("0x%02X sin respuesta valida; orden no enviada.\n", m.direccion);
    return false;
  }
  if (!m.secuenciaLista) { m.secuencia = estado[4]; m.secuenciaLista = true; }
  uint8_t p[bus::TAM_ORDEN] = {bus::CABECERA_ORDEN, m.version, operacion};
  p[3] = ++m.secuencia;
  bus::ponerUint32(p + 4, argumento);
  p[8] = 0;
  p[9] = bus::crc8(p, 9);
  Wire.beginTransmission(m.direccion);
  Wire.write(p, bus::TAM_ORDEN);
  uint8_t error = Wire.endTransmission();
  if (error) {
    prefijo(m); Serial.printf("Error I2C %u: ejecucion incierta; consultar e antes de repetir.\n", unsigned(error));
    return false;
  }
  m.secuenciaPendiente = p[3];
  m.esperando = true;
  m.envioMs = millis();
  prefijo(m); Serial.printf("Orden %u enviada, secuencia %u\n", unsigned(operacion), unsigned(p[3]));
  return true;
}

// Consulta periodica: confirma ordenes, avisa FIN y cambios de comunicacion.
inline void atenderModulo(Modulo &m) {
  uint8_t p[bus::TAM_ESTADO_MAX];
  bool valida = consultar(m, p);
  if (valida != m.respondia) {
    m.respondia = valida;
    prefijo(m);
    Serial.printf("0x%02X %s\n", m.direccion, valida ? "respondiendo." : "sin respuesta valida.");
  }
  if (valida) {
    if (m.esperando && p[4] == m.secuenciaPendiente) {
      m.esperando = false;
      prefijo(m); Serial.print("Orden procesada: "); Serial.println(bus::nombreResultado(p[3]));
    }
    bool ocupado = m.ocupado(p);
    if (m.ocupadoAnterior && !ocupado) { prefijo(m); Serial.print("FIN "); m.mostrarEstado(p); Serial.println(); }
    m.ocupadoAnterior = ocupado;
  }
  if (m.esperando && millis() - m.envioMs >= TIMEOUT_CONFIRMACION_MS) {
    m.esperando = false;
    prefijo(m); Serial.println("Sin confirmacion: ejecucion incierta. Consultar e; no se reenvia.");
  }
}
