/*----------------------------------------------------------------------------
  LCD.C

  Generic bit-banged HD44780-compatible LCD driver, 8-bit mode. R/W is
  assumed tied to GND (write-only, so all timing is delay-based rather than
  busy-flag polling). Board-specific pin map, LCD geometry and MCU clock are
  pulled in via LCD.H -> lcd_userconfig.h; nothing in this file should need
  to change when porting to a new board - edit lcd_userconfig.h instead.

  Delay calibration: Nuvoton MS5x parts are a 1T 8051 core, so one NOP takes
  ~1 / LCD_MCU_CLOCK_HZ seconds. Lcd_DelayUs() below turns that into a NOP
  loop sized from LCD_MCU_CLOCK_HZ (see lcd_userconfig.h). The loop has a
  few cycles of overhead per iteration on top of the NOPs themselves, so
  treat the delays as a lower bound, not exact - all HD44780 timings used
  here have generous margin over the datasheet minimums.
----------------------------------------------------------------------------*/
#include "LCD.H"
#include <intrins.h>

/* ---- function-set command for the configured row count ---------------- */
#if (LCD_ROWS == 1)
    #define LCD_FUNCTION_SET   LCD_CMD_FUNCTION_SET_8BIT_1LINE_5X8
#else
    #define LCD_FUNCTION_SET   LCD_CMD_FUNCTION_SET_8BIT_2LINE_5X8
#endif

/* ---- NOPs per microsecond at the configured clock ----------------------
   Split into a raw numeric macro (usable in #if - the preprocessor cannot
   evaluate a cast like "(unsigned char)...") and a typed constant for use
   in actual C code below. */
#define LCD_NOPS_PER_US_RAW    (LCD_MCU_CLOCK_HZ / 1000000UL)

#if (LCD_NOPS_PER_US_RAW < 1)
#error "LCD_MCU_CLOCK_HZ is too low for the 1us NOP-loop delay to resolve"
#endif

#define LCD_NOPS_PER_US    ((unsigned char)LCD_NOPS_PER_US_RAW)

/* ---------------------------------------------------------------------- */
void Lcd_DelayUs(unsigned int us)
{
    unsigned int i;
    unsigned char j;

    for (i = 0; i < us; i++)
    {
        for (j = 0; j < LCD_NOPS_PER_US_RAW; j++)
        {
           
        }
    }
}

void Lcd_DelayMs(unsigned int ms)
{
    unsigned int i;
    for (i = 0; i < ms; i++)
    {
        Lcd_DelayUs(1000);
    }
}

/* ---------------------------------------------------------------------- */
static void Lcd_WriteNibbleBits(unsigned char value)
{
    LCD_D0 = (bit)(value & 0x01);
    LCD_D1 = (bit)((value >> 1) & 0x01);
    LCD_D2 = (bit)((value >> 2) & 0x01);
    LCD_D3 = (bit)((value >> 3) & 0x01);
    LCD_D4 = (bit)((value >> 4) & 0x01);
    LCD_D5 = (bit)((value >> 5) & 0x01);
    LCD_D6 = (bit)((value >> 6) & 0x01);
    LCD_D7 = (bit)((value >> 7) & 0x01);
}

/* Pulse E to latch whatever is currently on RS/D0-D7 */
static void Lcd_Strobe(void)
{
    LCD_E = 1;
    Lcd_DelayUs(1);     /* E pulse width, tW > 230ns */
    LCD_E = 0;
    Lcd_DelayUs(1);     /* E cycle time margin */
}

static void Lcd_Write(unsigned char value, bit isData)
{
    LCD_RS = isData;
    Lcd_WriteNibbleBits(value);
    Lcd_Strobe();
    Lcd_DelayUs(50);    /* most commands settle within 37-43us */
}

