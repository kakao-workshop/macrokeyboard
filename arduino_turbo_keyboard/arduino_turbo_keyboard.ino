#include <EEPROM.h>
#include <Wire.h>
#include "LiquidCrystal_I2C.h"

const byte LCD_ADDR = 0x27;
LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);

const byte SLOT_COUNT = 4;
const byte MACRO_PINS[SLOT_COUNT] = {2, 3, 4, 5};
const byte PIN_SETUP = 6;
const byte PIN_LCD_BACKLIGHT_PWM = 9;
const byte LCD_BACKLIGHT_BRIGHTNESS = 100; // 0-255

// Set this to true while checking buttons in Serial Monitor. It disables HID reports.
const bool DEBUG_SERIAL = false;
// Set to true once when uploading if you want EEPROM reset to defaults on boot.
const bool FORCE_DEFAULT_ON_BOOT = false;

const unsigned long DEBOUNCE_MS = 35;
const unsigned long KEY_HOLD_MS = 25;
const unsigned long LONG_INTERVAL_COOLDOWN_MS = 1500;
const uint32_t LONG_INTERVAL_THRESHOLD_MS = 60000UL;
const unsigned long LCD_REFRESH_MS = 150;

const byte EEPROM_MAGIC = 0x54;
const byte EEPROM_VERSION = 1;

const uint32_t INTERVALS[] = {
  100UL, 200UL, 300UL, 500UL, 750UL,
  1000UL, 1500UL, 2000UL, 3000UL, 5000UL,
  10000UL, 15000UL, 30000UL,
  60000UL, 120000UL, 300000UL, 600000UL
};
const byte INTERVAL_COUNT = sizeof(INTERVALS) / sizeof(INTERVALS[0]);

struct KeyOption {
  const char label[3];
  byte hidCode;
  byte modifier;
};

const byte MOD_CTRL = 0x01;
const byte MOD_SHIFT = 0x02;
const byte MOD_ALT = 0x04;
const byte MOD_GUI = 0x08;

const KeyOption KEY_OPTIONS[] = {
  {"A", 4, 0}, {"B", 5, 0}, {"C", 6, 0}, {"D", 7, 0}, {"E", 8, 0},
  {"F", 9, 0}, {"G", 10, 0}, {"H", 11, 0}, {"I", 12, 0}, {"J", 13, 0},
  {"K", 14, 0}, {"L", 15, 0}, {"M", 16, 0}, {"N", 17, 0}, {"O", 18, 0},
  {"P", 19, 0}, {"Q", 20, 0}, {"R", 21, 0}, {"S", 22, 0}, {"T", 23, 0},
  {"U", 24, 0}, {"V", 25, 0}, {"W", 26, 0}, {"X", 27, 0}, {"Y", 28, 0},
  {"Z", 29, 0},
  {"1", 30, 0}, {"2", 31, 0}, {"3", 32, 0}, {"4", 33, 0}, {"5", 34, 0},
  {"6", 35, 0}, {"7", 36, 0}, {"8", 37, 0}, {"9", 38, 0}, {"0", 39, 0},
  {"EN", 40, 0}, {"ES", 41, 0}, {"BS", 42, 0}, {"TB", 43, 0}, {"SP", 44, 0},
  {"UP", 82, 0}, {"DN", 81, 0}, {"LT", 80, 0}, {"RT", 79, 0},
  {"F1", 58, 0}, {"F2", 59, 0}, {"F3", 60, 0}, {"F4", 61, 0},
  {"F5", 62, 0}, {"F6", 63, 0}, {"F7", 64, 0}, {"F8", 65, 0},
  {"F9", 66, 0}, {"10", 67, 0}, {"11", 68, 0}, {"12", 69, 0}
};
const byte KEY_COUNT = sizeof(KEY_OPTIONS) / sizeof(KEY_OPTIONS[0]);

struct MacroConfig {
  byte keyIndex;
  byte intervalIndex;
};

struct MacroState {
  bool enabled;
  unsigned long lastFireMs;
};

struct Button {
  byte pin;
  bool stablePressed;
  bool lastReading;
  unsigned long lastChangeMs;
};

enum ScreenMode {
  SCREEN_RUN,
  SCREEN_SLOT,
  SCREEN_KEY,
  SCREEN_TIME,
  SCREEN_DEFAULT,
  SCREEN_SAVE
};

MacroConfig configs[SLOT_COUNT];
MacroState states[SLOT_COUNT];
Button macroButtons[SLOT_COUNT];
Button setupButton;

