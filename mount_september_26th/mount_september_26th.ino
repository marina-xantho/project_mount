#include <Arduino.h>

// MOTOR DRIVER
const int IN1 = 12;
const int IN2 = 11;
const int ENA = 5;

// CAREGIVER BUTTON
const int CARE_PIN = 4;

// ENCODER
const int ENC_A = 2; // motor C2
const int ENC_B = 3; // motor C1

// MOTOR SETTINGS
const int MOTOR_SPEED = 150;

// Old calibration:
// 8800 counts = 360 degrees
// 2200 counts = 90 degrees
const long COUNTS_90 = 2200;

const unsigned long MOVE_TIMEOUT_MS = 5000;

volatile long encoderCount = 0;
volatile uint8_t lastEncoded = 0;

bool nextForward = true;

// -------------------------
// ENCODER
// -------------------------
void encoderISR() {
  uint8_t a = digitalRead(ENC_A);
  uint8_t b = digitalRead(ENC_B);

  uint8_t encoded = (a << 1) | b;
  uint8_t transition = (lastEncoded << 2) | encoded;

  if (
    transition == 0b0001 ||
    transition == 0b0111 ||
    transition == 0b1110 ||
    transition == 0b1000
  ) {
    encoderCount--;
  }
  else if (
    transition == 0b0010 ||
    transition == 0b0100 ||
    transition == 0b1101 ||
    transition == 0b1011
  ) {
    encoderCount++;
  }

  lastEncoded = encoded;
}

long readEncoder() {
  noInterrupts();
  long c = encoderCount;
  interrupts();
  return c;
}

// -------------------------
// MOTOR
// -------------------------
void forward() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  analogWrite(ENA, MOTOR_SPEED);
}

void reverse() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);
  analogWrite(ENA, MOTOR_SPEED);
}

void stopMotor() {
  analogWrite(ENA, 0);
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, LOW);
}

// -------------------------
// MOVE 90 DEGREES
// -------------------------
void move90(bool directionForward) {
  long startCount = readEncoder();

  Serial.println();
  Serial.println("----------------");

  if (directionForward) {
    Serial.println("MOVING 90 FORWARD");
    forward();
  }
  else {
    Serial.println("MOVING 90 REVERSE");
    reverse();
  }

  unsigned long startTime = millis();

  while (true) {
    long current = readEncoder();
    long moved = labs(current - startCount);

    Serial.print("Encoder moved: ");
    Serial.print(moved);
    Serial.print(" / ");
    Serial.println(COUNTS_90);

    // reached 90 degrees
    if (moved >= COUNTS_90) {
      stopMotor();
      Serial.println("90 DEGREE MOVE COMPLETE");
      break;
    }

    // safety timeout
    if (millis() - startTime > MOVE_TIMEOUT_MS) {
      stopMotor();
      Serial.println("!!! TIMEOUT !!!");
      Serial.println("Check encoder if count stayed at 0.");
      break;
    }

    delay(10);
  }

  delay(200);
}

// -------------------------
// SETUP
// -------------------------
void setup() {
  Serial.begin(9600);

  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(ENA, OUTPUT);

  pinMode(CARE_PIN, INPUT_PULLUP);

  pinMode(ENC_A, INPUT_PULLUP);
  pinMode(ENC_B, INPUT_PULLUP);

  stopMotor();

  lastEncoded =
    (digitalRead(ENC_A) << 1) |
    digitalRead(ENC_B);

  attachInterrupt(
    digitalPinToInterrupt(ENC_A),
    encoderISR,
    CHANGE
  );

  attachInterrupt(
    digitalPinToInterrupt(ENC_B),
    encoderISR,
    CHANGE
  );

  Serial.println("READY");
  Serial.println("Press caregiver switch.");
}

// -------------------------
// LOOP
// -------------------------
void loop() {
  if (digitalRead(CARE_PIN) == LOW) {
    delay(30);

    if (digitalRead(CARE_PIN) == LOW) {
      // wait until button released
      while (digitalRead(CARE_PIN) == LOW) {
      }

      delay(30);

      move90(nextForward);
      nextForward = !nextForward;

      Serial.println();
      Serial.println("READY FOR NEXT CLICK");
    }
  }
}
