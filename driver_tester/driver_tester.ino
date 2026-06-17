// Motor Driver inputs
const int IN1 = 12;
const int IN2 = 11;

const unsigned long RUN_MS   = 3000;
const unsigned long PAUSE_MS = 300;

void setup() {
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  stopCoast();
}

void loop() {
  // Move motor forward
  forward();
  delay(RUN_MS);

  // Pause, then reverse
  stopCoast();
  delay(PAUSE_MS);

  // Reverse
  reverse();
  delay(RUN_MS);

  // Pause, then repeat
  stopCoast();
  delay(PAUSE_MS);
}

// Forward Mode
void forward() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
}

// Backwards mode
void reverse() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);
}

// Stop (setting high for our braking motor)
void stopCoast() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, HIGHx);
}