#include <Arduino.h>
#include <DHT.h>
#include <DHT_U.h>
#include <ezButton.h>
#include <StateMachine.h>
#include "main.h"


// Buttons
ezButton nuc_hdd_led(8, INPUT);
ezButton nuc_pwr_led(9, INPUT);
ezButton hp_power_switch(A3);

// State Machine
StateMachine machine = StateMachine();
State* state_off = machine.addState(&stateOff);
State* state_on = machine.addState(&stateOn);
State* state_down = machine.addState(&stateTurningOff);

unsigned long lastDebounceTime = 0;  // the last time the output pin was toggled
unsigned long lastSensorTime = 0;  // the last time the output pin was toggled

//Interrupt handler. Stores the timestamps of the last 2 interrupts and handles debouncing
unsigned long volatile ts1=0,ts2=0;

// Variables will change:
int powerState = LOW;      // the current state of the output pin
int failCount = 0;
unsigned long pressStartTime = 0;  // when the power button was first held down
bool longPressHandled = false;     // prevent re-triggering while still held

void tachISR() {
    unsigned long m=millis();
    if((m-ts2)>DEBOUNCE){
        ts1=ts2;
        ts2=m;
    }
}

//Calculates the RPM based on the timestamps of the last 2 interrupts. Can be called at any time.
unsigned long calcRPM(){
    if(millis()-ts2<FANSTUCK_THRESHOLD&&ts2!=0){
        return (60000/(ts2-ts1))/2;
    }else return 0;
}


#ifdef MICRO
void setupTimer(){
    //Set PWM frequency to about 25khz on pins 9,10 (timer 1 mode 10, no prescale, count to 320)
    TCCR1A = (1 << COM1A1) | (1 << COM1B1) | (1 << WGM11);
    TCCR1B = (1 << CS10) | (1 << WGM13);
    ICR1 = 320;
    OCR1A = 0;
    OCR1B = 0;
}

//equivalent of analogWrite on pin 10
void setPWM(float f){
    f=f<0?0:f>1?1:f;
    OCR1B = (uint16_t)(320*f);
}
#endif

#ifdef MINI
//configure Timer 2 (pin 3) to output 25kHz PWM. Pin 11 will be unavailable for output in this mode
void setupTimer(){
    //Set PWM frequency to about 25khz on pin 3 (timer 2 mode 7, prescale 8, count to 79)
    TIMSK2 = 0;
    TIFR2 = 0;
    TCCR2A = (1 << COM2B1) | (1 << WGM21) | (1 << WGM20);
    TCCR2B = (1 << WGM22) | (1 << CS21);
    OCR2A = 79;
    OCR2B = 0;
}

// equivalent of analogWrite on pin 3
void setPWM(float f){
    f=f<0?0:f>1?1:f;
    OCR2B = (uint8_t)(79*f);
}

#endif



void setup() {
  // initialize pins
  pinMode(psu_ps_on, INPUT_PULLUP);
  pinMode(HP_FAN_TACH, INPUT_PULLUP); // set the sense pin as input with pullup resistor  
  pinMode(HP_FAN_PWM, OUTPUT);
  pinMode(arduino_power_led, OUTPUT);  
  pinMode(nuc_power_switch, OUTPUT);
  pinMode(nuc_reset_switch, OUTPUT);

  hp_power_switch.setDebounceTime(powerDelay);
  
  // initialize serial communication:
  Serial.begin(9600);

  // Fan 
  setupTimer();  
  setPWM(0.2f); // set duty to 20% on pin 3
  attachInterrupt(digitalPinToInterrupt(HP_FAN_TACH),tachISR,FALLING); // set tachISR to be triggered when the signal on the sense pin goes low

  // NUC
  // nuc_hdd_led.setDebounceTime(1);
  nuc_pwr_led.setDebounceTime(2000);

  // States
  state_off->addTransition(&hpPwrSwitchReleased,state_on);
  state_on->addTransition(&hpPwrSwitchReleased,state_down);
  state_on->addTransition(&nucPwrLedOff,state_off);
  state_down->addTransition(&nucPwrLedOff,state_off);

  // Temp
  dht.begin();
  sensor_t sensor;
  dht.temperature().getSensor(&sensor);
  delayMS = sensor.min_delay / 1000;
}

