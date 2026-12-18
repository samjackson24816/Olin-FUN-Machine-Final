// Teensy 4.1 firmware for the FUN machine. It reports inputs to the Pi and drives the outputs
// the Pi asks for. The protocol is in docs/pi-teensy-protocol.md; pin numbers are in pins.h.

#include <Adafruit_NeoPixel.h>
#include "pins.h"

const uint8_t PROTOCOL_VERSION = 8;
const uint8_t MAX_LINE = 63;
const uint16_t PULSE_UPDATE_MS = 20;

// TYPES

struct Input { bool stable; bool lastRaw; uint32_t changedMs; };  // a debounced digital input
struct Analog { float filtered; int sent; uint32_t sentMs; };     // a filtered slider

// A timed run switches its output off by itself, so nothing that moves or gets hot depends on
// the Pi remembering to stop it.
struct Run { bool active; uint32_t startMs; uint32_t lengthMs; };

struct Motor { uint8_t pinA; uint8_t pinB; bool isDrv; Run run; };  // isDrv: DRV8871, else BTS7960

// periodMs 0: steady. periodMs > 0: breathe from off to value and back once per period.
struct Lamp { uint8_t value; uint16_t periodMs; uint32_t startMs; };

enum StripMode { STRIP_SOLID, STRIP_CHASE };

// STATE

Input btns[NUM_BTNS];
Input halls[NUM_HALLS];
Input keys[NUM_KEY_ROWS][NUM_KEY_COLS];
Analog sliders[NUM_SLIDERS];

Motor dollar = { DOLLAR_IN1, DOLLAR_IN2, true, {} };
Motor actuators[] = {
  { PUNCH_RPWM, PUNCH_LPWM, false, {} },  // ACT 0
  { HAND_RPWM, HAND_LPWM, false, {} },    // ACT 1
};
const uint8_t NUM_ACTUATORS = sizeof(actuators) / sizeof(actuators[0]);
Run solenoidRun = {};

Lamp lamps[NUM_LAMPS];
uint32_t lastPulseMs = 0;

Adafruit_NeoPixel strip(STRIP_LEN, STRIP_PIN, NEO_GRB + NEO_KHZ800);
StripMode stripMode = STRIP_SOLID;
uint32_t chaseColour = 0;
uint16_t chaseStepMs = CHASE_STEP_MS;
uint16_t chaseStep = 0;
uint32_t lastChaseMs = 0;

void magnetLeverChanged(bool present);  // under MAGNET

// INPUTS

// Feed one raw reading in. Returns true when the stable state changes.
bool debounce(Input &in, bool raw) {
  if (raw != in.lastRaw) {
    in.lastRaw = raw;
    in.changedMs = millis();
  } else if (raw != in.stable && millis() - in.changedMs >= DEBOUNCE_MS) {
    in.stable = raw;
    return true;
  }
  return false;
}

void initInput(Input &in, bool raw) { in = { raw, raw, millis() }; }

void sendButton(uint8_t id) { Serial.printf("BTN %d %d\n", id, btns[id].stable); }
void sendHall(uint8_t id) { Serial.printf("HALL %d %d\n", id, halls[id].stable); }

void updateSwitches() {
  for (uint8_t i = 0; i < NUM_BTNS; i++) {
    if (debounce(btns[i], digitalRead(BTN_PINS[i]) == LOW)) sendButton(i);
  }
  for (uint8_t i = 0; i < NUM_HALLS; i++) {
    if (debounce(halls[i], digitalRead(HALL_PINS[i]) == LOW)) {
      sendHall(i);
      if (i == MAGNET_HALL_ID) magnetLeverChanged(halls[i].stable);
    }
  }
}

// Drive one column LOW at a time and read the rows. The other columns stay inputs, so two
// pressed keys cannot short two outputs together.
void updateKeypad() {
  for (uint8_t c = 0; c < NUM_KEY_COLS; c++) {
    pinMode(KEY_COL_PINS[c], OUTPUT);
    digitalWrite(KEY_COL_PINS[c], LOW);
    delayMicroseconds(5);  // let the lines settle
    for (uint8_t r = 0; r < NUM_KEY_ROWS; r++) {
      if (debounce(keys[r][c], digitalRead(KEY_ROW_PINS[r]) == LOW)) {
        Serial.printf("KEY %c %d\n", KEY_CHARS[r][c], keys[r][c].stable);
      }
    }
    pinMode(KEY_COL_PINS[c], INPUT);
  }
}

