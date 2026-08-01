/*----------------------------------------------------------------------------
  main.c

  Car audio controller entry point for NUCLEUS_PRO_UNIT_DISP_PCB
  (WC1602A 16x2 LCD + TDA7419 audio processor on U1 MS51PC0AE).

  Two screens on row 1 (row 0 is always the "NUCLEUS PRO" header):
    Music screen (home) - shows Volume + Source. Encoder rotation and
      BTN_UP/BTN_DOWN adjust Volume directly. BTN_SCR changes Source (and
      switches to this screen so the new source is visible). A short
      ENC_SW press enters the Menu screen.
    Menu screen - a long list covering every TDA7419 setting documented in
      datasheet/TDA7419_complete_configurations.md (tone controls, filter
      shaping, routing, mixing, spectrum analyzer, even the factory test
      mode) - see the menuItems[] table below. Encoder rotation and
      BTN_UP/BTN_DOWN adjust whichever item is focused. A short ENC_SW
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

/* ---- Same "raw code isn't monotonic" issue as Volume above, but for the
   BASS/MIDDLE/TREBLE tone controls' sign+magnitude encoding (Tda7419.h:
   codes 0-15 = 0..-15dB cut, code 16 = 0dB, codes 17-31 = +1..+15dB
   boost). Turning the knob "up" (incrementing the raw code) while in the
   cut region actually made the cut deeper, not shallower, and crossing
   from code 15 to 16 jumped from -15dB straight to 0dB in a single
   detent instead of stepping by 1dB - exactly the discontinuity
   VolumeUserToRaw() exists to hide for Volume, just unhandled here.
   ToneUserToRaw() applies the same fix: a monotonic 0..30 user scale
   (0=-15dB, 15=0dB, 30=+15dB) that "higher = louder" holds across the
   whole range, with dB = user-15 directly (no jump at the midpoint,
   since 15 and 16 both land on legitimate, adjacent dB values). */
#define TONE_USER_MIN       0
#define TONE_USER_MAX       30
#define TONE_USER_DEFAULT   15   /* 0dB flat */

static unsigned char ToneUserToRaw(unsigned char user)
{
    if (user <= 15)
    {
        return (unsigned char)(15 - user);   /* 0..15  -> code 15..0  (-15..0dB cut)   */
    }
    return (unsigned char)(user + 1);         /* 16..30 -> code 17..31 (+1..+15dB boost) */
}

/* ---- MIXING_GAIN's Gain/HPF effect field (Tda7419.h bits 4-7) has its own
   non-monotonic quirk: codes 0-9 climb 4dB->22dB in 2dB steps, but codes
   10-15 are all redundant encodings of "0dB/off" - so code 9 (22dB) to
   code 10 (0dB) is a cliff, not a step, exactly like the tone controls'
   discontinuity above. User scale: 0 = Off, 1..10 = 4..22dB. */
#define EFFECT_USER_MIN       0
#define EFFECT_USER_MAX       10
#define EFFECT_USER_DEFAULT   0   /* Off */

static unsigned char EffectGainUserToRaw(unsigned char user)
{
    if (user == 0)
    {
        return 10;   /* Off/0dB - any of codes 10-15 would do; 10 is as good as any */
    }
    return (unsigned char)(user - 1);   /* 1..10 -> code 0..9 (4..22dB) */
}

static unsigned char volume = VOLUME_DEFAULT;

/* ---- Screens ------------------------------------------------------------
   SCREEN_MUSIC is home (Volume + Source); SCREEN_MENU is the full
   TDA7419 configuration list (menuItems[] below). Source lives only on
   the Music screen (BTN_SCR-only, never part of the Menu); Volume lives
   only on the Music screen too (rotation/BTN_UP/BTN_DOWN adjust it
   directly, no menu entry). */
#define SCREEN_MUSIC   0
#define SCREEN_MENU    1

static unsigned char currentScreen = SCREEN_MUSIC;

/* Music screen normally shows just the source; a volume change shows
   "Vol:N" instead for VOLUME_DISPLAY_TICKS, then reverts to the source. */
#define VOLUME_DISPLAY_TICKS   750   /* ~1.5s at ~2ms/tick */

static bit volumeDisplayActive = 0;
static unsigned int volumeDisplayTicks = 0;

/* ENC_SW hold threshold that separates a short press (next setting /
   enter menu) from a long press (exit menu). ~800ms at the ~2ms/tick
   pace Lcd_DelayMs(2) gives the main loop. Classified at release, not
   at the moment the threshold is crossed, so nothing fires twice. */
