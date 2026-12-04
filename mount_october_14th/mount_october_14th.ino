#include <Arduino.h>
#include <Wire.h>

#define EEPROM_BASE_ADDR 0x50

// ============================================================
// MOTOR DRIVER
// ============================================================
const int IN1 = 12;
const int IN2 = 11;
const int ENA = 5;

const int MOTOR_SPEED = 150;
const int SLOW_SPEED  = 90;
const int HOME_SPEED  = 120;

// ============================================================
// CONTROLS
// ============================================================
const int CARE_PIN = 4;

const int BUTTON1 = 8;          // away / forward
const int BUTTON2 = 9;          // toward home / reverse

const int PROGRAMMER_PIN = 10;

// ============================================================
// ENCODER
// ============================================================
const int ENC_A = 2;
const int ENC_B = 3;

volatile long encoderCount = 0;
volatile uint8_t lastEncoded = 0;

// ============================================================
// MOVEMENT SETTINGS
// ============================================================
const long ERROR = 8;
const long SLOW_ZONE = 100;

const unsigned long MOVE_TIMEOUT_MS = 7000;
const unsigned long HOME_TIMEOUT_MS = 8000;

const unsigned long PRINT_EVERY_MS = 250;
unsigned long lastPrint = 0;

// ============================================================
// EEPROM STORAGE
// ============================================================
const int POSITION_ADDR = 0;
const int MAGIC_ADDR = 4;
const byte MAGIC_VALUE = 0xA7;

bool positionSaved = false;
long savedPosition = 0;

// ============================================================
// STATE
// ============================================================
// true  = next caregiver click goes to saved position
// false = next caregiver click returns to encoder zero
bool nextMoveToSaved = true;

// ============================================================
// ENCODER FUNCTIONS
// ============================================================
long readEncoder() {
  noInterrupts();
  long c = encoderCount;
  interrupts();
  return c;
}

void zeroEncoder() {
  noInterrupts();
  encoderCount = 0;
  interrupts();
}

void encoderISR() {
  uint8_t a = digitalRead(ENC_A);
  uint8_t b = digitalRead(ENC_B);

  uint8_t encoded =
    (a << 1) | b;

  uint8_t transition =
    (lastEncoded << 2) | encoded;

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

// ============================================================
// MOTOR
// ============================================================
void forward(int speedValue = MOTOR_SPEED) {
  // CONFIRMED:
  // forward / D8 makes encoder MORE NEGATIVE
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  analogWrite(ENA, speedValue);
}

void reverse(int speedValue = MOTOR_SPEED) {
  // CONFIRMED:
  // reverse / D9 makes encoder MORE POSITIVE
  // and moves toward physical home
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);
  analogWrite(ENA, speedValue);
}

void stopMotor() {
  analogWrite(ENA, 0);
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, HIGH);
}

// ============================================================
// BUTTONS
// ============================================================
bool caregiverPressed() {
  if (digitalRead(CARE_PIN) == LOW) {
    delay(25);

    if (digitalRead(CARE_PIN) == LOW) {
      while (digitalRead(CARE_PIN) == LOW) {
        // wait for release
      }

      delay(25);
      return true;
    }
  }

  return false;
}

bool programmingMode() {
  return
    digitalRead(PROGRAMMER_PIN) == LOW;
}

// ============================================================
// EEPROM ADDRESSING
// ============================================================
byte eepromControlAddress(int addr) {
  return EEPROM_BASE_ADDR |
         ((addr >> 8) & 0x07);
}

byte eepromWordAddress(int addr) {
  return addr & 0xFF;
}

// ============================================================
// EEPROM BYTE WRITE
// ============================================================
bool writeEEPROMByte(
  int addr,
  byte data
) {
  Wire.beginTransmission(
    eepromControlAddress(addr)
  );

  Wire.write(
    eepromWordAddress(addr)
  );

  Wire.write(data);

  byte result =
    Wire.endTransmission();

  delay(10);

  return result == 0;
}

// ============================================================
// EEPROM BYTE READ
// ============================================================
bool readEEPROMByte(
  int addr,
  byte &data
) {
  Wire.beginTransmission(
    eepromControlAddress(addr)
  );

  Wire.write(
    eepromWordAddress(addr)
  );

  byte result =
    Wire.endTransmission(false);

  if (result != 0) {
    return false;
  }

  Wire.requestFrom(
    (int)eepromControlAddress(addr),
    1
  );

  if (Wire.available()) {
    data = Wire.read();
    return true;
  }

  return false;
}

