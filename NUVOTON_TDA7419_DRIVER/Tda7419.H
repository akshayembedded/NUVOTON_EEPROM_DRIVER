/*----------------------------------------------------------------------------
  Tda7419.h

  Driver for the ST TDA7419 3-band car-audio processor over I2C (built on
  top of the NUVOTON_I2C_DRIVER module). Register map and field widths
  below are taken from the TDA7419's public register description (also
  cross-checked against the mainline Linux ASoC driver for this chip, and
  against datasheet/TDA7419_complete_configurations.md for every field):

      0x00 MAIN_SRC     - source select (bits 0-2), gain (bits 3-6), autozero (bit 7)
      0x01 LOUDNESS     - attenuation (bits 0-3), center freq (bits 4-5), boost (bit 6), soft step (bit 7)
      0x02 MUTE_CLK     - soft mute (bit 0), mute influence (bit 1), timings (bits 2-6), clock fast mode (bit 7)
      0x03 VOLUME       - master volume (bits 0-6), soft step (bit 7)
      0x04 TREBLE       - gain (bits 0-4), center freq (bits 5-6), ref output select (bit 7)
      0x05 MIDDLE       - gain (bits 0-4), Q factor (bits 5-6), soft step (bit 7)
      0x06 BASS         - gain (bits 0-4), Q factor (bits 5-6), soft step (bit 7)
      0x07 SECOND_SRC   - second source select (bits 0-2), gain (bits 3-6), rear source (bit 7)
      0x08 SUB_MID_BASS - subwoofer cutoff, middle/bass center freq, bass DC mode, smoothing filter
      0x09 MIXING_GAIN  - mix L/R, mix enable, subwoofer enable, HPF gain
      0x0A ATT_LF        speaker attenuators (front-left/front-right/rear-left/rear-right)
      0x0B ATT_RF
      0x0C ATT_LR
      0x0D ATT_RR
      0x0E MIXING_LEVEL
      0x0F ATT_SUB
      0x10 SA_CLK_AC    - spectrum analyzer / clock control
      0x11 TESTING      - reserved/test

  *** dB-to-register-code mapping, verified directly against ST's Rev 7
  datasheet Tables 9, 11-14 (not just the Linux kernel driver's UI-slider
  bounds, which round this off) ***
  VOLUME (and the LF/RF/LR/RR/SUB attenuators, MIXING_LEVEL - Table 11,
  same shape, applies to registers 3 and 10-15): 7-bit field. Code 0 =
  +0dB, codes 1-15 = +1..+15dB boost. Code 16 = "-0dB" (i.e. also 0dB,
  same audible output as code 0, just reached via the attenuation-side
  formula). Codes 17-95 = -1..-79dB, dB = 16 - code. Codes 96-127 (top
  two bits of the field both set) are explicitly defined as MUTE in the
  datasheet - NOT a continuation of the attenuation curve down to some
  "-80dB" - the chip goes silent there, it doesn't just get quieter. So
  the field is NOT a linear "0=quiet, 127=loud" scale, so picking a raw
  "midpoint" code as a default/starting volume (e.g. 64, which falls in
  the mute band) is silent, not merely quiet.
  BASS/MIDDLE/TREBLE (Tables 12-14): 5-bit field, code 16 = 0dB flat (the
  true midpoint, and also explicitly listed as its own "0dB" entry in the
  table, same as VOLUME's code 16). Codes 0-15 = 0..-15dB cut, codes
  17-31 = +1..+15dB boost.
  LOUDNESS (Table 9): 4-bit attenuation field (bits 0-3), same cut-style
  shape as BASS/MIDDLE/TREBLE's cut side (0 = no loudness attenuation).

  *** Reset condition (datasheet 6.1.3) - CRITICAL for audio to pass at all:
  every register (all of 0x00-0x11) powers up loaded with 0xFE. For the
  Volume-style registers (VOLUME, ATT_LF/RF/LR/RR, MIXING_LEVEL, ATT_SUB -
  all mask 0x7F), 0xFE & 0x7F = 0x7E = 126, which per Table 11 falls in
  the 96-127 MUTE band - i.e. hard-muted, not merely very attenuated. Per
  datasheet 5.13 ("Output Selector and Mixing"), ATT_LF/RF/LR/RR are the
  *final* gain stage between the source/tone path and the physical
  Front/Rear speaker output pins - so leaving them at their POR value
  blocks all audio regardless of MAIN_SRC/VOLUME/BASS/MIDDLE/TREBLE.
  Tda7419_Init() below brings them to 0 (0dB/unity) so output isn't
  silently muted.

  *** MUTE_CLK bit 0 polarity (datasheet Table 10) ***
  0 = mute ON, 1 = mute OFF - the opposite of what you'd guess. POR
  (0xFE, bit0=0) therefore boots muted. Tda7419_SetMute()'s own parameter
  uses the intuitive "1 = mute" convention and inverts internally - see
  its implementation in Tda7419.c for why this matters (an earlier
  version of this file wrote the bit un-inverted, so every unmute call
  was silently muting instead). Several other fields below are *also*
  active-low in the same way (datasheet's own caution: "many controls are
  active-low: 0 frequently means enabled/on and 1 means disabled/off") -
  every such setter here takes the intuitive "1 = on/enabled" boolean and
  inverts internally, documented at each one.

  All boolean-ish setters below take "unsigned char", not Keil C51's "bit"
  type, even though every value is really 0/1 - callers (main.c) invoke
  most of these through a single generic "bit (*)(unsigned char)" function
  pointer type in its menu table, and Keil C51 passes "bit" parameters via
  bit-addressable storage rather than a normal argument slot, which is a
  different calling convention. Calling a bit-parameter function through a
  function pointer typed for unsigned char would silently misread the
  argument - so every setter here standardizes on unsigned char instead.

  *** No real register readback (datasheet 6.1.2) ***
  On an I2C read, this chip always returns one fixed status byte (bit0 =
  SM/soft-mute-active, every other bit undefined) - never the actual
  stored contents of whichever register you selected. Tda7419_ReadReg()
  is only useful for that one bit; the driver keeps its own RAM shadow of
  every register (see Tda7419.c) so field setters can correctly preserve
  bits outside the field they're changing. Use Tda7419_GetShadow() to
  read back what this driver last wrote to a register.
----------------------------------------------------------------------------*/
#ifndef __TDA7419_H__
#define __TDA7419_H__

