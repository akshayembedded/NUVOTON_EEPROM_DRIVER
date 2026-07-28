/*----------------------------------------------------------------------------
  main.c

  Car audio controller entry point for NUCLEUS_PRO_UNIT_DISP_PCB
  (WC1602A 16x2 LCD + TDA7419 audio processor on U1 MS51PC0AE).
----------------------------------------------------------------------------*/
#include "NUVOTON_LCD_DRIVER/LCD.H"
#include "NUVOTON_I2C_DRIVER/I2C.H"
#include "NUVOTON_EEPROM_DRIVER/Eeprom.h"
#include "NUVOTON_ENCODER_DRIVER/Encoder.h"
#include "NUVOTON_BUTTON_DRIVER/Button.h"
#include "NUVOTON_TDA7419_DRIVER/Tda7419.h"

/* ---- Audio source selection (BTN_SCR) -----------------------------------
   Cycles the TDA7419's MAIN_SRC input among the sources wired on this
   board. sourceCodes[] are the TDA7419's raw MAIN_SRC field values (see
   Tda7419.h: 0=QD/differential, 1-3=SE1-3, 4=SE combined, 5-7=mute). */
#define SOURCE_COUNT   4

static const unsigned char sourceCodes[SOURCE_COUNT] = { 1, 0, 2, 3 };   /* MP3, Mixer, TV, AUX */
static char * const sourceLabels[SOURCE_COUNT]        = { "MP3", "Mixer", "TV", "AUX" };
static unsigned char sourceIndex = 0;

/* ---- Persisted settings (Data Flash via Eeprom_ReadBlock/WriteBlock) ----
   Flash reads as 0xFF when never written, so a magic byte distinguishes
   "real saved settings" from a first-ever boot / erased part. */
#define SETTINGS_ADDR    0
#define SETTINGS_MAGIC   0xA5

static void LoadSettings(void)
{
    unsigned char buf[2];

    Eeprom_ReadBlock(SETTINGS_ADDR, buf, 2);

    if (buf[0] == SETTINGS_MAGIC && buf[1] < SOURCE_COUNT)
    {
        sourceIndex = buf[1];
    }
    else
    {
        sourceIndex = 0;
    }
}

static void SaveSettings(void)
{
    unsigned char buf[2];

    buf[0] = SETTINGS_MAGIC;
    buf[1] = sourceIndex;

    Eeprom_WriteBlock(SETTINGS_ADDR, buf, 2);
}

static void ShowSource(void)
{
    Lcd_Clear();
    Lcd_Gotoxy(0, 0);
    Lcd_Puts("Source: ");
    Lcd_Puts(sourceLabels[sourceIndex]);
}

void main(void)
{
    Lcd_Init();
    I2C_Init();
    Encoder_Init();
    Button_Init();
    Tda7419_Init();

    LoadSettings();
    Tda7419_SetInput(sourceCodes[sourceIndex]);
    Tda7419_SetMute(0);
    ShowSource();

    while (1)
    {
        Encoder_Poll();
        Button_Poll();

        if (Button_WasPressed(BUTTON_IDX_SCR))
        {
            sourceIndex = (unsigned char)((sourceIndex + 1) % SOURCE_COUNT);
            Tda7419_SetInput(sourceCodes[sourceIndex]);
            ShowSource();
            SaveSettings();
        }

        /* application loop */

        Lcd_DelayMs(2);   /* paces Encoder_Poll()/Button_Poll() debounce windows to ~2ms/tick */
    }
}
