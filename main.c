/*----------------------------------------------------------------------------
  main.c

  Car audio controller entry point for NUCLEUS_PRO_UNIT_DISP_PCB
  (WC1602A 16x2 LCD + TDA7419 audio processor on U1 MS51PC0AE).

  Two screens on row 1 (row 0 is always the "NUCLEUS PRO" header):
    Music screen (home) - shows Volume + Source. Encoder rotation and
      BTN_UP/BTN_DOWN adjust Volume directly. BTN_SCR changes Source (and
      switches to this screen so the new source is visible). A short
      ENC_SW press enters the Menu screen.
    Menu screen - shows one of Bass/Mid/Treble/Loudness. Encoder rotation
      and BTN_UP/BTN_DOWN adjust whichever is focused. A short ENC_SW
      press moves to the next one; a long ENC_SW press exits back to the
      Music screen.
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

/* ---- Volume -------------------------------------------------------------
   The TDA7419's raw VOLUME register is NOT a simple "higher = louder"
   scale (see Tda7419.h's dB-mapping notes, verified against datasheet
   Table 11): code 0 = 0dB, codes 1-15 climb to +15dB (louder!), code 16
   is 0dB again, then codes 17-95 drop from -1dB to -79dB as the code
   keeps increasing, and codes 96-127 are hard MUTE (not just very quiet)
   - i.e. past code 15 the raw scale reverses direction, and it bottoms
   out in silence rather than fading out gradually. Exposing that raw
   code directly as "the volume knob" is exactly what made turning it up
   past 15 get quieter.

   volume below is instead a monotonic user-facing level: 0 (quietest -
   lands on code 96, i.e. MUTE) .. 95 (loudest, +15dB), with 80 landing
   on 0dB/unity. VolumeUserToRaw() converts it to the actual register
   code - "higher level" always means "louder" regardless of the raw
   scale's shape, and the bottom of the range is a real, clean mute. */
#define VOLUME_MIN      0
#define VOLUME_MAX      95
#define VOLUME_DEFAULT  80   /* 0dB/unity */

static unsigned char VolumeUserToRaw(unsigned char userVol)
{
    if (userVol >= 80)
    {
        return (unsigned char)(userVol - 80);   /* 80..95 -> code 0..15   (0..+15dB)     */
    }
    return (unsigned char)(96 - userVol);        /* 0..79  -> code 96..17 (MUTE..-1dB)    */
}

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

/* ---- Screens ------------------------------------------------------------
   SCREEN_MUSIC is home (Volume + Source); SCREEN_MENU is the Bass/Mid/
   Treble/Loudness list. Source lives only on the Music screen (BTN_SCR-
   only, never part of the Menu); Volume lives only on the Music screen
   too (rotation/BTN_UP/BTN_DOWN adjust it directly, no menu entry). */
#define SCREEN_MUSIC   0
#define SCREEN_MENU    1

static unsigned char currentScreen = SCREEN_MUSIC;

/* Music screen normally shows just the source; a volume change shows
   "Vol:N" instead for VOLUME_DISPLAY_TICKS, then reverts to the source. */
#define VOLUME_DISPLAY_TICKS   750   /* ~1.5s at ~2ms/tick */

static bit volumeDisplayActive = 0;
static unsigned int volumeDisplayTicks = 0;

#define MENU_BASS       0
#define MENU_MID        1
#define MENU_TREBLE     2
#define MENU_LOUDNESS   3
#define MENU_COUNT      4

static unsigned char menuIndex = MENU_BASS;

/* ENC_SW hold threshold that separates a short press (next setting /
   enter menu) from a long press (exit menu). ~800ms at the ~2ms/tick
   pace Lcd_DelayMs(2) gives the main loop. Classified at release, not
   at the moment the threshold is crossed, so nothing fires twice. */
#define LONG_PRESS_TICKS   400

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

/* ---- TEMPORARY DEBUG: shows the last input event the firmware actually
   detected, in the top-right corner of the header row (row 0, col 15) -
   'U'=BTN_UP edge, 'D'=BTN_DOWN edge, 'R'=encoder rotation, 'C'=BTN_SCR,
   'S'=ENC_SW short press, 'L'=ENC_SW long press. Lets us see directly
   which physical input is actually firing instead of inferring it from
   on-screen behavior. Remove once the up/down-sometimes-changes-mode
   issue is diagnosed. */
static char lastEvent = '-';

static void ShowLastEvent(void)
{
    Lcd_Gotoxy(15, 0);
    Lcd_PutChar(lastEvent);
}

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
    Tda7419_SetVolumeRaw(VolumeUserToRaw(volume));
    Tda7419_SetBassRaw(bass);
    Tda7419_SetMidRaw(mid);
    Tda7419_SetTrebleRaw(treble);
    Tda7419_SetLoudnessRaw(loudness);
}

/* Row 0 is a static header; row 1 is the only row either screen redraws into. */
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

static void ShowMusicScreen(void)
{
    ClearRow(1);
    Lcd_Gotoxy(0, 1);

    if (volumeDisplayActive)
    {
        Lcd_Puts("Vol:");
        Lcd_PutUint(volume);
    }
    else
    {
        Lcd_Puts(sourceLabels[sourceIndex]);
    }
}

