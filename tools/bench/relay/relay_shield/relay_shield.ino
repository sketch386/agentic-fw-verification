/*
 * relay_shield.ino -- bench relay controller for the motor-controller test setup.
 *
 * Hardware: Arduino Uno R3 + Arduino 4 Relays Shield (A000110). Relay k is driven from the pin below (shield defaults):
 *   relay 1 = D4   board 1 power (positive feed)
 *   relay 2 = D7   board 2 power (positive feed)
 *   relay 3 = D8   CANH-CANL short (closed = bus shorted)
 *   relay 4 = D12  spare
 * Only the NO and COM terminals are used. Everything starts OFF and the sketch never turns a relay on by itself.
 *
 * Protocol: 115200 baud, one ASCII command per line, one reply line per command (OK ... or ERR ...). Commands (not case sensitive):
 *   HELLO                 -> OK relay_shield <version> uptime_ms=<n>
 *   STATE                 -> STATE r1=<0|1> r2=.. r3=.. r4=.. failsafe=<0|1> timeout_ms=<n> hb_age_ms=<n> uptime_ms=<n>
 *   HB                    -> OK            (keeps the failsafe quiet; any valid command does the same)
 *   ON <n> [ms]           -> relay n on; with ms it turns itself off after ms (relay 3 and 4 are always limited, see MAX_ON_MS)
 *   OFF <n>               -> relay n off
 *   ALLOFF                -> every relay off, pending cycles cancelled
 *   CYCLE <n> <off_ms>    -> relay n (must be on) off for off_ms, then on again; off_ms 1000..60000 and at least MIN_OFF_MS[n]
 *   TIMEOUT <ms>          -> failsafe time-out, 500..600000 (default 3000)
 * Safety rules enforced here, whatever the PC sends:
 *   - Failsafe: if no valid command arrives for TIMEOUT ms, every relay is switched off (EVT failsafe).
 *   - MIN_OFF_MS: a power relay refuses to turn on again within 3 s of being off (the boards' rails must discharge), including after boot.
 *   - MAX_ON_MS: relay 3 (CAN short) and relay 4 release by themselves after 30 s.
 * Asynchronous lines start with EVT (failsafe, auto_off, cycle_on).
 */
#include <Arduino.h>

#define VERSION "1.0"

static const uint8_t NUM_RELAYS = 4;
static const uint8_t RELAY_PIN[NUM_RELAYS] = { 4, 7, 8, 12 };
/* Level that energizes a relay on this shield. Verify with the shield LEDs and a continuity check before wiring anything (README.md). */
#define RELAY_ON_LEVEL  HIGH
#define RELAY_OFF_LEVEL (RELAY_ON_LEVEL == HIGH ? LOW : HIGH)

static const unsigned long DEFAULT_TIMEOUT_MS = 3000UL;
static const unsigned long MIN_TIMEOUT_MS = 500UL;
static const unsigned long MAX_TIMEOUT_MS = 600000UL;
static const unsigned long MIN_OFF_MS[NUM_RELAYS] = { 3000UL, 3000UL, 0UL, 0UL };      /* refuse ON sooner than this after OFF */
static const unsigned long MAX_ON_MS[NUM_RELAYS]  = { 0UL, 0UL, 30000UL, 30000UL };    /* 0 = no limit; else automatic release */
static const unsigned long CYCLE_MIN_OFF_MS = 1000UL;
static const unsigned long CYCLE_MAX_OFF_MS = 60000UL;

static bool relayOn[NUM_RELAYS];
static unsigned long offSince[NUM_RELAYS];      /* millis() when the relay was last switched off (boot counts) */
static unsigned long onSince[NUM_RELAYS];
static unsigned long autoOffAfter[NUM_RELAYS];  /* 0 = none, else release this many ms after onSince */
static bool cyclePending[NUM_RELAYS];
static unsigned long cycleOnAt[NUM_RELAYS];

static unsigned long timeoutMs = DEFAULT_TIMEOUT_MS;
static unsigned long lastValidMs;
static bool failsafeTripped = false;

static char lineBuf[40];
static uint8_t lineLen = 0;
static bool lineOverflow = false;

static void setRelay(uint8_t i, bool on) {
  if (on) {
    digitalWrite(RELAY_PIN[i], RELAY_ON_LEVEL);
    if (!relayOn[i]) { onSince[i] = millis(); }
  } else {
    digitalWrite(RELAY_PIN[i], RELAY_OFF_LEVEL);
    if (relayOn[i]) { offSince[i] = millis(); }
  }
  relayOn[i] = on;
}