#include "../NUVOTON_I2C_DRIVER/I2C.H"

#ifndef TDA7419_I2C_ADDR
#define TDA7419_I2C_ADDR    0x44    /* 7-bit I2C address, per ST datasheet */
#endif

#define TDA7419_REG_MAIN_SRC        0x00
#define TDA7419_REG_LOUDNESS        0x01
#define TDA7419_REG_MUTE_CLK        0x02
#define TDA7419_REG_VOLUME          0x03
#define TDA7419_REG_TREBLE          0x04
#define TDA7419_REG_MIDDLE          0x05
#define TDA7419_REG_BASS            0x06
#define TDA7419_REG_SECOND_SRC      0x07
#define TDA7419_REG_SUB_MID_BASS    0x08
#define TDA7419_REG_MIXING_GAIN     0x09
#define TDA7419_REG_ATT_LF          0x0A
#define TDA7419_REG_ATT_RF          0x0B
#define TDA7419_REG_ATT_LR          0x0C
#define TDA7419_REG_ATT_RR          0x0D
#define TDA7419_REG_MIXING_LEVEL    0x0E
#define TDA7419_REG_ATT_SUB         0x0F
#define TDA7419_REG_SA_CLK_AC       0x10
#define TDA7419_REG_TESTING         0x11

/* Subaddress-byte flag for TESTING (0x11) - see Tda7419_SetTestMode(). Not
   a register bit; OR'd into the *subaddress* byte of the I2C transaction
   itself (datasheet section 1.1: D7 of the subaddress byte selects test
   mode, separate from the 5-bit register address in D4:D0). */
#define TDA7419_SUBADDR_TS         0x80

void Tda7419_Init(void);

/* Raw register access - always safe regardless of field-mapping certainty.
   Tda7419_ReadReg() only returns this chip's one fixed status byte (see
   the "No real register readback" note above), not reg's real contents. */
