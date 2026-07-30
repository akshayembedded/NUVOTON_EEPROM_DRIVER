/*----------------------------------------------------------------------------
  Tda7419.h

  Driver for the ST TDA7419 3-band car-audio processor over I2C (built on
  top of the NUVOTON_I2C_DRIVER module). Register map and field widths
  below are taken from the TDA7419's public register description (also
  cross-checked against the mainline Linux ASoC driver for this chip):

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
  silently muted. */

  *** MUTE_CLK bit 0 polarity (datasheet Table 10) ***
  0 = mute ON, 1 = mute OFF - the opposite of what you'd guess. POR
  (0xFE, bit0=0) therefore boots muted. Tda7419_SetMute()'s own parameter
  uses the intuitive "1 = mute" convention and inverts internally - see
  its implementation in Tda7419.c for why this matters (an earlier
  version of this file wrote the bit un-inverted, so every unmute call
  was silently muting instead).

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
bit Tda7419_SetInput(unsigned char sourceCode3bit);     /* MAIN_SRC bits 0-2, 0-7 - see datasheet for IN1..IN4 code table */
bit Tda7419_SetMute(bit mute);                           /* MUTE_CLK bit 0 - mute(1)=muted, mute(0)=unmuted from the caller's side; the on-wire bit is inverted (0=on/1=off per datasheet Table 10), inversion handled inside Tda7419.c */
/* SECOND_SRC bit 7: 0 = rear speaker output sources from MAIN_SRC (same
   as front), 1 = from the SECOND_SRC selector. Resets to 1 (second) with
   SECOND_SRC's own select bits reset to a mute code, so rear stays silent
   until either this is cleared or SECOND_SRC is configured - Tda7419_Init()
   clears it so rear defaults to following Main like front does. */
bit Tda7419_SetRearSource(bit useSecondSource);
bit Tda7419_SetVolumeRaw(unsigned char code7bit);        /* VOLUME bits 0-6, 0-127 */
bit Tda7419_SetBassRaw(unsigned char code5bit);          /* BASS bits 0-4, 0-31 */
bit Tda7419_SetMidRaw(unsigned char code5bit);           /* MIDDLE bits 0-4, 0-31 */
bit Tda7419_SetTrebleRaw(unsigned char code5bit);        /* TREBLE bits 0-4, 0-31 */
bit Tda7419_SetLoudnessRaw(unsigned char code4bit);      /* LOUDNESS bits 0-3, 0-15 */

/* Speaker-output attenuators (final gain stage before the physical
   outputs - see the reset-condition note above). code7bit uses the same
   scale as VOLUME: 0=+0dB, 1-15=+1..+15dB boost, 16=-0dB, 17-95=-1..-79dB,
   96-127=MUTE (see the dB-mapping note above - top two bits both set
   means silent, not just very attenuated). */
bit Tda7419_SetAttFrontLeftRaw(unsigned char code7bit);   /* ATT_LF bits 0-6, 0-127 */
bit Tda7419_SetAttFrontRightRaw(unsigned char code7bit);  /* ATT_RF bits 0-6, 0-127 */
bit Tda7419_SetAttRearLeftRaw(unsigned char code7bit);    /* ATT_LR bits 0-6, 0-127 */
bit Tda7419_SetAttRearRightRaw(unsigned char code7bit);   /* ATT_RR bits 0-6, 0-127 */
bit Tda7419_SetAttSubRaw(unsigned char code7bit);         /* ATT_SUB bits 0-6, 0-127 */
bit Tda7419_SetMixingLevelRaw(unsigned char code7bit);    /* MIXING_LEVEL bits 0-6, 0-127 */

#endif /* __TDA7419_H__ */
