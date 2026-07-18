/******
 * RotaRod Controller 
 * v.0.9 - moved to ESP32 core (PIN assigments), some jitter in stepper's STEP frequency 
 * v.0.95 - (pre-production) structured with functions, implemented state machine logic: IDLE → READY → RUNNING → STOPPED
 * v.0.96 - adjusted brightness
 * v.0.97 - reimplentation of stepper with hardware PWM, ContinuousStepper no longer needed.
 *
 * 
 * TODO:
 * 1. Buttons can be simplyfied by resistors network
 * 2. Split to .h and .cpp files
 * 3. Web interface with a table of last runs ? Time from ntp time server?
 * 4. 
 * 
 */


#include <Arduino.h>
#include <GyverSegment.h>
#include <EasyNeoPixels.h>
#include <Bounce2.h>

// -------------------- Constants --------------------
// Pins
#define DIO_PIN           13
#define CLK_PIN           12
#define LAT_PIN           14

#define NEOPIXEL_PIN      16

#define MOTOR_STEP_PIN    17
#define MOTOR_DIR_PIN     18
#define MOTOR_ENABLE_PIN  19

#define START_PIN         25
#define READY_PIN         26
#define STOP_ALL_PIN      27
#define STOP_1_PIN        32
#define STOP_2_PIN        33
#define STOP_3_PIN        2
#define STOP_4_PIN        4

// Timing
#define BUTTON_POLL_MS    10
#define TIMER_UPDATE_MS   100   // 0.1 s increments
#define DEBUG_PRINT_MS    1000
#define MOTOR_UPDATE_MS   100 // motor update frequency
#define MAX_TIME          300.0 // seconds
#define RPM_START         4.0
#define RPM_END           40.0
#define RAMP_DURATION     300.0 // seconds
#define RPM_STEP          ((RPM_END - RPM_START) / (RAMP_DURATION / (TIMER_UPDATE_MS / 1000.0))) // ~0.012 per 100ms

// Motor: steps/seconds per RPM at 16 microsteps
#define STEPS_PER_REV     26.666f  // Microstepping math constants (1/8 microstepping = 1600 steps per rev) = 1600.0 / 60.0
//#define STEPS_PER_REV     53.333f   // 1/16 microstepping 3200 etc.
//#define STEPS_PER_REV     230.000f //  

// NeoPixel count (1 status + 4 lane indicators)
#define NUM_PIXELS        5

// -------------------- Global objects --------------------
Disp595Static<16> disp(DIO_PIN, CLK_PIN, LAT_PIN);

const int keyPins[8] = {START_PIN, READY_PIN, STOP_ALL_PIN,
                        STOP_1_PIN, STOP_2_PIN, STOP_3_PIN, STOP_4_PIN};
Bounce buttons[8];

// -------------------- State machine --------------------
enum SystemState {
  STATE_IDLE,      // waiting for READY
  STATE_READY,     // spinning at 4 RPM, waiting for START
  STATE_RUNNING,   // ramping, counters active
  STATE_STOPPED    // all stopped, frozen displays
};
SystemState currentState = STATE_IDLE;

// -------------------- Counter management --------------------
struct Counter {
  bool running;
  float value;
};
Counter counters[4];   // lanes 1..4 (index 0..3)

// -------------------- Other globals --------------------
unsigned long lastButtonPoll = 0;
unsigned long lastTimerUpdate = 0;
unsigned long lastDebugPrint = 0;
unsigned long lastMotorUpdate = 0; 
float elapsedTime = 0.0;
float currentRPM = 0.0;
char displayBuffer[33];   // 16 digits + 16 decimal dots + null terminator


// LEDC Setup Constants
const uint8_t ledcChannel = 0;    
const uint32_t ledcResolution = 10; 
const uint32_t duty50Percent = 512; 

// Track active speeds
double currentFrequency = 0.0;
double targetFrequency = 0.0;
double activeIncrement = 50.0;


// -------------------- Function prototypes --------------------
void initHardware();
void initDisplay();
void initNeoPixels();
void initStepper();
void initButtons();

void handleButtons();
void updateTimers();
void updateDisplay();
void updateLEDs();
void updateMotor();

void setAllPixels(uint8_t r, uint8_t g, uint8_t b);
void setPixel(uint8_t idx, uint8_t r, uint8_t g, uint8_t b);
void goToState(SystemState newState);

// -------------------- setup() --------------------
void setup() {
  Serial.begin(115200);
  Serial.println("RotaRod v.0.99 is starting...");

  initHardware();
  goToState(STATE_IDLE);
}

