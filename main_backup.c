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

/* ---- Tone/volume settings (TDA7419 raw register codes) ------------------
   Ranges come from Tda7419.h's field widths. See the dB-mapping table in
   Tda7419.h (confirmed against ST's own reference driver): VOLUME's code 0
   is 0dB/unity (loudest, not mute) and higher codes attenuate down to -80dB,
   so its default must be 0, NOT a raw-range midpoint - a midpoint code
   (e.g. 64) decodes to about -48dB, effectively inaudible. BASS/MIDDLE/
   TREBLE/LOUDNESS instead have 0dB "flat" at their field's actual midpoint,
   so a midpoint default is correct for those. */
#define VOLUME_MIN      0
#define VOLUME_MAX      127
#define VOLUME_DEFAULT  0

#define TONE_MIN        0
#define TONE_MAX        31
#define TONE_DEFAULT    16

#define LOUDNESS_MIN       0
#define LOUDNESS_MAX       15
#define LOUDNESS_DEFAULT   0

static unsigned char volume   = VOLUME_DEFAULT;
static unsigned char bass     = TONE_DEFAULT;
static unsigned char mid      = TONE_DEFAULT;
static unsigned char treble   = TONE_DEFAULT;
static unsigned char loudness = LOUDNESS_DEFAULT;

/* ---- Settings menu. Source is NOT part of this menu - it's only ever
   changed by BTN_SCR, never by ENC_SW/encoder rotation/BTN_UP/BTN_DOWN.
   ENC_SW ("MENU") cycles focus among Volume/Bass/Mid/Treble/Loudness only
   (MENU_FIRST..SETTING_COUNT-1); encoder rotation and BTN_UP/BTN_DOWN
   adjust whichever of those is focused. Row 1 always shows whatever is
   currently focused/displayed. Pressing BTN_SCR switches the display to
   Source (SETTING_SOURCE) and changes the source; the next MENU press
   moves focus to the first adjustable setting (Volume). */
#define SETTING_SOURCE     0
#define SETTING_VOLUME     1
#define SETTING_BASS       2
#define SETTING_MID        3
#define SETTING_TREBLE     4
#define SETTING_LOUDNESS   5
#define SETTING_COUNT      6
#define MENU_FIRST         SETTING_VOLUME
#define MENU_COUNT         (SETTING_COUNT - MENU_FIRST)   /* Volume..Loudness = 5 */

static unsigned char settingIndex = SETTING_SOURCE;

/* ---- Persisted settings (Data Flash via Eeprom_ReadBlock/WriteBlock) ----
   Flash reads as 0xFF when never written, so a magic byte distinguishes
   "real saved settings" from a first-ever boot / erased part. */
#define SETTINGS_ADDR    0
#define SETTINGS_MAGIC   0xA5
#define SETTINGS_LEN     7   /* magic, sourceIndex, volume, bass, mid, treble, loudness */

/* Data Flash is erase-page-cycled on every write and has a finite erase-cycle
   life, so saves are debounced: a change just marks settingsDirty and resets
   settingsDirtyTicks, and the main loop only calls SaveSettings() once no
   further change has happened for SAVE_DEBOUNCE_TICKS main-loop ticks
   (~2ms/tick, see Lcd_DelayMs(2) below) - this avoids a flash write per
   encoder detent while the user is actively turning the knob. */
#define SAVE_DEBOUNCE_TICKS   250   /* ~500ms of no further change */

static bit settingsDirty = 0;
static unsigned int settingsDirtyTicks = 0;

static void LoadSettings(void)
{
    unsigned char buf[SETTINGS_LEN];

    Eeprom_ReadBlock(SETTINGS_ADDR, buf, SETTINGS_LEN);

    if (buf[0] == SETTINGS_MAGIC && buf[1] < SOURCE_COUNT &&
        buf[2] <= VOLUME_MAX && buf[3] <= TONE_MAX && buf[4] <= TONE_MAX && buf[5] <= TONE_MAX &&
        buf[6] <= LOUDNESS_MAX)
    {
        sourceIndex = buf[1];
        volume      = buf[2];
        bass        = buf[3];
        mid         = buf[4];
        treble      = buf[5];
        loudness    = buf[6];
    }
    else
    {
        sourceIndex = 0;
        volume      = VOLUME_DEFAULT;
        bass        = TONE_DEFAULT;
        mid         = TONE_DEFAULT;
        treble      = TONE_DEFAULT;
        loudness    = LOUDNESS_DEFAULT;
    }
}

static void SaveSettings(void)
{
    unsigned char buf[SETTINGS_LEN];

    buf[0] = SETTINGS_MAGIC;
    buf[1] = sourceIndex;
    buf[2] = volume;
    buf[3] = bass;
    buf[4] = mid;
    buf[5] = treble;
    buf[6] = loudness;

    Eeprom_WriteBlock(SETTINGS_ADDR, buf, SETTINGS_LEN);
}

static void ApplyAllSettings(void)
{
    Tda7419_SetInput(sourceCodes[sourceIndex]);
    Tda7419_SetVolumeRaw(volume);
    Tda7419_SetBassRaw(bass);
    Tda7419_SetMidRaw(mid);
    Tda7419_SetTrebleRaw(treble);
    Tda7419_SetLoudnessRaw(loudness);
}

/* Row 0 is a static header; row 1 is the only row settings redraw into. */
static void ShowHeader(void)
{
    Lcd_Gotoxy(0, 0);
    Lcd_Puts("NUCLEUS PRO");
}

static void ClearRow(unsigned char row)
{
    unsigned char i;

    Lcd_Gotoxy(0, row);
    for (i = 0; i < LCD_COLS; i++)
    {
        Lcd_PutChar(' ');
    }
}