int sliderValue(uint8_t id) { return (int)(sliders[id].filtered + 0.5f); }

void sendSlider(uint8_t id) {
  sliders[id].sent = sliderValue(id);
  sliders[id].sentMs = millis();
  Serial.printf("SLIDER %d %d\n", id, sliders[id].sent);
}

// Low-pass filter each slider, and report it once it has moved past the deadband
// and the last report is old enough.
void updateSliders() {
  for (uint8_t i = 0; i < NUM_SLIDERS; i++) {
    sliders[i].filtered += (analogRead(SLIDER_PINS[i]) - sliders[i].filtered) * 0.25f;
    if (abs(sliderValue(i) - sliders[i].sent) > SLIDER_DEADBAND &&
        millis() - sliders[i].sentMs >= SLIDER_INTERVAL_MS) {
      sendSlider(i);
    }
  }
}

void sendSnapshot() {
  for (uint8_t i = 0; i < NUM_BTNS; i++) sendButton(i);
  for (uint8_t i = 0; i < NUM_HALLS; i++) sendHall(i);
  for (uint8_t i = 0; i < NUM_SLIDERS; i++) sendSlider(i);
}

// TIMED RUNS

void startRun(Run &run, uint32_t ms, uint32_t maxMs) {
  run = { true, millis(), min(ms, maxMs) };
}

bool runExpired(const Run &run) {
  return run.active && millis() - run.startMs >= run.lengthMs;
}

// MOTORS AND ACTUATORS

// Duty 0..255. 0 and 255 are plain LOW and HIGH, so the pin is fully off or on.
void setDuty(uint8_t pin, int duty) {
  if (duty <= 0) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  } else if (duty >= 255) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  } else {
    analogWrite(pin, duty);
  }
}

// speed -255..255; 0 brakes.
void applySpeed(const Motor &m, int speed) {
  if (m.isDrv) {
    // DRV8871: one input HIGH, PWM the other. Both HIGH brakes.
    setDuty(m.pinA, speed >= 0 ? 255 : 255 + speed);
    setDuty(m.pinB, speed >= 0 ? 255 - speed : 255);
  } else {
    // BTS7960: PWM one side, the other LOW. Both LOW brakes.
    setDuty(m.pinA, speed >= 0 ? speed : 0);
    setDuty(m.pinB, speed >= 0 ? 0 : -speed);
  }
}

void stopMotor(Motor &m) {
  applySpeed(m, 0);
  m.run.active = false;
}

void runMotor(Motor &m, int speed, uint32_t ms) {
  if (speed == 0 || ms == 0) {
    stopMotor(m);
    return;
  }
  applySpeed(m, speed);
  startRun(m.run, ms, MAX_RUN_MS);
}

// SOLENOID

void stopSolenoid() {
  digitalWrite(SOLENOID_PIN, LOW);
  solenoidRun.active = false;
}

void runSolenoid(uint32_t ms) {
  if (ms == 0) {
    stopSolenoid();
    return;
  }
  digitalWrite(SOLENOID_PIN, HIGH);
  startRun(solenoidRun, ms, MAX_SOLENOID_MS);
}

// Switch off everything whose time is up.
void updateRuns() {
  if (runExpired(dollar.run)) stopMotor(dollar);
  for (Motor &m : actuators) {
    if (runExpired(m.run)) stopMotor(m);
  }
  if (runExpired(solenoidRun)) stopSolenoid();
}

// MAGNET
// No time limit: it stays on until MAGNET 0 or STOP. The power rules are next to
// MAGNET_GRAB_MS in pins.h and in the protocol doc ("Holding the lever").

uint8_t magnetLevel = 0;        // hold level, 0..255. 0 = off
bool magnetGrabbing = false;    // timed grab (MAGNET_GRAB_MS)
uint32_t magnetGrabStartMs = 0;
bool pullGrace = false;         // the lever just left: do not grab yet
uint32_t leverLeftMs = 0;
bool absentGrabbing = false;    // full power because the lever is missing
bool absentGrabDone = false;    // hit MAGNET_ABSENT_MAX_MS: wait for the lever or a new MAGNET
uint32_t absentGrabStartMs = 0;
int magnetDuty = -1;            // last duty written, so the pin is only written on a change

bool leverPresent() { return halls[MAGNET_HALL_ID].stable; }