// -------------------- loop() --------------------
void loop() {
  unsigned long now = millis();

  // 1. Display tickers (Actually, not needed with a shift-register static displays)
  disp.tick();

  // 2. Poll buttons at fixed interval
  if (now - lastButtonPoll >= BUTTON_POLL_MS) {
    lastButtonPoll = now;
    handleButtons();
  }

  // 3. Update timers and counters if running
  if (currentState == STATE_RUNNING && now - lastTimerUpdate >= TIMER_UPDATE_MS) {
    lastTimerUpdate = now;
    updateTimers();
  }

  // 4. Update display (always)
  updateDisplay();
  disp.setCursor(0);
  disp.printRight(false);
  disp.print(displayBuffer);
  disp.update();

  // 5. Update motor speed (100 ms)
  if (now - lastMotorUpdate >= MOTOR_UPDATE_MS) {
    lastMotorUpdate = now;
    updateMotor(); // 
  }

  // 6. Debug output
  if (now - lastDebugPrint >= DEBUG_PRINT_MS) {
    lastDebugPrint = now;
    //Serial.print("RPM:");
    //Serial.println(currentRPM);
    //Serial.print(" CPS "); 
    //Serial.println (stepper.speed());
    // optional serial prints
  }
}

// -------------------- Initialisation functions --------------------
void initHardware() {
  initButtons();
  initDisplay();
  initNeoPixels();
  initStepper();
}

void initButtons() {
  for (int i = 0; i < 8; i++) { // Eight buttons
    pinMode(keyPins[i], INPUT_PULLUP);
    buttons[i].attach(keyPins[i]);
    buttons[i].interval(20);
  }
}

void initDisplay() {
  disp.setCursor(0);
  disp.printRight(false);
  //disp.print("___.____.____.____._");
  disp.update();
}

void initNeoPixels() {
  setupEasyNeoPixels(NEOPIXEL_PIN, NUM_PIXELS);
  setAllPixels(0, 0, 0);
}

// Helper to push updates directly to the V3.x LEDC hardware silicon
void updateHardwareSpeed(double freq) {
  if (freq <= 0.5) {
    ledcWrite(MOTOR_STEP_PIN, 0); // V3.x Call: Set duty to 0% on this specific pin to stop pulses completely
    currentFrequency = 0.0;
  } else {
    // V3.x Calls: Pin number acts as the identifier, eliminating channel assignments
    ledcWriteTone(MOTOR_STEP_PIN, (uint32_t)freq);
    ledcWrite(MOTOR_STEP_PIN, duty50Percent);
  }
}

void initStepper() {
  pinMode(MOTOR_ENABLE_PIN, OUTPUT);
  digitalWrite(MOTOR_ENABLE_PIN, LOW);   // enable (active low)
  
  currentRPM = 0.0;
  pinMode(MOTOR_DIR_PIN, OUTPUT);
  digitalWrite(MOTOR_DIR_PIN, LOW);  // reverse
  
  ledcAttach(MOTOR_STEP_PIN, 1, ledcResolution); 
  updateHardwareSpeed(0); // Start at total rest
}

// -------------------- State transition --------------------
void goToState(SystemState newState) {
  currentState = newState;

  switch (newState) {
    case STATE_IDLE:
      elapsedTime = 0.0;
      currentRPM = 0.0;
      for (int i = 0; i < 4; i++) {
        counters[i].running = false;
        counters[i].value = 0.0;
      }
      setAllPixels(0, 0, 0);
      setAllPixels(64, 64, 64);    // status white
      initDisplay(); // Show "___._" on each display
      break;

    case STATE_READY:
      elapsedTime = 0.0;
      currentRPM = RPM_START;
      setAllPixels(64, 64, 0);    // yellow
      break;

    case STATE_RUNNING:
      elapsedTime = 0.0;
      for (int i = 0; i < 4; i++) {
        counters[i].running = true;
        counters[i].value = 0.0;
      }
      setAllPixels(0, 96, 0);     // green
      break;

    case STATE_STOPPED:
      // freeze counters (they already have values)
      setAllPixels(96, 0, 0);     // red
      currentRPM = 0.0;
      break;
  }
  updateLEDs();   // ensure pixels reflect state
}

// -------------------- Button handling --------------------
void handleButtons() {
  for (int i = 0; i < 8; i++) {
    buttons[i].update();
    if (buttons[i].fell()) {
      int pin = keyPins[i];

      // Map each pin to an action depending on current state
      if (pin == READY_PIN) {
        if (currentState == STATE_IDLE || currentState == STATE_STOPPED) {
          Serial.println("Ready pressed → go to READY");
          goToState(STATE_READY);
        }
      }
      else if (pin == START_PIN) {
        if (currentState == STATE_READY && currentRPM == RPM_START) {
          Serial.println("Start pressed → go to RUNNING");
          goToState(STATE_RUNNING);
        }
      }
      else if (pin == STOP_ALL_PIN) {
        if (currentState == STATE_RUNNING || currentState == STATE_READY) {
          Serial.println("Stop all pressed");
          goToState(STATE_STOPPED);
          // also print final times
          printResults();
        }
      }
      else if (pin == STOP_1_PIN || pin == STOP_2_PIN || pin == STOP_3_PIN || pin == STOP_4_PIN) {
        // Stop individual counter
        int lane = -1;
        if (pin == STOP_1_PIN) lane = 0;
        else if (pin == STOP_2_PIN) lane = 1;
        else if (pin == STOP_3_PIN) lane = 2;
        else if (pin == STOP_4_PIN) lane = 3;

        if (lane >= 0 && currentState == STATE_RUNNING && counters[lane].running) {
          counters[lane].running = false;
          counters[lane].value = elapsedTime;
          Serial.printf("Lane %d stopped at %.1f s\n", lane+1, elapsedTime);
          setPixel(lane+1, 0, 64, 64);   // cyan for stopped lane

          // Check if all lanes stopped -> go to STOPPED automatically
          bool allStopped = true;
          for (int j = 0; j < 4; j++) {
            if (counters[j].running) { allStopped = false; break; }
          }
          if (allStopped) {
            Serial.println("All lanes stopped → STOPPED");
            goToState(STATE_STOPPED);
            printResults();
          }
        }
      }
    }
  }
}

