/*----------------------------------------------------------------------------
  Tda7419.c

  Every field setter is a read-modify-write so bits this driver isn't
  confidently mapping (reserved fields, adjacent functions packed into the
  same byte) are preserved rather than clobbered.

  IMPORTANT: the "modify" half of that RMW comes from a software shadow
  copy of each register (regShadow[] below), NOT a live I2C read. Per
  datasheet 6.1.2, this chip's I2C read path always returns one fixed
  status byte (bit0 = SM/soft-mute-active, every other bit undefined) -
  it cannot report a register's actual stored contents, regardless of
  which subaddress is selected first (confirmed by ST's own Linux kernel
  driver, which marks every TDA7419 register unreadable). An earlier
  version of this file read-before-modified against that fixed status
  byte, which silently corrupted every bit outside the field being
  changed on every single call - e.g. it was scrambling MUTE_CLK's "mute
  influence" bit on every Tda7419_SetMute() call, which can expose the
  chip to being held muted by its external MUTE pin regardless of the
  I2C soft-mute bit. regShadow[] is seeded to 0xFE per register, matching
  the documented power-on-reset value (datasheet 6.1.3), and is kept in
  sync by Tda7419_WriteReg() on every successful write.

  Field setters below take the position they write pre-shifted into the
  field's bit position via Tda7419_UpdateField()'s mask/value pair, e.g.
  a bits-3-6 field is written as (value << 3) against mask 0x78.
----------------------------------------------------------------------------*/
#include "Tda7419.H"

#define TDA7419_REG_COUNT   (TDA7419_REG_TESTING + 1)   /* 0x12 = 18 registers, 0x00-0x11 */

static unsigned char regShadow[TDA7419_REG_COUNT] = {
    0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE,
    0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE
};

bit Tda7419_WriteReg(unsigned char reg, unsigned char val)
{
    bit ok = I2C_WriteReg(TDA7419_I2C_ADDR, reg, val);

    if (ok && reg < TDA7419_REG_COUNT)
    {
        regShadow[reg] = val;
    }

    return ok;
}

bit Tda7419_ReadReg(unsigned char reg, unsigned char *val)
{
    /* Raw I2C read - see the file header note: this always returns the
       chip's one fixed status byte (bit0 = SM), never reg's real
       contents. Kept for reading that one genuine bit; use
       Tda7419_GetShadow() to know what this driver last wrote to reg. */
    return I2C_ReadBlock(TDA7419_I2C_ADDR, reg, val, 1);
}

unsigned char Tda7419_GetShadow(unsigned char reg)
{
    return (reg < TDA7419_REG_COUNT) ? regShadow[reg] : 0xFE;
}

static bit Tda7419_UpdateField(unsigned char reg, unsigned char mask, unsigned char value)
{
    unsigned char cur = (reg < TDA7419_REG_COUNT) ? regShadow[reg] : 0xFE;

    cur = (unsigned char)((cur & ~mask) | (value & mask));
    return Tda7419_WriteReg(reg, cur);
}

void Tda7419_Init(void)
{
    /* mute immediately on power-up to avoid a startup pop before the
       caller has set a real source/volume */
    Tda7419_SetMute(1);

    /* Every register resets to 0xFE at power-on (datasheet 6.1.3), which
       on these volume-style registers decodes to -80dB - i.e. the speaker
       attenuators reset hard-muted and stay that way forever unless
       written. Bring them to 0dB/unity here so the source/tone settings
       the caller applies afterward actually reach the outputs. */
    Tda7419_SetAttFrontLeftRaw(0);
    Tda7419_SetAttFrontRightRaw(0);
    Tda7419_SetAttRearLeftRaw(0);
    Tda7419_SetAttRearRightRaw(0);
    Tda7419_SetAttSubRaw(0);
    Tda7419_SetMixingLevelRaw(0);

    /* SECOND_SRC resets pointing the rear output at an unconfigured,
       muted second source (see Tda7419_SetRearSource() above) - default
       rear to follow Main like front does. */
    Tda7419_SetRearSource(0);
}

/* ---- MAIN_SRC (0x00) ---------------------------------------------------- */
bit Tda7419_SetInput(unsigned char sourceCode3bit)
{
    return Tda7419_UpdateField(TDA7419_REG_MAIN_SRC, 0x07, sourceCode3bit);
}