/* ---------------------------------------------------------------------- */
void Lcd_Command(unsigned char cmd)
{
    Lcd_Write(cmd, 0);
    if (cmd == LCD_CMD_CLEAR || cmd == LCD_CMD_HOME)
    {
        Lcd_DelayMs(2);  /* clear/home need ~1.64ms */
    }
}

void Lcd_Data(unsigned char dat)
{
    Lcd_Write(dat, 1);
}

void Lcd_Init(void)
{
	  P0M1 = 0x00;  P0M2 = 0xFF;   /* P0.0-P0.7 -> push-pull (D0-D7) */
    P1M1 &= ~0x03; P1M2 |= 0x03; /* P1.0, P1.1 -> push-pull (E, RS) */
    P3M1 &= ~0x10; P3M2 |= 0x10; /* P3.4 -> push-pull (backlight) */
    LCD_E   = 0;
    LCD_RS  = 0;
#ifdef LCD_HAS_BACKLIGHT
    Lcd_Backlight(1);
#endif
    Lcd_DelayMs(20);    /* wait for LCD Vdd to stabilize (>15ms) */

    /* HD44780 power-on init sequence, forced 8-bit (no busy-flag reads) */
    Lcd_WriteNibbleBits(LCD_FUNCTION_SET);
    LCD_RS = 0;
    Lcd_Strobe();
    Lcd_DelayMs(5);

    Lcd_WriteNibbleBits(LCD_FUNCTION_SET);
    LCD_RS = 0;
    Lcd_Strobe();
    Lcd_DelayUs(150);

    Lcd_WriteNibbleBits(LCD_FUNCTION_SET);
    LCD_RS = 0;
    Lcd_Strobe();
    Lcd_DelayUs(150);

    Lcd_Command(LCD_FUNCTION_SET);                          /* 8-bit, row count, 5x8 font */
    Lcd_Command(LCD_CMD_DISPLAY_CTRL(0, 0, 0));             /* display off */
    Lcd_Command(LCD_CMD_CLEAR);                             /* clear display */
    Lcd_Command(LCD_CMD_ENTRY_MODE(1, 0));                  /* increment, no shift */
    Lcd_Command(LCD_CMD_DISPLAY_CTRL(1, 0, 0));             /* display on, cursor off, blink off */


}

void Lcd_Clear(void)
{
    Lcd_Command(LCD_CMD_CLEAR);
}

void Lcd_Home(void)
{
    Lcd_Command(LCD_CMD_HOME);
}

void Lcd_Gotoxy(unsigned char col, unsigned char row)
{
    unsigned char addr;

#if (LCD_ROWS == 1)
    addr = col;
#elif (LCD_ROWS == 2)
    addr = (row == 0) ? 0x00 : 0x40;
    addr += col;
#else /* LCD_ROWS == 4 : HD44780 split-address convention */
    switch (row)
    {
        case 0:  addr = 0x00;               break;
        case 1:  addr = 0x40;               break;
        case 2:  addr = LCD_COLS;           break;
        default: addr = 0x40 + LCD_COLS;    break;
    }
    addr += col;
#endif

    Lcd_Command(LCD_CMD_SET_DDRAM_ADDR(addr));
}

void Lcd_PutChar(char c)
{
    Lcd_Data((unsigned char)c);
}

void Lcd_Puts(char *str)
{
    while (*str)
    {
        Lcd_Data((unsigned char)*str);
        str++;
    }
}

void Lcd_CustomChar(unsigned char slot, unsigned char *c)
{
    unsigned char i;
    Lcd_Command(LCD_CMD_SET_CGRAM_ADDR((slot & 0x07) << 3));
    for (i = 0; i < 8; i++)
    {
        Lcd_Data(c[i]);
    }
}

#ifdef LCD_HAS_BACKLIGHT
void Lcd_Backlight(bit on)
{
#if LCD_BACKLIGHT_ACTIVE_HIGH
    LCD_BKL = on;
#else
    LCD_BKL = !on;
#endif
}
#endif