static void allOff() {
  for (uint8_t i = 0; i < NUM_RELAYS; i++) {
    setRelay(i, false);
    cyclePending[i] = false;
    autoOffAfter[i] = 0UL;
  }
}

static bool parseUlong(const char *s, unsigned long *out) {
  if (s == NULL || *s == '\0') { return false; }
  unsigned long v = 0UL;
  for (; *s; s++) {
    if (*s < '0' || *s > '9') { return false; }
    unsigned long d = (unsigned long)(*s - '0');
    if (v > (0xFFFFFFFFUL - d) / 10UL) { return false; }
    v = v * 10UL + d;
  }
  *out = v;
  return true;
}

static bool parseRelay(const char *s, uint8_t *idx) {
  unsigned long n;
  if (!parseUlong(s, &n) || n < 1UL || n > NUM_RELAYS) { return false; }
  *idx = (uint8_t)(n - 1UL);
  return true;
}

static void printState() {
  Serial.print(F("STATE"));
  for (uint8_t i = 0; i < NUM_RELAYS; i++) {
    Serial.print(F(" r")); Serial.print(i + 1); Serial.print('='); Serial.print(relayOn[i] ? 1 : 0);
  }
  Serial.print(F(" failsafe=")); Serial.print(failsafeTripped ? 1 : 0);
  Serial.print(F(" timeout_ms=")); Serial.print(timeoutMs);
  Serial.print(F(" hb_age_ms=")); Serial.print(millis() - lastValidMs);
  Serial.print(F(" uptime_ms=")); Serial.println(millis());
}

static void handleLine(char *line) {
  char *cmd = strtok(line, " ");
  if (cmd == NULL) { return; }
  for (char *p = cmd; *p; p++) { *p = toupper(*p); }
  char *a1 = strtok(NULL, " ");
  char *a2 = strtok(NULL, " ");
  uint8_t i;
  unsigned long v;

  if (strcmp(cmd, "HELLO") == 0) {
    lastValidMs = millis(); failsafeTripped = false;
    Serial.print(F("OK relay_shield ")); Serial.print(F(VERSION)); Serial.print(F(" uptime_ms=")); Serial.println(millis());
  } else if (strcmp(cmd, "HB") == 0) {
    lastValidMs = millis(); failsafeTripped = false;
    Serial.println(F("OK"));
  } else if (strcmp(cmd, "STATE") == 0) {
    lastValidMs = millis(); failsafeTripped = false;
    printState();
  } else if (strcmp(cmd, "ALLOFF") == 0) {
    lastValidMs = millis(); failsafeTripped = false;
    allOff();
    Serial.println(F("OK all off"));
  } else if (strcmp(cmd, "OFF") == 0) {
    if (!parseRelay(a1, &i)) { Serial.println(F("ERR relay 1..4")); return; }
    lastValidMs = millis(); failsafeTripped = false;
    setRelay(i, false); cyclePending[i] = false; autoOffAfter[i] = 0UL;
    Serial.print(F("OK r")); Serial.print(i + 1); Serial.println(F("=0"));
  } else if (strcmp(cmd, "ON") == 0) {
    if (!parseRelay(a1, &i)) { Serial.println(F("ERR relay 1..4")); return; }
    unsigned long hold = 0UL;
    if (a2 != NULL && (!parseUlong(a2, &hold) || hold == 0UL)) { Serial.println(F("ERR ms")); return; }
    if (MAX_ON_MS[i] != 0UL && (hold == 0UL || hold > MAX_ON_MS[i])) { hold = MAX_ON_MS[i]; }   /* relays 3 and 4 always release */
    if (!relayOn[i] && (millis() - offSince[i]) < MIN_OFF_MS[i]) {
      Serial.print(F("ERR minoff wait_ms=")); Serial.println(MIN_OFF_MS[i] - (millis() - offSince[i]));
      return;
    }
    lastValidMs = millis(); failsafeTripped = false;
    cyclePending[i] = false;
    setRelay(i, true);
    /* The release time counts from the moment the relay really turned on, so repeating ON can never stretch MAX_ON_MS. */
    if (hold != 0UL) {
      unsigned long already = millis() - onSince[i];
      unsigned long total = already + hold;
      if (MAX_ON_MS[i] != 0UL && total > MAX_ON_MS[i]) { total = MAX_ON_MS[i]; }
      autoOffAfter[i] = total;
    } else {
      autoOffAfter[i] = 0UL;
    }
    Serial.print(F("OK r")); Serial.print(i + 1); Serial.print(F("=1"));
    if (autoOffAfter[i] != 0UL) { Serial.print(F(" auto_off_in_ms=")); Serial.print(autoOffAfter[i] - (millis() - onSince[i])); }
    Serial.println();
  } else if (strcmp(cmd, "CYCLE") == 0) {
    if (!parseRelay(a1, &i)) { Serial.println(F("ERR relay 1..4")); return; }
    if (!parseUlong(a2, &v) || v < CYCLE_MIN_OFF_MS || v > CYCLE_MAX_OFF_MS || v < MIN_OFF_MS[i]) { Serial.println(F("ERR off_ms")); return; }
    if (!relayOn[i]) { Serial.println(F("ERR not_on")); return; }
    lastValidMs = millis(); failsafeTripped = false;
    setRelay(i, false);
    autoOffAfter[i] = 0UL;
    cyclePending[i] = true;
    cycleOnAt[i] = millis() + v;
    Serial.print(F("OK cycle r")); Serial.print(i + 1); Serial.print(F(" off_ms=")); Serial.println(v);
  } else if (strcmp(cmd, "TIMEOUT") == 0) {
    if (!parseUlong(a1, &v) || v < MIN_TIMEOUT_MS || v > MAX_TIMEOUT_MS) { Serial.println(F("ERR timeout 500..600000")); return; }
    lastValidMs = millis(); failsafeTripped = false;
    timeoutMs = v;
    Serial.print(F("OK timeout_ms=")); Serial.println(timeoutMs);
  } else {
    Serial.println(F("ERR unknown"));
  }
}

