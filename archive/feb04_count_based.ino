// FEB 4/2026 - Count Based
#include <Arduino.h>
#include <math.h>

const int IN1 = 12;
const int IN2 = 11;
const int BUTTON_PIN = 4;
const int ENC_A = 2;
const int ENC_B = 3;

const long COUNTS_PER_OUTPUT_REV = 2200;
const long COUNTS_FOR_90_DEG = COUNTS_PER_OUTPUT_REV / 4;
bool nextForward = true;
const unsigned long PRINT_EVERY_MS = 250;
unsigned long lastPrint = 0;
const unsigned long MOVE_TIMEOUT_MS = 4000;

volatile long encoderCount = 0;

long readEncoderCountAtomic() { noInterrupts(); long c = encoderCount; interrupts(); return c; }
void forward() { digitalWrite(IN1, HIGH); digitalWrite(IN2, LOW); }
void reverse() { digitalWrite(IN1, LOW); digitalWrite(IN2, HIGH); }
void stopMotor() { digitalWrite(IN1, HIGH); digitalWrite(IN2, HIGH); }

bool buttonPressed() {
  if (digitalRead(BUTTON_PIN) == LOW) { delay(25); if (digitalRead(BUTTON_PIN) == LOW) { while (digitalRead(BUTTON_PIN) == LOW) {} delay(25); return true; } } return false;
}

void moveToTargetCount(long targetCount) {
  unsigned long start = millis();
  long startCount = readEncoderCountAtomic();
  if (targetCount > startCount) forward(); else reverse();
  while (true) {
    long c = readEncoderCountAtomic();
    if (targetCount >= startCount && c >= targetCount) break;
    if (targetCount < startCount && c <= targetCount) break;
    if (millis() - start > MOVE_TIMEOUT_MS) { Serial.println("!! MOVE TIMEOUT !!"); break; }
  }
  stopMotor();
}

void encoderISR() { if (digitalRead(ENC_B) == HIGH) encoderCount++; else encoderCount--; }

void setup() {
  pinMode(IN1, OUTPUT); pinMode(IN2, OUTPUT); pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(ENC_A, INPUT_PULLUP); pinMode(ENC_B, INPUT_PULLUP);
  Serial.begin(9600); stopMotor();
  attachInterrupt(digitalPinToInterrupt(ENC_A), encoderISR, RISING);
  Serial.println("Ready: click button to move 90 degrees each time.");
}

void loop() {
  if (buttonPressed()) {
    long current = readEncoderCountAtomic();
    long target = nextForward ? current + COUNTS_FOR_90_DEG : current - COUNTS_FOR_90_DEG;
    Serial.print("Current count = "); Serial.print(current); Serial.print(" | Target count = "); Serial.println(target);
    moveToTargetCount(target);
    nextForward = !nextForward;
  }
  if (millis() - lastPrint >= PRINT_EVERY_MS) {
    lastPrint = millis();
    long c = readEncoderCountAtomic();
    Serial.print("count="); Serial.print(c); Serial.print(" deg="); Serial.println(((float)c / (float)COUNTS_PER_OUTPUT_REV) * 360.0, 2);
  }
}