ScreenMode screen = SCREEN_RUN;
byte selectedSlot = 0;
unsigned long lastLcdRefreshMs = 0;
bool lcdDirty = true;

bool hidPressed = false;
unsigned long hidReleaseAtMs = 0;
unsigned long nextHidAllowedMs = 0;
uint32_t activeHidIntervalMs = 0;
byte hidReport[8] = {0, 0, 0, 0, 0, 0, 0, 0};

void setup() {
  Serial.begin(9600);
  delay(300);

  if (DEBUG_SERIAL) {
    Serial.println(F("Turbo keyboard debug mode"));
    Serial.println(F("Baud: 9600"));
    Serial.println(F("Pins: K1=D2 K2=D3 K3=D4 K4=D5 SETUP=D6"));
    Serial.println(F("Buttons must connect each pin to GND when pressed."));
  }

  for (byte i = 0; i < SLOT_COUNT; i++) {
    pinMode(MACRO_PINS[i], INPUT_PULLUP);
    macroButtons[i] = makeButton(MACRO_PINS[i]);
    states[i].enabled = false;
    states[i].lastFireMs = 0;
  }

  pinMode(PIN_SETUP, INPUT_PULLUP);
  setupButton = makeButton(PIN_SETUP);
  pinMode(PIN_LCD_BACKLIGHT_PWM, OUTPUT);
  analogWrite(PIN_LCD_BACKLIGHT_PWM, LCD_BACKLIGHT_BRIGHTNESS);

  loadConfig();
  if (FORCE_DEFAULT_ON_BOOT) {
    setDefaultConfig();
    saveConfig();
  }

  lcd.init();
  lcd.backlight();
  lcd.clear();
  drawRunScreen();
  debugState(F("BOOT"));
}

void loop() {
  unsigned long now = millis();

  bool macroPressed[SLOT_COUNT];
  for (byte i = 0; i < SLOT_COUNT; i++) {
    macroPressed[i] = updateButton(macroButtons[i], now);
  }
  bool setupPressed = updateButton(setupButton, now);

  handleButtons(macroPressed, setupPressed);
  serviceHid(now);

  if (screen == SCREEN_RUN) {
    serviceMacros(now);
  }

  if (lcdDirty || now - lastLcdRefreshMs >= LCD_REFRESH_MS) {
    refreshLcd();
    lastLcdRefreshMs = now;
    lcdDirty = false;
  }
}

Button makeButton(byte pin) {
  Button b;
  b.pin = pin;
  b.stablePressed = false;
  b.lastReading = false;
  b.lastChangeMs = 0;
  return b;
}

bool updateButton(Button &button, unsigned long now) {
  bool reading = digitalRead(button.pin) == LOW;

  if (reading != button.lastReading) {
    button.lastReading = reading;
    button.lastChangeMs = now;
  }

  if ((now - button.lastChangeMs) >= DEBOUNCE_MS && reading != button.stablePressed) {
    button.stablePressed = reading;
    return button.stablePressed;
  }

  return false;
}

void handleButtons(bool macroPressed[], bool setupPressed) {
  if (screen == SCREEN_RUN) {
    for (byte i = 0; i < SLOT_COUNT; i++) {
      if (macroPressed[i]) {
        debugButton(i);
        states[i].enabled = !states[i].enabled;
        if (states[i].enabled) {
          fireMacroNow(i, millis());
        }
        lcdDirty = true;
        debugState(F("RUN TOGGLE"));
      }
    }

    if (setupPressed) {
      debugSetupButton();
      screen = SCREEN_SLOT;
      lcdDirty = true;
      debugState(F("ENTER SETUP"));
    }
    return;
  }

  if (setupPressed) {
    debugSetupButton();
    screen = SCREEN_RUN;
    lcdDirty = true;
    debugState(F("CANCEL SETUP"));
    return;
  }

  if (macroPressed[0]) {
    debugButton(0);
    changeCurrentValue(-1);
    lcdDirty = true;
    debugState(F("K1 MINUS"));
  }

  if (macroPressed[1]) {
    debugButton(1);
    changeCurrentValue(1);
    lcdDirty = true;
    debugState(F("K2 PLUS"));
  }

  if (macroPressed[2]) {
    debugButton(2);
    advanceScreen();
    lcdDirty = true;
    debugState(F("K3 NEXT"));
  }

  if (macroPressed[3]) {
    debugButton(3);
    if (screen == SCREEN_DEFAULT) {
      setDefaultConfig();
      debugState(F("DEFAULT CONFIG"));
    }
    saveConfig();
    screen = SCREEN_RUN;
    lcdDirty = true;
    debugState(F("K4 SAVE"));
  }
}

