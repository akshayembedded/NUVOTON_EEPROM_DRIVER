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
      0x04 TREBLE       - gain (bits 0-4), center freq (bit 5), ref output select (bit 7)
      0x05 MIDDLE       - gain (bits 0-4), Q factor (bit 5), soft step (bit 7)
      0x06 BASS         - gain (bits 0-4), Q factor (bit 5), soft step (bit 7)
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

  *** The exact dB-to-register-code table for VOLUME/TREBLE/MIDDLE/BASS
  could not be verified against ST's datasheet in this session (PDF fetch
  failed). SetXxxRaw() functions below take the raw register field value
  directly - confirm the dB mapping in the TDA7419 datasheet's register
  tables before assuming a specific raw code equals a specific dB level. ***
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

/* Raw register access - always safe regardless of field-mapping certainty. */
bit Tda7419_WriteReg(unsigned char reg, unsigned char val);
bit Tda7419_ReadReg(unsigned char reg, unsigned char *val);

/* Field-level convenience wrappers - each does a read-modify-write so
   bits outside the field described above (reserved/other functions in
   the same register) are left untouched. */
bit Tda7419_SetInput(unsigned char sourceCode3bit);     /* MAIN_SRC bits 0-2, 0-7 - see datasheet for IN1..IN4 code table */
bit Tda7419_SetMute(bit mute);                           /* MUTE_CLK bit 0 */
bit Tda7419_SetVolumeRaw(unsigned char code7bit);        /* VOLUME bits 0-6, 0-127 */
bit Tda7419_SetBassRaw(unsigned char code5bit);          /* BASS bits 0-4, 0-31 */
bit Tda7419_SetMidRaw(unsigned char code5bit);           /* MIDDLE bits 0-4, 0-31 */
bit Tda7419_SetTrebleRaw(unsigned char code5bit);        /* TREBLE bits 0-4, 0-31 */

#endif /* __TDA7419_H__ */