void startTimedGrab() {
  magnetGrabbing = true;
  magnetGrabStartMs = millis();
}

void updateMagnet() {
  uint32_t now = millis();
  if (magnetGrabbing && now - magnetGrabStartMs >= MAGNET_GRAB_MS) magnetGrabbing = false;
  if (pullGrace && now - leverLeftMs >= MAGNET_PULL_GRACE_MS) pullGrace = false;

  bool wantAbsent = magnetLevel > 0 && !leverPresent() && !pullGrace && !absentGrabDone;
  if (wantAbsent && !absentGrabbing) {
    absentGrabbing = true;
    absentGrabStartMs = now;
  } else if (!wantAbsent) {
    absentGrabbing = false;
  } else if (now - absentGrabStartMs >= MAGNET_ABSENT_MAX_MS) {
    absentGrabbing = false;
    absentGrabDone = true;
  }

  int duty = magnetLevel == 0 ? 0 : (magnetGrabbing || absentGrabbing) ? 255 : magnetLevel;
  if (duty != magnetDuty) {
    magnetDuty = duty;
    setDuty(MAGNET_PIN, duty);
  }
}

// Called on every debounced change of the magnet's hall sensor.
void magnetLeverChanged(bool present) {
  if (present) {
    pullGrace = false;
    absentGrabDone = false;
    startTimedGrab();  // it is a few cm away: pull it in all the way
  } else {
    pullGrace = true;  // being pulled off or falling: do not fight it
    leverLeftMs = millis();
  }
  updateMagnet();
}

// level 0 = off. A new level while on applies right away, with no grab.
void setMagnet(uint8_t level) {
  bool turningOn = magnetLevel == 0 && level > 0;
  magnetLevel = level;
  if (level == 0) magnetGrabbing = false;
  if (turningOn) {
    absentGrabDone = false;
    if (leverPresent()) startTimedGrab();  // not while it falls: the absent rule handles that
  }
  updateMagnet();
}

// LAMPS

// How bright a lamp is right now, 0..1 of its value.
float lampLevel(const Lamp &lamp) {
  if (lamp.periodMs == 0) return 1.0f;
  float phase = (float)((millis() - lamp.startMs) % lamp.periodMs) / lamp.periodMs;
  float wave = (1.0f - cosf(2.0f * PI * phase)) / 2.0f;  // 0 -> 1 -> 0, smooth
  return wave * wave;  // squared: looks more even to the eye
}

void drawLamp(uint8_t id) {
  analogWrite(LAMP_PINS[id], (int)(lamps[id].value * lampLevel(lamps[id]) + 0.5f));
}

void setLamp(uint8_t id, uint8_t value, uint16_t periodMs) {
  lamps[id] = { value, periodMs, millis() };
  drawLamp(id);
}

void updatePulses() {
  if (millis() - lastPulseMs < PULSE_UPDATE_MS) return;
  lastPulseMs = millis();
  for (uint8_t i = 0; i < NUM_LAMPS; i++) {
    if (lamps[i].periodMs != 0) drawLamp(i);
  }
}

// LED STRIP

// LEDs first..last to one colour, every other LED off.
void stripRange(uint16_t first, uint16_t last, uint8_t r, uint8_t g, uint8_t b) {
  stripMode = STRIP_SOLID;
  strip.clear();
  strip.fill(strip.Color(r, g, b), first, last - first + 1);
  strip.show();
}

void stripFill(uint8_t r, uint8_t g, uint8_t b) { stripRange(0, STRIP_LEN - 1, r, g, b); }

void startChase(uint32_t colour, uint16_t stepMs) {
  stripMode = STRIP_CHASE;
  chaseColour = colour;
  chaseStepMs = stepMs;
  chaseStep = 0;
  lastChaseMs = millis() - stepMs;  // draw the first frame right away
}

// Marquee: CHASE_GROUP LEDs on, CHASE_GROUP off, moving toward higher numbers.
void updateStrip() {
  if (stripMode != STRIP_CHASE || millis() - lastChaseMs < chaseStepMs) return;
  lastChaseMs = millis();
  const uint16_t cycle = 2 * CHASE_GROUP;
  for (uint16_t i = 0; i < STRIP_LEN; i++) {
    bool on = (i + cycle - chaseStep) % cycle < CHASE_GROUP;
    strip.setPixelColor(i, on ? chaseColour : 0);
  }
  strip.show();
  chaseStep = (chaseStep + 1) % cycle;
}