bit Tda7419_SetMainInputGainRaw(unsigned char gain4bit)
{
    return Tda7419_UpdateField(TDA7419_REG_MAIN_SRC, 0x78, (unsigned char)(gain4bit << 3));
}

bit Tda7419_SetAutoZero(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_MAIN_SRC, 0x80, (unsigned char)(on ? 0x00 : 0x80));
}

/* ---- LOUDNESS (0x01) ----------------------------------------------------- */
bit Tda7419_SetLoudnessRaw(unsigned char code4bit)
{
    return Tda7419_UpdateField(TDA7419_REG_LOUDNESS, 0x0F, code4bit);
}

bit Tda7419_SetLoudnessCenterFreq(unsigned char freq2bit)
{
    return Tda7419_UpdateField(TDA7419_REG_LOUDNESS, 0x30, (unsigned char)(freq2bit << 4));
}

bit Tda7419_SetLoudnessHighBoost(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_LOUDNESS, 0x40, (unsigned char)(on ? 0x00 : 0x40));
}

bit Tda7419_SetLoudnessSoftStep(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_LOUDNESS, 0x80, (unsigned char)(on ? 0x00 : 0x80));
}

/* ---- MUTE_CLK (0x02) ------------------------------------------------------ */
bit Tda7419_SetMute(unsigned char mute)
{
    /* Datasheet Table 10 (Soft Mute / Clock Generator): bit0 is
       0 = mute ON, 1 = mute OFF - inverted from the "1 = muted" this
       function's own parameter uses, so the value written is inverted
       here. Getting this backwards (as an earlier version of this file
       did) means every "unmute" call actually mutes and vice versa - the
       chip's power-on reset value (0xFE, bit0=0) boots muted either way,
       so the bug only shows up once code tries to unmute. */
    return Tda7419_UpdateField(TDA7419_REG_MUTE_CLK, 0x01, (unsigned char)(mute ? 0x00 : 0x01));
}

bit Tda7419_SetMutePinInfluence(unsigned char i2cOnly)
{
    return Tda7419_UpdateField(TDA7419_REG_MUTE_CLK, 0x02, (unsigned char)(i2cOnly ? 0x02 : 0x00));
}

bit Tda7419_SetSoftMuteTime(unsigned char time2bit)
{
    return Tda7419_UpdateField(TDA7419_REG_MUTE_CLK, 0x0C, (unsigned char)(time2bit << 2));
}

bit Tda7419_SetSoftStepTime(unsigned char time3bit)
{
    return Tda7419_UpdateField(TDA7419_REG_MUTE_CLK, 0x70, (unsigned char)(time3bit << 4));
}

bit Tda7419_SetClockFastMode(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_MUTE_CLK, 0x80, (unsigned char)(on ? 0x00 : 0x80));
}

/* ---- VOLUME (0x03) --------------------------------------------------------- */
bit Tda7419_SetVolumeRaw(unsigned char code7bit)
{
    return Tda7419_UpdateField(TDA7419_REG_VOLUME, 0x7F, code7bit);
}

bit Tda7419_SetVolumeSoftStep(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_VOLUME, 0x80, (unsigned char)(on ? 0x00 : 0x80));
}

/* ---- TREBLE (0x04) ---------------------------------------------------------- */
bit Tda7419_SetTrebleRaw(unsigned char code5bit)
{
    return Tda7419_UpdateField(TDA7419_REG_TREBLE, 0x1F, code5bit);
}

bit Tda7419_SetTrebleCenterFreq(unsigned char freq2bit)
{
    return Tda7419_UpdateField(TDA7419_REG_TREBLE, 0x60, (unsigned char)(freq2bit << 5));
}

bit Tda7419_SetTrebleVref(unsigned char internalVref)
{
    return Tda7419_UpdateField(TDA7419_REG_TREBLE, 0x80, (unsigned char)(internalVref ? 0x80 : 0x00));
}

/* ---- MIDDLE (0x05) ----------------------------------------------------------- */
bit Tda7419_SetMidRaw(unsigned char code5bit)
{
    return Tda7419_UpdateField(TDA7419_REG_MIDDLE, 0x1F, code5bit);
}

bit Tda7419_SetMiddleQ(unsigned char q2bit)
{
    return Tda7419_UpdateField(TDA7419_REG_MIDDLE, 0x60, (unsigned char)(q2bit << 5));
}

