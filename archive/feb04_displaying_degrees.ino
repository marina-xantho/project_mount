// FEB 4/2026 - Displaying Degrees
#include <Wire.h>

const int IN1 = 12;
const int IN2 = 11;
const int BUTTON_PIN = 4;
const int ENC_A = 2;
const int ENC_B = 3;

const unsigned long RUN_MS = 2000;
const unsigned long PRINT_EVERY_MS = 250;
bool nextForward = true;
unsigned long lastPrint = 0;

volatile long encoderCount = 0;
const long COUNTS_PER_OUTPUT_REV = 2200;

long readEncoderCountAtomic() { noInterrupts(); long c = encoderCount; interrupts(); return c; }

void forward() { digitalWrite(IN1, HIGH); digitalWrite(IN2, LOW); }
void reverse() { digitalWrite(IN1, LOW); digitalWrite(IN2, HIGH); }
void stopMotor() { digitalWrite(IN1, HIGH); digitalWrite(IN2, HIGH); }

bool buttonPressed() {
  if (digitalRead(BUTTON_PIN) == LOW) { delay(25); if (digitalRead(BUTTON_PIN) == LOW) { while (digitalRead(BUTTON_PIN) == LOW) {} delay(25); return true; } } return false;
}

void encoderISR() { if (digitalRead(ENC_B) == HIGH) encoderCount++; else encoderCount--; }

void setup() {
  pinMode(IN1, OUTPUT); pinMode(IN2, OUTPUT); pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(ENC_A, INPUT_PULLUP); pinMode(ENC_B, INPUT_PULLUP);
  Serial.begin(9600); stopMotor();
  attachInterrupt(digitalPinToInterrupt(ENC_A), encoderISR, RISING);
  Serial.println("END SETUP");
}

void loop() {
  if (buttonPressed()) {
    long c = readEncoderCountAtomic();
    Serial.print("Button pressed. Current encoder count = "); Serial.println(c);
    if (nextForward) forward(); else reverse();
    delay(RUN_MS);
    stopMotor();
    nextForward = !nextForward;
  }
  if (millis() - lastPrint >= PRINT_EVERY_MS) {
    lastPrint = millis();
    long c = readEncoderCountAtomic();
    float degrees = ((float)c / (float)COUNTS_PER_OUTPUT_REV) * 360.0;
    float wrapped = fmod(degrees, 360.0);
    if (wrapped < 0) wrapped += 360.0;
    Serial.print("count="); Serial.print(c);
    Serial.print("  deg="); Serial.print(degrees, 2);
    Serial.print("  wrapped="); Serial.println(wrapped, 2);
  }
}
