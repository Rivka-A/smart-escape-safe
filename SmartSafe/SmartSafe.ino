// SmartSafe - three-stage safe
//   Stage 1: keypad code            (something you know)
//   Stage 2: PC challenge/response  (something you have)
//   Stage 3: memory game with a hidden rule (something you know how to do)
//            In round k (1..4) the item number k of the shown sequence is
//            skipped. Repeating the full sequence fails silently.
// Application logic only. All hardware access goes through hal.h.

#include "config.h"
#include "hal.h"

enum State : uint8_t {
  ST_LOCKED, ST_CODE, ST_AUTH, ST_SHOW, ST_INPUT, ST_OPEN, ST_LOCKOUT, ST_FAULT
};

static const char *STATE_NAMES[] = {
  "LOCKED", "CODE", "AUTH", "SHOW", "INPUT", "OPEN", "LOCKOUT", "FAULT"
};

static State state = ST_LOCKED;
static unsigned long stateSince = 0;
static uint8_t fails = 0;

// stage 1
static char codeBuf[CODE_LENGTH + 1];
static uint8_t codeLen = 0;

// stage 2
static uint16_t challenge = 0;
static unsigned long authDeadline = 0;

// stage 3
static uint8_t gameRound = 0;                    // 0..GAME_ROUNDS-1
static uint8_t seq[SEQ_LEN];                     // what the safe shows
static uint8_t expectedSeq[SEQ_LEN - 1];         // what the owner must press
static uint8_t showIdx = 0;
static bool showOn = false;
static unsigned long phaseStart = 0;
static uint8_t inputIdx = 0;
static unsigned long lastKeyTime = 0;
static int8_t fbLed = -1;                        // LED lit as key feedback
static unsigned long fbOffAt = 0;
static unsigned long noticeUntil = 0;

// misc
static bool seeded = false;
static bool lidOpen = false;
static bool muted = false;
static unsigned long lastSample = 0;
static unsigned long lastLcd = 0;
static unsigned long beepUntil = 0;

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

static void issueChallenge() {
  challenge = (uint16_t)random(1000, 10000);
  authDeadline = millis() + AUTH_TIMEOUT_MS;
  Serial.print(F("CHALLENGE:"));
  Serial.println(challenge);
}

static uint16_t expectedResponse() {
  return (uint16_t)(((uint32_t)challenge * 31UL + SHARED_KEY) % 10000UL);
}

// Build a new random sequence and the sequence the owner must enter.
static void startRound() {
  for (uint8_t i = 0; i < SEQ_LEN; i++) seq[i] = (uint8_t)random(4);
  uint8_t j = 0;
  for (uint8_t i = 0; i < SEQ_LEN; i++) {
    if (i != gameRound) expectedSeq[j++] = seq[i];   // hidden rule: skip item #round
  }
}

static void setState(State s);

static void startGame() {
  gameRound = 0;
  startRound();
  setState(ST_SHOW);
}

static void setState(State s) {
  state = s;
  stateSince = millis();
  lastLcd = 0;                           // force a redraw
  fbLed = -1;
  hal_leds_all(s == ST_OPEN);
  hal_lock(s != ST_OPEN);
  Serial.print(F("STATE:"));
  Serial.println(STATE_NAMES[s]);
  switch (s) {
    case ST_LOCKED:
    case ST_CODE:
      clearCode();
      break;
    case ST_AUTH:
      issueChallenge();
      break;
    case ST_SHOW:
      showIdx = 0;
      showOn = false;
      phaseStart = millis();
      break;
    case ST_INPUT:
      inputIdx = 0;
      lastKeyTime = millis();
      break;
    case ST_FAULT:
      beep(500);
      break;
    default:
      break;
  }
}

// Count a failed attempt. Returns true if it caused a lockout.
static bool failAttempt(const __FlashStringHelper *event) {
  Serial.println(event);
  fails++;
  beep(200);
  if (fails >= MAX_FAILS) {
    fails = 0;
    gameRound = 0;
    beep(1000);
    setState(ST_LOCKOUT);
    return true;
  }
  return false;
}