bit Tda7419_WriteReg(unsigned char reg, unsigned char val);
bit Tda7419_ReadReg(unsigned char reg, unsigned char *val);

/* What this driver last wrote to reg (RAM shadow, not a hardware read) -
   the only reliable way to know a register's current intended value on
   this write-only-for-configuration chip. */
unsigned char Tda7419_GetShadow(unsigned char reg);

/* Field-level convenience wrappers - each does a read-modify-write so
   bits outside the field described above (reserved/other functions in
   the same register) are left untouched. */

/* ---- MAIN_SRC (0x00) ----------------------------------------------------
   0x07/0x78/0x80: reset (110 = mute per the source table) */
bit Tda7419_SetInput(unsigned char sourceCode3bit);      /* MAIN_SRC bits 0-2, 0-7 - see datasheet for IN1..IN4 code table */
bit Tda7419_SetMainInputGainRaw(unsigned char gain4bit);  /* MAIN_SRC bits 3-6, 0-15 -> 0..+15dB, 1dB/step */
bit Tda7419_SetAutoZero(unsigned char on);                          /* MAIN_SRC bit 7, active-low on wire: on(1)=AutoZero enabled, on(0)=disabled */

/* ---- LOUDNESS (0x01) ----------------------------------------------------- */
bit Tda7419_SetLoudnessRaw(unsigned char code4bit);       /* LOUDNESS bits 0-3, 0-15 -> 0..-15dB attenuation */
bit Tda7419_SetLoudnessCenterFreq(unsigned char freq2bit);/* LOUDNESS bits 4-5: 0=flat,1=400Hz,2=800Hz,3=2.4kHz */
bit Tda7419_SetLoudnessHighBoost(unsigned char on);                 /* LOUDNESS bit 6, active-low: on(1)=boost enabled */
bit Tda7419_SetLoudnessSoftStep(unsigned char on);                  /* LOUDNESS bit 7, active-low: on(1)=soft-step enabled */

/* ---- MUTE_CLK (0x02) ------------------------------------------------------ */
bit Tda7419_SetMute(unsigned char mute);                            /* MUTE_CLK bit 0 - mute(1)=muted, mute(0)=unmuted from the caller's side; the on-wire bit is inverted (0=on/1=off per datasheet Table 10), inversion handled inside Tda7419.c */
bit Tda7419_SetMutePinInfluence(unsigned char i2cOnly);             /* MUTE_CLK bit 1: i2cOnly(0)=hardware MUTE pin + I2C both control mute, i2cOnly(1)=I2C only */
bit Tda7419_SetSoftMuteTime(unsigned char time2bit);      /* MUTE_CLK bits 2-3: 0=0.48ms,1=0.96ms,2/3=123ms */
bit Tda7419_SetSoftStepTime(unsigned char time3bit);      /* MUTE_CLK bits 4-6: 0=0.160ms .. 7=20.48ms, doubling each step */
bit Tda7419_SetClockFastMode(unsigned char on);                     /* MUTE_CLK bit 7, active-low: on(1)=fast clock mode enabled */

/* ---- VOLUME (0x03) --------------------------------------------------------
   code7bit: 0=+0dB, 1-15=+1..+15dB boost, 16=-0dB, 17-95=-1..-79dB,
   96-127=MUTE (see the dB-mapping note above). */
bit Tda7419_SetVolumeRaw(unsigned char code7bit);         /* VOLUME bits 0-6, 0-127 */
bit Tda7419_SetVolumeSoftStep(unsigned char on);                    /* VOLUME bit 7, active-low: on(1)=soft-step enabled */

/* ---- TREBLE (0x04) --------------------------------------------------------- */
bit Tda7419_SetTrebleRaw(unsigned char code5bit);         /* TREBLE bits 0-4, 0-31 */
bit Tda7419_SetTrebleCenterFreq(unsigned char freq2bit);  /* TREBLE bits 5-6: 0=10.0kHz,1=12.5kHz,2=15.0kHz,3=17.5kHz */
bit Tda7419_SetTrebleVref(unsigned char internalVref);              /* TREBLE bit 7: internalVref(0)=external 4V reference, internalVref(1)=internal 3.3V reference */