void advanceScreen() {
  if (screen == SCREEN_SLOT) {
    screen = SCREEN_KEY;
  } else if (screen == SCREEN_KEY) {
    screen = SCREEN_TIME;
  } else if (screen == SCREEN_TIME) {
    screen = SCREEN_DEFAULT;
  } else if (screen == SCREEN_DEFAULT) {
    screen = SCREEN_SAVE;
  } else {
    screen = SCREEN_SLOT;
  }
}

void changeCurrentValue(int delta) {
  if (screen == SCREEN_RUN) {
    return;
  }

  if (screen == SCREEN_SLOT || screen == SCREEN_SAVE) {
    selectedSlot = wrapIndex(selectedSlot, SLOT_COUNT, delta);
  } else if (screen == SCREEN_KEY) {
    configs[selectedSlot].keyIndex = wrapIndex(configs[selectedSlot].keyIndex, KEY_COUNT, delta);
  } else if (screen == SCREEN_TIME) {
    configs[selectedSlot].intervalIndex = wrapIndex(configs[selectedSlot].intervalIndex, INTERVAL_COUNT, delta);
  }
}

void fireMacroNow(byte slot, unsigned long now) {
  if (hidPressed || (long)(now - nextHidAllowedMs) < 0) {
    uint32_t interval = INTERVALS[configs[slot].intervalIndex];
    states[slot].lastFireMs = now - interval;
    return;
  }

  sendMacroKeyPress(slot, now);
  states[slot].lastFireMs = now;
}

byte wrapIndex(byte value, byte count, int delta) {
  int next = value + delta;
  if (next < 0) {
    next = count - 1;
  } else if (next >= count) {
    next = 0;
  }
  return (byte)next;
}

void serviceMacros(unsigned long now) {
  if (hidPressed || (long)(now - nextHidAllowedMs) < 0) {
    return;
  }

  byte selectedSlotToFire = SLOT_COUNT;
  uint32_t selectedInterval = 0;

  for (byte i = 0; i < SLOT_COUNT; i++) {
    if (!states[i].enabled) {
      continue;
    }

    uint32_t interval = INTERVALS[configs[i].intervalIndex];
    if (now - states[i].lastFireMs >= interval) {
      if (selectedSlotToFire == SLOT_COUNT || interval > selectedInterval) {
        selectedSlotToFire = i;
        selectedInterval = interval;
      }
    }
  }

  if (selectedSlotToFire != SLOT_COUNT) {
    sendMacroKeyPress(selectedSlotToFire, now);
    states[selectedSlotToFire].lastFireMs = now;
  }
}

void sendMacroKeyPress(byte slot, unsigned long now) {
  uint32_t interval = INTERVALS[configs[slot].intervalIndex];
  sendKeyPress(configs[slot].keyIndex, interval, now);
}

void sendKeyPress(byte keyIndex, uint32_t interval, unsigned long now) {
  if (DEBUG_SERIAL) {
    Serial.print(F("HID suppressed key="));
    Serial.print(KEY_OPTIONS[keyIndex].label);
    Serial.print(F(" interval="));
    Serial.print(interval);
    Serial.print(F(" ms="));
    Serial.println(now);
    return;
  }

  clearReport();
  hidReport[0] = KEY_OPTIONS[keyIndex].modifier;
  hidReport[2] = KEY_OPTIONS[keyIndex].hidCode;
  Serial.write(hidReport, 8);
  hidPressed = true;
  activeHidIntervalMs = interval;
  hidReleaseAtMs = now + KEY_HOLD_MS;
}

void serviceHid(unsigned long now) {
  if (DEBUG_SERIAL) {
    return;
  }

  if (hidPressed && (long)(now - hidReleaseAtMs) >= 0) {
    clearReport();
    Serial.write(hidReport, 8);
    hidPressed = false;
    if (activeHidIntervalMs >= LONG_INTERVAL_THRESHOLD_MS) {
      nextHidAllowedMs = now + LONG_INTERVAL_COOLDOWN_MS;
    } else {
      nextHidAllowedMs = now;
    }
    activeHidIntervalMs = 0;
  }
}

void clearReport() {
  for (byte i = 0; i < 8; i++) {
    hidReport[i] = 0;
  }
}

