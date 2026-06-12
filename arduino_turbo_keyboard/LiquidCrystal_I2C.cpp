#include "LiquidCrystal_I2C.h"

#define LCD_CLEARDISPLAY 0x01
#define LCD_RETURNHOME 0x02
#define LCD_ENTRYMODESET 0x04
#define LCD_DISPLAYCONTROL 0x08
#define LCD_FUNCTIONSET 0x20
#define LCD_SETDDRAMADDR 0x80

#define LCD_ENTRYLEFT 0x02
#define LCD_ENTRYSHIFTDECREMENT 0x00

#define LCD_DISPLAYON 0x04
#define LCD_DISPLAYOFF 0x00
#define LCD_CURSOROFF 0x00
#define LCD_BLINKOFF 0x00

#define LCD_4BITMODE 0x00
#define LCD_2LINE 0x08
#define LCD_5x8DOTS 0x00

#define LCD_BACKLIGHT 0x08
#define LCD_NOBACKLIGHT 0x00

#define ENABLE 0x04
#define REGISTER_SELECT 0x01

LiquidCrystal_I2C::LiquidCrystal_I2C(uint8_t lcdAddr, uint8_t lcdCols, uint8_t lcdRows) {
  _addr = lcdAddr;
  _cols = lcdCols;
  _rows = lcdRows;
  _displayControl = 0;
  _displayMode = 0;
  _backlight = LCD_BACKLIGHT;
}

void LiquidCrystal_I2C::init() {
  begin();
}

void LiquidCrystal_I2C::begin() {
  Wire.begin();
  delay(50);

  expanderWrite(_backlight);
  delay(100);

  write4bits(0x03 << 4);
  delayMicroseconds(4500);
  write4bits(0x03 << 4);
  delayMicroseconds(4500);
  write4bits(0x03 << 4);
  delayMicroseconds(150);
  write4bits(0x02 << 4);

  command(LCD_FUNCTIONSET | LCD_4BITMODE | LCD_2LINE | LCD_5x8DOTS);

  _displayControl = LCD_DISPLAYON | LCD_CURSOROFF | LCD_BLINKOFF;
  display();

  clear();

  _displayMode = LCD_ENTRYLEFT | LCD_ENTRYSHIFTDECREMENT;
  command(LCD_ENTRYMODESET | _displayMode);
}

void LiquidCrystal_I2C::clear() {
  command(LCD_CLEARDISPLAY);
  delayMicroseconds(2000);
}

void LiquidCrystal_I2C::home() {
  command(LCD_RETURNHOME);
  delayMicroseconds(2000);
}

void LiquidCrystal_I2C::setCursor(uint8_t col, uint8_t row) {
  static const uint8_t rowOffsets[] = {0x00, 0x40, 0x14, 0x54};
  if (row >= _rows) {
    row = _rows - 1;
  }
  command(LCD_SETDDRAMADDR | (col + rowOffsets[row]));
}

void LiquidCrystal_I2C::noDisplay() {
  _displayControl &= ~LCD_DISPLAYON;
  command(LCD_DISPLAYCONTROL | _displayControl);
}

void LiquidCrystal_I2C::display() {
  _displayControl |= LCD_DISPLAYON;
  command(LCD_DISPLAYCONTROL | _displayControl);
}

void LiquidCrystal_I2C::noBacklight() {
  _backlight = LCD_NOBACKLIGHT;
  expanderWrite(0);
}

void LiquidCrystal_I2C::backlight() {
  _backlight = LCD_BACKLIGHT;
  expanderWrite(0);
}

size_t LiquidCrystal_I2C::write(uint8_t value) {
  send(value, REGISTER_SELECT);
  return 1;
}

void LiquidCrystal_I2C::command(uint8_t value) {
  send(value, 0);
}

void LiquidCrystal_I2C::send(uint8_t value, uint8_t mode) {
  uint8_t high = value & 0xF0;
  uint8_t low = (value << 4) & 0xF0;
  write4bits(high | mode);
  write4bits(low | mode);
}

void LiquidCrystal_I2C::write4bits(uint8_t value) {
  expanderWrite(value);
  pulseEnable(value);
}

void LiquidCrystal_I2C::pulseEnable(uint8_t value) {
  expanderWrite(value | ENABLE);
  delayMicroseconds(1);
  expanderWrite(value & ~ENABLE);
  delayMicroseconds(50);
}

void LiquidCrystal_I2C::expanderWrite(uint8_t value) {
  Wire.beginTransmission(_addr);
  Wire.write(value | _backlight);
  Wire.endTransmission();
}
