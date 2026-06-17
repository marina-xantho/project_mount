// 4/10/2026 - Drifting Corrected
#include <Arduino.h>
#include <math.h>

const int IN1 = 11;
const int IN2 = 12;
const int BUTTON_PIN = 5;
const int ENC_A = 2;
const int ENC_B = 3;

const long COUNTS = 8800;
const long COUNTS90 = COUNTS / 4;
const long ERROR = 0;
const long SLOW_ZONE = 40;
const unsigned long CORRECTION_PULSE_MS = 8;
const unsigned long SETTLE_MS = 60;
bool nextForward = true;
const unsigned long PRINT_EVERY_MS = 250;
unsigned long lastPrint = 0;
const unsigned long MOVE_TIMEOUT_MS = 20000;

volatile long encoderCount = 0;
volatile uint8_t lastEncoded = 0;

long readEncoderCountAtomic() { noInterrupts(); long c = encoderCount; interrupts(); return c; }

void encoderISR() {
  uint8_t a = digitalRead(ENC_A), b = digitalRead(ENC_B);
  uint8_t encoded = (a << 1) | b;
  uint8_t transition = (lastEncoded << 2) | encoded;
  if (transition == 0b0001 || transition == 0b0111 || transition == 0b1110 || transition == 0b1000) encoderCount--;
  else if (transition == 0b0010 || transition == 0b0100 || transition == 0b1101 || transition == 0b1011) encoderCount++;
  lastEncoded = encoded;
}

void forward() { digitalWrite(IN1, HIGH); digitalWrite(IN2, LOW); }
void reverse() { digitalWrite(IN1, LOW); digitalWrite(IN2, HIGH); }
void stopMotor() { digitalWrite(IN1, HIGH); digitalWrite(IN2, HIGH); }

bool buttonPressed() {
  if (digitalRead(BUTTON_PIN) == LOW) { delay(25); if (digitalRead(BUTTON_PIN) == LOW) { while (digitalRead(BUTTON_PIN) == LOW) {} delay(25); return true; } } return false;
}

void moveTowardTarget(bool movingForward) { if (movingForward) forward(); else reverse(); }
void pulseTowardTarget(bool movingForward) {
  if (movingForward) forward(); else reverse();
  delay(CORRECTION_PULSE_MS); stopMotor(); delay(SETTLE_MS);
}

void moveToTargetCount(long target) {
  unsigned long moveStart = millis();
  long count = readEncoderCountAtomic();
  while (labs(count - target) > ERROR) {
    count = readEncoderCountAtomic();
    long error = target - count;
    bool movingForward = (error > 0);
    if (millis() - moveStart > MOVE_TIMEOUT_MS) { Serial.println("!! MOVE TIMEOUT !!"); stopMotor(); return; }
    if (labs(error) > SLOW_ZONE) {
      moveTowardTarget(movingForward);
      while (true) {
        count = readEncoderCountAtomic(); error = target - count;
        if (millis() - moveStart > MOVE_TIMEOUT_MS) { stopMotor(); return; }
        if (labs(error) <= SLOW_ZONE) { stopMotor(); delay(SETTLE_MS); break; }
        if ((movingForward && count >= target) || (!movingForward && count <= target)) { stopMotor(); delay(SETTLE_MS); break; }
      }
    } else { pulseTowardTarget(movingForward); }
    count = readEncoderCountAtomic();
    Serial.print("target="); Serial.print(target); Serial.print(" count="); Serial.print(count); Serial.print(" error="); Serial.println(count - target);
  }
  stopMotor(); delay(100);
}

void setup() {
  pinMode(IN1, OUTPUT); pinMode(IN2, OUTPUT); pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(ENC_A, INPUT_PULLUP); pinMode(ENC_B, INPUT_PULLUP);
  Serial.begin(9600); stopMotor();
  lastEncoded = (digitalRead(ENC_A) << 1) | digitalRead(ENC_B);
  attachInterrupt(digitalPinToInterrupt(ENC_A), encoderISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_B), encoderISR, CHANGE);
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
