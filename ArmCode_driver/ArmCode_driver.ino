// Pins
const int IN1 = 12;
const int IN2 = 11;
const int BUTTON_PIN = 2;

// Time Constants
const unsigned long RUN_MS = 2000;

// State
bool nextForward = true;

void setup() {
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  
  // HIGH when idle, LOW when pressed
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  stopMotor();
  Serial.begin(9600);
}

void loop() {
  if (buttonPressed()) {
    if (nextForward) {
      forward();
    } else {
      reverse();
    }

    // Run motor for a few seconds before stopping
    delay(RUN_MS);
    stopMotor();

    // Flip direction for next time
    nextForward = !nextForward;
  }
}


bool buttonPressed() {
  // Detect a press (LOW)
  if (digitalRead(BUTTON_PIN) == LOW) {
    delay(25);
    if (digitalRead(BUTTON_PIN) == LOW) {
      // Wait until the button is released so one press counts once
      while (digitalRead(BUTTON_PIN) == LOW) {}
      delay(25);
      return true;
    }
  }
  return false;
}

// Forward code
void forward() {
  // Adjust HIGH/LOW if your motor spins the "wrong" way
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
}

// Backwards code
void reverse() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);
}

// Disengage motor
void stopMotor() {
  // Set both to high for braking and stopping the motor from spinning
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, HIGH);
}