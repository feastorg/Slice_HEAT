// SLC_HEAT: two-channel heater controller (R1 11-2026 board).
//
// DRAFT: a minimal first sketch. It compiles but has not run on hardware,
// and it needs review and revision: per-channel I2C reads, a command
// watchdog and the port to bread-slice-core are still to come.
//
// Pin map (A1, Arduino Nano):
//   D11 PWM1   heater 1 low-side gate (Q2), analogWrite
//   D10 PWM2   heater 2 low-side gate (Q4), analogWrite
//   D12 HTR_EN high = high-side P-FETs may conduct (with ESTOP_BUF high)
//   D2  ESTOP  input, buffered bus E_STOP: high = run, low = heaters off
//   D5  LED    WS2812B status LED
//   D9  CLK, D7 SO, D8 CS1 (thermocouple 1), D6 CS2 (thermocouple 2):
//       MAX31855K pair, read by software SPI through the 3.3 V shifters
//
// A channel heats only after GOOD_READS good thermocouple reads in a row, and
// goes off on the first bad one. HTR_EN is high only while a PWM is above 0, so a
// low-side FET that has failed shorted heats only while a heater is to be on.
// HTR_EN drops, and both PWMs go to 0, on a
// thermocouple fault (three bad reads in a row, on either channel, heating or
// not), on either channel above MAXTEMP, or with E_STOP low. A thermocouple or
// over-temperature fault, no rise at full power (checkRise), or a heater that
// warms while it is off (checkOff) latches until a new command arrives, and sets both
// targets to 0, so that a command for one channel cannot restart the other.
//
// E_STOP low (polled each loop pass, and a falling edge on D2/INT0 between
// passes) latches an E-stop: heaters off and both targets set to 0.
// The latch holds after E_STOP returns high, and commands are ignored,
// until a clear ("C" on serial, the byte 0x43 on I2C) with E_STOP high,
// or a reset. A clear leaves the targets at 0: send a new command to heat.
//
// A 250 ms hardware watchdog resets the Nano if the loop hangs. HTR_EN and the
// PWMs then float, which is off, and the targets start at 0.
//
// Commands
//   serial: "<ch>,<target C>,<ramp C/min>\n" (ch 1 or 2, 0 = both);
//   "OFF\n" turns both heaters off at once and "OFF <ch>\n" one, at the end
//   of any line, however old, cut or too long. It clears no latch.
//   "C\n" clears the E-stop latch. Anything else is refused with ERR and
//   changes nothing. A full receive buffer turns the heaters off
//   (pollOverrun).
//   I2C (address 22): two floats, target and ramp, applied to both
//   channels, or refused with ERR on serial when out of the serial command's
//   range or NAN; one byte 0x43 clears the E-stop latch; a read returns
//   channel 1's temperature and setpoint.
#include <avr/wdt.h>
#include <Wire.h>
#include <bsc_parse.h>
#include <bsc_status_led.h>
#include "max31855.h"

#ifndef I2C_ADR
#define I2C_ADR 22
#endif
#define MAXTEMP 100.0   // above it: fault
#define MAXTARGET 90.0  // room for the overshoot
#define MAXRAMP 10000.0

// No rise: a heater has been at full power for NO_RISE_MS and its temperature has
// risen less than NO_RISE_DELTA_C in that time. Starting points, not measured
// values. A heater slows down as it gets hot, so the time must be longer than it
// takes for that rise just below its highest target (README). 0 ms switches the
// check off.
#ifndef NO_RISE_MS
#define NO_RISE_MS 120000
#endif
#ifndef NO_RISE_DELTA_C
#define NO_RISE_DELTA_C 2.0
#endif

// Warming while off: a heater whose PWM has been 0 for OFF_WARM_MS gets
// OFF_WARM_DELTA_C warmer than its lowest reading since, and OFF_WARM_OTHER_C warmer
// than the other one has been in this time, so that the heat does not come from there. Its low-side FET is then
// probably shorted. The time is for the heat still on its way to the sensor.
#define OFF_WARM_MS 60000
#define OFF_WARM_DELTA_C 10.0
#define OFF_WARM_OTHER_C 5.0

