// AsteroidShield MISSION CONTROL - ESP32 console (runs in Wokwi)
// TFT screen animates the asteroid clone cloud, the LED ring shows risk,
// the 7-segment shows lead time, the buzzer plays sounds:
// start-up tune, launch whoosh, impact boom, RED siren, YELLOW warning, GREEN victory tune.
// AUTO mode plays every strategy by itself. Blue button = AUTO/MANUAL.
// In MANUAL: knob = push size, slider = days before impact, green button = LAUNCH.
// Impact probabilities below come from our simulation (summary_cpu.csv).
// The dot animation is an illustration of those numbers.
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <Adafruit_NeoPixel.h>
#include <TM1637Display.h>

#define TFT_CS     15
#define TFT_DC     2
#define TFT_RST    4
#define RING_PIN   13
#define RING_N     16
#define SEG_CLK    22
#define SEG_DIO    21
#define BUZZER     14
#define KNOB_DV    34
#define SLIDE_LEAD 35
#define BTN_LAUNCH 32
#define BTN_MODE   33

Adafruit_ILI9341 tft(TFT_CS, TFT_DC, TFT_RST);
Adafruit_NeoPixel ring(RING_N, RING_PIN, NEO_GRB + NEO_KHZ800);
TM1637Display seg(SEG_CLK, SEG_DIO);

// ---- our simulation results (from summary_cpu.csv) ----
const int N_STRAT = 10;
const char* NAMES[N_STRAT] = {"No deflection", "5 m/s, 60 d", "10 m/s, 60 d", "20 m/s, 60 d",
                              "5 m/s, 180 d", "10 m/s, 180 d", "20 m/s, 180 d",
                              "5 m/s, 300 d", "10 m/s, 300 d", "20 m/s, 300 d"};
float PROB[N_STRAT] = {0.489, 0.494, 0.487, 0.490, 0.373, 0.170, 0.009, 0.396, 0.202, 0.012};
int   DV[N_STRAT]   = {0, 5, 10, 20, 5, 10, 20, 5, 10, 20};
int   LEAD[N_STRAT] = {0, 60, 60, 60, 180, 180, 180, 300, 300, 300};
// --------------------------------------------------------

const unsigned long STEP_MS = 4000;   // pause between strategies in AUTO mode
const int CLONES = 48;                // dots drawn in the animation
float off[CLONES];                    // each clone's random offset, sorted from centre outwards

// scene geometry (screen turned sideways: 320 x 240)
const int SUN_X = 40, SUN_Y = 85, ORBIT_R = 210;
const int EARTH_X = SUN_X + ORBIT_R, EARTH_Y = SUN_Y;   // Earth at (250, 85)
const float START_X = 305, START_Y = 12;                // where the cloud starts
const float DIR_X = -0.617, DIR_Y = 0.787;              // direction of travel (towards Earth)
const float PERP_X = 0.787, PERP_Y = 0.617;             // sideways direction

bool autoMode = true;
int autoStep = -1;          // 0..9 = strategies, 10 = best pick
int current = 0;            // strategy shown now
int selected = -1;          // strategy picked by knob + slider (manual)
unsigned long lastStep = 0;
bool lastLaunch = HIGH, lastMode = HIGH;

uint16_t levelColor(float p) {
  if (p > 0.10) return ILI9341_RED;
  if (p >= 0.01) return ILI9341_YELLOW;
  return ILI9341_GREEN;
}
const char* levelName(float p) {
  if (p > 0.10) return "RED";
  if (p >= 0.01) return "YELLOW";
  return "GREEN";
}
int bestStrategy() {
  int b = 0;
  for (int i = 1; i < N_STRAT; i++) if (PROB[i] < PROB[b]) b = i;
  return b;
}

// ---------------- drawing ----------------
void drawBackground() {
  tft.fillRect(0, 0, 320, 170, ILI9341_BLACK);
  for (int i = 0; i < 40; i++) tft.drawPixel(random(320), random(170), ILI9341_DARKGREY);   // stars
  tft.drawCircle(SUN_X, SUN_Y, ORBIT_R, ILI9341_NAVY);                                     // Earth's orbit
  tft.fillCircle(SUN_X, SUN_Y, 12, ILI9341_YELLOW);                                         // Sun
  tft.setTextSize(1); tft.setTextColor(ILI9341_YELLOW);
  tft.setCursor(SUN_X - 8, SUN_Y + 18); tft.print("SUN");
}
void drawEarth(uint16_t c) {
  tft.fillCircle(EARTH_X, EARTH_Y, 7, c);
  tft.setTextSize(1); tft.setTextColor(ILI9341_CYAN);
  tft.setCursor(EARTH_X - 14, EARTH_Y + 12); tft.print("EARTH");
}

