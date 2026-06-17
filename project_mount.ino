// 4/20/2026 - ENA New Driver (latest)
#include <Arduino.h>
#include <Wire.h>
#include <math.h>

#define EEPROM_BASE_ADDR 0x50

// Motor Driver Pins
const int IN1 = 12;
const int IN2 = 11;
const int ENA = 5; // enable pin (PWM)

int MOTOR_SPEED = 150;

// Button Pins
const int BUTTON_PIN = 4;
const int CARE_PIN = 13;
const int PROGRAMMER_PIN = 10;
const int BUTTON1 = 8;
const int BUTTON2 = 9;

// Encoder Pins
const int ENC_A = 2;
const int ENC_B = 3;

// Encoder constants
const long COUNTS = 8800;
const long COUNTS90 = COUNTS / 4;
const long ERROR = 5;

// Slowdown behavior
const long SLOW_ZONE = 30;
const unsigned long CORRECTION_PULSE_MS = 14;
const unsigned long SETTLE_MS = 80;

bool nextForward = true;
const unsigned long PRINT_EVERY_MS = 250;
unsigned long lastPrint = 0;

const unsigned long MOVE_TIMEOUT_MS = 5000;

volatile long encoderCount = 0;
volatile uint8_t lastEncoded = 0;

long readEncoderCountAtomic() {
  noInterrupts();
  long c = encoderCount;
  interrupts();
  return c;
}

void encoderISR() {
  uint8_t a = digitalRead(ENC_A);
  uint8_t b = digitalRead(ENC_B);
  uint8_t encoded = (a << 1) | b;
  uint8_t transition = (lastEncoded << 2) | encoded;

  if (transition == 0b0001 || transition == 0b0111 ||
      transition == 0b1110 || transition == 0b1000) {
    encoderCount--;
  } else if (transition == 0b0010 || transition == 0b0100 ||
             transition == 0b1101 || transition == 0b1011) {
    encoderCount++;
  }
  lastEncoded = encoded;
}

void forward() {
  analogWrite(ENA, MOTOR_SPEED);
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
}

void reverse() {
  analogWrite(ENA, MOTOR_SPEED);
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);
}

void stopMotor() {
  analogWrite(ENA, 0);
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, HIGH);
}

bool buttonPressed() {
  if (digitalRead(BUTTON_PIN) == LOW) {
    delay(25);
    if (digitalRead(BUTTON_PIN) == LOW) {
      while (digitalRead(BUTTON_PIN) == LOW) {}
      delay(25);
      return true;
    }
  }
  return false;
}

bool careButtonPressed() {
  if (digitalRead(CARE_PIN) == LOW) {
    delay(25);
    if (digitalRead(CARE_PIN) == LOW) {
      while (digitalRead(CARE_PIN) == LOW) {}
      delay(25);
      return true;
    }
  }
  return false;
}

void moveTowardTarget(bool movingForward) {
  if (movingForward) forward();
  else reverse();
}

void pulseTowardTarget(bool movingForward) {
  if (movingForward) forward();
  else reverse();
  delay(CORRECTION_PULSE_MS);
  stopMotor();
  delay(SETTLE_MS);
}

void moveToTargetCount(long target) {
  unsigned long moveStart = millis();
  long count = readEncoderCountAtomic();

  while (labs(count - target) > ERROR) {
    count = readEncoderCountAtomic();
    long error = target - count;
    bool movingForward = (error > 0);

    if (millis() - moveStart > MOVE_TIMEOUT_MS) {
      Serial.println("!! MOVE TIMEOUT !!");
      stopMotor();
      return;
    }

    if (labs(error) > SLOW_ZONE) {
      moveTowardTarget(movingForward);
      while (true) {
        count = readEncoderCountAtomic();
        error = target - count;
        if (millis() - moveStart > MOVE_TIMEOUT_MS) { stopMotor(); return; }
        if (labs(error) <= SLOW_ZONE) { stopMotor(); delay(SETTLE_MS); break; }
        if ((movingForward && count >= target) || (!movingForward && count <= target)) { stopMotor(); delay(SETTLE_MS); break; }
      }
    } else {
      pulseTowardTarget(movingForward);
    }

    count = readEncoderCountAtomic();
    Serial.print("target="); Serial.print(target);
    Serial.print(" count="); Serial.print(count);
    Serial.print(" error="); Serial.println(count - target);
  }

  stopMotor();
  delay(100);
}

