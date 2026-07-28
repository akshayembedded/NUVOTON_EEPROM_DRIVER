/*----------------------------------------------------------------------------
  lcd_userconfig.h

  Per-board configuration for the generic HD44780-compatible LCD driver
  (LCD.H / LCD.C). EDIT THIS FILE when porting the driver to a new board or
  MCU. LCD.H and LCD.C are generic and should not need to change.

  See README.md for the full porting checklist.
----------------------------------------------------------------------------*/
#ifndef __LCD_USERCONFIG_H__
#define __LCD_USERCONFIG_H__

/* ---------------------------------------------------------------------------
   Target MCU header
   Include whichever Nuvoton device header matches your project
   (e.g. MS51_16K.H, MS51_32K.H, MS51FB9AE.H). The driver only assumes a
   standard 8051-family part with bit-addressable P0-P3 GPIO ports and a
   Keil C51 (or compatible) toolchain that supports sbit/bit types.
----------------------------------------------------------------------------*/
/* MS51_32K.H has no #ifndef include guard of its own, so wrap it here -
   main.c pulls in several *_userconfig.h files that each need this device
   header, and without this guard the SFRs would be declared repeatedly in
   the same translation unit ("redefinition" errors). */
#ifndef __MS51_32K_INCLUDED__
#define __MS51_32K_INCLUDED__
#include "MS51_32K.H"
#endif

/* ---------------------------------------------------------------------------
   MCU clock, used to calibrate Lcd_DelayUs()
   Must match the actual oscillator/CLOCK() setting used elsewhere in the
   project. The MS5x series is a 1T 8051 core, so one NOP takes
   ~1 / LCD_MCU_CLOCK_HZ seconds. Get this wrong and every LCD timing
   (E pulse width, command settle time, clear/home delay) scales with it.
----------------------------------------------------------------------------*/
#define LCD_MCU_CLOCK_HZ        24000000UL

/* ---------------------------------------------------------------------------
   LCD geometry
   Supported row counts: 1, 2, 4 (the only layouts HD44780 controllers
   define addressing for). Column count can be whatever the physical module
   supports (8-40 typical). 4-row modules use the standard HD44780
   split-address convention (row2/row3 start LCD_COLS bytes after
   row0/row1) - Lcd_Gotoxy() handles this automatically.
----------------------------------------------------------------------------*/
#define LCD_COLS                16
#define LCD_ROWS                2

/* ---------------------------------------------------------------------------
   Bus mode
   Only 8-bit mode is currently implemented (all of D0-D7 wired to the MCU).
   4-bit mode (D4-D7 only) is not supported by this version of the driver.
----------------------------------------------------------------------------*/
#define LCD_BUS_8BIT

/* ---------------------------------------------------------------------------
   Pin map - edit to match your schematic
   RS, E and D0-D7 must each be a bit-addressable GPIO pin (any bit of
   P0-P3 on MS5x parts). They do not need to be on the same port or be
   contiguous bits - each is driven individually.

   R/W is assumed tied to GND on the board (write-only, delay-based timing,
   no busy-flag polling). If your board instead wires R/W to an MCU pin,
   add "sbit LCD_RW = Px^n;" here and drive it low in Lcd_Init()/Lcd_Write()
   in LCD.C before each bus access.
----------------------------------------------------------------------------*/
sbit LCD_RS  = P1^1;
sbit LCD_E   = P1^0;
sbit LCD_D0  = P0^0;
sbit LCD_D1  = P0^1;
sbit LCD_D2  = P0^2;
sbit LCD_D3  = P0^3;
sbit LCD_D4  = P0^4;
sbit LCD_D5  = P0^5;
sbit LCD_D6  = P0^6;
sbit LCD_D7  = P0^7;

/* ---------------------------------------------------------------------------
   Optional backlight control
   Comment out LCD_HAS_BACKLIGHT (and remove/comment the sbit below) if your
   board has no MCU-controlled backlight pin. LCD_BACKLIGHT_ACTIVE_HIGH
   controls polarity: 1 if driving the pin HIGH turns the backlight ON
   (e.g. through an NPN transistor to LCD LED-), 0 if HIGH turns it OFF.
----------------------------------------------------------------------------*/
#define LCD_HAS_BACKLIGHT
#define LCD_BACKLIGHT_ACTIVE_HIGH   1
sbit LCD_BKL = P3^4;

#endif /* __LCD_USERCONFIG_H__ */