void stopAllMacros() {
  for (byte i = 0; i < SLOT_COUNT; i++) {
    states[i].enabled = false;
  }
  if (hidPressed) {
    clearReport();
    if (!DEBUG_SERIAL) {
      Serial.write(hidReport, 8);
    }
    hidPressed = false;
    activeHidIntervalMs = 0;
  }
}

void debugButton(byte index) {
  if (!DEBUG_SERIAL) {
    return;
  }

  Serial.print(F("BUTTON K"));
  Serial.print(index + 1);
  Serial.print(F(" pressed at "));
  Serial.println(millis());
}

void debugSetupButton() {
  if (!DEBUG_SERIAL) {
    return;
  }

  Serial.print(F("BUTTON SETUP pressed at "));
  Serial.println(millis());
}

void debugState(const __FlashStringHelper *event) {
  if (!DEBUG_SERIAL) {
    return;
  }

  Serial.print(event);
  Serial.print(F(" | screen="));
  Serial.print(screenName());
  Serial.print(F(" selected=K"));
  Serial.print(selectedSlot + 1);
  Serial.print(F(" key="));
  Serial.print(KEY_OPTIONS[configs[selectedSlot].keyIndex].label);
  Serial.print(F(" interval="));
  Serial.print(INTERVALS[configs[selectedSlot].intervalIndex]);
  Serial.print(F("ms enabled="));
  for (byte i = 0; i < SLOT_COUNT; i++) {
    Serial.print(states[i].enabled ? '1' : '0');
  }
  Serial.println();
}

const char *screenName() {
  if (screen == SCREEN_RUN) {
    return "RUN";
  }
  if (screen == SCREEN_SLOT) {
    return "SLOT";
  }
  if (screen == SCREEN_KEY) {
    return "KEY";
  }
  if (screen == SCREEN_TIME) {
    return "TIME";
  }
  if (screen == SCREEN_DEFAULT) {
    return "DEFAULT";
  }
  return "SAVE";
}

void refreshLcd() {
  if (screen == SCREEN_RUN) {
    drawRunScreen();
  } else {
    drawMenuScreen();
  }
}

void drawRunScreen() {
  char line1[17];
  char line2[17];
  fillSpaces(line1);
  fillSpaces(line2);

  for (byte slot = 0; slot < SLOT_COUNT; slot++) {
    byte base = slot * 4;
    line1[base] = states[slot].enabled ? '*' : ' ';
    line1[base + 1] = KEY_OPTIONS[configs[slot].keyIndex].label[0];
    line1[base + 2] = KEY_OPTIONS[configs[slot].keyIndex].label[1] == '\0'
      ? ' '
      : KEY_OPTIONS[configs[slot].keyIndex].label[1];
    line1[base + 3] = ' ';

    char timeText[5];
    formatInterval(INTERVALS[configs[slot].intervalIndex], timeText);
    for (byte i = 0; i < 4; i++) {
      line2[base + i] = timeText[i];
    }
  }

  lcd.setCursor(0, 0);
  lcd.print(line1);
  lcd.setCursor(0, 1);
  lcd.print(line2);
}

void drawMenuScreen() {
  char top[17];
  char bottom[17];
  fillSpaces(top);
  fillSpaces(bottom);

  if (screen == SCREEN_SLOT) {
    copyText(top, "SLOT SELECT");
    bottom[0] = 'K';
    bottom[1] = char('1' + selectedSlot);
    bottom[2] = ' ';
    copyTextAt(bottom, 4, KEY_OPTIONS[configs[selectedSlot].keyIndex].label);
    char timeText[5];
    formatInterval(INTERVALS[configs[selectedSlot].intervalIndex], timeText);
    copyTextAt(bottom, 8, timeText);
  } else if (screen == SCREEN_KEY) {
    copyText(top, "KEY");
    top[4] = 'K';
    top[5] = char('1' + selectedSlot);
    copyTextAt(bottom, 0, KEY_OPTIONS[configs[selectedSlot].keyIndex].label);
    copyTextAt(bottom, 4, "K1-/K2+");
  } else if (screen == SCREEN_TIME) {
    copyText(top, "TIME");
    top[5] = 'K';
    top[6] = char('1' + selectedSlot);
    char timeText[5];
    formatInterval(INTERVALS[configs[selectedSlot].intervalIndex], timeText);
    copyTextAt(bottom, 0, timeText);
    copyTextAt(bottom, 5, "K1-/K2+");
  } else if (screen == SCREEN_DEFAULT) {
    copyText(top, "DEFAULT?");
    copyText(bottom, "K4=YES K3=NO");
  } else {
    copyText(top, "SAVE?");
    copyText(bottom, "K4=YES K3=NO");
  }

  lcd.setCursor(0, 0);
  lcd.print(top);
  lcd.setCursor(0, 1);
  lcd.print(bottom);
}

