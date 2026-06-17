// 4/10/2026 - Correction Integration
#include <Arduino.h>
#include <math.h>

const int IN1 = 11;
const int IN2 = 12;
const int BUTTON_PIN = 5;
const int ENC_A = 2;
const int ENC_B = 3;

const long COUNTS = 2200;
const long COUNTS90 = COUNTS / 4;
const long ERROR = 5;
bool nextForward = true;
const unsigned long PRINT_EVERY_MS = 250;
unsigned long lastPrint = 0;
const unsigned long MOVE_TIMEOUT_MS = 10000;

volatile long encoderCount = 0;

long readEncoderCountAtomic() { noInterrupts(); long c = encoderCount; interrupts(); return c; }

void encoderISR() {
  if (digitalRead(ENC_B) == HIGH) encoderCount--;
  else encoderCount++;
}

void forward() { digitalWrite(IN1, HIGH); digitalWrite(IN2, LOW); }
void reverse() { digitalWrite(IN1, LOW); digitalWrite(IN2, HIGH); }
void stopMotor() { digitalWrite(IN1, HIGH); digitalWrite(IN2, HIGH); }

bool buttonPressed() {
  if (digitalRead(BUTTON_PIN) == LOW) { delay(25); if (digitalRead(BUTTON_PIN) == LOW) { while (digitalRead(BUTTON_PIN) == LOW) {} delay(25); return true; } } return false;
}

void moveToTargetCount(long target) {
  long count = readEncoderCountAtomic();
  while (labs(count - target) > ERROR) {
    unsigned long passStart = millis();
    bool movingForward = (target > count);
    if (movingForward) forward(); else reverse();
    while (true) {
      count = readEncoderCountAtomic();
      if (movingForward && count >= target) break;
      if (!movingForward && count <= target) break;
      if (millis() - passStart > MOVE_TIMEOUT_MS) { Serial.println("!! MOVE TIMEOUT !!"); stopMotor(); return; }
    }
    stopMotor(); delay(100);
    count = readEncoderCountAtomic();
    Serial.print("target="); Serial.print(target); Serial.print(" count="); Serial.print(count); Serial.print(" error="); Serial.println(count - target);
  }
  stopMotor(); delay(100);
}

void setup() {
  pinMode(IN1, OUTPUT); pinMode(IN2, OUTPUT); pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(ENC_A, INPUT_PULLUP); pinMode(ENC_B, INPUT_PULLUP);
  Serial.begin(9600); stopMotor();
  attachInterrupt(digitalPinToInterrupt(ENC_A), encoderISR, RISING);
}

void loop() {
  if (buttonPressed()) {
    long current = readEncoderCountAtomic();
    long target = nextForward ? current + COUNTS90 : current - COUNTS90;
    Serial.print("Current count = "); Serial.print(current); Serial.print(" | Target count = "); Serial.println(target);
    moveToTargetCount(target);
    nextForward = !nextForward;
  }
  if (millis() - lastPrint >= PRINT_EVERY_MS) {
    lastPrint = millis();
    long c = readEncoderCountAtomic();
    Serial.print("count="); Serial.print(c); Serial.print(" deg="); Serial.println(((float)c / (float)COUNTS) * 360.0, 2);
  }
}