/* Prints an unsigned value (0-127 fits our fields) as decimal ASCII -
   avoids pulling in sprintf() on an 8051 target. */
static void Lcd_PutUint(unsigned char val)
{
    char digits[3];
    unsigned char i = 0;

    if (val == 0)
    {
        Lcd_PutChar('0');
        return;
    }

    while (val > 0)
    {
        digits[i++] = (char)('0' + (val % 10));
        val = (unsigned char)(val / 10);
    }

    while (i > 0)
    {
        Lcd_PutChar(digits[--i]);
    }
}

static void ShowSetting(void)
{
    ClearRow(1);
    Lcd_Gotoxy(0, 1);

    switch (settingIndex)
    {
        case SETTING_SOURCE:
            Lcd_Puts("Source: ");
            Lcd_Puts(sourceLabels[sourceIndex]);
            break;

        case SETTING_VOLUME:
            Lcd_Puts("Volume: ");
            Lcd_PutUint(volume);
            break;

        case SETTING_BASS:
            Lcd_Puts("Bass: ");
            Lcd_PutUint(bass);
            break;

        case SETTING_MID:
            Lcd_Puts("Mid: ");
            Lcd_PutUint(mid);
            break;

        case SETTING_TREBLE:
            Lcd_Puts("Treble: ");
            Lcd_PutUint(treble);
            break;

        case SETTING_LOUDNESS:
            Lcd_Puts("Loudness: ");
            Lcd_PutUint(loudness);
            break;
    }
}

static unsigned char ClampAdd(unsigned char cur, int delta, unsigned char lo, unsigned char hi)
{
    int v = (int)cur + delta;

    if (v < (int)lo)
    {
        v = lo;
    }
    if (v > (int)hi)
    {
        v = hi;
    }
    return (unsigned char)v;
}

static void MarkSettingsDirty(void)
{
    settingsDirty = 1;
    settingsDirtyTicks = 0;
}

/* Applies +/-delta (encoder steps or a single BTN_UP/BTN_DOWN press) to
   whichever setting is currently focused, pushes it to the TDA7419, and
   redraws row 1. */
static void AdjustFocusedSetting(int delta)
{
    /* Source is never adjusted here - only BTN_SCR changes it (see main()) -
       so if Source happens to be what's displayed, this is a deliberate
       no-op rather than falling through the switch with nothing to do. */
    if (delta == 0 || settingIndex == SETTING_SOURCE)
    {
        return;
    }

    switch (settingIndex)
    {
        case SETTING_VOLUME:
            volume = ClampAdd(volume, delta, VOLUME_MIN, VOLUME_MAX);
            Tda7419_SetVolumeRaw(volume);
            break;

        case SETTING_BASS:
            bass = ClampAdd(bass, delta, TONE_MIN, TONE_MAX);
            Tda7419_SetBassRaw(bass);
            break;

        case SETTING_MID:
            mid = ClampAdd(mid, delta, TONE_MIN, TONE_MAX);
            Tda7419_SetMidRaw(mid);
            break;

        case SETTING_TREBLE:
            treble = ClampAdd(treble, delta, TONE_MIN, TONE_MAX);
            Tda7419_SetTrebleRaw(treble);
            break;

        case SETTING_LOUDNESS:
            loudness = ClampAdd(loudness, delta, LOUDNESS_MIN, LOUDNESS_MAX);
            Tda7419_SetLoudnessRaw(loudness);
            break;
    }

    ShowSetting();
    MarkSettingsDirty();
}

void main(void)
{
    int encoderDelta;

    Lcd_Init();
    I2C_Init();
    Encoder_Init();
    Button_Init();
    Tda7419_Init();

    LoadSettings();
    ApplyAllSettings();
    Tda7419_SetMute(0);
    ShowHeader();
    ShowSetting();

    while (1)
    {
        Encoder_Poll();
        Button_Poll();

        if (Button_WasPressed(BUTTON_IDX_SCR))
        {
            sourceIndex = (unsigned char)((sourceIndex + 1) % SOURCE_COUNT);
            settingIndex = SETTING_SOURCE;
            Tda7419_SetInput(sourceCodes[sourceIndex]);
            ShowSetting();
            MarkSettingsDirty();
        }

        if (Button_WasPressed(BUTTON_IDX_UP))
        {
            AdjustFocusedSetting(1);
        }

        if (Button_WasPressed(BUTTON_IDX_DOWN))
        {
            AdjustFocusedSetting(-1);
        }

        if (Encoder_ButtonPressed())
        {
            /* Cycle Volume..Loudness only - Source is excluded from the
               MENU rotation (BTN_SCR-only). If Source is currently shown
               (settingIndex < MENU_FIRST), land on the first adjustable
               setting instead of stepping relative to it. */
            if (settingIndex < MENU_FIRST)
            {
                settingIndex = MENU_FIRST;
            }
            else
            {
                unsigned char menuPos = (unsigned char)(settingIndex - MENU_FIRST);
                menuPos = (unsigned char)((menuPos + 1) % MENU_COUNT);
                settingIndex = (unsigned char)(MENU_FIRST + menuPos);
            }
            ShowSetting();
        }

        encoderDelta = Encoder_GetDelta();
        if (encoderDelta != 0)
        {
            AdjustFocusedSetting(encoderDelta);
        }

        if (settingsDirty)
        {
            settingsDirtyTicks++;
            if (settingsDirtyTicks >= SAVE_DEBOUNCE_TICKS)
            {
                SaveSettings();
                settingsDirty = 0;
            }
        }

        /* application loop */

        Lcd_DelayMs(2);   /* paces Encoder_Poll()/Button_Poll() debounce windows to ~2ms/tick */
    }
}
