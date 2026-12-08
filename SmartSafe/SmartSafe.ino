// SmartSafe - multi-stage escape-room safe
// Application logic only. All hardware access goes through hal.h.

#include "config.h"
#include "hal.h"

enum State : uint8_t {
  ST_LOCKED, ST_STAGE1, ST_STAGE2, ST_STAGE3, ST_OPEN, ST_LOCKOUT, ST_FAULT
};

static const char *STATE_NAMES[] = {
  "LOCKED", "STAGE1", "STAGE2", "STAGE3", "OPEN", "LOCKOUT", "FAULT"
};

static State state = ST_LOCKED;
static unsigned long stateSince = 0;

static char codeBuf[CODE_LENGTH + 1];
static uint8_t codeLen = 0;
static uint8_t fails = 0;

static unsigned long holdStart = 0;      // 0 = not holding
static unsigned long badSince = 0;       // start of invalid distance readings
static uint8_t goodCount = 0;
static uint8_t lastPot = 0;
static int lastDist = -1;

static unsigned long lastSample = 0;
static unsigned long lastLcd = 0;
static unsigned long beepUntil = 0;
static bool muted = false;

static char uartBuf[UART_BUF_LEN];
static uint8_t uartLen = 0;
static bool uartOverflow = false;

// ---------------- helpers ----------------
static void beep(unsigned long ms) {
  beepUntil = millis() + ms;
}

static void clearCode() {
  codeLen = 0;
  codeBuf[0] = '\0';
}

static void setState(State s) {
  state = s;
  stateSince = millis();
  holdStart = 0;
  lastLcd = 0;                           // force a redraw
  if (s == ST_LOCKED || s == ST_STAGE1) clearCode();
  if (s == ST_FAULT) goodCount = 0;
  hal_lock(s != ST_OPEN);
  Serial.print(F("STATE:"));
  Serial.println(STATE_NAMES[s]);
}

static void render() {
  char l0[17], l1[17];
  switch (state) {
    case ST_LOCKED:
      snprintf(l0, sizeof(l0), "SAFE LOCKED");
      snprintf(l1, sizeof(l1), "Press any key");
      break;
    case ST_STAGE1: {
      char stars[CODE_LENGTH + 1];
      for (uint8_t i = 0; i < CODE_LENGTH; i++) stars[i] = (i < codeLen) ? '*' : '_';
      stars[CODE_LENGTH] = '\0';
      snprintf(l0, sizeof(l0), "1/3 Enter code");
      snprintf(l1, sizeof(l1), "%s", stars);
      break;
    }
    case ST_STAGE2:
      snprintf(l0, sizeof(l0), "2/3 Turn dial");
      snprintf(l1, sizeof(l1), "Value: %u", lastPot);
      break;
    case ST_STAGE3:
      snprintf(l0, sizeof(l0), "3/3 Hand dist.");
      snprintf(l1, sizeof(l1), "Dist: %d cm", lastDist);
      break;
    case ST_OPEN:
      snprintf(l0, sizeof(l0), "OPEN!");
      snprintf(l1, sizeof(l1), "Well done");
      break;
    case ST_LOCKOUT:
      snprintf(l0, sizeof(l0), "LOCKED OUT");
      snprintf(l1, sizeof(l1), "Wait %lus",
               (LOCKOUT_MS - (millis() - stateSince)) / 1000 + 1);
      break;
    default:
      snprintf(l0, sizeof(l0), "SENSOR FAULT");
      snprintf(l1, sizeof(l1), "Locked, waiting");
      break;
  }
  hal_lcd_show(l0, l1);
}

// ---------------- UART commands ----------------
static void handleCommand(const char *cmd) {
  if (strcmp(cmd, "STATUS") == 0) {
    Serial.print(F("STATE:"));
    Serial.print(STATE_NAMES[state]);
    Serial.print(F(" FAILS:"));
    Serial.print(fails);
    Serial.print(F(" MUTED:"));
    Serial.println(muted ? 1 : 0);
  } else if (strcmp(cmd, "RESET") == 0) {
    fails = 0;
    setState(ST_LOCKED);
    Serial.println(F("OK"));
  } else if (strcmp(cmd, "MUTE") == 0) {
    muted = !muted;
    Serial.println(F("OK"));
  } else {
    Serial.println(F("ERR:UNKNOWN"));
  }
}