// ============================================================
// EEPROM LONG WRITE
// ============================================================
bool writeEEPROMLong(
  int addr,
  long value
) {
  uint32_t raw =
    (uint32_t)value;

  for (int i = 0; i < 4; i++) {
    byte b =
      (raw >> (8 * i)) & 0xFF;

    if (
      !writeEEPROMByte(
        addr + i,
        b
      )
    ) {
      return false;
    }
  }

  return true;
}

// ============================================================
// EEPROM LONG READ
// ============================================================
bool readEEPROMLong(
  int addr,
  long &value
) {
  uint32_t raw = 0;

  for (int i = 0; i < 4; i++) {
    byte b;

    if (
      !readEEPROMByte(
        addr + i,
        b
      )
    ) {
      return false;
    }

    raw |=
      ((uint32_t)b)
      << (8 * i);
  }

  value =
    (long)((int32_t)raw);

  return true;
}

// ============================================================
// LOAD SAVED POSITION
// ============================================================
void loadSavedPosition() {
  byte magic = 0;

  if (
    !readEEPROMByte(
      MAGIC_ADDR,
      magic
    )
  ) {
    Serial.println(
      "EEPROM read failed."
    );

    positionSaved = false;
    return;
  }

  if (magic != MAGIC_VALUE) {
    Serial.println(
      "No programmed position yet."
    );

    positionSaved = false;
    return;
  }

  long value = 0;

  if (
    !readEEPROMLong(
      POSITION_ADDR,
      value
    )
  ) {
    Serial.println(
      "Could not read saved position."
    );

    positionSaved = false;
    return;
  }

  savedPosition = value;
  positionSaved = true;

  Serial.print(
    "Saved position loaded: "
  );

  Serial.println(
    savedPosition
  );
}

// ============================================================
// SAVE CURRENT POSITION
// ============================================================
void saveCurrentPosition() {
  stopMotor();

  long current =
    readEncoder();

  Serial.println();
  Serial.println("========================");
  Serial.println("SAVING POSITION");
  Serial.println("========================");

  Serial.print(
    "Current encoder count = "
  );

  Serial.println(current);

  if (
    !writeEEPROMLong(
      POSITION_ADDR,
      current
    )
  ) {
    Serial.println(
      "!!! EEPROM WRITE FAILED !!!"
    );

    return;
  }

  if (
    !writeEEPROMByte(
      MAGIC_ADDR,
      MAGIC_VALUE
    )
  ) {
    Serial.println(
      "!!! EEPROM MARKER FAILED !!!"
    );

    return;
  }

  long verify = 0;

  if (
    !readEEPROMLong(
      POSITION_ADDR,
      verify
    )
  ) {
    Serial.println(
      "!!! EEPROM VERIFY FAILED !!!"
    );

    return;
  }

  Serial.print(
    "EEPROM readback = "
  );

  Serial.println(verify);

  if (verify == current) {
    savedPosition = verify;
    positionSaved = true;

    Serial.println(
      "*** SAVE VERIFIED ***"
    );
  }
  else {
    Serial.println(
      "!!! SAVE MISMATCH !!!"
    );
  }

  Serial.println();
}

// ============================================================
// MOVE TO AN ENCODER TARGET
//
// CONFIRMED:
// forward() -> count DECREASES
// reverse() -> count INCREASES
//
// target < current = forward
// target > current = reverse
// ============================================================
bool moveToTarget(long target) {
  Serial.println();
  Serial.println("========================");

  Serial.print(
    "MOVING TO TARGET: "
  );

  Serial.println(target);
  Serial.println("========================");

  unsigned long moveStart =
    millis();

  long bestError =
    labs(target - readEncoder());

  unsigned long lastProgress =
    millis();

  while (true) {
    long current =
      readEncoder();

    long error =
      target - current;

    long absError =
      labs(error);

    // --------------------------------------------------------
    // ARRIVED
    // --------------------------------------------------------
    if (absError <= ERROR) {
      stopMotor();

      Serial.print(
        "TARGET REACHED: "
      );

      Serial.println(
        readEncoder()
      );

      return true;
    }

    // --------------------------------------------------------
    // TIMEOUT
    // --------------------------------------------------------
    if (
      millis() - moveStart >
      MOVE_TIMEOUT_MS
    ) {
      stopMotor();

      Serial.println(
        "!!! MOVE TIMEOUT !!!"
      );

      Serial.print(
        "Current="
      );

      Serial.print(current);

      Serial.print(
        " Target="
      );

      Serial.println(target);

      return false;
    }

    // --------------------------------------------------------
    // SPEED
    // --------------------------------------------------------
    int speedValue;

    if (absError <= SLOW_ZONE) {
      speedValue =
        SLOW_SPEED;
    }
    else {
      speedValue =
        MOTOR_SPEED;
    }

    // --------------------------------------------------------
    // DIRECTION
    // --------------------------------------------------------
    if (error < 0) {
      // Need count to become MORE NEGATIVE
      forward(speedValue);
    }
    else {
      // Need count to become MORE POSITIVE
      reverse(speedValue);
    }

    // --------------------------------------------------------
    // WRONG-DIRECTION / NO-PROGRESS SAFETY
    // --------------------------------------------------------
    if (absError < bestError) {
      bestError =
        absError;

      lastProgress =
        millis();
    }

    if (
      absError > bestError + 150 &&
      millis() - lastProgress > 400
    ) {
      stopMotor();

      Serial.println(
        "!!! WRONG DIRECTION DETECTED !!!"
      );

      return false;
    }

    // --------------------------------------------------------
    // STATUS
    // --------------------------------------------------------
    if (
      millis() - lastPrint >=
      PRINT_EVERY_MS
    ) {
      lastPrint =
        millis();

      Serial.print(
        "count="
      );

      Serial.print(current);

      Serial.print(
        " target="
      );

      Serial.print(target);

      Serial.print(
        " error="
      );

      Serial.println(error);
    }

    delay(5);
  }
}