// A wrong game move looks like an ordinary retry: no hint what was wrong.
static void gameWrong(const __FlashStringHelper *event) {
  if (!failAttempt(event)) {
    gameRound = 0;
    noticeUntil = millis() + NOTICE_MS;
    startRound();
    setState(ST_SHOW);
  }
}

static void render() {
  char l0[17], l1[17];
  switch (state) {
    case ST_LOCKED:
      snprintf(l0, sizeof(l0), "SAFE LOCKED");
      snprintf(l1, sizeof(l1), "Press any key");
      break;
    case ST_CODE: {
      char stars[CODE_LENGTH + 1];
      for (uint8_t i = 0; i < CODE_LENGTH; i++) stars[i] = (i < codeLen) ? '*' : '_';
      stars[CODE_LENGTH] = '\0';
      snprintf(l0, sizeof(l0), "1/3 Enter code");
      snprintf(l1, sizeof(l1), "%s", stars);
      break;
    }
    case ST_AUTH:
      snprintf(l0, sizeof(l0), "2/3 Verify PC");
      snprintf(l1, sizeof(l1), "Waiting for PC");
      break;
    case ST_SHOW:
      if (millis() < noticeUntil) {
        snprintf(l0, sizeof(l0), "Almost! Retry");
        snprintf(l1, sizeof(l1), "Round 1/%u", GAME_ROUNDS);
      } else {
        snprintf(l0, sizeof(l0), "3/3 Memory game");
        snprintf(l1, sizeof(l1), "Round %u/%u Watch", gameRound + 1, GAME_ROUNDS);
      }
      break;
    case ST_INPUT:
      snprintf(l0, sizeof(l0), "3/3 Memory game");
      snprintf(l1, sizeof(l1), "Round %u/%u Go!", gameRound + 1, GAME_ROUNDS);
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
      snprintf(l0, sizeof(l0), "PC NO RESPONSE");
      snprintf(l1, sizeof(l1), "Locked, waiting");
      break;
  }
  hal_lcd_show(l0, l1);
}

// ---------------- UART commands ----------------
static void handleResponse(const char *digits) {
  if (state != ST_AUTH) {
    Serial.println(F("ERR:STATE"));
    return;
  }
  size_t n = strlen(digits);
  bool ok = (n >= 1 && n <= 4);
  for (size_t i = 0; ok && i < n; i++) {
    if (digits[i] < '0' || digits[i] > '9') ok = false;
  }
  if (!ok) {
    Serial.println(F("ERR:FORMAT"));
    return;
  }
  if ((uint16_t)atoi(digits) == expectedResponse()) {
    Serial.println(F("OK"));
    startGame();
  } else if (!failAttempt(F("EVENT:AUTH_FAILED"))) {
    issueChallenge();                    // new challenge: old answers are useless
  }
}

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
    gameRound = 0;
    setState(ST_LOCKED);
    Serial.println(F("OK"));
  } else if (strcmp(cmd, "MUTE") == 0) {
    muted = !muted;
    Serial.println(F("OK"));
  } else if (strcmp(cmd, "LIGHT") == 0) {
    Serial.print(F("LIGHT:"));
    Serial.println(hal_light_raw());
  } else if (strncmp(cmd, "RESP:", 5) == 0) {
    handleResponse(cmd + 5);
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
  unsigned long now = millis();

  if (state == ST_LOCKED) {
    if (!seeded) {                       // human timing = unpredictable seed
      randomSeed(micros());
      seeded = true;
    }
    setState(ST_CODE);
    return;
  }

  if (state == ST_CODE) {
    if (k == '*') {
      clearCode();
    } else if (k >= '0' && k <= '9' && codeLen < CODE_LENGTH) {
      codeBuf[codeLen++] = k;
      codeBuf[codeLen] = '\0';
    }
    lastLcd = 0;
    if (codeLen == CODE_LENGTH) {
      if (strcmp(codeBuf, SECRET_CODE) == 0) {
        setState(ST_AUTH);
      } else if (!failAttempt(F("EVENT:WRONG_CODE"))) {
        clearCode();
      }
    }
    return;
  }

  if (state == ST_INPUT) {
    if (k < '1' || k > '4') return;      // only the four game keys count
    uint8_t idx = (uint8_t)(k - '1');
    lastKeyTime = now;
    fbLed = (int8_t)idx;                 // flash the LED as feedback
    fbOffAt = now + LED_FEEDBACK_MS;
    hal_led(idx, true);

    if (idx != expectedSeq[inputIdx]) {
      gameWrong(F("EVENT:GAME_WRONG"));
      return;
    }
    inputIdx++;
    if (inputIdx >= SEQ_LEN - 1) {       // round complete
      gameRound++;
      if (gameRound >= GAME_ROUNDS) {
        fails = 0;
        setState(ST_OPEN);
      } else {
        startRound();
        setState(ST_SHOW);
      }
    }
  }
}

