#include <EEPROMex.h> // Store and read variables to nonvolatile memory
#include <Bounce2.h>   // Debounce button using Bounce2
#include <LEDFader.h>  // Manage LEDs without delay() jgillick/arduino-LEDFader


#define DEBUG 1  // Set to 1 to enable debug prints


int maxBrightness = 190;
const byte interruptPin = INT0;   // Galvanometer input
const byte knobPin = A0;          // Knob analog input (potentiometer)
const byte polyphony = 5;         // Number of simultaneous notes DEĞİŞTİRDİM
int noteMin = 36;                 // C2 - keyboard note minimum
int noteMax = 96;                 // C7 - keyboard note maximum
int channel = 1;                  // Default MIDI channel (will be controlled by potentiometer)
byte controlVoltage = 1;          // Output PWM CV on controlLED
volatile unsigned long microseconds;  // Sampling timer
volatile byte index = 0;          // Sampling index
volatile unsigned long samples[10];   // Array to hold samples

// LED setup for light show
#define LED_NUM 6
LEDFader leds[LED_NUM] = {LEDFader(3), LEDFader(5), LEDFader(6), LEDFader(9), LEDFader(10), LEDFader(11)};
int ledNums[LED_NUM] = {3, 5, 6, 9, 10, 11};

float threshold = 1.0;  // Default threshold value
unsigned long currentMillis = 0;  // Declare currentMillis variable

typedef struct _MIDImessage {
  unsigned int type;
  int value;
  int velocity;
  long duration;
  int channel;
} 
MIDImessage;

MIDImessage noteArray[polyphony];  // Manage MIDI note data as an array
int noteIndex = 0;

void setup() {
  pinMode(knobPin, INPUT);
  Serial.begin(31250);   // Initialize at MIDI rate (MIDI communication)
  attachInterrupt(interruptPin, sample, RISING);  // Begin sampling from interrupt
  if (maxBrightness > 1) bootLightshow(); // Display light show on startup
}

void loop() {
  currentMillis = millis();  // Update time at the start of each loop cycle

  if (index >= 10) analyzeSample();  // Analyze samples if full
  checkNote();  // Check if notes need to be turned off
  checkLED();   // Update LEDs without delay()

  int potValue = analogRead(knobPin);  // Read potentiometer
  threshold = map(potValue, 0, 1023, 0, 100);
}

// Function to set note
void setNote(int value, int velocity, long duration, int notechannel) {
  for (int i = 0; i < polyphony; i++) {
    if (!noteArray[i].velocity) {
      noteArray[i].value = value;
      noteArray[i].velocity = velocity;
      noteArray[i].duration = currentMillis + duration;
      noteArray[i].channel = notechannel;
      midiSerial(144, notechannel, value, velocity);
      for (byte j = 0; j < LED_NUM - 1; j++) {  // Light show on note trigger
        if (!leds[j].is_fading()) {
          rampUp(j, maxBrightness, duration);
          break;
        }
      }
      break;
    }
  }
}

void checkNote() {
  for (int i = 0; i < polyphony; i++) {
    if (noteArray[i].velocity) {
      Serial.print("Note ");
      Serial.print(noteArray[i].value);
      Serial.print(" duration: ");
      Serial.print(noteArray[i].duration);
      Serial.print(", currentMillis: ");
      Serial.println(currentMillis);

      if (noteArray[i].duration <= currentMillis) {
        Serial.println("Sending note-off");
        midiSerial(144, noteArray[i].channel, noteArray[i].value, 0);
        noteArray[i].velocity = 0;
        rampDown(i, 0, 225);
      }
    }
  }
  delay(50);  // Delay to make serial output more readable
}



// Send MIDI message
void midiSerial(int type, int channel, int data1, int data2) {
  cli();  // Disable interrupts
  
  data1 &= 0x7F;  // Ensure 7-bit data
  data2 &= 0x7F;
  byte statusbyte = (type | ((channel - 1) & 0x0F));
  
  // Debug output for MIDI messages
  Serial.print("MIDI message - Type: ");
  Serial.print(type);
  Serial.print(", Channel: ");
  Serial.print(channel);
  Serial.print(", Data1: ");
  Serial.print(data1);
  Serial.print(", Data2: ");
  Serial.println(data2);

  // Send MIDI message
  Serial.write(statusbyte);
  Serial.write(data1);
  Serial.write(data2);
  
  sei();  // Re-enable interrupts
}


// LED ramp up
void rampUp(int ledPin, int value, int time) {
  LEDFader *led = &leds[ledPin];
  led->fade(map(value, 0, 255, 0, maxBrightness), time); 
}

// LED ramp down
void rampDown(int ledPin, int value, int time) {
  LEDFader *led = &leds[ledPin];
  led->fade(value, time); 
}

// LED check (update without delay)
void checkLED() {
  for (byte i = 0; i < LED_NUM; i++) {
    leds[i].update();
  }
}

// Light show on boot
void bootLightshow() {
  for (byte i = 5; i > 0; i--) {
    LEDFader *led = &leds[i - 1];
    led->fade(200, 150);  // Fade up
    while (led->is_fading()) checkLED();
    led->fade(0, 150 + i * 17);  // Fade down
    while (led->is_fading()) checkLED();
  }
}

// Sampling function (interrupt handler)
void sample() {
  if (index < 10) {
    samples[index] = micros() - microseconds;
    microseconds = samples[index] + microseconds;  // Rebuild micros() without calling it
    index += 1;
  }
}

// Analyze the sample array and generate notes if threshold is passed
void analyzeSample() {
  unsigned long maxim = 0, minim = 100000, averg = 0;
  for (byte i = 1; i < 10; i++) {
    if (samples[i] > maxim) maxim = samples[i];
    if (samples[i] < minim) minim = samples[i];
    averg += samples[i];
  }
  averg /= 9;
  unsigned long delta = maxim - minim;
  if (delta > (threshold * 10)) {  // Threshold comparison
    int setnote = map(averg % 127, 1, 127, noteMin, noteMax);  // Map to note range
    int dur = 150 + (map(delta % 127, 1, 127, 100, 2500));     // Note duration
    setNote(setnote, 100, dur, channel);  // Set the note with the current channel
  }

 #if DEBUG
   Serial.print("thresh: ");
  Serial.print(threshold);
  Serial.print(", maxim: ");
  Serial.print(maxim);
  Serial.print(", minim: ");
  Serial.print(minim);
  Serial.print(", averg: ");
  Serial.print(averg);
  Serial.print(", delta: ");
  Serial.println(delta);
  #endif

  index = 0;  // Reset sample index for next cycle
}