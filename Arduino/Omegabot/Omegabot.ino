// Arduino Uno / Nano, ATmega328P, 16 МГц. I²C адрес 0x12.
#include <Arduino.h>
#include <avr/interrupt.h>
#include <util/atomic.h>
// Контакты HC-SR04 по test.ino.
const byte TRIG = 10, ECHO = 11;
volatile unsigned int rangeMm = 0xffff;
volatile unsigned long lastCommand;
volatile bool moving;
volatile unsigned long echoStart = 0, echoWidth = 0;
volatile bool echoArmed = false, echoRise = false, echoDone = false;

// D11 = PB3 / PCINT3. Измеряем фронты независимо от обмена I2C.
ISR(PCINT0_vect) {
  if (!echoArmed) return;
  if (PINB & _BV(PB3)) { echoStart = micros(); echoRise = true; }
  else if (echoRise) {
    echoWidth = micros() - echoStart;
    echoDone = true;
    echoArmed = false;
  }
}

byte crc8(const byte *p, byte n) {
  byte crc = 0;
  while (n--) {
    crc ^= *p++;
    for (byte i = 0; i < 8; i++)
      crc = (crc >> 1) ^ ((crc & 1) ? 0x8c : 0);
  }
  return crc;
}

void motors(int left, int right) {
  digitalWrite(4, left > 0);
  digitalWrite(7, right > 0);
  analogWrite(5, abs(left));
  analogWrite(6, abs(right));
  moving = left || right;
}

// Аппаратный I²C. Команда 131 задаёт ШИМ, 233 запрашивает расстояние.
ISR(TWI_vect) {
  static byte rx[7], tx[3], n, pos;
  switch (TWSR & 0xf8) {
    case 0x60: case 0x68:                       // Начало записи
      n = 0;
      break;
    case 0x80:                                  // Байт от Raspberry Pi
      if (n < 7) rx[n++] = TWDR;
      else n = 8;
      break;
    case 0xa0:                                  // STOP или повторный START
      if (n == 7 && rx[0] == 131 && rx[1] == 5 && crc8(rx + 2, 4) == rx[6]) {
        motors(int(rx[2]) - rx[3], int(rx[4]) - rx[5]);
        lastCommand = millis();
      }
      break;
    case 0xa8: case 0xb0:                       // Начало чтения
      tx[0] = highByte(rangeMm);
      tx[1] = lowByte(rangeMm);
      tx[2] = crc8(tx, 2);
      pos = (n == 1 && rx[0] == 233) ? 0 : 3;
      TWDR = pos < 3 ? tx[pos++] : 0xff;
      break;
    case 0xb8:                                  // Следующий байт
      TWDR = pos < 3 ? tx[pos++] : 0xff;
      break;
  }
  TWCR = _BV(TWINT) | _BV(TWEN) | _BV(TWIE) | _BV(TWEA);
}

void setup() {
  for (byte pin = 4; pin <= 7; pin++) pinMode(pin, OUTPUT);
  motors(0, 0);
  pinMode(TRIG, OUTPUT);
  digitalWrite(TRIG, LOW);
  pinMode(ECHO, INPUT);
  PCIFR = _BV(PCIF0);
  PCMSK0 |= _BV(PCINT3);
  PCICR |= _BV(PCIE0);
  Serial.begin(115200);

  // D10 используется только как TRIG. PWM сервопривода отключён.

  TWAR = 0x12 << 1;
  TWCR = _BV(TWEN) | _BV(TWIE) | _BV(TWEA);
}

void loop() {
  noInterrupts();
  if (moving && millis() - lastCommand >= 350) motors(0, 0);
  interrupts();

  static unsigned long lastPing = 0, pingAt = 0, lastReport = 0;
  static bool waiting = false;
  unsigned long t = millis();
  if (waiting) {
    bool done;
    unsigned long width;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { done = echoDone; width = echoWidth; }
    if (done || micros() - pingAt >= 30000UL) {
      unsigned long mm = (width * 10 + 29) / 58;
      ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        echoArmed = false;
        rangeMm = (done && width && mm <= 4000) ? (mm < 20 ? 20 : mm) : 0xffff;
      }
      waiting = false;
    }
  }
  if (!waiting && t - lastPing >= 65) {
    lastPing = t;
    digitalWrite(TRIG, LOW);
    delayMicroseconds(2);
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
      echoRise = echoDone = false;
      echoWidth = 0;
      echoArmed = true;
    }
    pingAt = micros();
    digitalWrite(TRIG, HIGH);
    delayMicroseconds(10);
    digitalWrite(TRIG, LOW);
    waiting = true;
  }
  if (t - lastReport >= 500) {
    lastReport = t;
    unsigned int value;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { value = rangeMm; }
    if (value == 0xffff) Serial.println(F("RANGE NO_ECHO"));
    else { Serial.print(F("RANGE mm=")); Serial.println(value); }
  }
}