// ============================================================
// PHYSICAL HOMING
//
// ONLY used:
// 1. startup
// 2. after leaving setting mode
//
// Normal caregiver return DOES NOT use this.
// ============================================================
bool goHome() {
  Serial.println();
  Serial.println("========================");
  Serial.println("PHYSICAL HOMING");
  Serial.println("========================");

  unsigned long start =
    millis();

  // D9 / reverse is physical home direction
  reverse(HOME_SPEED);

  // Give motor time to start
  delay(300);

  int stoppedSamples = 0;

  while (true) {
    long before =
      readEncoder();

    delay(100);

    long after =
      readEncoder();

    long movement =
      labs(after - before);

    Serial.print(
      "Home movement/100ms = "
    );

    Serial.println(
      movement
    );

    if (movement <= 5) {
      stoppedSamples++;
    }
    else {
      stoppedSamples = 0;
    }

    // 3 consecutive stopped readings
    if (stoppedSamples >= 3) {
      stopMotor();

      delay(100);

      zeroEncoder();

      Serial.println(
        "*** PHYSICAL HOME FOUND ***"
      );

      Serial.println(
        "Encoder = 0"
      );

      Serial.println();

      return true;
    }

    if (
      millis() - start >
      HOME_TIMEOUT_MS
    ) {
      stopMotor();

      Serial.println(
        "!!! HOME TIMEOUT !!!"
      );

      return false;
    }
  }
}

// ============================================================
// SERIAL INSTRUCTIONS
// ============================================================
void printNormalInstructions() {
  Serial.println();
  Serial.println("############################");
  Serial.println("NORMAL MODE");
  Serial.println("############################");

  if (positionSaved) {
    Serial.print(
      "Saved position = "
    );

    Serial.println(
      savedPosition
    );

    Serial.println();

    Serial.println(
      "D4 click #1 -> saved position"
    );

    Serial.println(
      "D4 click #2 -> encoder zero"
    );
  }
  else {
    Serial.println(
      "No position programmed."
    );
  }

  Serial.println();

  Serial.println(
    "D10 ON -> SETTING MODE"
  );

  Serial.println();
}

void printSettingInstructions() {
  Serial.println();
  Serial.println("############################");
  Serial.println("SETTING MODE");
  Serial.println("############################");

  Serial.println(
    "D8 = move AWAY"
  );

  Serial.println(
    "D9 = move toward HOME"
  );

  Serial.println(
    "D4 = SAVE current position"
  );

  Serial.println(
    "D10 OFF = finish + physical home"
  );

  Serial.println();
}

// ============================================================
// SETUP
// ============================================================
void setup() {
  Serial.begin(9600);

  Wire.begin();

  Wire.setWireTimeout(
    25000,
    true
  );

  // Motor
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(ENA, OUTPUT);

  // Buttons
  pinMode(
    CARE_PIN,
    INPUT_PULLUP
  );

  pinMode(
    BUTTON1,
    INPUT_PULLUP
  );

  pinMode(
    BUTTON2,
    INPUT_PULLUP
  );

  pinMode(
    PROGRAMMER_PIN,
    INPUT_PULLUP
  );

  // Encoder
  pinMode(
    ENC_A,
    INPUT_PULLUP
  );

  pinMode(
    ENC_B,
    INPUT_PULLUP
  );

  stopMotor();

  lastEncoded =
    (digitalRead(ENC_A) << 1)
    |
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

  delay(1000);

  Serial.println();
  Serial.println(
    "################################"
  );

  Serial.println(
    "MOUNT CONTROLLER STARTING"
  );

  Serial.println(
    "################################"
  );

  // ==========================================================
  // EEPROM CHECK
  // ==========================================================
  Wire.beginTransmission(
    EEPROM_BASE_ADDR
  );

  byte result =
    Wire.endTransmission();

  if (result == 0) {
    Serial.println(
      "EEPROM DETECTED"
    );

    loadSavedPosition();
  }
  else {
    Serial.println(
      "!!! EEPROM NOT DETECTED !!!"
    );
  }

  // ==========================================================
  // STARTUP PHYSICAL HOME
  // ==========================================================
  Serial.println();
  Serial.println(
    "Startup physical homing..."
  );

  goHome();

  nextMoveToSaved = true;

  printNormalInstructions();
}