// Animate the clone cloud: the first H clones (closest to the centre) hit Earth, the rest miss.
void animate(int s) {
  float p = PROB[s];
  int hits = (int)(p * CLONES + 0.5);
  float pushShift = DV[s] == 0 ? 0 : 6;   // deflected clouds are drawn a little further out
  drawBackground();
  drawEarth(ILI9341_BLUE);

  tft.setTextSize(1); tft.setTextColor(ILI9341_ORANGE);
  tft.setCursor(6, 6);
  if (DV[s] == 0) tft.print("NO PUSH");
  else { tft.print("PUSH "); tft.print(DV[s]); tft.print(" m/s, "); tft.print(LEAD[s]); tft.print(" days early"); }

  int px[CLONES], py[CLONES];
  for (int i = 0; i < CLONES; i++) { px[i] = -10; py[i] = -10; }
  const int FRAMES = 26;
  for (int f = 0; f <= FRAMES; f++) {
    float t = 1.6 * f / FRAMES;
    for (int i = 0; i < CLONES; i++) {
      bool hit = i < hits;
      float sx = START_X + PERP_X * off[i] * 14, sy = START_Y + PERP_Y * off[i] * 14;
      float side = off[i] >= 0 ? 1 : -1;
      float miss = hit ? 0 : side * (14 + pushShift + fabs(off[i]) * 22);
      float ex = EARTH_X + PERP_X * miss + (hit ? off[i] * 3 : 0);
      float ey = EARTH_Y + PERP_Y * miss + (hit ? off[i] * 3 : 0);
      float tt = hit && t > 1 ? 1 : t;
      int x = (int)(sx + (ex - sx) * tt), y = (int)(sy + (ey - sy) * tt);
      if (px[i] >= 0) tft.fillRect(px[i] - 1, py[i] - 1, 3, 3, ILI9341_BLACK);   // erase old dot
      if (y < 168 && x > 0 && x < 320) {
        tft.fillRect(x - 1, y - 1, 3, 3, hit ? ILI9341_RED : ILI9341_LIGHTGREY);
        px[i] = x; py[i] = y;
      } else { px[i] = -10; }
    }
    drawEarth(hits > 0 && t >= 1 ? ILI9341_RED : ILI9341_BLUE);
    tft.fillCircle(SUN_X, SUN_Y, 12, ILI9341_YELLOW);
    delay(30);
  }
}

void drawStatus() {
  float p = PROB[current];
  tft.fillRect(0, 170, 320, 70, 0x1082);   // dark panel
  tft.drawFastHLine(0, 170, 320, levelColor(p));
  tft.setTextColor(levelColor(p));
  tft.setTextSize(3); tft.setCursor(8, 180);
  tft.print(p * 100, 1); tft.print("%");
  tft.setTextSize(2); tft.setCursor(190, 184); tft.print(levelName(p));
  tft.setTextSize(1); tft.setTextColor(ILI9341_WHITE);
  tft.setCursor(8, 212); tft.print("Impact probability | "); tft.print(NAMES[current]);
  tft.setCursor(8, 226);
  tft.setTextColor(ILI9341_CYAN);
  if (autoMode) {
    if (autoStep == N_STRAT) tft.print("AUTO: best strategy found");
    else { tft.print("AUTO "); tft.print(autoStep + 1); tft.print("/10  (blue = manual)"); }
  } else {
    tft.print("MANUAL next: "); tft.print(selected >= 0 ? NAMES[selected] : "-"); tft.print(" (green)");
  }
}

void showRing(float p) {
  int lit = (int)(p / 0.5 * RING_N + 0.5);
  if (lit < 1) lit = 1;
  if (lit > RING_N) lit = RING_N;
  uint32_t c = p > 0.10 ? ring.Color(255, 0, 0) : (p >= 0.01 ? ring.Color(255, 160, 0) : ring.Color(0, 255, 0));
  ring.clear();
  for (int i = 0; i < lit; i++) ring.setPixelColor(i, c);
  ring.show();
}

void spinRing() {                       // short "launch" spin
  for (int k = 0; k < RING_N; k++) {
    ring.clear(); ring.setPixelColor(k, ring.Color(0, 120, 255)); ring.show(); delay(25);
  }
}

void showSegment(int s) {
  if (LEAD[s] == 0) {
    uint8_t dashes[] = {SEG_G, SEG_G, SEG_G, SEG_G};
    seg.setSegments(dashes);
  } else {
    seg.showNumberDec(LEAD[s], false);
  }
}

// ---------------- sounds ----------------
void beep(int f, int ms) { tone(BUZZER, f, ms); delay(ms + 15); }

void startupTune() {                    // rising "systems online" tune
  int notes[] = {523, 659, 784, 1047};
  for (int i = 0; i < 4; i++) beep(notes[i], 120);
  beep(1319, 260);
}

