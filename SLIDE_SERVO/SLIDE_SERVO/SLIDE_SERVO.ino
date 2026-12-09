
#include <ESP32Servo.h>

Servo servoMotor;

// Configuracion de pines
const int SERVO_PIN = 4;
const int BUTTON_PIN = 9;

// Configuracion de movimiento
const int ANGULO_MIN = 0;
const int ANGULO_MAX = 180;

const int VELOCIDAD = 700;

// Tiempo entre incrementos
const int INTERVALO = 15;

// Variables
int posicion = 0;

void moverServo(int destino) {

  int paso = (destino > posicion) ? 1 : -1;

  while (posicion != destino) {

    posicion += paso;

    servoMotor.write(posicion);

    delay(INTERVALO * 100 / VELOCIDAD);
  }
}

void ejecutarCiclo() {

  // Movimiento de 0 a 180 grados
  moverServo(ANGULO_MAX);

  // Pausa de 2 segundos
  delay(700);

  // Movimiento de 180 a 0 grados
  moverServo(ANGULO_MIN);

  // Pausa de 1 segundo
  delay(300);
}

void setup() {

  servoMotor.setPeriodHertz(50);

  servoMotor.attach(SERVO_PIN, 500, 2400);

  pinMode(BUTTON_PIN, INPUT_PULLUP);

  servoMotor.write(ANGULO_MIN);

  delay(500);
}

void loop() {

  if (digitalRead(BUTTON_PIN) == LOW) {

    delay(40);

    if (digitalRead(BUTTON_PIN) == LOW) {

      ejecutarCiclo();

      // Esperar liberacion del boton
      while (digitalRead(BUTTON_PIN) == LOW) {
        delay(10);
      }
    }
  }
}
