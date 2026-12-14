// AsteroidShield - Planetary Defense Alert Console (ESP32, runs in Wokwi)
// Knob = choose a deflection strategy, button = LAUNCH it.
// OLED shows impact probability, LEDs show risk level, buzzer warns on RED.
// The numbers below are copied from summary_cpu.csv (our simulation results).
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

Adafruit_SSD1306 oled(128, 64, &Wire, -1);

#define LED_GREEN 25
#define LED_YELLOW 26
#define LED_RED 27
#define BUZZER 14
#define KNOB 34
#define BUTTON 4

// ---- paste your results here (from summary_cpu.csv) ----
const int N_STRAT = 10;
const char* NAMES[N_STRAT] = {"No deflection", "5 m/s, 60 d", "10 m/s, 60 d", "20 m/s, 60 d",
                              "5 m/s, 180 d", "10 m/s, 180 d", "20 m/s, 180 d",
                              "5 m/s, 300 d", "10 m/s, 300 d", "20 m/s, 300 d"};
float PROB[N_STRAT] = {0.489, 0.494, 0.487, 0.490, 0.373, 0.170, 0.009, 0.396, 0.202, 0.012};
// ---------------------------------------------------------

int launched = 0;          // strategy currently applied (0 = none)
unsigned long lastPress = 0;

void showRisk(float p) {
  digitalWrite(LED_GREEN,  p < 0.01);
  digitalWrite(LED_YELLOW, p >= 0.01 && p <= 0.10);
  digitalWrite(LED_RED,    p > 0.10);
  if (p > 0.10) tone(BUZZER, 1000, 80); else noTone(BUZZER);
}

void setup() {
  pinMode(LED_GREEN, OUTPUT); pinMode(LED_YELLOW, OUTPUT); pinMode(LED_RED, OUTPUT);
  pinMode(BUTTON, INPUT_PULLUP);
  Serial.begin(115200);
  oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  oled.setTextColor(SSD1306_WHITE);
}

void loop() {
  int choice = map(analogRead(KNOB), 0, 4095, 0, N_STRAT - 1);   // knob picks a strategy

  if (digitalRead(BUTTON) == LOW && millis() - lastPress > 300) {   // LAUNCH (debounced)
    lastPress = millis();
    launched = choice;
    Serial.printf("LAUNCH: %s -> impact prob %.1f%%\n", NAMES[launched], PROB[launched] * 100);
  }

  float p = PROB[launched];
  const char* level = p > 0.10 ? "RED" : (p >= 0.01 ? "YELLOW" : "GREEN");

  oled.clearDisplay();
  oled.setTextSize(1); oled.setCursor(0, 0);  oled.print("ASTEROIDSHIELD  ");
  oled.print(level);
  oled.setCursor(0, 14); oled.print("Active: "); oled.print(NAMES[launched]);
  oled.setTextSize(2); oled.setCursor(0, 28); oled.print(p * 100, 1); oled.print("%");
  oled.setTextSize(1); oled.setCursor(0, 50); oled.print("Knob: "); oled.print(NAMES[choice]);
  oled.display();

  showRisk(p);
  delay(150);
}