void fillSpaces(char line[17]) {
  for (byte i = 0; i < 16; i++) {
    line[i] = ' ';
  }
  line[16] = '\0';
}

void copyText(char *target, const char *text) {
  copyTextAt(target, 0, text);
}

void copyTextAt(char *target, byte offset, const char *text) {
  for (byte i = 0; text[i] != '\0' && offset + i < 16; i++) {
    target[offset + i] = text[i];
  }
}

void formatInterval(uint32_t ms, char out[5]) {
  out[0] = ' ';
  out[1] = ' ';
  out[2] = ' ';
  out[3] = ' ';
  out[4] = '\0';

  if (ms < 1000UL) {
    writeLeftAlignedNumber(out, ms, 0);
    out[3] = 'm';
    return;
  }

  if (ms < 10000UL && ms % 1000UL != 0) {
    byte whole = ms / 1000UL;
    byte tenth = (ms % 1000UL) / 100UL;
    out[0] = char('0' + whole);
    out[1] = '.';
    out[2] = char('0' + tenth);
    out[3] = 's';
    return;
  }

  if (ms < 60000UL) {
    uint16_t seconds = ms / 1000UL;
    byte used = writeLeftAlignedNumber(out, seconds, 0);
    if (used < 4) {
      out[used] = 's';
    }
    return;
  }

  uint16_t minutes = ms / 60000UL;
  byte used = writeLeftAlignedNumber(out, minutes, 0);
  if (used <= 2) {
    out[used] = 'm';
    out[used + 1] = 'n';
  }
}

byte writeLeftAlignedNumber(char out[5], uint16_t number, byte start) {
  char digits[6];
  byte count = 0;

  do {
    digits[count++] = char('0' + (number % 10));
    number /= 10;
  } while (number > 0 && count < sizeof(digits));

  for (byte i = 0; i < count && start + i < 4; i++) {
    out[start + i] = digits[count - i - 1];
  }

  return count;
}

void loadConfig() {
  if (EEPROM.read(0) != EEPROM_MAGIC || EEPROM.read(1) != EEPROM_VERSION) {
    setDefaultConfig();
    saveConfig();
    return;
  }

  byte addr = 2;
  for (byte i = 0; i < SLOT_COUNT; i++) {
    configs[i].keyIndex = EEPROM.read(addr++);
    configs[i].intervalIndex = EEPROM.read(addr++);

    if (configs[i].keyIndex >= KEY_COUNT || configs[i].intervalIndex >= INTERVAL_COUNT) {
      setDefaultConfig();
      saveConfig();
      return;
    }
  }
}

void saveConfig() {
  EEPROM.update(0, EEPROM_MAGIC);
  EEPROM.update(1, EEPROM_VERSION);

  byte addr = 2;
  for (byte i = 0; i < SLOT_COUNT; i++) {
    EEPROM.update(addr++, configs[i].keyIndex);
    EEPROM.update(addr++, configs[i].intervalIndex);
  }
}

void setDefaultConfig() {
  configs[0].keyIndex = findKeyIndex("1");
  configs[0].intervalIndex = findIntervalIndex(1500UL);

  configs[1].keyIndex = findKeyIndex("2");
  configs[1].intervalIndex = findIntervalIndex(30000UL);

  configs[2].keyIndex = findKeyIndex("3");
  configs[2].intervalIndex = findIntervalIndex(600000UL);

  configs[3].keyIndex = findKeyIndex("4");
  configs[3].intervalIndex = findIntervalIndex(600000UL);
}

byte findKeyIndex(const char *label) {
  for (byte i = 0; i < KEY_COUNT; i++) {
    if (KEY_OPTIONS[i].label[0] == label[0] && KEY_OPTIONS[i].label[1] == label[1]) {
      return i;
    }
  }
  return 0;
}

byte findIntervalIndex(uint32_t interval) {
  for (byte i = 0; i < INTERVAL_COUNT; i++) {
    if (INTERVALS[i] == interval) {
      return i;
    }
  }
  return 0;
}
