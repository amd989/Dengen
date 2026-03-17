#ifndef MAIN_H
#define MAIN_H

#define BUILD_TYPE_MINI 0 
#define BUILD_TYPE_MICRO 1

#ifndef BUILD_TYPE
    #error "Must define BUILD_TYPE..."
#endif

#if BUILD_TYPE == BUILD_TYPE_MINI
    #define MINI
    #define HP_FAN_PWM 3
#endif

#if BUILD_TYPE == BUILD_TYPE_MICRO
    #define MICRO
    #define HP_FAN_PWM 10
#endif

// this constant won't change:
const int arduino_power_led = 13;    // the pin that the LED is attached to
const int psu_ps_on = 10;

const int nuc_reset_switch = 6;
const int nuc_power_switch = 7;

const int powerDelay = 50;      // the debounce time; increase if the output flickers
#define LONG_PRESS_MS 4000      // hold power button this long (ms) to force immediate power off

// Temp
#define DHTPIN      11          // Digital pin connected to the DHT sensor 
#define DHTTYPE     DHT11       // DHT 11
DHT_Unified dht(DHTPIN, DHTTYPE);
uint32_t delayMS;
#define HIGHTEMP 49
#define LOWTEMP 25

// Fan
#define HP_FAN_TACH 2           //where we connected the fan sense pin. Must be an interrupt capable pin (2 or 3 on Arduino Uno)
#define DEBOUNCE 0              //0 is fine for most fans, crappy fans may require 10 or 20 to filter out noise
#define FANSTUCK_THRESHOLD 500  //if no interrupts were received for 500ms, consider the fan as stuck and report 0 RPM

// Functions
void pressNucPwrButton();
void forcePowerOff();

// State Functions
bool hpPwrSwitchReleased();
bool nucPwrLedOff();

void stateOff();
void stateOn();
void stateTurningOff();

#endif