// ============================================================
// LOOP
// ============================================================
void loop() {

  // ==========================================================
  // SETTING MODE
  // ==========================================================
  if (programmingMode()) {
    printSettingInstructions();

    while (programmingMode()) {

      // ------------------------------------------------------
      // D8 = AWAY
      // ------------------------------------------------------
      if (
        digitalRead(BUTTON1) == LOW &&
        digitalRead(BUTTON2) == HIGH
      ) {
        forward();

        while (
          digitalRead(BUTTON1) == LOW &&
          programmingMode()
        ) {
          if (
            millis() - lastPrint >=
            PRINT_EVERY_MS
          ) {
            lastPrint =
              millis();

            Serial.print(
              "D8 AWAY count="
            );

            Serial.println(
              readEncoder()
            );
          }
        }

        stopMotor();
      }

      // ------------------------------------------------------
      // D9 = TOWARD HOME
      // ------------------------------------------------------
      else if (
        digitalRead(BUTTON2) == LOW &&
        digitalRead(BUTTON1) == HIGH
      ) {
        reverse();

        while (
          digitalRead(BUTTON2) == LOW &&
          programmingMode()
        ) {
          if (
            millis() - lastPrint >=
            PRINT_EVERY_MS
          ) {
            lastPrint =
              millis();

            Serial.print(
              "D9 HOME-DIRECTION count="
            );

            Serial.println(
              readEncoder()
            );
          }
        }

        stopMotor();
      }

      else {
        stopMotor();
      }

      // ------------------------------------------------------
      // D4 = SAVE
      // ------------------------------------------------------
      if (caregiverPressed()) {
        saveCurrentPosition();

        Serial.println(
          "Position saved."
        );

        Serial.println(
          "Flip D10 OFF when finished."
        );
      }

      delay(5);
    }

    // ========================================================
    // EXIT SETTING MODE
    // ========================================================
    stopMotor();

    Serial.println();
    Serial.println(
      "EXITING SETTING MODE"
    );

    Serial.println(
      "Finding physical home..."
    );

    if (goHome()) {
      nextMoveToSaved = true;
    }

    printNormalInstructions();

    delay(300);

    return;
  }

  // ==========================================================
  // NORMAL CAREGIVER OPERATION
  // ==========================================================
  if (caregiverPressed()) {
    if (!positionSaved) {
      Serial.println();
      Serial.println(
        "NO SAVED POSITION."
      );

      Serial.println(
        "Use D10 setting mode first."
      );

      return;
    }

    // --------------------------------------------------------
    // CLICK #1:
    // ENCODER ZERO -> SAVED POSITION
    // --------------------------------------------------------
    if (nextMoveToSaved) {
      Serial.println();
      Serial.println(
        "CAREGIVER PRESSED"
      );

      Serial.print(
        "Going to saved position: "
      );

      Serial.println(
        savedPosition
      );

      if (
        moveToTarget(
          savedPosition
        )
      ) {
        nextMoveToSaved =
          false;
      }
    }

    // --------------------------------------------------------
    // CLICK #2:
    // SAVED POSITION -> ENCODER ZERO
    //
    // IMPORTANT:
    // THIS DOES NOT PHYSICALLY HOME.
    // It only reverses the number of encoder counts traveled.
    // --------------------------------------------------------
    else {
      Serial.println();
      Serial.println(
        "CAREGIVER PRESSED"
      );

      Serial.println(
        "Returning to encoder zero..."
      );

      if (
        moveToTarget(0)
      ) {
        nextMoveToSaved =
          true;

        Serial.println(
          "*** BACK AT ZERO ***"
        );
      }
    }
  }

  // ==========================================================
  // NORMAL STATUS
  // ==========================================================
  if (
    millis() - lastPrint >=
    PRINT_EVERY_MS
  ) {
    lastPrint =
      millis();

    Serial.print(
      "[NORMAL] count="
    );

    Serial.println(
      readEncoder()
    );
  }
}