static void handleUart() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (uartOverflow) {
        Serial.println(F("ERR:TOO_LONG"));
      } else if (uartLen > 0) {
        uartBuf[uartLen] = '\0';
        handleCommand(uartBuf);
      }
      uartLen = 0;
      uartOverflow = false;
    } else if (uartLen < UART_BUF_LEN - 1) {
      uartBuf[uartLen++] = c;            // buffer is bounded
    } else {
      uartOverflow = true;               // drop the rest of the line
    }
  }
}

// ---------------- state logic ----------------
static void onKey(char k) {
  if (state == ST_LOCKED) {
    setState(ST_STAGE1);
    return;
  }
  if (state != ST_STAGE1) return;

  if (k == '*') {
    clearCode();
  } else if (k >= '0' && k <= '9' && codeLen < CODE_LENGTH) {
    codeBuf[codeLen++] = k;
    codeBuf[codeLen] = '\0';
  }
  lastLcd = 0;

  if (codeLen == CODE_LENGTH) {
    if (strcmp(codeBuf, SECRET_CODE) == 0) {
      setState(ST_STAGE2);
    } else {
      fails++;
      beep(200);
      Serial.println(F("EVENT:WRONG_CODE"));
      if (fails >= MAX_FAILS) {
        fails = 0;
        beep(1000);
        setState(ST_LOCKOUT);
      } else {
        clearCode();
      }
    }
  }
}

static void sampleSensors(unsigned long now) {
  if (state == ST_STAGE2) {
    lastPot = hal_pot_percent();
    int diff = (int)lastPot - POT_TARGET_PCT;
    bool inRange = (diff >= -POT_TOLERANCE && diff <= POT_TOLERANCE);
    if (!inRange) {
      holdStart = 0;
    } else if (holdStart == 0) {
      holdStart = now;
    } else if (now - holdStart >= POT_HOLD_MS) {
      setState(ST_STAGE3);
    }
  } else if (state == ST_STAGE3 || state == ST_FAULT) {
    lastDist = hal_distance_cm();
    bool valid = (lastDist >= 0);

    if (state == ST_STAGE3) {
      if (!valid) {
        holdStart = 0;
        if (badSince == 0) badSince = now;
        if (now - badSince >= FAULT_BAD_MS) {
          badSince = 0;
          beep(500);
          Serial.println(F("EVENT:SENSOR_FAULT"));
          setState(ST_FAULT);
        }
      } else {
        badSince = 0;
        bool inRange = (lastDist >= DIST_MIN_CM && lastDist <= DIST_MAX_CM);
        if (!inRange) {
          holdStart = 0;
        } else if (holdStart == 0) {
          holdStart = now;
        } else if (now - holdStart >= DIST_HOLD_MS) {
          fails = 0;
          setState(ST_OPEN);
        }
      }
    } else {                              // ST_FAULT: stays locked until sensor recovers
      goodCount = valid ? goodCount + 1 : 0;
      if (goodCount >= FAULT_GOOD_COUNT) {
        Serial.println(F("EVENT:RECOVERED"));
        setState(ST_LOCKED);
      }
    }
  }
}

// ---------------- Arduino entry points ----------------
void setup() {
  Serial.begin(UART_BAUD);
  hal_init();
  clearCode();
  setState(ST_LOCKED);
  Serial.println(F("SmartSafe ready. Commands: STATUS, RESET, MUTE"));
}

void loop() {
  unsigned long now = millis();

  handleUart();

  if (hal_tamper_take()) {                // ISR set a flag, real work happens here
    Serial.println(F("EVENT:TAMPER"));
    beep(500);
  }

  char k = hal_keypad_read();
  if (k != 0) onKey(k);

  if (now - lastSample >= SAMPLE_PERIOD_MS) {
    lastSample = now;
    sampleSensors(now);
  }

  if (state == ST_LOCKOUT && now - stateSince >= LOCKOUT_MS) setState(ST_LOCKED);
  if (state == ST_OPEN && now - stateSince >= OPEN_MS) setState(ST_LOCKED);

  hal_buzzer(!muted && now < beepUntil);

  if (now - lastLcd >= LCD_PERIOD_MS) {
    lastLcd = now;
    render();
  }
}
