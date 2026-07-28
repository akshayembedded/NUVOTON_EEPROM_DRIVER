/*----------------------------------------------------------------------------
  Tda7419.c

  Every field setter is a read-modify-write against the live register so
  bits this driver isn't confidently mapping (reserved fields, adjacent
  functions packed into the same byte) are preserved rather than clobbered.
----------------------------------------------------------------------------*/
#include "Tda7419.H"

bit Tda7419_WriteReg(unsigned char reg, unsigned char val)
{
    return I2C_WriteReg(TDA7419_I2C_ADDR, reg, val);
}

bit Tda7419_ReadReg(unsigned char reg, unsigned char *val)
{
    return I2C_ReadBlock(TDA7419_I2C_ADDR, reg, val, 1);
}

static bit Tda7419_UpdateField(unsigned char reg, unsigned char mask, unsigned char value)
{
    unsigned char cur;

    if (!Tda7419_ReadReg(reg, &cur))
    {
        return 0;
    }

    cur = (unsigned char)((cur & ~mask) | (value & mask));
    return Tda7419_WriteReg(reg, cur);
}

void Tda7419_Init(void)
{
    /* mute immediately on power-up to avoid a startup pop before the
       caller has set a real source/volume */
    Tda7419_SetMute(1);
}

bit Tda7419_SetInput(unsigned char sourceCode3bit)
{
    return Tda7419_UpdateField(TDA7419_REG_MAIN_SRC, 0x07, sourceCode3bit);
}

bit Tda7419_SetMute(bit mute)
{
    return Tda7419_UpdateField(TDA7419_REG_MUTE_CLK, 0x01, (unsigned char)(mute ? 0x01 : 0x00));
}

bit Tda7419_SetVolumeRaw(unsigned char code7bit)
{
    return Tda7419_UpdateField(TDA7419_REG_VOLUME, 0x7F, code7bit);
}

bit Tda7419_SetBassRaw(unsigned char code5bit)
{
    return Tda7419_UpdateField(TDA7419_REG_BASS, 0x1F, code5bit);
}

bit Tda7419_SetMidRaw(unsigned char code5bit)
{
    return Tda7419_UpdateField(TDA7419_REG_MIDDLE, 0x1F, code5bit);
}

bit Tda7419_SetTrebleRaw(unsigned char code5bit)
{
    return Tda7419_UpdateField(TDA7419_REG_TREBLE, 0x1F, code5bit);
}