#define LONG_PRESS_TICKS   400

/* Menu screen auto-exits back to Music after this many ticks of no
   activity (no rotation, no BTN_UP/DOWN, no ENC_SW press) - same idea as
   a car head unit dropping back to the home screen if you wander into
   settings and walk away. Reset on every menu interaction; counted only
   while actually in the menu. ~10s at ~2ms/tick. */
#define MENU_TIMEOUT_TICKS   5000

/* BTN_UP/BTN_DOWN hold-to-repeat: holding either one for
   BUTTON_HOLD_THRESHOLD_TICKS starts auto-repeating the adjustment for as
   long as it stays held, instead of requiring a tap per step. The repeat
   rate ramps from slow to fast the longer it's held (like scrolling a
   long list by holding a key rather than tapping it repeatedly). Ticks
   are the same ~2ms main-loop unit as LONG_PRESS_TICKS above. */
   
#define BUTTON_HOLD_THRESHOLD_TICKS       25   /* ~2.0s before auto-repeat starts */
#define BUTTON_REPEAT_TICKS_SLOW            20   /* ~150ms/step - first ~1s of repeating */
#define BUTTON_REPEAT_TICKS_MEDIUM          15   /* ~70ms/step - next ~2s */
#define BUTTON_REPEAT_TICKS_FAST            8   /* ~24ms/step - after that */
#define BUTTON_REPEAT_RAMP_MEDIUM_TICKS   (BUTTON_HOLD_THRESHOLD_TICKS + 500)    /* ~1s into repeating */
#define BUTTON_REPEAT_RAMP_FAST_TICKS     (BUTTON_HOLD_THRESHOLD_TICKS + 1500)   /* ~3s into repeating */

/* ---- TEMPORARY DEBUG (disabled): shows the last input event the firmware
   actually detected, in the top-right corner of the header row (row 0,
   col 15) - 'U'=BTN_UP edge, 'D'=BTN_DOWN edge, 'R'=encoder rotation,
   'C'=BTN_SCR, 'S'=ENC_SW short press, 'L'=ENC_SW long press, 'T'=menu
   timeout. Commented out rather than removed - uncomment this block plus
   every "lastEvent = '_'; ShowLastEvent();" pair below to bring it back. */
#if 0
static char lastEvent = '-';

static void ShowLastEvent(void)
{
    Lcd_Gotoxy(15, 0);
    Lcd_PutChar(lastEvent);
}
#endif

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

/* Prints a signed dB value as decimal ASCII: '+'/'-' sign (no sign shown
   for exactly 0) followed by the magnitude via Lcd_PutUint(). All fields
   here fit in a signed char's range (max magnitude 79, for VOLUME). */
static void Lcd_PutInt(int val)
{
    if (val < 0)
    {
        Lcd_PutChar('-');
        val = -val;
    }
    else if (val > 0)
    {
        Lcd_PutChar('+');
    }
    Lcd_PutUint((unsigned char)val);
}

/* ---- Register code -> actual dB, for display -------------------------
   Mirrors the code/dB tables cited in Tda7419.H (ST datasheet Tables
   9, 11-14), confirmed directly against tda7419.pdf and against
   datasheet/TDA7419_complete_configurations.md. Shown on the LCD instead
   of the bare internal level so what's on screen always matches what the
   chip is actually doing to the audio. */
static int VolumeRawToDb(unsigned char raw)   /* VOLUME-format field, 0-127 - shared by VOLUME, the four speaker attenuators, MIXING_LEVEL and ATT_SUB (all identical format) */
{
    if (raw <= 15)
    {
        return (int)raw;           /* +0..+15dB */
    }
    if (raw == 16)
    {
        return 0;                  /* "-0dB", i.e. 0dB */
    }
    if (raw <= 95)
    {
        return 16 - (int)raw;      /* -1..-79dB */
    }
    return 0;                      /* 96-127 = MUTE - caller checks this separately */
}

static int LoudnessRawToDb(unsigned char raw) /* LOUDNESS field, 0-15 */
{
    return -(int)raw;
}