const uint8_t PIN_PWM[2] = {11, 10};
const uint8_t PIN_CS[2] = {8, 6};
const uint8_t PIN_HTR_EN = 12;
const uint8_t PIN_ESTOP = 2;
const uint8_t PIN_CLK = 9;
const uint8_t PIN_SO = 7;

const float KP = 20.0;  // counts per C
const float KI = 0.5;   // counts per C per second

typedef union {
  float number;
  uint8_t bytes[4];
} FloatBytes;

float temp[2] = {NAN, NAN};
float setpoint[2] = {0, 0};
float target[2] = {0, 0};
float ramp[2] = {0, 0};   // C per minute, 0 = step
float integ[2] = {0, 0};
uint8_t duty[2] = {0, 0};
volatile float shown[2] = {NAN, 0};  // channel 1's temperature and setpoint for I2C
unsigned long offTime[2] = {0, 0};  // checkOff(): ms that one was off and the other in use
uint8_t badReads[2] = {0, 0};
uint8_t goodReads[2] = {0, 0};
const uint8_t GOOD_READS = 4;  // one second
bool fault = false;
volatile bool estop = false;  // latched by E_STOP low; cleared by clearEstop() or a reset

volatile bool estopNew = false;  // a stop that pollEstop() has yet to act on

volatile bool i2cNew = false;
volatile bool i2cRefused = false;  // to be reported on serial
volatile bool i2cClear = false;
volatile float i2cTarget, i2cRamp;

const unsigned long RX_IDLE_MS = 100;
const unsigned long RX_LINE_MS = 5000;  // a line that stops for longer is dropped
char line[40];
uint8_t lineLen = 0;      // stops at sizeof line, which marks a line too long
bool rxOverrun = false;   // dropping input until the line is idle
uint8_t rxOld = 0;        // unread bytes from before the last markStale()
bool rxStale = false;     // the line in hand has a byte from before it
volatile uint8_t rxRead = 0;  // bytes read so far, modulo 256
uint8_t lineStart = 0;        // rxRead at the first byte of the line in hand
volatile uint8_t i2cMark;     // rxRead behind the last byte from before the I2C command

// MAX31855: 32 bits, MSB first. NAN for anything but a good reading.
float readTC(uint8_t cs) {
  uint32_t d = 0;
  digitalWrite(PIN_CLK, LOW);
  digitalWrite(cs, LOW);
  delayMicroseconds(10);
  for (int8_t i = 31; i >= 0; i--) {
    digitalWrite(PIN_CLK, LOW);
    delayMicroseconds(10);
    d <<= 1;
    if (digitalRead(PIN_SO)) d |= 1;
    digitalWrite(PIN_CLK, HIGH);
    delayMicroseconds(10);
  }
  digitalWrite(cs, HIGH);
  return max31855Celsius(d);
}

bsc::StatusLed statusLed;  // D1 on D5

void allOff() {
  digitalWrite(PIN_HTR_EN, LOW);
  for (uint8_t c = 0; c < 2; c++) {
    duty[c] = 0;
    integ[c] = 0;
    analogWrite(PIN_PWM[c], 0);
  }
}

void command(int ch, float t, float r) {
  if (estop) return;
  for (uint8_t c = 0; c < 2; c++) {
    if (ch != 0 && ch != c + 1) continue;
    target[c] = t;
    ramp[c] = r;
    setpoint[c] = r <= 0 ? t : temp[c];  // NAN: the ramp starts at the first good read
  }
  fault = false;
}

// What a command may carry. False for NAN.
bool inRange(float t, float r) {
  return t >= -MAXTEMP && t <= MAXTARGET && r >= 0 && r <= MAXRAMP;
}

// Refuses every line begun before now, in hand or still unread: one that began
// before a stop or a fault, or during a stop, must not clear it or heat after it.
void markStale() {
  rxOld = Serial.available();
  rxStale = lineLen > 0;
}