void whoosh() {                         // launch: falling sweep
  for (int f = 1600; f >= 300; f -= 100) { tone(BUZZER, f, 18); delay(20); }
}

void boom() {                           // clones reaching Earth: low rumble
  for (int i = 0; i < 6; i++) { tone(BUZZER, 120 - i * 12, 60); delay(70); }
}

void siren() {                          // RED: up-down siren, 2 cycles
  for (int c = 0; c < 2; c++) {
    for (int f = 500; f <= 1000; f += 50) { tone(BUZZER, f, 20); delay(22); }
    for (int f = 1000; f >= 500; f -= 50) { tone(BUZZER, f, 20); delay(22); }
  }
}

void warning() {                        // YELLOW: two double beeps
  for (int i = 0; i < 2; i++) { beep(880, 90); beep(880, 90); delay(150); }
}

void victory() {                        // GREEN: short victory tune
  beep(784, 120); beep(784, 120); beep(784, 120); beep(988, 360);
  beep(880, 120); beep(988, 120); beep(1175, 400);
}

void sound(float p) {
  if (p > 0.10)       siren();
  else if (p >= 0.01) warning();
  else                victory();
}

void launch(int s) {
  current = s;
  Serial.printf("LAUNCH %s -> impact probability %.1f%% (%s)\n", NAMES[s], PROB[s] * 100, levelName(PROB[s]));
  showSegment(s);
  whoosh();
  spinRing();
  animate(s);
  if (PROB[s] * CLONES >= 0.5) boom();   // some clones hit Earth
  showRing(PROB[s]);
  drawStatus();
  sound(PROB[s]);
}

int readSelection() {
  int dvIdx = map(analogRead(KNOB_DV), 0, 4095, 0, 3);        // 0 = none, 1 = 5, 2 = 10, 3 = 20 m/s
  int leadIdx = map(analogRead(SLIDE_LEAD), 0, 4095, 0, 2);   // 0 = 60, 1 = 180, 2 = 300 days
  dvIdx = constrain(dvIdx, 0, 3);
  leadIdx = constrain(leadIdx, 0, 2);
  return dvIdx == 0 ? 0 : 1 + leadIdx * 3 + (dvIdx - 1);
}

void splash() {
  tft.fillScreen(ILI9341_BLACK);
  tft.setTextColor(ILI9341_ORANGE); tft.setTextSize(3);
  tft.setCursor(22, 80); tft.print("ASTEROIDSHIELD");
  tft.setTextColor(ILI9341_WHITE); tft.setTextSize(2);
  tft.setCursor(70, 120); tft.print("Mission Control");
  tft.setTextSize(1); tft.setTextColor(ILI9341_LIGHTGREY);
  tft.setCursor(40, 160); tft.print("Parallel asteroid deflection simulator");
  startupTune();
  delay(800);
}

void setup() {
  Serial.begin(115200);
  pinMode(BTN_LAUNCH, INPUT_PULLUP);
  pinMode(BTN_MODE, INPUT_PULLUP);
  tft.begin();
  tft.setRotation(1);
  ring.begin(); ring.setBrightness(80); ring.show();
  seg.setBrightness(5);

  // clone offsets: fixed random numbers, sorted so the most central clones come first
  randomSeed(42);
  for (int i = 0; i < CLONES; i++) off[i] = (random(-1000, 1001) + random(-1000, 1001)) / 2000.0;
  for (int i = 1; i < CLONES; i++) {
    float v = off[i]; int j = i - 1;
    while (j >= 0 && fabs(off[j]) > fabs(v)) { off[j + 1] = off[j]; j--; }
    off[j + 1] = v;
  }

  splash();
  autoStep = 0;
  launch(0);
  lastStep = millis();
}

void loop() {
  bool m = digitalRead(BTN_MODE), l = digitalRead(BTN_LAUNCH);

  if (lastMode == HIGH && m == LOW) {               // blue button: AUTO <-> MANUAL
    autoMode = !autoMode;
    selected = readSelection();
    Serial.println(autoMode ? "Mode: AUTO" : "Mode: MANUAL");
    drawStatus();
    lastStep = millis();
    delay(50);
  }
  lastMode = m;

  if (autoMode) {
    if (millis() - lastStep > STEP_MS) {
      autoStep = (autoStep + 1) % (N_STRAT + 1);
      launch(autoStep == N_STRAT ? bestStrategy() : autoStep);
      lastStep = millis();
    }
  } else {
    int s = readSelection();
    if (s != selected) { selected = s; showSegment(s); drawStatus(); }
    if (lastLaunch == HIGH && l == LOW) { launch(selected); delay(50); }
  }
  lastLaunch = l;
  delay(20);
}