/* ---- MIDDLE (0x05) --------------------------------------------------------- */
bit Tda7419_SetMidRaw(unsigned char code5bit);            /* MIDDLE bits 0-4, 0-31 */
bit Tda7419_SetMiddleQ(unsigned char q2bit);              /* MIDDLE bits 5-6: 0=0.50,1=0.75,2=1.00,3=1.25 */
bit Tda7419_SetMiddleSoftStep(unsigned char on);                    /* MIDDLE bit 7, active-low: on(1)=soft-step enabled */

/* ---- BASS (0x06) ------------------------------------------------------------ */
bit Tda7419_SetBassRaw(unsigned char code5bit);           /* BASS bits 0-4, 0-31 */
bit Tda7419_SetBassQ(unsigned char q2bit);                /* BASS bits 5-6: 0=1.00,1=1.25,2=1.50,3=2.00 */
bit Tda7419_SetBassSoftStep(unsigned char on);                      /* BASS bit 7, active-low: on(1)=soft-step enabled */

/* ---- SECOND_SRC (0x07) -------------------------------------------------------
   SECOND_SRC bit 7: 0 = rear speaker output sources from MAIN_SRC (same
   as front), 1 = from the SECOND_SRC selector. Resets to 1 (second) with
   SECOND_SRC's own select bits reset to a mute code, so rear stays silent
   until either this is cleared or SECOND_SRC is configured - Tda7419_Init()
   clears it so rear defaults to following Main like front does. */
bit Tda7419_SetRearSource(unsigned char useSecondSource);
bit Tda7419_SetSecondSourceSelect(unsigned char sourceCode3bit);  /* SECOND_SRC bits 0-2, same source code table as MAIN_SRC */
bit Tda7419_SetSecondSourceGainRaw(unsigned char gain4bit);       /* SECOND_SRC bits 3-6, 0-15 -> 0..+15dB */

/* ---- SUB_MID_BASS (0x08) ------------------------------------------------------
   Shared filter-shaping register for the subwoofer, middle, and bass
   paths - none of this has a per-path setter elsewhere. */
bit Tda7419_SetSubwooferCutoff(unsigned char cutoff2bit);   /* bits 0-1: 0=flat,1=80Hz,2=120Hz,3=160Hz (2nd-order Butterworth LPF) */
bit Tda7419_SetMiddleCenterFreq(unsigned char freq2bit);    /* bits 2-3: 0=500Hz,1=1.0kHz,2=1.5kHz,3=2.5kHz */
bit Tda7419_SetBassCenterFreq(unsigned char freq2bit);      /* bits 4-5: 0=60Hz,1=80Hz,2=100Hz,3=200Hz */
bit Tda7419_SetBassDcMode(unsigned char on);                          /* bit 6, active-low: on(1)=DC/shelving mode enabled (cut-only; +~4.4dB DC gain, -25% center freq, -25% Q) */
bit Tda7419_SetSmoothingFilter(unsigned char on);                     /* bit 7, active-low: on(1)=smoothing filter enabled, on(0)=bypassed */

/* ---- MIXING_GAIN (0x09) ---------------------------------------------------------
   The mix signal has its own level control at MIXING_LEVEL (0x0E); the
   mixing stage sits after the front-speaker attenuators. */
bit Tda7419_SetMixLeftFront(unsigned char on);      /* bit 0, active-low: on(1)=mix into left-front speaker enabled */
bit Tda7419_SetMixRightFront(unsigned char on);     /* bit 1, active-low: on(1)=mix into right-front speaker enabled */
bit Tda7419_SetMixingEnable(unsigned char on);      /* bit 2, active-low: on(1)=mixing stage enabled */
bit Tda7419_SetSubwooferEnable(unsigned char on);   /* bit 3, active-low: on(1)=subwoofer output enabled */
bit Tda7419_SetEffectGainRaw(unsigned char gain4bit);  /* bits 4-7, 0-15: 0-9 -> 4..22dB in 2dB steps, 10-15 -> 0dB (see datasheet Gain/HPF table) */

