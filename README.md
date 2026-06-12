# Arduino Turbo Macro Keyboard

Arduino Uno R2/R3로 만드는 4슬롯 반복 입력 매크로 키보드입니다. 각 슬롯은 독립적인 키와 반복 주기를 가지며, 1602 I2C LCD에 현재 키, ON/OFF 상태, 반복 시간이 표시됩니다.

이 프로젝트는 Arduino Uno의 ATmega16U2에 HID 키보드 펌웨어를 올려 PC가 장치를 USB 키보드로 인식하게 하는 구성을 전제로 합니다.

## Features

- 4개 매크로 슬롯
- 슬롯별 키값 및 반복 주기 설정
- ON으로 켜는 순간 즉시 1회 입력 후 반복 동작
- EEPROM 저장 및 전원 재부팅 후 설정 복원
- 1602 I2C LCD 상태 표시
- D9 PWM 기반 LCD backlight brightness control
- 매크로 스위치 4개 + SETUP 버튼 1개로 메뉴 조작
- 설정 메뉴 진입 중에는 ON/OFF 상태와 타이밍 유지, HID 입력만 일시정지
- 여러 슬롯 입력 시점이 겹칠 경우 긴 반복 주기의 슬롯 우선 입력
- 1분 이상 반복 주기의 키 입력 후 1.5초 글로벌 쿨다운
- 로컬 `LiquidCrystal_I2C` 드라이버 포함

## Hardware

- Arduino Uno R2/R3
- 1602 I2C LCD
- 버튼 5개
  - K1, K2, K3, K4
  - SETUP
- 점퍼 와이어

버튼은 모두 Arduino의 `INPUT_PULLUP`을 사용합니다. 각 버튼은 입력 핀과 GND 사이에 연결합니다.

## Pin Map

| Arduino Pin | Connection | Description |
|---|---|---|
| D2 | K1 button | Slot 1 toggle / menu control |
| D3 | K2 button | Slot 2 toggle / menu control |
| D4 | K3 button | Slot 3 toggle / menu control |
| D5 | K4 button | Slot 4 toggle / menu control |
| D6 | SETUP button | Enter/cancel setup menu |
| D9 | LCD LED+/A | PWM backlight brightness |
| A4 | LCD SDA | I2C data |
| A5 | LCD SCL | I2C clock |
| 5V | LCD VCC | LCD power |
| GND | LCD GND, buttons | Common ground |

See [`wiring_diagram.svg`](wiring_diagram.svg) for the wiring diagram.

## Backlight PWM

The sketch uses Arduino Uno PWM pin `D9` to control LCD backlight brightness.

```cpp
const byte PIN_LCD_BACKLIGHT_PWM = 9;
const byte LCD_BACKLIGHT_BRIGHTNESS = 160; // 0-255
```

Use this only for the LCD backlight LED `+` / `A` pin. Keep the LCD logic `VCC` connected to `5V`.

Most PCF8574 LCD backpacks have an `LED` jumper for backlight power. To dim the backlight, remove the jumper and connect the LED `+` side to `D9`. The other side remains controlled by the backpack circuit. Some modules expose this as `A` / `LED+`; others may require checking the board trace.

## LCD Display

The 1602 LCD is split into four 4-character areas.

```text
0-3  4-7  8-11 12-15
K1   K2   K3   K4
T1   T2   T3   T4
```

Top row format:

```text
[state][key1][key2][space]
```

- ON: `*`
- OFF: blank
- Key labels use short names such as `1`, `SP`, `EN`, `UP`

Bottom row examples:

```text
100m  1.5s  30s  10mn
```

Units:

- `m`: milliseconds
- `s`: seconds
- `mn`: minutes

## Controls

Run mode:

| Button | Action |
|---|---|
| K1-K4 | Toggle each macro slot ON/OFF |
| SETUP | Enter setup menu |

Setup mode:

| Button | Action |
|---|---|
| K1 | Decrease current value |
| K2 | Increase current value |
| K3 | Next setup screen |
| K4 | Save to EEPROM and return to run mode |
| SETUP | Cancel without saving and return to run mode |

Setup screens:

```text
SLOT -> KEY -> TIME -> DEFAULT? -> SAVE?
```

On the `DEFAULT?` screen, pressing K4 restores the default configuration and saves it to EEPROM.

## Default Configuration

| Slot | Key | Interval |
|---|---|---|
| K1 | `1` | 1.5 seconds |
| K2 | `2` | 30 seconds |
| K3 | `3` | 10 minutes |
| K4 | `4` | 10 minutes |

## Interval Presets

```text
100ms, 200ms, 300ms, 500ms, 750ms,
1s, 1.5s, 2s, 3s, 5s,
10s, 15s, 30s,
1min, 2min, 5min, 10min
```

## Upload Notes

1. Keep the ATmega16U2 in USB-Serial firmware mode while uploading the sketch.
2. Open `arduino_turbo_keyboard/arduino_turbo_keyboard.ino` in Arduino IDE.
3. Select Arduino Uno and upload.
4. After upload, flash HID keyboard firmware to the ATmega16U2.
5. Reconnect the board. The PC should recognize it as a USB keyboard.

If you need to upload the sketch again, restore the ATmega16U2 USB-Serial firmware first.

## Configuration Flags

In `arduino_turbo_keyboard.ino`:

```cpp
const bool DEBUG_SERIAL = false;
const bool FORCE_DEFAULT_ON_BOOT = false;
```

- Set `DEBUG_SERIAL` to `true` to print button/menu logs to Serial Monitor. HID reports are disabled while this is true.
- Set `FORCE_DEFAULT_ON_BOOT` to `true` for one upload if you want to reset EEPROM to defaults on boot. Set it back to `false` afterward.

## Files

| File | Description |
|---|---|
| `arduino_turbo_keyboard/arduino_turbo_keyboard.ino` | Main Arduino sketch |
| `arduino_turbo_keyboard/LiquidCrystal_I2C.h` | Local LCD driver header |
| `arduino_turbo_keyboard/LiquidCrystal_I2C.cpp` | Local LCD driver implementation |
| `manual.html` | Korean user manual |
| `wiring_diagram.svg` | Wiring diagram |

## Safety

This device sends real keyboard input to the connected PC. Test with a safe text editor first, and avoid enabling macros while a shell, editor, game, or production tool has focus.
