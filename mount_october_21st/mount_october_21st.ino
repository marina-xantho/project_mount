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
const int ACCESS_PIN = 22;        // accessible user switch; NORMAL mode only

const int BUTTON1 = 8;          // setting mode: forward
const int BUTTON2 = 9;          // setting mode: reverse

const int PROGRAMMER_PIN = 10;

// 3-way ON-OFF-ON side sensing
// D13 selected -> home COUNTERCLOCKWISE
// D6 selected  -> home CLOCKWISE
const int SIDE_CW_PIN  = 6;
const int SIDE_CCW_PIN = 13;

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

enum MountSide {
  SIDE_OFF,
  SIDE_CW,
  SIDE_CCW
};

MountSide currentSide = SIDE_OFF;
MountSide lastSide = SIDE_OFF;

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

// ============================================================
// MOTOR
// ============================================================
void forward(int speedValue = MOTOR_SPEED) {
  // CONFIRMED in current wiring:
  // forward makes encoder MORE NEGATIVE
  // For side sensing logic, this is CLOCKWISE homing.
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  analogWrite(ENA, speedValue);
}

void reverse(int speedValue = MOTOR_SPEED) {
  // CONFIRMED in current wiring:
  // reverse makes encoder MORE POSITIVE
  // For side sensing logic, this is COUNTERCLOCKWISE homing.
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
// BUTTONS / SWITCHES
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

bool accessiblePressed() {
  if (digitalRead(ACCESS_PIN) == LOW) {
    delay(25);

    if (digitalRead(ACCESS_PIN) == LOW) {
      while (digitalRead(ACCESS_PIN) == LOW) {
        // wait for release
      }

      delay(25);
      return true;
    }
  }

  return false;
}

bool programmingMode() {
  return digitalRead(PROGRAMMER_PIN) == LOW;
}

MountSide readMountSide() {
  bool cwSelected =
    digitalRead(SIDE_CW_PIN) == LOW;

  bool ccwSelected =
    digitalRead(SIDE_CCW_PIN) == LOW;

  if (ccwSelected && !cwSelected) {
    return SIDE_CCW;
  }

  if (cwSelected && !ccwSelected) {
    return SIDE_CW;
  }

  // center OFF, or invalid state where both are active
  return SIDE_OFF;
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
bool writeEEPROMByte(int addr, byte data) {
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
bool readEEPROMByte(int addr, byte &data) {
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
bool writeEEPROMLong(int addr, long value) {
  uint32_t raw = (uint32_t)value;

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
bool readEEPROMLong(int addr, long &value) {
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
// ============================================================
bool moveToTarget(long target) {
  MountSide moveSide =
    readMountSide();

  if (moveSide == SIDE_OFF) {
    stopMotor();

    Serial.println(
      "Cannot move: main switch is OFF."
    );

    return false;
  }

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
    MountSide liveSide =
      readMountSide();

    // If the main switch goes OFF or changes sides,
    // abort the movement immediately.
    if (
      liveSide == SIDE_OFF ||
      liveSide != moveSide
    ) {
      stopMotor();

      Serial.println(
        "MOVE ABORTED: main switch changed."
      );

      return false;
    }

    long current =
      readEncoder();

    long error =
      target - current;

    long absError =
      labs(error);

    // ARRIVED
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

    // TIMEOUT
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

    // SPEED
    int speedValue;

    if (absError <= SLOW_ZONE) {
      speedValue =
        SLOW_SPEED;
    }
    else {
      speedValue =
        MOTOR_SPEED;
    }

    // DIRECTION
    if (error < 0) {
      // Need count to become MORE NEGATIVE
      forward(speedValue);
    }
    else {
      // Need count to become MORE POSITIVE
      reverse(speedValue);
    }

    // WRONG-DIRECTION / NO-PROGRESS SAFETY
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

    // STATUS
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
// D13 selected -> COUNTERCLOCKWISE
// D6 selected  -> CLOCKWISE
//
// The encoder is reset to zero only after the motor reaches
// the physical stop.
// ============================================================
bool goHome(MountSide side) {
  if (side == SIDE_OFF) {
    stopMotor();

    Serial.println(
      "Cannot home: main switch is OFF."
    );

    return false;
  }

  Serial.println();
  Serial.println("========================");
  Serial.println("PHYSICAL HOMING");
  Serial.println("========================");

  unsigned long start =
    millis();

  if (side == SIDE_CCW) {
    Serial.println(
      "D13 ACTIVE -> HOMING COUNTERCLOCKWISE"
    );

    reverse(HOME_SPEED);
  }
  else if (side == SIDE_CW) {
    Serial.println(
      "D6 ACTIVE -> HOMING CLOCKWISE"
    );

    forward(HOME_SPEED);
  }

  // Give motor time to start
  delay(300);

  int stoppedSamples = 0;

  while (true) {
    MountSide liveSide =
      readMountSide();

    // Do NOT falsely declare home if power was switched off
    // or if the user changed sides during homing.
    if (
      liveSide == SIDE_OFF ||
      liveSide != side
    ) {
      stopMotor();

      Serial.println(
        "HOMING ABORTED: main switch changed."
      );

      return false;
    }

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
      "D4 caregiver OR D22 accessible click #1 -> saved position"
    );

    Serial.println(
      "D4 caregiver OR D22 accessible click #2 -> encoder zero"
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

  Serial.println(
    "D13 -> CCW home | D6 -> CW home"
  );

  Serial.println();
}

void printSettingInstructions() {
  Serial.println();
  Serial.println("############################");
  Serial.println("SETTING MODE");
  Serial.println("############################");

  Serial.println(
    "D8 = move forward"
  );

  Serial.println(
    "D9 = move reverse"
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
    ACCESS_PIN,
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

  // 3-way switch sensing
  pinMode(
    SIDE_CW_PIN,
    INPUT_PULLUP
  );

  pinMode(
    SIDE_CCW_PIN,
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

  // EEPROM CHECK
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

  // Read main 3-way switch at startup
  currentSide =
    readMountSide();

  lastSide =
    currentSide;

  if (currentSide == SIDE_CCW) {
    Serial.println(
      "Startup: D13 selected."
    );

    if (goHome(currentSide)) {
      nextMoveToSaved = true;
    }
  }
  else if (currentSide == SIDE_CW) {
    Serial.println(
      "Startup: D6 selected."
    );

    if (goHome(currentSide)) {
      nextMoveToSaved = true;
    }
  }
  else {
    Serial.println(
      "Startup: main switch is OFF."
    );

    stopMotor();
  }

  printNormalInstructions();
}

// ============================================================
// LOOP
// ============================================================
void loop() {
  currentSide =
    readMountSide();

  // ==========================================================
  // CENTER POSITION = OFF
  // ==========================================================
  if (currentSide == SIDE_OFF) {
    stopMotor();

    lastSide =
      SIDE_OFF;

    delay(10);
    return;
  }

  // ==========================================================
  // SWITCH JUST TURNED ON OR CHANGED SIDES
  // ==========================================================
  if (
    lastSide == SIDE_OFF ||
    currentSide != lastSide
  ) {
    stopMotor();
    delay(50);

    // Re-read after a short debounce delay
    currentSide =
      readMountSide();

    if (currentSide == SIDE_OFF) {
      lastSide = SIDE_OFF;
      return;
    }

    Serial.println();
    Serial.println(
      "3-WAY SWITCH TURNED ON / SIDE CHANGED"
    );

    if (currentSide == SIDE_CCW) {
      Serial.println(
        "D13 ACTIVE -> CCW HOME"
      );
    }
    else if (currentSide == SIDE_CW) {
      Serial.println(
        "D6 ACTIVE -> CW HOME"
      );
    }

    if (goHome(currentSide)) {
      nextMoveToSaved = true;
    }

    lastSide =
      currentSide;
  }

  // ==========================================================
  // SETTING MODE
  // D22 accessible switch is intentionally ignored in this mode.
  // ==========================================================
  if (programmingMode()) {
    printSettingInstructions();

    while (programmingMode()) {
      currentSide =
        readMountSide();

      // If main switch goes OFF or changes side,
      // leave setting mode handling immediately.
      if (
        currentSide == SIDE_OFF ||
        currentSide != lastSide
      ) {
        stopMotor();
        return;
      }

      // D8 = FORWARD
      if (
        digitalRead(BUTTON1) == LOW &&
        digitalRead(BUTTON2) == HIGH
      ) {
        forward();

        while (
          digitalRead(BUTTON1) == LOW &&
          programmingMode()
        ) {
          currentSide =
            readMountSide();

          if (
            currentSide == SIDE_OFF ||
            currentSide != lastSide
          ) {
            stopMotor();
            return;
          }

          if (
            millis() - lastPrint >=
            PRINT_EVERY_MS
          ) {
            lastPrint =
              millis();

            Serial.print(
              "D8 FORWARD count="
            );

            Serial.println(
              readEncoder()
            );
          }
        }

        stopMotor();
      }

      // D9 = REVERSE
      else if (
        digitalRead(BUTTON2) == LOW &&
        digitalRead(BUTTON1) == HIGH
      ) {
        reverse();

        while (
          digitalRead(BUTTON2) == LOW &&
          programmingMode()
        ) {
          currentSide =
            readMountSide();

          if (
            currentSide == SIDE_OFF ||
            currentSide != lastSide
          ) {
            stopMotor();
            return;
          }

          if (
            millis() - lastPrint >=
            PRINT_EVERY_MS
          ) {
            lastPrint =
              millis();

            Serial.print(
              "D9 REVERSE count="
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

      // D4 = SAVE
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

    currentSide =
      readMountSide();

    if (currentSide == SIDE_OFF) {
      Serial.println(
        "Setting mode ended while main switch is OFF."
      );

      lastSide =
        SIDE_OFF;

      return;
    }

    Serial.println();
    Serial.println(
      "EXITING SETTING MODE"
    );

    Serial.println(
      "Finding physical home..."
    );

    if (
      goHome(currentSide)
    ) {
      nextMoveToSaved = true;
    }

    lastSide =
      currentSide;

    printNormalInstructions();

    delay(300);

    return;
  }

  // ==========================================================
  // NORMAL CAREGIVER / ACCESSIBLE SWITCH OPERATION
  // ==========================================================
  if (
    caregiverPressed() ||
    accessiblePressed()
  ) {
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

    // CLICK #1: ZERO -> SAVED POSITION
    if (nextMoveToSaved) {
      Serial.println();
      Serial.println(
        "CAREGIVER / ACCESSIBLE SWITCH PRESSED"
      );

      // Mirror the saved travel direction based on wheelchair side.
      // D13 home = CCW, so caregiver must move CW = negative encoder counts.
      // D6  home = CW,  so caregiver must move CCW = positive encoder counts.
      long caregiverTarget;

      if (currentSide == SIDE_CCW) {
        caregiverTarget = -labs(savedPosition);
      }
      else {
        caregiverTarget = labs(savedPosition);
      }

      Serial.print(
        "Going to side-aware saved position: "
      );

      Serial.println(
        caregiverTarget
      );

      if (
        moveToTarget(
          caregiverTarget
        )
      ) {
        nextMoveToSaved =
          false;
      }
    }

    // CLICK #2: SAVED POSITION -> ENCODER ZERO
    // This is NOT a physical home.
    else {
      Serial.println();
      Serial.println(
        "CAREGIVER / ACCESSIBLE SWITCH PRESSED"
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
