#ifndef LOCAL_LIQUID_CRYSTAL_I2C_H
#define LOCAL_LIQUID_CRYSTAL_I2C_H

#include <Arduino.h>
#include <Print.h>
#include <Wire.h>

class LiquidCrystal_I2C : public Print {
public:
  LiquidCrystal_I2C(uint8_t lcdAddr, uint8_t lcdCols, uint8_t lcdRows);

  void init();
  void begin();
  void clear();
  void home();
  void setCursor(uint8_t col, uint8_t row);
  void noDisplay();
  void display();
  void noBacklight();
  void backlight();

  virtual size_t write(uint8_t value);

private:
  void command(uint8_t value);
  void send(uint8_t value, uint8_t mode);
  void write4bits(uint8_t value);
  void pulseEnable(uint8_t value);
  void expanderWrite(uint8_t value);

  uint8_t _addr;
  uint8_t _cols;
  uint8_t _rows;
  uint8_t _displayControl;
  uint8_t _displayMode;
  uint8_t _backlight;
};

#endif