static void updateShow(unsigned long now) {
  if (showOn) {
    if (now - phaseStart >= SHOW_ON_MS) {
      hal_led(seq[showIdx], false);
      showOn = false;
      phaseStart = now;
      showIdx++;
      if (showIdx >= SEQ_LEN) setState(ST_INPUT);
    }
  } else if (now - phaseStart >= SHOW_GAP_MS) {
    hal_led(seq[showIdx], true);
    beep(60);
    showOn = true;
    phaseStart = now;
  }
}

static void sampleSensors() {
  int light = hal_light_raw();
  if (state == ST_OPEN) return;
  if (!lidOpen && light > LID_OPEN_THRESHOLD) {
    lidOpen = true;
    Serial.println(F("EVENT:LID_OPEN"));
    beep(500);
  } else if (lidOpen && light < LID_OPEN_THRESHOLD - LID_HYSTERESIS) {
    lidOpen = false;
  }
}

// ---------------- Arduino entry points ----------------
void setup() {
  Serial.begin(UART_BAUD);
  hal_init();
  clearCode();
  setState(ST_LOCKED);
  Serial.println(F("SmartSafe ready. Commands: STATUS, RESET, MUTE, LIGHT, RESP:<n>"));
}

void loop() {
  unsigned long now = millis();

  handleUart();

  if (hal_tamper_take()) {               // ISR set a flag, real work happens here
    Serial.println(F("EVENT:TAMPER"));
    beep(500);
  }

  char k = hal_keypad_read();
  if (k != 0) {
    State before = state;
    unsigned long t0 = micros();
    onKey(k);
    if (state != before) {               // key press -> new state, for the response-time test
      Serial.print(F("LAT_US:"));
      Serial.println(micros() - t0);
    }
  }

  if (now - lastSample >= SAMPLE_PERIOD_MS) {
    lastSample = now;
    sampleSensors();
  }

  switch (state) {
    case ST_SHOW:
      updateShow(now);
      break;
    case ST_INPUT:
      if (now - lastKeyTime >= INPUT_TIMEOUT_MS) gameWrong(F("EVENT:GAME_TIMEOUT"));
      break;
    case ST_AUTH:
      if ((long)(now - authDeadline) >= 0) {
        Serial.println(F("EVENT:AUTH_TIMEOUT"));
        setState(ST_FAULT);
      }
      break;
    case ST_FAULT:
      hal_leds_all((now / 250) % 2 == 0);  // blink
      if (now - stateSince >= FAULT_MS) setState(ST_LOCKED);
      break;
    case ST_LOCKOUT:
      if (now - stateSince >= LOCKOUT_MS) setState(ST_LOCKED);
      break;
    case ST_OPEN:
      if (now - stateSince >= OPEN_MS) setState(ST_LOCKED);
      break;
    default:
      break;
  }

  if (fbLed >= 0 && (long)(now - fbOffAt) >= 0) {
    hal_led((uint8_t)fbLed, false);
    fbLed = -1;
  }

  hal_buzzer(!muted && now < beepUntil);

  if (now - lastLcd >= LCD_PERIOD_MS) {
    lastLcd = now;
    render();
  }
}