bit Tda7419_SetMiddleSoftStep(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_MIDDLE, 0x80, (unsigned char)(on ? 0x00 : 0x80));
}

/* ---- BASS (0x06) -------------------------------------------------------------- */
bit Tda7419_SetBassRaw(unsigned char code5bit)
{
    return Tda7419_UpdateField(TDA7419_REG_BASS, 0x1F, code5bit);
}

bit Tda7419_SetBassQ(unsigned char q2bit)
{
    return Tda7419_UpdateField(TDA7419_REG_BASS, 0x60, (unsigned char)(q2bit << 5));
}

bit Tda7419_SetBassSoftStep(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_BASS, 0x80, (unsigned char)(on ? 0x00 : 0x80));
}

/* ---- SECOND_SRC (0x07) ---------------------------------------------------------- */
bit Tda7419_SetRearSource(unsigned char useSecondSource)
{
    return Tda7419_UpdateField(TDA7419_REG_SECOND_SRC, 0x80, (unsigned char)(useSecondSource ? 0x80 : 0x00));
}

bit Tda7419_SetSecondSourceSelect(unsigned char sourceCode3bit)
{
    return Tda7419_UpdateField(TDA7419_REG_SECOND_SRC, 0x07, sourceCode3bit);
}

bit Tda7419_SetSecondSourceGainRaw(unsigned char gain4bit)
{
    return Tda7419_UpdateField(TDA7419_REG_SECOND_SRC, 0x78, (unsigned char)(gain4bit << 3));
}

/* ---- SUB_MID_BASS (0x08) ---------------------------------------------------------- */
bit Tda7419_SetSubwooferCutoff(unsigned char cutoff2bit)
{
    return Tda7419_UpdateField(TDA7419_REG_SUB_MID_BASS, 0x03, cutoff2bit);
}

bit Tda7419_SetMiddleCenterFreq(unsigned char freq2bit)
{
    return Tda7419_UpdateField(TDA7419_REG_SUB_MID_BASS, 0x0C, (unsigned char)(freq2bit << 2));
}

bit Tda7419_SetBassCenterFreq(unsigned char freq2bit)
{
    return Tda7419_UpdateField(TDA7419_REG_SUB_MID_BASS, 0x30, (unsigned char)(freq2bit << 4));
}

bit Tda7419_SetBassDcMode(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_SUB_MID_BASS, 0x40, (unsigned char)(on ? 0x00 : 0x40));
}

bit Tda7419_SetSmoothingFilter(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_SUB_MID_BASS, 0x80, (unsigned char)(on ? 0x00 : 0x80));
}

/* ---- MIXING_GAIN (0x09) ------------------------------------------------------------ */
bit Tda7419_SetMixLeftFront(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_MIXING_GAIN, 0x01, (unsigned char)(on ? 0x00 : 0x01));
}

bit Tda7419_SetMixRightFront(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_MIXING_GAIN, 0x02, (unsigned char)(on ? 0x00 : 0x02));
}

bit Tda7419_SetMixingEnable(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_MIXING_GAIN, 0x04, (unsigned char)(on ? 0x00 : 0x04));
}

bit Tda7419_SetSubwooferEnable(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_MIXING_GAIN, 0x08, (unsigned char)(on ? 0x00 : 0x08));
}

bit Tda7419_SetEffectGainRaw(unsigned char gain4bit)
{
    return Tda7419_UpdateField(TDA7419_REG_MIXING_GAIN, 0xF0, (unsigned char)(gain4bit << 4));
}

/* ---- Speaker-output attenuators + mixing level + subwoofer level ------------------- */
bit Tda7419_SetAttFrontLeftRaw(unsigned char code7bit)
{
    return Tda7419_UpdateField(TDA7419_REG_ATT_LF, 0x7F, code7bit);
}

bit Tda7419_SetAttFrontLeftSoftStep(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_ATT_LF, 0x80, (unsigned char)(on ? 0x00 : 0x80));
}

bit Tda7419_SetAttFrontRightRaw(unsigned char code7bit)
{
    return Tda7419_UpdateField(TDA7419_REG_ATT_RF, 0x7F, code7bit);
}

bit Tda7419_SetAttFrontRightSoftStep(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_ATT_RF, 0x80, (unsigned char)(on ? 0x00 : 0x80));
}

