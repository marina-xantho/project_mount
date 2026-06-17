// Pin assignments
const int buttonPin = 2;    // pushbutton input
const int relayEngager  = 12;   // relay coil control


const int relayDirection  = 7;   // relay coil control
int count = 0;

void setup() {
  pinMode(buttonPin, INPUT_PULLUP); // button with internal pullup
  pinMode(relayEngager, OUTPUT);        
  digitalWrite(relayEngager, LOW);      // start with relay OFF

  pinMode(relayDirection, OUTPUT);
  digitalWrite(relayDirection, LOW);


  pinMode (4, OUTPUT);
  pinMode (8, OUTPUT);
}

void loop() {
  int buttonState = digitalRead(buttonPin);

  if (buttonState == LOW) {
    // Button pressed → turn relay ON
    digitalWrite(relayEngager, HIGH);
    count += 1;

    if (count % 2 == 0) {
      digitalWrite(relayDirection, HIGH);
    }
    else {
      digitalWrite(relayDirection, LOW);
    }
    
  } else {
    // Button not pressed → turn relay OFF
    digitalWrite(relayEngager, LOW);
  }
}