// -------------------- Timer update (RPM ramp & counters) --------------------
void updateTimers() {
  // Update elapsed time (cap at MAX_TIME)
  elapsedTime += TIMER_UPDATE_MS / 1000.0;
  if (elapsedTime > MAX_TIME) elapsedTime = MAX_TIME;

  // Ramp RPM from start to end 4-40 in 300 seconds
  if (currentRPM < RPM_END) {
    currentRPM += RPM_STEP;
    if (currentRPM > RPM_END) currentRPM = RPM_END;
  }

  // Update counters that are still running
  for (int i = 0; i < 4; i++) {
    if (counters[i].running) {
      counters[i].value = elapsedTime;
    }
  }

  // Check if time limit reached
  if (elapsedTime >= MAX_TIME) {
    Serial.println("Max time reached → STOPPED");
    goToState(STATE_STOPPED);
    printResults();
  }

  // Update LED colours (green for running, but individual lanes might have changed due to stops)
  updateLEDs();
}

// -------------------- Display update --------------------
void updateDisplay() {
  // Format: 4 counters each with 4 digits (including decimal) = 16 characters.
  // Example: "001.2 003.4 005.6 007.8" (needs to be padded with leading zeros)
  char buf[6];  // for each counter
  char temp[21]; // 4*4 digits + 4 dots + \0
  temp[0] = '\0';

  for (int i = 0; i < 4; i++) {
    // Format with 4 characters: 3 digits + 1 decimal (e.g., "001.2")
    dtostrf(counters[i].value, 5, 1, buf);
    // Replace leading spaces with '0'
    for (int j = 0; j < 4; j++) {
      if (buf[j] == ' ') buf[j] = '0';
    }
    strcat(temp, buf);
  }
  snprintf(displayBuffer, sizeof(displayBuffer), "%s", temp);
}

// -------------------- NeoPixel helpers --------------------
void setAllPixels(uint8_t r, uint8_t g, uint8_t b) {
  for (int i = 0; i < NUM_PIXELS; i++) {
    writeEasyNeoPixel(i, r, g, b);
  }
}

void setPixel(uint8_t idx, uint8_t r, uint8_t g, uint8_t b) {
  if (idx < NUM_PIXELS) writeEasyNeoPixel(idx, r, g, b);
}

void updateLEDs() {
  // Update lane indicators based on running status
  for (int i = 0; i < 4; i++) {
    uint8_t r=0, g=0, b=0;
    if (currentState == STATE_RUNNING) {
      if (counters[i].running) {
        r=0; g=32; b=0;   // green running
      } else {
        r=0; g=18; b=18;  // cyan stopped
      }
    } else if (currentState == STATE_READY) {
      r=18; g=18; b=0;    // yellow
    } else if (currentState == STATE_STOPPED) {
      r=32; g=0; b=0;     // red
    } else { // IDLE
      r=0; g=0; b=0;
    }
    setPixel(i+1, r, g, b);
  }
  // Status pixel (index 0) is set in goToState()
}

// -------------------- Motor update --------------------
void updateMotor() {
  // Convert RPM to steps per second for ContinuousStepper
  float speed = currentRPM * STEPS_PER_REV; // 

  // poor man's acceleration control implementation

         if (currentFrequency < speed) {
          currentFrequency += activeIncrement;
          if (currentFrequency >= speed) {
            currentFrequency = speed;
            //systemState = STATE_RUNNING;
            //Serial.println("[Motor] Target velocity reached. Cruise mode active.");
          }
          updateHardwareSpeed(currentFrequency);
          return;
        }
         if (currentFrequency > speed) {
          currentFrequency -= activeIncrement;
          if (currentFrequency <= speed) {
            currentFrequency = 0.0;
            //systemState = STATE_IDLE;
            //Serial.println("[Motor] Deceleration complete. Motor fully at rest.");
          }
          updateHardwareSpeed(currentFrequency);
          return;
        }
  updateHardwareSpeed(speed);
}

// -------------------- Utility: print results --------------------
void printResults() {
  Serial.print("Final times: ");
  for (int i = 0; i < 4; i++) {
    Serial.print(counters[i].value);
    if (i < 3) Serial.print(", ");
  }
  Serial.println();
}