static void ShowMenuSetting(void)
{
    ClearRow(1);
    Lcd_Gotoxy(0, 1);

    switch (menuIndex)
    {
        case MENU_BASS:
            Lcd_Puts("Bass: ");
            Lcd_PutUint(bass);
            break;

        case MENU_MID:
            Lcd_Puts("Mid: ");
            Lcd_PutUint(mid);
            break;

        case MENU_TREBLE:
            Lcd_Puts("Treble: ");
            Lcd_PutUint(treble);
            break;

        case MENU_LOUDNESS:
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

/* Encoder rotation and BTN_UP/BTN_DOWN both call one of these two,
   depending on currentScreen - same +/-delta convention either way. */
static void AdjustVolume(int delta)
{
    if (delta == 0)
    {
        return;
    }

    volume = ClampAdd(volume, delta, VOLUME_MIN, VOLUME_MAX);
    Tda7419_SetVolumeRaw(VolumeUserToRaw(volume));

    volumeDisplayActive = 1;
    volumeDisplayTicks = 0;
    ShowMusicScreen();
    MarkSettingsDirty();
}

static void AdjustMenuSetting(int delta)
{
    bit ok = 1;

    if (delta == 0)
    {
        return;
    }

    switch (menuIndex)
    {
        case MENU_BASS:
            bass = ClampAdd(bass, delta, TONE_MIN, TONE_MAX);
            ok = Tda7419_SetBassRaw(bass);
            break;

        case MENU_MID:
            mid = ClampAdd(mid, delta, TONE_MIN, TONE_MAX);
            ok = Tda7419_SetMidRaw(mid);
            break;

        case MENU_TREBLE:
            treble = ClampAdd(treble, delta, TONE_MIN, TONE_MAX);
            ok = Tda7419_SetTrebleRaw(treble);
            break;

        case MENU_LOUDNESS:
            loudness = ClampAdd(loudness, delta, LOUDNESS_MIN, LOUDNESS_MAX);
            ok = Tda7419_SetLoudnessRaw(loudness);
            break;
    }

    ShowMenuSetting();

    /* TEMPORARY DEBUG: '!' at bottom-right corner of row 1 means the I2C
       write for this change was NACKed/failed - the LCD number above it
       still updated (that's from the local variable, not the chip), so
       this is the only way to tell whether the chip actually got it. */
    if (!ok)
    {
        Lcd_Gotoxy(15, 1);
        Lcd_PutChar('!');
    }

    MarkSettingsDirty();
}

void main(void)
{
    int encoderDelta;
    bit encBtnDown;
    bit encBtnWasDown = 0;
    unsigned int encBtnHoldTicks = 0;

    Lcd_Init();
    I2C_Init();
    Encoder_Init();
    Button_Init();
    Tda7419_Init();

    LoadSettings();
    ApplyAllSettings();
    Tda7419_SetMute(0);
    ShowHeader();
    ShowMusicScreen();
    ShowLastEvent();

    while (1)
    {
        /* Encoder sampling runs on its own Timer0 interrupt now (see
           Encoder.H) - only Button_Poll() needs a main-loop tick. */
        Button_Poll();

        if (Button_WasPressed(BUTTON_IDX_SCR))
        {
            sourceIndex = (unsigned char)((sourceIndex + 1) % SOURCE_COUNT);
            Tda7419_SetInput(sourceCodes[sourceIndex]);
            currentScreen = SCREEN_MUSIC;
            volumeDisplayActive = 0;
            ShowMusicScreen();
            lastEvent = 'C';
            ShowLastEvent();
            MarkSettingsDirty();
        }

        encoderDelta = Encoder_GetDelta();
        if (currentScreen == SCREEN_MUSIC)
        {
            if (encoderDelta != 0)
            {
                AdjustVolume(encoderDelta);
                lastEvent = 'R';
                ShowLastEvent();
            }
            if (Button_WasPressed(BUTTON_IDX_UP))
            {
                AdjustVolume(1);
                lastEvent = 'U';
                ShowLastEvent();
            }
            if (Button_WasPressed(BUTTON_IDX_DOWN))
            {
                AdjustVolume(-1);
                lastEvent = 'D';
                ShowLastEvent();
            }
        }
        else /* SCREEN_MENU */
        {
            if (encoderDelta != 0)
            {
                AdjustMenuSetting(encoderDelta);
                lastEvent = 'R';
                ShowLastEvent();
            }
            if (Button_WasPressed(BUTTON_IDX_UP))
            {
                AdjustMenuSetting(1);
                lastEvent = 'U';
                ShowLastEvent();
            }
            if (Button_WasPressed(BUTTON_IDX_DOWN))
            {
                AdjustMenuSetting(-1);
                lastEvent = 'D';
                ShowLastEvent();
            }
        }

        /* ENC_SW short press (next setting / enter menu) vs long press
           (exit menu) - decided at release so a long press never also
           fires the short-press action. */
        encBtnDown = Encoder_ButtonDown();

        if (encBtnDown)
        {
            if (encBtnHoldTicks < LONG_PRESS_TICKS)
            {
                encBtnHoldTicks++;
            }
        }
        else if (encBtnWasDown)
        {
            if (encBtnHoldTicks >= LONG_PRESS_TICKS)
            {
                lastEvent = 'L';

                if (currentScreen == SCREEN_MENU)
                {
                    currentScreen = SCREEN_MUSIC;
                    volumeDisplayActive = 0;
                    ShowMusicScreen();
                }
            }
            else
            {
                lastEvent = 'S';

                if (currentScreen == SCREEN_MUSIC)
                {
                    currentScreen = SCREEN_MENU;
                    menuIndex = MENU_BASS;
                    ShowMenuSetting();
                }
                else
                {
                    menuIndex = (unsigned char)((menuIndex + 1) % MENU_COUNT);
                    ShowMenuSetting();
                }
            }

            ShowLastEvent();
            encBtnHoldTicks = 0;
        }

        encBtnWasDown = encBtnDown;

        if (volumeDisplayActive)
        {
            volumeDisplayTicks++;
            if (volumeDisplayTicks >= VOLUME_DISPLAY_TICKS)
            {
                volumeDisplayActive = 0;
                if (currentScreen == SCREEN_MUSIC)
                {
                    ShowMusicScreen();
                }
            }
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