// The same for the lines begun before an I2C target or clear came, which can be a
// pass ago. The target sets both channels, so it replaces what they ask for, and
// what was sent before a clear was sent to a latched sketch.
void markOlder() {
  const int8_t unread = i2cMark - rxRead;
  if (unread > (int8_t)rxOld) rxOld = unread;
  if (lineLen > 0 && (int8_t)(i2cMark - lineStart) > 0) rxStale = true;
}

uint8_t readRx() {
  const uint8_t c = Serial.read();
  rxRead++;
  return c;
}

bool timing[2] = {false, false};  // checkRise() has a window open

// Heaters off, and nothing asked for before now heats again.
void stopHeating() {
  i2cNew = false;
  timing[0] = timing[1] = false;
  offTime[0] = offTime[1] = 0;
  allOff();
  for (uint8_t c = 0; c < 2; c++) {
    target[c] = 0;
    setpoint[c] = 0;
  }
}

void enableHeaters() { digitalWrite(PIN_HTR_EN, duty[0] || duty[1] ? HIGH : LOW); }

// An I2C target that waits is taken.
void takeI2c() {
  if (!i2cNew) return;
  noInterrupts();
  float t = i2cTarget, r = i2cRamp;
  i2cNew = false;
  interrupts();
  markOlder();
  command(0, t, r);
}

// One heater off at once. The I2C target sets both, so it goes first.
void channelOff(uint8_t c) {
  takeI2c();
  timing[c] = false;
  target[c] = setpoint[c] = 0;
  duty[c] = integ[c] = 0;
  analogWrite(PIN_PWM[c], 0);
  enableHeaters();
}

void estopISR() {
  estop = true;
  estopNew = true;
  i2cClear = false;  // received before the stop
}

// Not a stop that pollEstop() has yet to act on: the clear is older than it.
void clearEstop() {
  noInterrupts();
  if (!estopNew && digitalRead(PIN_ESTOP) == HIGH) estop = false;
  interrupts();
}

// On every pass, so that a stop of any length turns the heaters off at once and
// drops the targets.
void pollEstop() {
  static bool wasLow = false;
  const bool low = digitalRead(PIN_ESTOP) == LOW;
  if (low && !estop) estopISR();
  if (wasLow && !low) markStale();
  wasLow = low;
  if (!estopNew) return;
  estopNew = false;
  stopHeating();
  markStale();
}

// Latches a thermocouple or over-temperature fault until the next command.
void setFault() {
  if (!fault) {
    stopHeating();
    markStale();
  }
  fault = true;
}

#if NO_RISE_MS
// Run on each reading. Catches a thermocouple that is off the heater, or stuck.
void checkRise(uint8_t c) {
  static unsigned long atFull[2];  // readings at full power in this window
  static float from[2], lowest[2];
  if (duty[c] < 255) {
    // The time off after a bad reading does not count, but does not start the
    // window again either, or one a minute would put the fault off for ever.
    if (goodReads[c] >= GOOD_READS) timing[c] = false;
    return;
  }
  bool restart = !timing[c] || temp[c] - from[c] >= NO_RISE_DELTA_C;
  if (!restart) {
    lowest[c] = min(lowest[c], temp[c]);
    if (++atFull[c] * 250 < NO_RISE_MS) return;
    // A cold load took it down, and it is on its way up again.
    restart = temp[c] - lowest[c] >= NO_RISE_DELTA_C;
  }
  if (restart) {
    timing[c] = true;
    atFull[c] = 0;
    from[c] = lowest[c] = temp[c];
    return;
  }
  setFault();
  Serial.print(F("ERR: NO RISE on channel "));
  Serial.print(c + 1);
  Serial.println(F(", heaters off"));
}
#endif