// Everything off, including the magnet.
void allOff() {
  setMagnet(0);
  stopSolenoid();
  stopMotor(dollar);
  for (Motor &m : actuators) stopMotor(m);
  for (uint8_t i = 0; i < NUM_LAMPS; i++) setLamp(i, 0, 0);
  stripFill(0, 0, 0);
}

// COMMANDS

// A whole number, optionally negative, of at most 9 digits (so it cannot overflow).
bool parseInt(const char *text, long &value) {
  const char *p = text;
  if (*p == '-') p++;
  size_t digits = strlen(p);
  if (digits == 0 || digits > 9) return false;
  for (; *p; p++) {
    if (!isdigit((unsigned char)*p)) return false;
  }
  value = atol(text);
  return true;
}

bool inRange(long v, long lo, long hi) { return v >= lo && v <= hi; }

bool isColor(const long *c) {
  return inRange(c[0], 0, 255) && inRange(c[1], 0, 255) && inRange(c[2], 0, 255);
}

// Runs one command. Returns nullptr if accepted, or the reason for ERR.
const char *runCommand(const char *cmd, char **args, uint8_t argc) {
  // STRIP CHASE <r> <g> <b> [step_ms] is the only command with a word argument.
  if (strcmp(cmd, "STRIP") == 0 && argc >= 1 && strcmp(args[0], "CHASE") == 0) {
    long c[3];
    long stepMs = CHASE_STEP_MS;
    if ((argc != 4 && argc != 5) || !parseInt(args[1], c[0]) || !parseInt(args[2], c[1]) ||
        !parseInt(args[3], c[2]) || (argc == 5 && !parseInt(args[4], stepMs))) return "usage";
    if (!isColor(c) || !inRange(stepMs, 10, 10000)) return "range";
    startChase(strip.Color(c[0], c[1], c[2]), (uint16_t)stepMs);
    return nullptr;
  }

  // Every other command takes only numbers: check how many, then parse them all.
  struct Spec { const char *name; uint8_t argc; };
  static const Spec SPECS[] = {
    { "STOP", 0 }, { "STRIP", 3 }, { "STRIPRANGE", 5 }, { "LAMP", 2 },
    { "LAMPPULSE", 3 }, { "MOTOR", 3 }, { "ACT", 3 }, { "MAGNET", 1 }, { "SOLENOID", 1 },
  };
  const Spec *spec = nullptr;
  for (const Spec &s : SPECS) {
    if (strcmp(cmd, s.name) == 0) spec = &s;
  }
  if (spec == nullptr) return "unknown";
  if (argc != spec->argc) return "usage";
  long n[5] = { 0 };
  for (uint8_t i = 0; i < argc; i++) {
    if (!parseInt(args[i], n[i])) return "usage";
  }

  if (strcmp(cmd, "STOP") == 0) {
    allOff();
  } else if (strcmp(cmd, "STRIP") == 0) {
    if (!isColor(n)) return "range";
    stripFill(n[0], n[1], n[2]);
  } else if (strcmp(cmd, "STRIPRANGE") == 0) {
    // A last past the end means "to the end".
    if (!inRange(n[0], 0, STRIP_LEN - 1) || n[1] < n[0] || !isColor(n + 2)) return "range";
    stripRange(n[0], min(n[1], (long)(STRIP_LEN - 1)), n[2], n[3], n[4]);
  } else if (strcmp(cmd, "LAMP") == 0) {
    if (!inRange(n[0], 0, NUM_LAMPS - 1) || !inRange(n[1], 0, 255)) return "range";
    setLamp(n[0], n[1], 0);
  } else if (strcmp(cmd, "LAMPPULSE") == 0) {
    if (!inRange(n[0], 0, NUM_LAMPS - 1) || !inRange(n[1], 0, 255) ||
        !inRange(n[2], 100, 60000)) return "range";
    setLamp(n[0], n[1], n[2]);
  } else if (strcmp(cmd, "MOTOR") == 0 || strcmp(cmd, "ACT") == 0) {
    bool isAct = strcmp(cmd, "ACT") == 0;
    if (!inRange(n[0], 0, isAct ? NUM_ACTUATORS - 1 : 0) || !inRange(n[1], -255, 255) ||
        n[2] < 0) return "range";
    runMotor(isAct ? actuators[n[0]] : dollar, n[1], n[2]);
  } else if (strcmp(cmd, "MAGNET") == 0) {
    if (!inRange(n[0], 0, 255)) return "range";
    setMagnet(n[0]);
  } else {  // SOLENOID
    if (n[0] < 0) return "range";
    runSolenoid(n[0]);
  }
  return nullptr;
}

