/*----------------------------------------------------------------------------
  LCD.H

  Generic bit-banged driver for HD44780-compatible character LCDs (16x2,
  16x1, 20x4, etc.) on Nuvoton 8051-family MCUs. 8-bit mode only; R/W is
  assumed tied to GND (write-only, all timing is delay-based rather than
  busy-flag polling).

  This file and LCD.C are board-agnostic - do not edit them to port to a
  new board. All board-specific details (MCU header, clock, LCD geometry,
  pin map, backlight) live in lcd_userconfig.h. See README.md.
----------------------------------------------------------------------------*/
#ifndef __LCD_H__
#define __LCD_H__

#include "lcd_userconfig.h"

#if !defined(LCD_COLS) || !defined(LCD_ROWS)
#error "lcd_userconfig.h must define LCD_COLS and LCD_ROWS"
#endif

#if (LCD_ROWS != 1) && (LCD_ROWS != 2) && (LCD_ROWS != 4)
#error "LCD_ROWS must be 1, 2, or 4 (the only row counts HD44780 addressing supports)"
#endif

#if !defined(LCD_MCU_CLOCK_HZ)
#error "lcd_userconfig.h must define LCD_MCU_CLOCK_HZ"
#endif

#ifndef LCD_BUS_8BIT
#error "lcd_userconfig.h must define LCD_BUS_8BIT (4-bit mode is not supported by this driver)"
#endif

/* ---- HD44780 command set --------------------------------------------- */
#define LCD_CMD_CLEAR              0x01
#define LCD_CMD_HOME               0x02
#define LCD_CMD_ENTRY_MODE(inc, shift) \
        (0x04 | ((inc) ? 0x02 : 0x00) | ((shift) ? 0x01 : 0x00))
#define LCD_CMD_DISPLAY_CTRL(on, cursor, blink) \
        (0x08 | ((on) ? 0x04 : 0x00) | ((cursor) ? 0x02 : 0x00) | ((blink) ? 0x01 : 0x00))
#define LCD_CMD_FUNCTION_SET_8BIT_1LINE_5X8  0x30
#define LCD_CMD_FUNCTION_SET_8BIT_2LINE_5X8  0x38
#define LCD_CMD_SET_DDRAM_ADDR(addr)   (0x80 | (addr))
#define LCD_CMD_SET_CGRAM_ADDR(addr)   (0x40 | (addr))

/* ---- API --------------------------------------------------------------- */
void Lcd_Init(void);
void Lcd_Command(unsigned char cmd);
void Lcd_Data(unsigned char dat);
void Lcd_Clear(void);
void Lcd_Home(void);
void Lcd_Gotoxy(unsigned char col, unsigned char row);
void Lcd_PutChar(char c);
void Lcd_Puts(char *str);
void Lcd_CustomChar(unsigned char slot, unsigned char *c);

#ifdef LCD_HAS_BACKLIGHT
void Lcd_Backlight(bit on);
#endif

void Lcd_DelayUs(unsigned int us);
void Lcd_DelayMs(unsigned int ms);

#endif /* __LCD_H__ */