static void ShowMusicScreen(void)
{
    ClearRow(1);
    Lcd_Gotoxy(0, 1);

    if (volumeDisplayActive)
    {
        unsigned char raw = VolumeUserToRaw(volume);

        Lcd_Puts("Vol:");
        if (raw >= 96)
        {
            Lcd_Puts("MUTE");
        }
        else
        {
            Lcd_PutInt(VolumeRawToDb(raw));
            Lcd_Puts("dB");
        }
    }
    else
    {
        Lcd_Puts(sourceLabels[sourceIndex]);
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

static bit settingsDirty = 0;
static unsigned int settingsDirtyTicks = 0;

/* Data Flash is erase-page-cycled on every write and has a finite erase-cycle
   life, so saves are debounced: a change just marks settingsDirty and resets
   settingsDirtyTicks, and the main loop only calls SaveSettings() once no
   further change has happened for SAVE_DEBOUNCE_TICKS main-loop ticks
   (~2ms/tick, see Lcd_DelayMs(2) below) - this avoids a flash write per
   encoder detent while the user is actively turning the knob. */
#define SAVE_DEBOUNCE_TICKS   250   /* ~500ms of no further change */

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

/* ===========================================================================
   Menu screen - every TDA7419 setting from
   datasheet/TDA7419_complete_configurations.md, table-driven rather than a
   giant switch (55 items would make a hand-written switch unreadable and
   error-prone to keep in sync). Each entry owns one persisted byte in
   settingValue[], a legal range, a function that pushes it to the chip, and
   a function that draws its current value on the LCD.
   =========================================================================== */
#define MENU_COUNT   55

/* Small fixed label tables for the "selector" fields (frequency/Q/mode
   choices etc.) - looked up by raw code via ShowFromTable(). */
static char * const loudFreqLabels[4]     = { "Flat", "400Hz", "800Hz", "2.4kHz" };
static char * const mutePinLabels[2]      = { "Pin+I2C", "I2COnly" };
static char * const softMuteTimeLabels[4] = { "0.48ms", "0.96ms", "123ms", "123ms" };
static char * const softStepTimeLabels[8] = { "0.16ms", "0.32ms", "0.64ms", "1.28ms", "2.56ms", "5.12ms", "10.2ms", "20.5ms" };
static char * const trebFreqLabels[4]     = { "10.0k", "12.5k", "15.0k", "17.5k" };
static char * const trebVrefLabels[2]     = { "Ext4V", "Int3V3" };
static char * const midQLabels[4]         = { "0.50", "0.75", "1.00", "1.25" };
static char * const bassQLabels[4]        = { "1.00", "1.25", "1.50", "2.00" };
static char * const src2SelLabels[8]      = { "QD", "SE1", "SE2", "SE3", "SE", "Mute", "Mute", "Mute" };
static char * const rearSrcLabels[2]      = { "Main", "Second" };
static char * const subCutoffLabels[4]    = { "Flat", "80Hz", "120Hz", "160Hz" };
static char * const midFreqLabels[4]      = { "500Hz", "1.0kHz", "1.5kHz", "2.5kHz" };
static char * const bassFreqLabels[4]     = { "60Hz", "80Hz", "100Hz", "200Hz" };
static char * const saResetModeLabels[2]  = { "I2C", "Auto" };
static char * const saSourceLabels[2]     = { "Bass", "InGain" };
static char * const saClkSrcLabels[2]     = { "Intern", "Extern" };
static char * const couplingLabels[4]     = { "DC", "AC+Gain", "DC+HPF", "AC+Bass" };
static char * const saQLabels[2]          = { "3.5", "1.75" };
static char * const saResetLabels[2]      = { "Held", "Run" };

static void ShowFromTable(unsigned char val, char * const *table)
{
    Lcd_Puts(table[val]);
}

static void ShowOnOff(unsigned char val)      { Lcd_Puts(val ? "On" : "Off"); }

/* val here is the monotonic USER scale (see ToneUserToRaw() above), not
   the raw TDA7419 code - dB = user-15 directly, no need to go through
   the raw code's sign+magnitude shape at all for display. */
static void ShowToneDb(unsigned char val)     { Lcd_PutInt((int)val - 15); Lcd_Puts("dB"); }

static void ShowLoudnessDb(unsigned char val) { Lcd_PutInt(LoudnessRawToDb(val)); Lcd_Puts("dB"); }

static void ShowLevelDb(unsigned char val)    /* val is the monotonic USER scale (see VolumeUserToRaw()) - convert to the raw code before interpreting it, same as ShowMusicScreen()'s Vol display */
{
    unsigned char raw = VolumeUserToRaw(val);

    if (raw >= 96)
    {
        Lcd_Puts("MUTE");
    }
    else
    {
        Lcd_PutInt(VolumeRawToDb(raw));
        Lcd_Puts("dB");
    }
}

static void ShowPositiveGain(unsigned char val)  /* 0-15 -> 0..+15dB, boost-only fields (input gains) - already monotonic raw, no remapping needed */
{
    Lcd_PutChar('+');
    Lcd_PutUint(val);
    Lcd_Puts("dB");
}

static void ShowEffectGain(unsigned char val)   /* val is the monotonic USER scale (see EffectGainUserToRaw() above): 0=Off, 1..10=4..22dB */
{
    if (val == 0)
    {
        Lcd_Puts("Off");
    }
    else
    {
        Lcd_PutInt((int)(2 * val + 2));
        Lcd_Puts("dB");
    }
}

static void ShowPlainNumber(unsigned char val) { Lcd_PutUint(val); }

static void ShowLoudFreq(unsigned char v)     { ShowFromTable(v, loudFreqLabels); }
static void ShowMutePin(unsigned char v)      { ShowFromTable(v, mutePinLabels); }
static void ShowSoftMuteTime(unsigned char v) { ShowFromTable(v, softMuteTimeLabels); }
static void ShowSoftStepTime(unsigned char v) { ShowFromTable(v, softStepTimeLabels); }
static void ShowTrebFreq(unsigned char v)     { ShowFromTable(v, trebFreqLabels); }
static void ShowTrebVref(unsigned char v)     { ShowFromTable(v, trebVrefLabels); }
static void ShowMidQ(unsigned char v)         { ShowFromTable(v, midQLabels); }
static void ShowBassQ(unsigned char v)        { ShowFromTable(v, bassQLabels); }
static void ShowSrc2Sel(unsigned char v)      { ShowFromTable(v, src2SelLabels); }
static void ShowRearSrc(unsigned char v)      { ShowFromTable(v, rearSrcLabels); }
static void ShowSubCutoff(unsigned char v)    { ShowFromTable(v, subCutoffLabels); }
static void ShowMidFreq(unsigned char v)      { ShowFromTable(v, midFreqLabels); }
static void ShowBassFreq(unsigned char v)     { ShowFromTable(v, bassFreqLabels); }
static void ShowSaResetMode(unsigned char v)  { ShowFromTable(v, saResetModeLabels); }
static void ShowSaSource(unsigned char v)     { ShowFromTable(v, saSourceLabels); }
static void ShowSaClkSrc(unsigned char v)     { ShowFromTable(v, saClkSrcLabels); }
static void ShowCoupling(unsigned char v)     { ShowFromTable(v, couplingLabels); }
static void ShowSaQ(unsigned char v)          { ShowFromTable(v, saQLabels); }
static void ShowSaReset(unsigned char v)      { ShowFromTable(v, saResetLabels); }

/* Current value of every menu item, indexed the same as menuItems[] below -
   this is what's persisted to EEPROM and pushed to the chip. */
static unsigned char settingValue[MENU_COUNT];

/* TESTING (0x11) needs both its own value and the OTHER test field's
   current value on every write (Tda7419_SetTestMode() takes both at once -
   see Tda7419.h), so its two menu items can't call the driver setter
   directly the way every other item does. */
#define MENU_IDX_MUTE          4
#define MENU_IDX_TEST_ENABLE   53
#define MENU_IDX_TEST_MUX      54

static bit ApplyTestEnable(unsigned char on)
{
    return Tda7419_SetTestMode(on, settingValue[MENU_IDX_TEST_MUX]);
}

static bit ApplyTestMux(unsigned char mux)
{
    return Tda7419_SetTestMode(settingValue[MENU_IDX_TEST_ENABLE], mux);
}

/* Bass/Mid/Treble and the six VOLUME-format level controls store the
   monotonic USER scale in settingValue[] (see ToneUserToRaw()/
   VolumeUserToRaw() above), not the chip's raw code - these wrappers
   convert before handing off to the actual driver setter, the same way
   AdjustVolume() already does for the Music-screen Volume control. */
static bit ApplyBass(unsigned char user)    { return Tda7419_SetBassRaw(ToneUserToRaw(user)); }
static bit ApplyMid(unsigned char user)     { return Tda7419_SetMidRaw(ToneUserToRaw(user)); }
static bit ApplyTreble(unsigned char user)  { return Tda7419_SetTrebleRaw(ToneUserToRaw(user)); }

static bit ApplyAttFrontLeft(unsigned char user)  { return Tda7419_SetAttFrontLeftRaw(VolumeUserToRaw(user)); }
static bit ApplyAttFrontRight(unsigned char user) { return Tda7419_SetAttFrontRightRaw(VolumeUserToRaw(user)); }
static bit ApplyAttRearLeft(unsigned char user)   { return Tda7419_SetAttRearLeftRaw(VolumeUserToRaw(user)); }
static bit ApplyAttRearRight(unsigned char user)  { return Tda7419_SetAttRearRightRaw(VolumeUserToRaw(user)); }
static bit ApplyMixingLevel(unsigned char user)   { return Tda7419_SetMixingLevelRaw(VolumeUserToRaw(user)); }
static bit ApplySubLevel(unsigned char user)      { return Tda7419_SetAttSubRaw(VolumeUserToRaw(user)); }

static bit ApplyEffectGain(unsigned char user)    { return Tda7419_SetEffectGainRaw(EffectGainUserToRaw(user)); }

typedef struct
{
    char *label;                      /* includes trailing ": " */
    unsigned char minVal;
    unsigned char maxVal;
    unsigned char defaultVal;
    bit (*apply)(unsigned char);      /* pushes value to the TDA7419; returns I2C ok/fail */
    void (*show)(unsigned char val);  /* draws the value part at the current cursor position */
} MenuItemDef;

static const MenuItemDef menuItems[MENU_COUNT] = {
    /*  0 */ { "Bass: ",        TONE_USER_MIN, TONE_USER_MAX, TONE_USER_DEFAULT, ApplyBass,   ShowToneDb },
    /*  1 */ { "Mid: ",         TONE_USER_MIN, TONE_USER_MAX, TONE_USER_DEFAULT, ApplyMid,    ShowToneDb },
    /*  2 */ { "Treble: ",      TONE_USER_MIN, TONE_USER_MAX, TONE_USER_DEFAULT, ApplyTreble, ShowToneDb },
    /*  3 */ { "Loudness: ",    0,  15,   0, Tda7419_SetLoudnessRaw,         ShowLoudnessDb },
    /*  4 */ { "Mute: ",        0,   1,   0, Tda7419_SetMute,                ShowOnOff },
    /*  5 */ { "InGain: ",      0,  15,   0, Tda7419_SetMainInputGainRaw,    ShowPositiveGain },
    /*  6 */ { "AutoZero: ",    0,   1,   1, Tda7419_SetAutoZero,            ShowOnOff },
    /*  7 */ { "LoudFreq: ",    0,   3,   0, Tda7419_SetLoudnessCenterFreq,  ShowLoudFreq },
    /*  8 */ { "LoudBoost: ",   0,   1,   1, Tda7419_SetLoudnessHighBoost,   ShowOnOff },
    /*  9 */ { "LoudStep: ",    0,   1,   1, Tda7419_SetLoudnessSoftStep,    ShowOnOff },
    /* 10 */ { "MutePin: ",     0,   1,   0, Tda7419_SetMutePinInfluence,    ShowMutePin },
    /* 11 */ { "SMuteTime: ",   0,   3,   0, Tda7419_SetSoftMuteTime,        ShowSoftMuteTime },
    /* 12 */ { "SStepTime: ",   0,   7,   3, Tda7419_SetSoftStepTime,        ShowSoftStepTime },
    /* 13 */ { "ClkFast: ",     0,   1,   1, Tda7419_SetClockFastMode,       ShowOnOff },
    /* 14 */ { "VolStep: ",     0,   1,   1, Tda7419_SetVolumeSoftStep,      ShowOnOff },
    /* 15 */ { "TrebFreq: ",    0,   3,   0, Tda7419_SetTrebleCenterFreq,    ShowTrebFreq },
    /* 16 */ { "TrebVref: ",    0,   1,   0, Tda7419_SetTrebleVref,          ShowTrebVref },
    /* 17 */ { "MidQ: ",        0,   3,   2, Tda7419_SetMiddleQ,             ShowMidQ },
    /* 18 */ { "MidStep: ",     0,   1,   1, Tda7419_SetMiddleSoftStep,      ShowOnOff },
    /* 19 */ { "BassQ: ",       0,   3,   2, Tda7419_SetBassQ,               ShowBassQ },
    /* 20 */ { "BassStep: ",    0,   1,   1, Tda7419_SetBassSoftStep,        ShowOnOff },
    /* 21 */ { "Src2Sel: ",     0,   7,   5, Tda7419_SetSecondSourceSelect,  ShowSrc2Sel },
    /* 22 */ { "Src2Gain: ",    0,  15,   0, Tda7419_SetSecondSourceGainRaw, ShowPositiveGain },
    /* 23 */ { "RearSrc: ",     0,   1,   0, Tda7419_SetRearSource,          ShowRearSrc },
    /* 24 */ { "SubCutoff: ",   0,   3,   0, Tda7419_SetSubwooferCutoff,     ShowSubCutoff },
    /* 25 */ { "MidFreq: ",     0,   3,   0, Tda7419_SetMiddleCenterFreq,    ShowMidFreq },
    /* 26 */ { "BassFreq: ",    0,   3,   0, Tda7419_SetBassCenterFreq,      ShowBassFreq },
    /* 27 */ { "BassDC: ",      0,   1,   0, Tda7419_SetBassDcMode,          ShowOnOff },
    /* 28 */ { "Smooth: ",      0,   1,   1, Tda7419_SetSmoothingFilter,     ShowOnOff },
    /* 29 */ { "MixLF: ",       0,   1,   0, Tda7419_SetMixLeftFront,        ShowOnOff },
    /* 30 */ { "MixRF: ",       0,   1,   0, Tda7419_SetMixRightFront,       ShowOnOff },
    /* 31 */ { "MixEn: ",       0,   1,   0, Tda7419_SetMixingEnable,        ShowOnOff },
    /* 32 */ { "SubEn: ",       0,   1,   0, Tda7419_SetSubwooferEnable,     ShowOnOff },
    /* 33 */ { "FxGain: ",      EFFECT_USER_MIN, EFFECT_USER_MAX, EFFECT_USER_DEFAULT, ApplyEffectGain,   ShowEffectGain },
    /* 34 */ { "AttFL: ",       VOLUME_MIN, VOLUME_MAX, VOLUME_DEFAULT, ApplyAttFrontLeft,  ShowLevelDb },
    /* 35 */ { "AttFLStep: ",   0,   1,   1, Tda7419_SetAttFrontLeftSoftStep,  ShowOnOff },
    /* 36 */ { "AttFR: ",       VOLUME_MIN, VOLUME_MAX, VOLUME_DEFAULT, ApplyAttFrontRight, ShowLevelDb },
    /* 37 */ { "AttFRStep: ",   0,   1,   1, Tda7419_SetAttFrontRightSoftStep, ShowOnOff },
    /* 38 */ { "AttLR: ",       VOLUME_MIN, VOLUME_MAX, VOLUME_DEFAULT, ApplyAttRearLeft,   ShowLevelDb },
    /* 39 */ { "AttLRStep: ",   0,   1,   1, Tda7419_SetAttRearLeftSoftStep,   ShowOnOff },
    /* 40 */ { "AttRR: ",       VOLUME_MIN, VOLUME_MAX, VOLUME_DEFAULT, ApplyAttRearRight,  ShowLevelDb },
    /* 41 */ { "AttRRStep: ",   0,   1,   1, Tda7419_SetAttRearRightSoftStep,  ShowOnOff },
    /* 42 */ { "MixLvl: ",      VOLUME_MIN, VOLUME_MAX, VOLUME_DEFAULT, ApplyMixingLevel,   ShowLevelDb },
    /* 43 */ { "MixLvlStep: ",  0,   1,   1, Tda7419_SetMixingLevelSoftStep,   ShowOnOff },
    /* 44 */ { "SubLvl: ",      VOLUME_MIN, VOLUME_MAX, VOLUME_DEFAULT, ApplySubLevel,      ShowLevelDb },
    /* 45 */ { "SubLvlStep: ",  0,   1,   1, Tda7419_SetAttSubSoftStep,        ShowOnOff },
    /* 46 */ { "SA Q: ",        0,   1,   0, Tda7419_SetSaQ,                 ShowSaQ },
    /* 47 */ { "SAResetMd: ",   0,   1,   0, Tda7419_SetSaResetMode,         ShowSaResetMode },
    /* 48 */ { "SASource: ",    0,   1,   0, Tda7419_SetSaSource,            ShowSaSource },
    /* 49 */ { "SARun: ",       0,   1,   0, Tda7419_SetSaRun,               ShowOnOff },
    /* 50 */ { "SAReset: ",     0,   1,   0, Tda7419_SetSaResetOff,          ShowSaReset },
    /* 51 */ { "SAClkSrc: ",    0,   1,   0, Tda7419_SetSaClockSource,       ShowSaClkSrc },
    /* 52 */ { "Coupling: ",    0,   3,   0, Tda7419_SetCouplingMode,        ShowCoupling },
    /* 53 */ { "TestEn: ",      0,   1,   0, ApplyTestEnable,                ShowOnOff },
    /* 54 */ { "TestMux: ",     0,  31,   0, ApplyTestMux,                   ShowPlainNumber }
};

static unsigned char menuIndex = 0;   /* index into menuItems[]/settingValue[] - 0 = Bass */

static void ShowMenuSetting(void)
{
    ClearRow(1);
    Lcd_Gotoxy(0, 1);
    Lcd_Puts(menuItems[menuIndex].label);
    menuItems[menuIndex].show(settingValue[menuIndex]);
}

static void AdjustMenuSetting(int delta)
{
    unsigned char newVal;
    bit ok;

    if (delta == 0)
    {
        return;
    }

    newVal = ClampAdd(settingValue[menuIndex], delta, menuItems[menuIndex].minVal, menuItems[menuIndex].maxVal);
    settingValue[menuIndex] = newVal;
    ok = menuItems[menuIndex].apply(newVal);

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

/* ---- Persisted settings (Data Flash via Eeprom_ReadBlock/WriteBlock) ----
   Flash reads as 0xFF when never written, so a magic byte distinguishes
   "real saved settings" from a first-ever boot / erased part. Bumped
   0xA5 (old 7-byte layout) -> 0xA6 (55-item layout) -> 0xA7 here because
   Bass/Mid/Treble and the six VOLUME-format level controls changed what
   their stored byte *means*, not just the layout size: they used to
   store the TDA7419's raw sign+magnitude code, now they store the
   monotonic user scale ToneUserToRaw()/VolumeUserToRaw() expect (see
   those functions' comments) - a 0xA6 save's raw-code bytes would
   silently be reinterpreted as wrong, different dB values under the new
   scheme instead of being rejected, so the magic must change too. */
#define SETTINGS_ADDR    0
#define SETTINGS_MAGIC   0xA7
#define SETTINGS_LEN     (1 + 1 + 1 + MENU_COUNT)   /* magic, sourceIndex, volume, settingValue[] */

static void LoadSettings(void)
{
    unsigned char buf[SETTINGS_LEN];
    unsigned char i;
    bit valid;

    Eeprom_ReadBlock(SETTINGS_ADDR, buf, SETTINGS_LEN);

    valid = (bit)(buf[0] == SETTINGS_MAGIC && buf[1] < SOURCE_COUNT && buf[2] <= VOLUME_MAX);

    if (valid)
    {
        for (i = 0; i < MENU_COUNT; i++)
        {
            if (buf[3 + i] > menuItems[i].maxVal)
            {
                valid = 0;
                break;
            }
        }
    }

    if (valid)
    {
        sourceIndex = buf[1];
        volume      = buf[2];

        for (i = 0; i < MENU_COUNT; i++)
        {
            settingValue[i] = buf[3 + i];
        }
    }
    else
    {
        sourceIndex = 0;
        volume      = VOLUME_DEFAULT;

        for (i = 0; i < MENU_COUNT; i++)
        {
            settingValue[i] = menuItems[i].defaultVal;
        }
    }
}

static void SaveSettings(void)
{
    unsigned char buf[SETTINGS_LEN];
    unsigned char i;

    buf[0] = SETTINGS_MAGIC;
    buf[1] = sourceIndex;
    buf[2] = volume;

    for (i = 0; i < MENU_COUNT; i++)
    {
        buf[3 + i] = settingValue[i];
    }

    Eeprom_WriteBlock(SETTINGS_ADDR, buf, SETTINGS_LEN);
}

static void ApplyAllSettings(void)
{
    unsigned char i;

    Tda7419_SetInput(sourceCodes[sourceIndex]);
    Tda7419_SetVolumeRaw(VolumeUserToRaw(volume));

    for (i = 0; i < MENU_COUNT; i++)
    {
        menuItems[i].apply(settingValue[i]);
    }
}

/* True once per tick that button idx should fire an adjustment step:
   immediately on its press edge (same as a plain tap always did), then -
   if it's still held down past BUTTON_HOLD_THRESHOLD_TICKS - repeatedly,
   at a rate that ramps from slow to fast the longer it stays held. Caller
   owns *holdTicks/*repeatTicks (one persistent pair per button) and must
   call this once per main-loop tick for that button, release or not, so
   the hold duration is tracked accurately. */
static bit ButtonRepeatPulse(unsigned char idx, unsigned int *holdTicks, unsigned char *repeatTicks)
{
    if (Button_WasPressed(idx))
    {
        *holdTicks = 0;
        *repeatTicks = 0;
        return 1;
    }

    if (!Button_IsDown(idx))
    {
        *holdTicks = 0;
        *repeatTicks = 0;
        return 0;
    }

    if (*holdTicks < BUTTON_REPEAT_RAMP_FAST_TICKS)
    {
        (*holdTicks)++;
    }

    if (*holdTicks < BUTTON_HOLD_THRESHOLD_TICKS)
    {
        return 0;
    }

    (*repeatTicks)++;

    {
        unsigned char interval;

        if (*holdTicks >= BUTTON_REPEAT_RAMP_FAST_TICKS)
        {
            interval = BUTTON_REPEAT_TICKS_FAST;
        }
        else if (*holdTicks >= BUTTON_REPEAT_RAMP_MEDIUM_TICKS)
        {
            interval = BUTTON_REPEAT_TICKS_MEDIUM;
        }
        else
        {
            interval = BUTTON_REPEAT_TICKS_SLOW;
        }

        if (*repeatTicks >= interval)
        {
            *repeatTicks = 0;
            return 1;
        }
    }

    return 0;
}

void main(void)
{
    int encoderDelta;
    bit encBtnDown;
    bit encBtnWasDown = 0;
    unsigned int encBtnHoldTicks = 0;
    unsigned int menuTimeoutTicks = 0;
    unsigned int btnUpHoldTicks = 0;
    unsigned int btnDownHoldTicks = 0;
    unsigned char btnUpRepeatTicks = 0;
    unsigned char btnDownRepeatTicks = 0;

    Lcd_Init();
    I2C_Init();
    Encoder_Init();
    Button_Init();
    Tda7419_Init();

    LoadSettings();
    ApplyAllSettings();
    Tda7419_SetMute(settingValue[MENU_IDX_MUTE]);   /* apply the persisted Mute setting now that everything else is configured */
    ShowHeader();
    ShowMusicScreen();
    /* ShowLastEvent(); */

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
            /* lastEvent = 'C'; ShowLastEvent(); */
            MarkSettingsDirty();
        }

        encoderDelta = Encoder_GetDelta();
        if (currentScreen == SCREEN_MUSIC)
        {
            if (encoderDelta != 0)
            {
                AdjustVolume(encoderDelta);
                /* lastEvent = 'R'; ShowLastEvent(); */
            }
            if (ButtonRepeatPulse(BUTTON_IDX_UP, &btnUpHoldTicks, &btnUpRepeatTicks))
            {
                AdjustVolume(1);
                /* lastEvent = 'U'; ShowLastEvent(); */
            }
            if (ButtonRepeatPulse(BUTTON_IDX_DOWN, &btnDownHoldTicks, &btnDownRepeatTicks))
            {
                AdjustVolume(-1);
                /* lastEvent = 'D'; ShowLastEvent(); */
            }
        }
        else /* SCREEN_MENU */
        {
            if (encoderDelta != 0)
            {
                AdjustMenuSetting(encoderDelta);
                /* lastEvent = 'R'; ShowLastEvent(); */
                menuTimeoutTicks = 0;
            }
            if (ButtonRepeatPulse(BUTTON_IDX_UP, &btnUpHoldTicks, &btnUpRepeatTicks))
            {
                AdjustMenuSetting(1);
                /* lastEvent = 'U'; ShowLastEvent(); */
                menuTimeoutTicks = 0;
            }
            if (ButtonRepeatPulse(BUTTON_IDX_DOWN, &btnDownHoldTicks, &btnDownRepeatTicks))
            {
                AdjustMenuSetting(-1);
                /* lastEvent = 'D'; ShowLastEvent(); */
                menuTimeoutTicks = 0;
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
                /* lastEvent = 'L'; */

                if (currentScreen == SCREEN_MENU)
                {
                    currentScreen = SCREEN_MUSIC;
                    volumeDisplayActive = 0;
                    ShowMusicScreen();
                }
            }
            else
            {
                /* lastEvent = 'S'; */

                if (currentScreen == SCREEN_MUSIC)
                {
                    currentScreen = SCREEN_MENU;
                    menuIndex = 0;
                    ShowMenuSetting();
                }
                else
                {
                    menuIndex = (unsigned char)((menuIndex + 1) % MENU_COUNT);
                    ShowMenuSetting();
                }

                menuTimeoutTicks = 0;
            }

            /* ShowLastEvent(); */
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

        if (currentScreen == SCREEN_MENU)
        {
            menuTimeoutTicks++;
            if (menuTimeoutTicks >= MENU_TIMEOUT_TICKS)
            {
                currentScreen = SCREEN_MUSIC;
                volumeDisplayActive = 0;
                ShowMusicScreen();
                /* lastEvent = 'T'; ShowLastEvent(); */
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