bit Tda7419_SetAttRearLeftRaw(unsigned char code7bit)
{
    return Tda7419_UpdateField(TDA7419_REG_ATT_LR, 0x7F, code7bit);
}

bit Tda7419_SetAttRearLeftSoftStep(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_ATT_LR, 0x80, (unsigned char)(on ? 0x00 : 0x80));
}

bit Tda7419_SetAttRearRightRaw(unsigned char code7bit)
{
    return Tda7419_UpdateField(TDA7419_REG_ATT_RR, 0x7F, code7bit);
}

bit Tda7419_SetAttRearRightSoftStep(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_ATT_RR, 0x80, (unsigned char)(on ? 0x00 : 0x80));
}

bit Tda7419_SetMixingLevelRaw(unsigned char code7bit)
{
    return Tda7419_UpdateField(TDA7419_REG_MIXING_LEVEL, 0x7F, code7bit);
}

bit Tda7419_SetMixingLevelSoftStep(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_MIXING_LEVEL, 0x80, (unsigned char)(on ? 0x00 : 0x80));
}

bit Tda7419_SetAttSubRaw(unsigned char code7bit)
{
    return Tda7419_UpdateField(TDA7419_REG_ATT_SUB, 0x7F, code7bit);
}

bit Tda7419_SetAttSubSoftStep(unsigned char on)
{
    return Tda7419_UpdateField(TDA7419_REG_ATT_SUB, 0x80, (unsigned char)(on ? 0x00 : 0x80));
}

/* ---- SA_CLK_AC (0x10) --------------------------------------------------------------- */
bit Tda7419_SetSaQ(unsigned char q1bit)
{
    return Tda7419_UpdateField(TDA7419_REG_SA_CLK_AC, 0x01, q1bit);
}

bit Tda7419_SetSaResetMode(unsigned char mode1bit)
{
    return Tda7419_UpdateField(TDA7419_REG_SA_CLK_AC, 0x02, (unsigned char)(mode1bit << 1));
}

bit Tda7419_SetSaSource(unsigned char src1bit)
{
    return Tda7419_UpdateField(TDA7419_REG_SA_CLK_AC, 0x04, (unsigned char)(src1bit << 2));
}

bit Tda7419_SetSaRun(unsigned char running)
{
    return Tda7419_UpdateField(TDA7419_REG_SA_CLK_AC, 0x08, (unsigned char)(running ? 0x00 : 0x08));
}

bit Tda7419_SetSaResetOff(unsigned char resetOff)
{
    /* Not active-low like most bits here - datasheet Table 15 (D4) is
       0=reset on, 1=reset off directly, matching this parameter as-is. */
    return Tda7419_UpdateField(TDA7419_REG_SA_CLK_AC, 0x10, (unsigned char)(resetOff ? 0x10 : 0x00));
}

bit Tda7419_SetSaClockSource(unsigned char clk1bit)
{
    return Tda7419_UpdateField(TDA7419_REG_SA_CLK_AC, 0x20, (unsigned char)(clk1bit << 5));
}

bit Tda7419_SetCouplingMode(unsigned char mode2bit)
{
    return Tda7419_UpdateField(TDA7419_REG_SA_CLK_AC, 0xC0, (unsigned char)(mode2bit << 6));
}

/* ---- TESTING (0x11) ------------------------------------------------------------------ */
bit Tda7419_SetTestMode(unsigned char enable, unsigned char mux5bit)
{
    /* Bypasses Tda7419_WriteReg()/Tda7419_UpdateField() on purpose: test
       mode requires the subaddress byte's TS flag (bit 7 of the byte
       that selects the register, not a bit inside the register itself)
       set on the very same transaction that writes D0=1, so the normal
       always-TS=0 write path can't express it. Shadow is still updated
       manually so Tda7419_GetShadow() stays accurate. */
    unsigned char val = (unsigned char)(((mux5bit & 0x1F) << 1) | (enable ? 0x01 : 0x00));
    unsigned char subAddr = (unsigned char)(TDA7419_REG_TESTING | (enable ? TDA7419_SUBADDR_TS : 0x00));
    bit ok = I2C_WriteReg(TDA7419_I2C_ADDR, subAddr, val);

    if (ok)
    {
        regShadow[TDA7419_REG_TESTING] = val;
    }

    return ok;
}
