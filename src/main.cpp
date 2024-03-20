#include <Arduino.h>
#include <DHT.h>
#include <DHT_U.h>
#include <ezButton.h>


// this constant won't change:

const int arduino_power_led = 13;    // the pin that the LED is attached to
const int psu_ps_on = 10;
//const int hp_power_switch = A3;
const int hp_fan_pwm = 3;

const int nuc_rst_switch = 6;
const int nuc_pwr_switch = 7;
//const int nuc_hdd_led = 8;
//const int nuc_pwr_led = 9;

ezButton nuc_hdd_led(8);
ezButton nuc_pwr_led(9);

ezButton hp_power_switch(A3);


// Temp
#define DHTPIN 11           // Digital pin connected to the DHT sensor 
#define DHTTYPE    DHT11    // DHT 11
DHT_Unified dht(DHTPIN, DHTTYPE);
uint32_t delayMS;

// Fan
#define PIN_SENSE 2             //where we connected the fan sense pin. Must be an interrupt capable pin (2 or 3 on Arduino Uno)
#define DEBOUNCE 0              //0 is fine for most fans, crappy fans may require 10 or 20 to filter out noise
#define FANSTUCK_THRESHOLD 500  //if no interrupts were received for 500ms, consider the fan as stuck and report 0 RPM

// Thresholds
#define HIGHTEMP 49
#define LOWTEMP 25

// Variables will change:
int powerState = LOW;      // the current state of the output pin
int failCount = 0;

// the following variables are unsigned longs because the time, measured in
// milliseconds, will quickly become a bigger number than can be stored in an int.
unsigned long lastDebounceTime = 0;  // the last time the output pin was toggled
unsigned long lastSensorTime = 0;  // the last time the output pin was toggled
unsigned long powerDelay = 50;    // the debounce time; increase if the output flickers
unsigned long forceShutdown = 4000;    // the debounce time; increase if the output flickers

//Interrupt handler. Stores the timestamps of the last 2 interrupts and handles debouncing
unsigned long volatile ts1=0,ts2=0;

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

//equivalent of analogWrite on pin 3
void setPWM(float f){
    f=f<0?0:f>1?1:f;
    OCR2B = (uint8_t)(79*f);
}

void setup() {
  // initialize pins
  pinMode(psu_ps_on, INPUT_PULLUP);
  pinMode(arduino_power_led, OUTPUT);  
  pinMode(PIN_SENSE, INPUT_PULLUP); // set the sense pin as input with pullup resistor  

  hp_power_switch.setDebounceTime(powerDelay);
  nuc_hdd_led.setDebounceTime(powerDelay);
  nuc_pwr_led.setDebounceTime(powerDelay);

  // initialize serial communication:
  Serial.begin(9600);

  // Fan
  pinMode(hp_fan_pwm, OUTPUT);
  setupTimer();  
  setPWM(0.2f); // set duty to 20% on pin 3
  attachInterrupt(digitalPinToInterrupt(PIN_SENSE),tachISR,FALLING); //set tachISR to be triggered when the signal on the sense pin goes low

  // NUC
  /*
  pinMode(nuc_pwr_led, INPUT_PULLUP);
  pinMode(nuc_hdd_led, INPUT_PULLUP);
  pinMode(nuc_pwr_switch, OUTPUT);
  pinMode(nuc_rst_switch, OUTPUT);
  */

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


  if(hp_power_switch.isPressed()){    
    powerState = !powerState; // HIGH off / LOW on
    Serial.println(F("Power Button Pressed!")); 
    
    Serial.println(F("NUC Power Button Pressed!"));     
    digitalWrite(nuc_pwr_switch, 1); 
    delay(150);                         // ON for 150ms
    digitalWrite(nuc_pwr_switch, 0);    
  }

  if(nuc_pwr_led.isPressed()){
    Serial.println(F("NUC Power LED On!"));  
  }

  if(nuc_pwr_led.isReleased()){
    Serial.println(F("NUC Power LED Off!"));  
  }

  if(nuc_hdd_led.isPressed()){
    Serial.println(F("NUC HDD LED On!"));  
  }

  if(nuc_hdd_led.isReleased()){
    Serial.println(F("NUC HDD LED Off!"));  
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
        Serial.println(F("Duty: 100%"));        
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

  // set the power:
  digitalWrite(arduino_power_led, powerState);  // HIGH on
  pinMode(psu_ps_on, OUTPUT); 
  int power = !powerState; 
  digitalWrite(psu_ps_on, power); // LOW on
  
}