/* ---- Speaker-output attenuators (0x0A-0x0D, 0x0E, 0x0F) -------------------------
   Final gain stage before the physical outputs (see the reset-condition
   note above). code7bit uses the same scale as VOLUME: 0=+0dB,
   1-15=+1..+15dB boost, 16=-0dB, 17-95=-1..-79dB, 96-127=MUTE. Because the
   four speaker attenuators are independent, they implement left/right
   balance, front/rear fader, and independent per-channel trim/mute. */
bit Tda7419_SetAttFrontLeftRaw(unsigned char code7bit);   /* ATT_LF bits 0-6, 0-127 */
bit Tda7419_SetAttFrontLeftSoftStep(unsigned char on);              /* ATT_LF bit 7, active-low: on(1)=soft-step enabled */
bit Tda7419_SetAttFrontRightRaw(unsigned char code7bit);  /* ATT_RF bits 0-6, 0-127 */
bit Tda7419_SetAttFrontRightSoftStep(unsigned char on);             /* ATT_RF bit 7, active-low: on(1)=soft-step enabled */
bit Tda7419_SetAttRearLeftRaw(unsigned char code7bit);    /* ATT_LR bits 0-6, 0-127 */
bit Tda7419_SetAttRearLeftSoftStep(unsigned char on);               /* ATT_LR bit 7, active-low: on(1)=soft-step enabled */
bit Tda7419_SetAttRearRightRaw(unsigned char code7bit);   /* ATT_RR bits 0-6, 0-127 */
bit Tda7419_SetAttRearRightSoftStep(unsigned char on);              /* ATT_RR bit 7, active-low: on(1)=soft-step enabled */
bit Tda7419_SetMixingLevelRaw(unsigned char code7bit);    /* MIXING_LEVEL bits 0-6, 0-127 */
bit Tda7419_SetMixingLevelSoftStep(unsigned char on);               /* MIXING_LEVEL bit 7, active-low: on(1)=soft-step enabled */
bit Tda7419_SetAttSubRaw(unsigned char code7bit);         /* ATT_SUB bits 0-6, 0-127 */
bit Tda7419_SetAttSubSoftStep(unsigned char on);                    /* ATT_SUB bit 7, active-low: on(1)=soft-step enabled */

/* ---- SA_CLK_AC (0x10) - spectrum analyzer / clock / signal coupling --------------- */
bit Tda7419_SetSaQ(unsigned char q1bit);            /* bit 0: 0=Q3.5, 1=Q1.75 */
bit Tda7419_SetSaResetMode(unsigned char mode1bit); /* bit 1: 0=I2C controlled, 1=automatic */
bit Tda7419_SetSaSource(unsigned char src1bit);     /* bit 2: 0=bass-stage output, 1=input-gain-stage output */
bit Tda7419_SetSaRun(unsigned char running);        /* bit 3, active-low: running(1)=analyzer running, running(0)=off */
bit Tda7419_SetSaResetOff(unsigned char resetOff);  /* bit 4: resetOff(1)=reset off (normal run), resetOff(0)=held in reset - NOT active-low, matches datasheet directly */
bit Tda7419_SetSaClockSource(unsigned char clk1bit);/* bit 5: 0=internal clock, 1=external clock */
bit Tda7419_SetCouplingMode(unsigned char mode2bit);/* bits 6-7: 0=DC no HPF,1=AC after input gain,2=DC with HPF,3=AC after bass */

/* ---- TESTING (0x11) - factory/debug facility, NOT a normal audio control ----------
   Routes an internal test signal onto SE1R (disconnecting its normal
   100kOhm input resistance) and requires the subaddress-byte TS flag to
   be set on the SAME write that enables it (datasheet section 14) - this
   is why enabling goes through a dedicated function instead of the usual
   Tda7419_UpdateField()+Tda7419_WriteReg() path (which always sends TS=0).
   Leave disabled during normal audio operation. */
bit Tda7419_SetTestMode(unsigned char enable, unsigned char mux5bit);  /* mux5bit: D5:D1 test multiplexer selection, 0-31 - see datasheet's signal table */

#endif /* __TDA7419_H__ */