bool programmingMode() {
  return digitalRead(PROGRAMMER_PIN) == LOW;
}

// EEPROM helpers
byte eepromControlAddress(int addr) { return EEPROM_BASE_ADDR | ((addr >> 8) & 0x07); }
byte eepromWordAddress(int addr) { return addr & 0xFF; }

void writeEEPROMByte24LC16B(int addr, byte data) {
  Wire.beginTransmission(eepromControlAddress(addr));
  Wire.write(eepromWordAddress(addr));
  Wire.write(data);
  Wire.endTransmission();
  delay(10);
}

byte readEEPROMByte24LC16B(int addr) {
  Wire.beginTransmission(eepromControlAddress(addr));
  Wire.write(eepromWordAddress(addr));
  Wire.endTransmission(false);
  Wire.requestFrom((int)eepromControlAddress(addr), 1);
  if (Wire.available()) return Wire.read();
  return 0;
}

void writeEEPROMLong(int addr, long value) {
  for (int i = 0; i < 4; i++) {
    writeEEPROMByte24LC16B(addr + i, (value >> (8 * i)) & 0xFF);
  }
}

long readEEPROMLong(int addr) {
  long value = 0;
  for (int i = 0; i < 4; i++) {
    value |= ((long)readEEPROMByte24LC16B(addr + i)) << (8 * i);
  }
  return value;
}

long calcVelocity() {
  long ci, cf;
  noInterrupts(); ci = encoderCount; interrupts();
  delay(25);
  noInterrupts(); cf = encoderCount; interrupts();
  long velocity = labs(cf - ci);
  Serial.print("Snapshot V: "); Serial.println(velocity);
  return velocity;
}

void goHome() {
  reverse();
  delay(25);
  while (true) {
    if (calcVelocity() < 15) break;
  }
  stopMotor();
  delay(20);
  Serial.println("--- STOPPED ---");
  encoderCount = 0; delay(5);
  encoderCount = 0; delay(5);
  encoderCount = 0;
}

void setup() {
  pinMode(IN1, OUTPUT); pinMode(IN2, OUTPUT); pinMode(ENA, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(PROGRAMMER_PIN, INPUT_PULLUP);
  pinMode(BUTTON1, INPUT_PULLUP); pinMode(BUTTON2, INPUT_PULLUP);
  pinMode(CARE_PIN, INPUT_PULLUP);
  pinMode(ENC_A, INPUT_PULLUP); pinMode(ENC_B, INPUT_PULLUP);

  Serial.begin(9600);
  Wire.begin();
  analogWrite(ENA, MOTOR_SPEED);
  stopMotor();

  lastEncoded = (digitalRead(ENC_A) << 1) | digitalRead(ENC_B);
  attachInterrupt(digitalPinToInterrupt(ENC_A), encoderISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_B), encoderISR, CHANGE);

  goHome();
}

void loop() {
  bool needHome = false;

  if (buttonPressed() || careButtonPressed()) {
    if (nextForward) {
      moveToTargetCount(readEEPROMLong(0));
    } else {
      goHome();
    }
    nextForward = !nextForward;
  }

  while (programmingMode()) {
    Serial.println("On");
    while (digitalRead(BUTTON1) == LOW) { Serial.println("Button1 Pressed"); forward(); }
    stopMotor();
    while (digitalRead(BUTTON2) == LOW) { Serial.println("Button2 Pressed"); reverse(); }
    stopMotor();

    if (careButtonPressed()) {
      long current = readEncoderCountAtomic();
      if (current != readEEPROMLong(0)) writeEEPROMLong(0, current);
      needHome = true;
    }
  }

  delay(200);
  if (needHome) { goHome(); nextForward = true; needHome = false; }

  if (millis() - lastPrint >= PRINT_EVERY_MS) {
    lastPrint = millis();
    long c = readEncoderCountAtomic();
    float deg = ((float)c / (float)COUNTS) * 360.0;
    Serial.print("count="); Serial.print(c);
    Serial.print(" deg="); Serial.println(deg, 2);
  }
}
