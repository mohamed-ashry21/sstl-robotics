#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>
#include <Servo.h>

// Motors
  #define IN1 13
  #define IN3 12
  #define ENA 10
  #define ENB 11
  #define BUZZ 7

  int  Steering, throttle , Degree;
  int motorSpeedA = 0;
  int motorSpeedB = 0;

// Color sensors
  #define S0 6
  #define S1 5
  #define S2 3
  #define S3 4
  #define OUT 2

  int redFreq = 0, greenFreq = 0, blueFreq = 0;

// IR sensors
  #define IR1 A0
  #define IR2 A1
  #define IR3 A2

// Servo
  #define SERVO_PIN A5
  Servo SteeringServo;

// Mission selection
  int mission = 3;

// NRF module
  RF24 radio(A4, A3); // CE, CSN
  const byte address[6] = {0x39, 0x38, 0x39, 0x31, 0x31};

struct Remote_Data {
  byte j1PotY;
  byte j1Button;
  byte j2PotX;
// byte j2Button;
  byte Mission1;
  byte Mission2;
  byte TCSstate;
  byte IRSstate;
};

Remote_Data data;

void setup() {
  // Initialize Serial for debugging
  Serial.begin(9600);

  // Initialize NRF module
  radio.begin();
  radio.openReadingPipe(0, address);
  radio.setAutoAck(false);            // Disable automatic acknowledgment
  radio.setDataRate(RF24_1MBPS);     // Set the data rate for long-range communication
  radio.setPALevel(RF24_PA_HIGH);
  radio.startListening();

  // Default values/////////
    data.j1PotY=127;
    data.j1Button=1;
    data.j2PotX=127;
    // data.j2Button=1;
    data.Mission1=1;
    data.Mission2=1;
    data.TCSstate=1;
    data.IRSstate=1;

  // Buzzer
    pinMode(BUZZ, OUTPUT);
  // Initialize motor pins
    pinMode(IN1, OUTPUT);
    pinMode(IN3, OUTPUT);
    pinMode(ENA, OUTPUT);
    pinMode(ENB, OUTPUT);

  // Initialize color sensor pins
    pinMode(S0, OUTPUT);
    pinMode(S1, OUTPUT);
    pinMode(S2, OUTPUT);
    pinMode(S3, OUTPUT);
    pinMode(OUT, INPUT);
    digitalWrite(S0, HIGH);
    digitalWrite(S1, LOW);

  // Initialize IR sensor pins
    pinMode(IR1, INPUT);
    pinMode(IR2, INPUT);
    pinMode(IR3, INPUT);
  
  // servo
    SteeringServo.attach(SERVO_PIN);
    SteeringServo.write(90); 

}

void loop() {
// Mission switch
  if (radio.available()) {
    radio.read(&data, sizeof(Remote_Data));
   if (data.Mission1 == 0) {
      mission = 1;
      Serial.println("Mission 1 Selected");
    } else if (data.Mission2 == 0) {
      mission = 2;
      Serial.println("Mission 2 Selected");
    } else {
      mission = 3;
      Serial.println("Mission 3 (Manual) Selected");
    }
  }
  // Execute mission 
  switch (mission) {
    case 1:
      mission1(); // Bluetooth communication for color detection
      break;
    case 2:
      mission2(); // Path-following using IR sensors
      break;
    case 3:
      mission3(); // Manual control via NRF
      break;
  }
}

void mission1() {
  // Color sensor
  digitalWrite(S2, LOW);
  digitalWrite(S3, LOW);
  redFreq = pulseIn(OUT, LOW);

  digitalWrite(S2, HIGH);
  digitalWrite(S3, HIGH);
  greenFreq = pulseIn(OUT, LOW);

  digitalWrite(S2, LOW);
  digitalWrite(S3, HIGH);
  blueFreq = pulseIn(OUT, LOW);

  // Calibration 
  int RED = map(redFreq, 0, 550, 255, 0);
  int GREEN = map(greenFreq, 0, 550, 255, 0);
  int BLUE = map(blueFreq, 0, 550, 255, 0);

  RED = constrain(RED, 0, 255);
  GREEN = constrain(GREEN, 0, 255);
  BLUE = constrain(BLUE, 0, 255);

  Serial.print("R:");
  Serial.print(RED);
  Serial.print(",G:");
  Serial.print(GREEN);
  Serial.print(",B:");
  Serial.println(BLUE);

  // Bluetooth control from LabVIEW
  if (Serial.available()) {
    char btCommand[32] = "";
    Serial.readBytes(btCommand, sizeof(btCommand));
    if (strcmp(btCommand, "FWD") == 0) {
      moveForward();
      analogWrite(ENA, 200);
      analogWrite(ENB, 200);}
    else if (strcmp(btCommand, "BWD") == 0) { 
      moveBackward();
      analogWrite(ENA, 150);
      analogWrite(ENB, 150);}
    else if (strcmp(btCommand, "LEFT") == 0) turnLeft();
    else if (strcmp(btCommand, "RIGHT") == 0) turnRight();
    else if (strcmp(btCommand, "STOP") == 0) SteeringServo.write(90); 
;
  }
}

void mission2() {

  int ir1 = digitalRead(IR1);
  int ir2 = digitalRead(IR2);
  int ir3 = digitalRead(IR3);

  if (ir1 == LOW && ir2 == HIGH && ir3 == LOW) {
    moveForward();
    SteeringServo.write(90); // Straight
  } else if (ir1 == HIGH && ir2 == LOW && ir3 == LOW) {
    moveForward();
    SteeringServo.write(60); // Left
  } else if (ir1 == LOW && ir2 == LOW && ir3 == HIGH) {
    moveForward();
    SteeringServo.write(120); // Right
  } 
}

void mission3() {
  // Manual control via NRF
  throttle = data.j1PotY;
    if (throttle <110){
      moveBackward();
      motorSpeedA=map(throttle, 110, 0, 0, 255);
      motorSpeedA=map(throttle, 110, 0, 0, 255);}
    else if(throttle >140){
      moveForward();
      motorSpeedA=map(throttle, 140, 255, 0, 255);
      motorSpeedA=map(throttle, 140, 255, 0, 255);
  }
    else {
      motorSpeedA = 0;
      motorSpeedB = 0;; 
  }
  analogWrite(ENA, motorSpeedA); 
  analogWrite(ENB, motorSpeedB); 

  Steering = data.j2PotX;

    if (Steering <110) Degree=map(Steering, 110, 0, 90, 0);
    else if(Steering >140) Degree=map(Steering, 140, 255, 0, 255);
    else Degree=90;

  SteeringServo.write(Degree);
  
  if(!data.j1Button) tone(BUZZ, 590);
  
}
void moveForward() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN3, HIGH);
}
void moveBackward() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN3, LOW);
}
void turnLeft() {
  SteeringServo.write(60);
}
void turnRight() {
  SteeringServo.write(120);
}