void handleLine(char *line) {
  for (char *p = line; *p; p++) *p = toupper((unsigned char)*p);
  char echo[MAX_LINE + 1];
  strcpy(echo, line);

  char *cmd = strtok(line, " ");
  if (cmd == nullptr) return;
  // No command has more than 5 arguments; a 6th is kept so it can be rejected.
  char *args[6];
  uint8_t argc = 0;
  while (argc < 6) {
    char *token = strtok(nullptr, " ");
    if (token == nullptr) break;
    args[argc++] = token;
  }

  if (strcmp(cmd, "PING") == 0 || strcmp(cmd, "SNAPSHOT") == 0) {
    if (argc != 0) Serial.println("ERR usage");
    else if (cmd[0] == 'P') Serial.println("PONG");
    else sendSnapshot();
    return;
  }
  const char *error = runCommand(cmd, args, argc);
  if (error) Serial.printf("ERR %s\n", error);
  else Serial.printf("OK %s\n", echo);
}

// Collect characters up to '\n', then handle the line. Over-long lines are discarded.
void updateSerial() {
  static char buf[MAX_LINE + 1];
  static uint8_t len = 0;
  static bool tooLong = false;

  while (Serial.available() > 0) {
    char c = Serial.read();
    if (c == '\n') {
      if (tooLong) {
        Serial.println("ERR toolong");
      } else if (len > 0) {
        buf[len] = '\0';
        handleLine(buf);
      }
      len = 0;
      tooLong = false;
      return;  // one command per loop, so timed runs are never kept waiting
    } else if (c != '\r') {
      if (len < MAX_LINE) buf[len++] = c;
      else tooLong = true;
    }
  }
}

// MAIN

void setup() {
  // First hold every output that could move or heat something LOW.
  const uint8_t lowPins[] = { MAGNET_PIN, SOLENOID_PIN, LAMP_PINS[0], LAMP_PINS[1],
                              PUNCH_RPWM, PUNCH_LPWM, HAND_RPWM, HAND_LPWM };
  for (uint8_t pin : lowPins) {
    digitalWrite(pin, LOW);
    pinMode(pin, OUTPUT);
  }
  analogWriteFrequency(MAGNET_PIN, MAGNET_PWM_HZ);  // pin 24 has its own PWM timer

  for (uint8_t pin : BTN_PINS) pinMode(pin, INPUT_PULLUP);
  for (uint8_t pin : HALL_PINS) pinMode(pin, INPUT_PULLUP);
  for (uint8_t pin : KEY_ROW_PINS) pinMode(pin, INPUT_PULLUP);
  for (uint8_t pin : KEY_COL_PINS) pinMode(pin, INPUT);

  strip.begin();
  strip.setBrightness(STRIP_BRIGHTNESS);
  allOff();

  // Start from the current input states, so nothing is reported at boot. The halls are read
  // before the magnet turns on, so it knows whether the lever is there.
  for (uint8_t i = 0; i < NUM_BTNS; i++) initInput(btns[i], digitalRead(BTN_PINS[i]) == LOW);
  for (uint8_t i = 0; i < NUM_HALLS; i++) initInput(halls[i], digitalRead(HALL_PINS[i]) == LOW);
  for (uint8_t i = 0; i < NUM_SLIDERS; i++) {
    sliders[i].filtered = analogRead(SLIDER_PINS[i]);
    sliders[i].sent = sliderValue(i);
    sliders[i].sentMs = millis();
  }
  setMagnet(MAGNET_BOOT_LEVEL);  // holds the lever from boot

  Serial.begin(115200);  // USB serial ignores the baud rate
  uint32_t start = millis();
  while (!Serial && millis() - start < 2000) {
    // wait up to 2 s for the Pi, so READY is not missed
  }
  Serial.printf("READY %d\n", PROTOCOL_VERSION);
}

void loop() {
  updateRuns();
  updateMagnet();
  updateSerial();
  updateSwitches();
  updateKeypad();
  updateSliders();
  updatePulses();
  updateStrip();
}