// Run on each reading. The other channel has to be in use: without it HTR_EN is low
// while this one is off, and what warms it is not its FET.
void checkOff(uint8_t c) {
  static float lowest[2], hottest[2];  // of this one, and of the other
  const uint8_t other = 1 - c;
  if (duty[c] || target[other] <= 0) {
    offTime[c] = 0;
    return;
  }
  if (offTime[c] == 0) hottest[c] = -MAXTEMP;
  if (temp[other] > hottest[c]) hottest[c] = temp[other];  // not when it is NAN
  if (goodReads[c] < GOOD_READS) return;
  if (offTime[c] < OFF_WARM_MS) {
    offTime[c] += 250;
    lowest[c] = temp[c];
    return;
  }
  lowest[c] = min(lowest[c], temp[c]);
  if (temp[c] - lowest[c] < OFF_WARM_DELTA_C || temp[c] - hottest[c] < OFF_WARM_OTHER_C) return;
  setFault();
  Serial.print(F("ERR: WARMING WHILE OFF on channel "));
  Serial.print(c + 1);
  Serial.println(F(", heaters off"));
}

void receiveEvent(int n) {
  FloatBytes a, b;
  for (int i = 0; i < n; i++) {
    uint8_t v = Wire.read();
    if (i < 4) a.bytes[i] = v;
    else if (i < 8) b.bytes[i - 4] = v;
  }
  if (n == 1 && a.bytes[0] == 'C' && digitalRead(PIN_ESTOP) == HIGH) {
    i2cClear = true;
    i2cMark = rxRead + Serial.available();
  }
  if (n >= 8 && !estop) {
    // Refused here, so that it cannot replace a good one still waiting.
    if (!inRange(a.number, b.number)) {
      i2cRefused = true;
      return;
    }
    i2cTarget = a.number;
    i2cRamp = b.number;
    i2cNew = true;
    i2cMark = rxRead + Serial.available();
  }
}

void requestEvent() {
  FloatBytes a, b;
  a.number = shown[0];
  b.number = shown[1];
  Wire.write(a.bytes, 4);
  Wire.write(b.bytes, 4);
}

// The next comma-separated field, without spaces around it, or nullptr.
char *nextField(char *&rest) {
  if (!rest) return nullptr;
  char *f = rest, *comma = strchr(f, ',');
  if (comma) *comma = '\0';
  rest = comma ? comma + 1 : nullptr;
  while (*f == ' ') f++;
  for (char *end = f + strlen(f); end > f && end[-1] == ' ';) *--end = '\0';
  return f;
}

uint8_t offSeen = 0;  // of "OFF 1" at the end of what was read: 3 is OFF, 4 the space, 5 the channel
uint8_t offs = 0;  // how many OFFs stand in this line

// Follows every byte that is read, also of dropped input. At the end of a line that
// ends in OFF or OFF <ch> it turns off what that says, whatever is before it, and
// returns true: refused, it would leave a heater on.
bool takeOff(char c) {
  static uint8_t ch;
  if (c == '\r' || c == '\0') return false;
  c = toupper(c);
  if (c == '\n') {
    const uint8_t was = offSeen;
    offSeen = 0;
    // Two are two lines without the line end between them: both heaters.
    const bool two = offs >= 2;
    offs = 0;
    if (was == 5 && !two) channelOff(ch);
    else if (was >= 3) stopHeating();
    return was >= 3;
  }
  if (c == 'O') offSeen = 1;
  else if (c == 'F' && (offSeen == 1 || offSeen == 2)) offs += ++offSeen == 3 && offs < 2;
  else if (c == ' ' && offSeen >= 3) offSeen = max(offSeen, 4);
  else if ((c == '1' || c == '2') && offSeen == 4) {
    offSeen = 5;
    ch = c - '1';
  } else offSeen = 0;
  return false;
}

void handleLine(char *s, bool stale) {
  char *rest = s;
  char *f = nextField(rest);
  long ch;
  if (stale) {
    Serial.println(F("ERR: STALE, send it again"));
    return;
  }
  if (!rest) {
    if (!*f) return;
    if (!strcmp(f, "C")) {
      clearEstop();
      return;
    }
  }
  float t, r;
  char *ft = nextField(rest), *fr = nextField(rest);
  if (fr && !rest && bsc::parseLong(f, 0, 2, &ch) && bsc::parseFloat(ft, -MAXTEMP, MAXTARGET, &t) &&
      bsc::parseFloat(fr, 0, MAXRAMP, &r))
    command(ch, t, r);
  else
    Serial.println(F("ERR: want <ch 0-2>,<C, max 90>,<C/min>, OFF, OFF <ch> or C"));
}