void setup() {
  /* Write the OFF level before switching the pin to output so the relays never see a glitch. */
  for (uint8_t i = 0; i < NUM_RELAYS; i++) {
    digitalWrite(RELAY_PIN[i], RELAY_OFF_LEVEL);
    pinMode(RELAY_PIN[i], OUTPUT);
    relayOn[i] = false;
    offSince[i] = millis();
    onSince[i] = 0UL;
    autoOffAfter[i] = 0UL;
    cyclePending[i] = false;
  }
  pinMode(LED_BUILTIN, OUTPUT);
  Serial.begin(115200);
  lastValidMs = millis();
  Serial.print(F("READY relay_shield ")); Serial.print(F(VERSION)); Serial.println(F(" all relays off"));
}

void loop() {
  unsigned long now = millis();

  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\r') { continue; }
    if (c == '\n') {
      if (lineOverflow) { Serial.println(F("ERR too_long")); }
      else { lineBuf[lineLen] = '\0'; handleLine(lineBuf); }
      lineLen = 0; lineOverflow = false;
    } else if (lineLen < sizeof(lineBuf) - 1) {
      lineBuf[lineLen++] = c;
    } else {
      lineOverflow = true;
    }
  }

  now = millis();
  /* Failsafe: the host went silent. */
  if (!failsafeTripped && (now - lastValidMs) > timeoutMs) {
    bool any = false;
    for (uint8_t i = 0; i < NUM_RELAYS; i++) { if (relayOn[i] || cyclePending[i]) { any = true; } }
    failsafeTripped = true;
    allOff();
    if (any) { Serial.println(F("EVT failsafe all_off")); }
  }
  for (uint8_t i = 0; i < NUM_RELAYS; i++) {
    if (relayOn[i] && autoOffAfter[i] != 0UL && (now - onSince[i]) >= autoOffAfter[i]) {
      setRelay(i, false); autoOffAfter[i] = 0UL;
      Serial.print(F("EVT auto_off ")); Serial.println(i + 1);
    }
    if (cyclePending[i] && (long)(now - cycleOnAt[i]) >= 0L) {
      cyclePending[i] = false;
      setRelay(i, true);
      Serial.print(F("EVT cycle_on ")); Serial.println(i + 1);
    }
  }

  /* LED: on while any relay is on, fast blink after a failsafe until the host talks again. */
  bool anyOn = false;
  for (uint8_t i = 0; i < NUM_RELAYS; i++) { if (relayOn[i]) { anyOn = true; } }
  if (failsafeTripped) { digitalWrite(LED_BUILTIN, ((now / 100UL) & 1UL) ? HIGH : LOW); }
  else { digitalWrite(LED_BUILTIN, anyOn ? HIGH : LOW); }
}
