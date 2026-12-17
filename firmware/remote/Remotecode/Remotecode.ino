#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>

#define M1 2
#define M2 4
#define IRS 7
#define TCS 9
#define BEEP 11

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

 Serial.begin(9600);

  pinMode(M1, INPUT_PULLUP);
  pinMode(M2, INPUT_PULLUP);
  pinMode(IRS, INPUT_PULLUP);
  pinMode(TCS, INPUT_PULLUP);
  pinMode(BEEP, INPUT_PULLUP);
  

//Default values
  data.j1PotY=127;
  data.j1Button=1;
  data.j2PotX=127;
  // data.j2Button=1;
  data.Mission1=1;
  data.Mission2=1;
  data.TCSstate=1;
  data.IRSstate=1;

}

void loop() {

   // Initialize NRF module
  radio.begin();
  radio.openWritingPipe(address);
  radio.setAutoAck(false);            
  radio.setDataRate(RF24_1MBPS);     
  radio.setPALevel(RF24_PA_HIGH); 
  
  data.j1PotY = map(analogRead(A0), 0, 1023, 0, 255);
  data.j2PotX = map(analogRead(A1), 0, 1023, 0, 255);

  data.j1Button=digitalRead(BEEP);
  data.Mission1=digitalRead(M1);
  data.Mission2=digitalRead(M2);
  data.TCSstate=digitalRead(TCS);
  data.IRSstate=digitalRead(IRS);

  radio.write(&data ,sizeof(Remote_Data));
}