// A full receive buffer may have lost bytes, and what is left can join up into
// a command that was never sent, such as a higher target. So only an OFF is
// used until the line has been idle for RX_IDLE_MS. The lost bytes may
// have been a target of 0, so both heaters go off and stay off until a new
// command. An I2C target still counts, so they go off again if the buffer fills
// up again. The core gives no sign of a loss, but the buffer stays full until
// it is read, so this runs every pass.
void pollOverrun() {
  static unsigned long lastRx = 0;
  if (Serial.available() >= SERIAL_RX_BUFFER_SIZE - 1) {
    lineLen = 0;
    rxStale = false;
    stopHeating();
    if (!rxOverrun) Serial.println(F("ERR: OVERRUN, heaters off"));
    rxOverrun = true;
    lastRx = millis();
  }
  if (!rxOverrun) return;
  while (Serial.available()) {
    takeOff(readRx());
    lastRx = millis();
  }
  if (millis() - lastRx >= RX_IDLE_MS) {
    if (offSeen >= 3) takeOff('\n');  // its line end may never come
    offs = 0;
    rxOverrun = false;
    rxOld = 0;  // those were dropped with the rest
  }
}

// Half a line would wait for ever: its rest, or just a line end, would run it hours
// later. So it is dropped once it has waited for RX_LINE_MS, also if nothing more comes.
// Only an OFF at its end counts, and half an OFF with its rest. n is how many bytes wait:
// asked again, a byte that came in between would be read without this check.
bool dropCut(int n) {
  static unsigned long lastByte = 0;
  const bool cut = !n && lineLen && millis() - lastByte >= RX_LINE_MS;
  if (n || cut) lastByte = millis();
  if (!cut) return false;
  lineLen = 0;
  rxStale = false;
  if (offSeen >= 3) takeOff('\n');
  else Serial.println(F("ERR: line cut, send it again"));
  offs = 0;
  return true;
}

// At most one line per loop pass.
void pollSerial() {
  int n = Serial.available();
  if (dropCut(n)) return;
  while (n--) {
    if (!lineLen) lineStart = rxRead;
    const char c = readRx();
    if (rxOld) {
      rxOld--;
      rxStale = true;
    }
    if (takeOff(c)) {
      lineLen = 0;
      rxStale = false;
      return;
    }
    if (c == '\r') continue;
    if (c == '\0') lineLen = sizeof line;  // it would end the line early
    if (c != '\n') {
      if (lineLen < sizeof line) line[lineLen++] = c;
      continue;
    }
    const bool fits = lineLen < sizeof line, stale = rxStale && lineLen;
    if (fits) line[lineLen] = '\0';
    lineLen = 0;
    rxStale = false;
    if (fits) handleLine(line, stale);
    else Serial.println(stale ? F("ERR: STALE, send it again") : F("ERR: line too long"));
    return;
  }
}

// What reset the Nano, from the flags in MCUSR. optiboot clears them before the
// sketch starts, so behind it this is usually "unknown".
const __FlashStringHelper *resetCause(uint8_t flags) {
  if (flags & _BV(WDRF)) return F("watchdog");
  if (flags & _BV(PORF)) return F("power-on");
  if (flags & _BV(BORF)) return F("brown-out");
  if (flags & _BV(EXTRF)) return F("reset pin");
  return F("unknown");
}

