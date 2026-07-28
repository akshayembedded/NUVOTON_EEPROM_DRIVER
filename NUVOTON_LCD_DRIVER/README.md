# Nuvoton HD44780 LCD Driver

Generic, bit-banged driver for HD44780-compatible character LCDs (16x2,
16x1, 20x4, etc.) on Nuvoton 8051-family MCUs. Originally written for the
MS51PC0AE driving a WC1602A 16x2 module; the pin map, geometry and MCU
header have since been pulled out into a per-board config file so the same
`LCD.H` / `LCD.C` can be reused on other boards and other MS5x/8051-family
Nuvoton parts without modification.

## Files

| File                | Edit when porting? | Purpose                                             |
|---------------------|:-------------------:|------------------------------------------------------|
| `lcd_userconfig.h`  | **Yes**              | MCU header, clock, LCD geometry, pin map, backlight  |
| `LCD.H`             | No                    | Public API + HD44780 command macros                  |
| `LCD.C`             | No                    | Driver implementation                                 |

All board-specific knowledge lives in `lcd_userconfig.h`. `LCD.H`/`LCD.C`
only ever reference the symbols that file defines (`LCD_RS`, `LCD_E`,
`LCD_D0`..`LCD_D7`, `LCD_COLS`, `LCD_ROWS`, `LCD_MCU_CLOCK_HZ`, etc.), so
porting to a new board is a config-file edit, not a driver edit.

## Hardware requirements

- Nuvoton 8051-family MCU (MS51, MS52, MS53, ...) with a Keil C51-compatible
  toolchain (needs `sbit`/`bit` types and `<intrins.h>`).
- RS, E, and D0-D7 each wired to any bit-addressable GPIO pin (any bit of
  P0-P3). They do not need to be contiguous or on the same port.
- **R/W tied to GND.** This driver is write-only and never reads the busy
  flag - all timing is delay-based. If your board wires R/W to an MCU pin
  instead, you'll need to add it to `lcd_userconfig.h` and drive it low in
  `Lcd_Init()`/`Lcd_Write()` in `LCD.C`.
- Only **8-bit mode** is implemented (all of D0-D7 wired). 4-bit mode
  (D4-D7 only) is not currently supported.
- Optional MCU-controlled backlight pin (any polarity).

## Porting to a new board

Edit `lcd_userconfig.h` only:

1. `#include` the correct Nuvoton device header for your part.
2. Set `LCD_MCU_CLOCK_HZ` to match your project's actual clock - the
   delay loop timing scales directly off this.
3. Set `LCD_COLS` / `LCD_ROWS` to your module's size (rows: 1, 2, or 4).
4. Update the `sbit LCD_RS`, `LCD_E`, `LCD_D0`..`LCD_D7` lines to match
   your schematic.
5. Keep or remove `LCD_HAS_BACKLIGHT` / `LCD_BKL` / `LCD_BACKLIGHT_ACTIVE_HIGH`
   depending on whether your board has an MCU-driven backlight pin.

Nothing in `LCD.H` or `LCD.C` needs to change for a new board.

## API

```c
void Lcd_Init(void);
void Lcd_Command(unsigned char cmd);
void Lcd_Data(unsigned char dat);
void Lcd_Clear(void);
void Lcd_Home(void);
void Lcd_Gotoxy(unsigned char col, unsigned char row);
void Lcd_PutChar(char c);
void Lcd_Puts(char *str);
void Lcd_CustomChar(unsigned char slot, unsigned char *c);
void Lcd_Backlight(bit on);          /* only if LCD_HAS_BACKLIGHT is defined */

void Lcd_DelayUs(unsigned int us);
void Lcd_DelayMs(unsigned int ms);
```

### Example

```c
#include "LCD.H"

void main(void)
{
    Lcd_Init();
    Lcd_Puts("Hello, world!");
    Lcd_Gotoxy(0, 1);
    Lcd_Puts("Line 2");

    while (1) { }
}
```

## Notes and limitations

- **Timing is approximate.** `Lcd_DelayUs()` scales a NOP loop off
  `LCD_MCU_CLOCK_HZ`; loop overhead means actual delays run a bit longer
  than requested, never shorter. Every HD44780 timing used by this driver
  (E pulse width, command settle time, clear/home delay) has enough margin
  over the datasheet minimums to absorb that.
- **4-row modules** use the standard HD44780 split-address convention
  (rows 2/3 start `LCD_COLS` bytes after rows 0/1). `Lcd_Gotoxy()` handles
  this automatically from `LCD_COLS`/`LCD_ROWS` - no config needed beyond
  setting geometry correctly.
- **Custom characters**: `Lcd_CustomChar(slot, data)` writes an 8-byte glyph
  into CGRAM slot 0-7. Write the character *before* using it with
  `Lcd_PutChar()`/`Lcd_Puts()` (bytes 0x00-0x07), and call `Lcd_Gotoxy()`
  again afterward - writing to CGRAM leaves the DDRAM address pointer in an
  undefined position for subsequent character writes.
- `Lcd_Backlight()` is only declared/defined when `LCD_HAS_BACKLIGHT` is
  defined in `lcd_userconfig.h`.