void loop() {  
  nuc_hdd_led.loop();
  nuc_pwr_led.loop();
  hp_power_switch.loop();
  machine.run();

  if(hp_power_switch.isPressed()){
    Serial.println(F("Power Button Pressed!"));
    pressStartTime = millis();
    longPressHandled = false;
  }

  // Long press detection: check while button is held
  if(hp_power_switch.getState() == LOW && pressStartTime > 0 && !longPressHandled){
    if((millis() - pressStartTime) >= LONG_PRESS_MS){
      Serial.println(F("LONG PRESS - Force Power Off!"));
      longPressHandled = true;
      forcePowerOff();
    }
  }

  // Clear press tracking on release; skip normal transition if long press already handled
  if(hp_power_switch.isReleased()){
    if(longPressHandled){
      Serial.println(F("Long press release - ignoring"));
    }
    pressStartTime = 0;
    longPressHandled = false;
  }

  if(nuc_pwr_led.isPressed()){
    Serial.println(F("NUC Power LED Off!"));  
  }

  if(nuc_pwr_led.isReleased()){
    Serial.println(F("NUC Power LED On!"));  
  }

  if(nuc_hdd_led.isPressed()){
    ///Serial.println(F("NUC HDD LED Off!"));  
  }

  if(nuc_hdd_led.isReleased()){
    ///Serial.println(F("NUC HDD LED On!"));  
  }
}

// OFF State
void stateOff(){
  ////Serial.println("State Off");
  if(machine.executeOnce){    
    digitalWrite(arduino_power_led, LOW);  // HIGH on
    Serial.println("Turn Off Power Supply");
    setPWM(0.0f); // Turn Off Fan
    pinMode(psu_ps_on, OUTPUT); 
    digitalWrite(psu_ps_on, HIGH); // LOW on
  }
}

bool hpPwrSwitchReleased(){
  return hp_power_switch.isReleased() && !longPressHandled;
}

// ON State
void stateOn(){
  ////Serial.println("State On");
  if(machine.executeOnce){    
    digitalWrite(arduino_power_led, HIGH);  // HIGH on
    Serial.println("Turn On Power Supply");
    pinMode(psu_ps_on, OUTPUT); 
    digitalWrite(psu_ps_on, LOW); // LOW on
    delay(50);
    Serial.println("Turn On NUC");
    pressNucPwrButton();
  }

  // Temp Sensor
  if ((millis() - lastSensorTime) > delayMS) {    
    lastSensorTime = millis();
    
    sensors_event_t event;
    dht.temperature().getEvent(&event);    
    if (isnan(event.temperature)) {
      Serial.println(F("Error reading temperature!"));
      failCount++;
      if(failCount > 30){
        setPWM(0.99f); 
        Serial.println(F("Duty: 100% (Error Override)"));        
      }
    }
    else {
      failCount = 0; // Reset Failure Count
      float scaled_value = (event.temperature - LOWTEMP) / (HIGHTEMP - LOWTEMP);
      scaled_value = max(0, min(scaled_value, 1));
      setPWM(scaled_value);      
      
      Serial.print(F("Temperature: "));      
      Serial.print(event.temperature);
      Serial.println(F("°C"));
      
      Serial.print(F("Duty: "));      
      Serial.print(scaled_value*100);
      Serial.println(F("%"));

      Serial.print("RPM:");
      Serial.println(calcRPM());
    }
  }
}

// Offing State 
void stateTurningOff(){
  ////Serial.println("State Turning Off");
  if(machine.executeOnce){        
    Serial.println("Jet Mode Engaged");
    setPWM(0.99f);  // Turn Fans 99%
    Serial.println("Turn Off NUC");
    pressNucPwrButton();
  }
}

bool nucPwrLedOff(){
  // The Pwr LED turned off
  return nuc_pwr_led.isPressed(); 
}

// Misc

void pressNucPwrButton(){
    digitalWrite(nuc_power_switch, 1);
    delay(200);                         // ON for 200ms
    digitalWrite(nuc_power_switch, 0);
}

void forcePowerOff(){
    Serial.println(F("Force: Killing PSU immediately"));
    machine.transitionTo(state_off);
}