void setup() {
  // The flag of a watchdog reset keeps the watchdog on, at 16 ms, whatever
  // wdt_disable() does. Without a bootloader nothing else clears it.
  const uint8_t resetFlags = MCUSR;
  MCUSR = 0;
  wdt_disable();
  pinMode(PIN_HTR_EN, OUTPUT);
  digitalWrite(PIN_HTR_EN, LOW);
  statusLed.begin();
  statusLed.set(bsc::StatusLed::Boot);
  for (uint8_t c = 0; c < 2; c++) {
    pinMode(PIN_PWM[c], OUTPUT);
    analogWrite(PIN_PWM[c], 0);
    pinMode(PIN_CS[c], OUTPUT);
    digitalWrite(PIN_CS[c], HIGH);
  }
  pinMode(PIN_CLK, OUTPUT);
  pinMode(PIN_SO, INPUT);
  pinMode(PIN_ESTOP, INPUT);  // R17 100k pulls it low: unwired = off
  attachInterrupt(digitalPinToInterrupt(PIN_ESTOP), estopISR, FALLING);  // a press shorter than a loop tick still latches

  Serial.begin(115200);
  Wire.begin(I2C_ADR);
  Wire.onReceive(receiveEvent);
  Wire.onRequest(requestEvent);
  // on a line of its own even if a reset cut one short
  Serial.println();
  Serial.print(F("HEAT ready. Reset: "));
  Serial.print(resetCause(resetFlags));
  Serial.println(F(". Heaters off, targets 0"));
  // a hang leaves the heaters at their last duty; the longest loop pass is
  // about 11 ms in simulation, with several malformed lines
  wdt_enable(WDTO_250MS);
}

void loop() {
  wdt_reset();
  pollEstop();
  pollOverrun();
  // On every pass, as serial is: kept for the next reading, an I2C target would
  // undo a serial command that came after it.
  if (i2cClear) {
    i2cClear = false;
    markOlder();
    clearEstop();
  }
  takeI2c();
  if (i2cRefused) {
    i2cRefused = false;
    Serial.println(F("ERR: I2C target refused"));
  }
  if (!rxOverrun) pollSerial();
  statusLed.set(bsc::StatusLed::stateFor(digitalRead(PIN_ESTOP) == LOW, estop || fault));
  noInterrupts();  // an I2C read can come at any time
  shown[0] = temp[0];
  shown[1] = setpoint[0];
  interrupts();

  static unsigned long last = 0;
  if (millis() - last < 250) return;
  last += 250;
  const float dt = 0.25;

  for (uint8_t c = 0; c < 2; c++) {
    float v = readTC(PIN_CS[c]);
    temp[c] = v;
    if (isnan(v)) {
      goodReads[c] = 0;
      if (badReads[c] < 255) badReads[c]++;
    } else {
      badReads[c] = 0;
      if (goodReads[c] < 255) goodReads[c]++;
    }
    if (badReads[c] >= 3 || temp[c] > MAXTEMP) setFault();
  }

  if (fault || estop) {
    allOff();
  } else {
    for (uint8_t c = 0; c < 2; c++) {
      const bool ready = goodReads[c] >= GOOD_READS;
      if (ready && isnan(setpoint[c])) setpoint[c] = temp[c];
      if (ready && ramp[c] > 0 && setpoint[c] != target[c]) {
        float step = ramp[c] / 60.0 * dt;
        if (setpoint[c] < target[c]) setpoint[c] = min(setpoint[c] + step, target[c]);
        else setpoint[c] = max(setpoint[c] - step, target[c]);
      }
      float err = setpoint[c] - temp[c];
      if (target[c] <= 0 || !ready) {
        integ[c] = 0;
        duty[c] = 0;
      } else {
        // Not far past full power, or it overshoots. A little, or noise in a reading
        // takes the output below it, and checkRise() starts again.
        if (KP * err + integ[c] < 255 + 60) integ[c] = constrain(integ[c] + KI * err * dt, 0, 255);
        duty[c] = (uint8_t)constrain(KP * err + integ[c], 0, 255);
      }
      analogWrite(PIN_PWM[c], duty[c]);
#if NO_RISE_MS
      checkRise(c);
#endif
    }
    enableHeaters();
    for (uint8_t c = 0; c < 2; c++) checkOff(c);
  }

  static uint8_t n = 0;
  if (++n >= 4) {  // once a second: ch1 sp, temp, duty%, ch2 sp, temp, duty%, flags
    n = 0;
    for (uint8_t c = 0; c < 2; c++) {
      Serial.print(setpoint[c]);
      Serial.print(',');
      Serial.print(temp[c]);
      Serial.print(',');
      Serial.print(duty[c] * 100 / 255);
      Serial.print(',');
    }
    Serial.println(estop ? "ESTOP" : (fault ? "FAULT" : "RUN"));
  }
}
