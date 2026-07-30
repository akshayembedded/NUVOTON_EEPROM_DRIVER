/*----------------------------------------------------------------------------
  I2C.C

  Generic I2C master driver, hardware peripheral mode. Board-specific clock
  divider and timeout are pulled in via I2C.H -> i2c_userconfig.h; nothing
  in this file should need to change when porting to a new board.

  Status codes below are the standard Philips I2C-bus master-mode codes
  (I2STAT) shared by most 8051-family hardware I2C controllers, including
  MS51's I2CON/I2DAT/I2STAT block.
----------------------------------------------------------------------------*/
#include "I2C.H"

#define I2C_BIT_I2CEN   0x40
#define I2C_BIT_STA     0x20
#define I2C_BIT_STO     0x10
#define I2C_BIT_SI      0x08
#define I2C_BIT_AA      0x04

#define I2C_STAT_START          0x08    /* START condition transmitted */
#define I2C_STAT_REP_START      0x10    /* repeated START transmitted */
#define I2C_STAT_SLAW_ACK       0x18    /* SLA+W transmitted, ACK received */
#define I2C_STAT_SLAW_NACK      0x20    /* SLA+W transmitted, NACK received */
#define I2C_STAT_DATA_TX_ACK    0x28    /* data byte transmitted, ACK received */
#define I2C_STAT_DATA_TX_NACK   0x30    /* data byte transmitted, NACK received */
#define I2C_STAT_ARB_LOST       0x38    /* arbitration lost */
#define I2C_STAT_SLAR_ACK       0x40    /* SLA+R transmitted, ACK received */
#define I2C_STAT_SLAR_NACK      0x48    /* SLA+R transmitted, NACK received */
#define I2C_STAT_DATA_RX_ACK    0x50    /* data byte received, ACK returned */
#define I2C_STAT_DATA_RX_NACK   0x58    /* data byte received, NACK returned */

/* Poll SI with a bounded guard - returns 0 (instead of hanging forever) if
   the hardware never signals completion. */
static bit I2C_WaitSI(void)
{
    unsigned int guard = I2C_TIMEOUT_LOOPS;

    while (!(I2CON & I2C_BIT_SI) && --guard)
    {
    }

    return (bit)(guard != 0);
}

void I2C_Init(void)
{
    I2C_CONFIGURE_PINS();

    I2CLK  = I2C_CLK_DIV;
    I2ADDR = 0x00;          /* master-only: this device's own slave address is unused */
    I2CON  = I2C_BIT_I2CEN;
}

bit I2C_Start(void)
{
    I2CON = (I2CON & ~I2C_BIT_STO) | I2C_BIT_STA;
    I2CON &= ~I2C_BIT_SI;

    if (!I2C_WaitSI())
    {
        return 0;
    }

    I2CON &= ~I2C_BIT_STA;

    return (I2STAT == I2C_STAT_START) || (I2STAT == I2C_STAT_REP_START);
}

void I2C_Stop(void)
{
    I2CON = (I2CON & ~I2C_BIT_SI) | I2C_BIT_STO;
    /* STO is cleared by hardware once the stop condition has been sent -
       no status/SI wait defined for this transition. */
}

bit I2C_SendByte(unsigned char dat)
{
    I2DAT = dat;
    I2CON &= ~I2C_BIT_SI;

    if (!I2C_WaitSI())
    {
        return 0;
    }

    return (I2STAT == I2C_STAT_SLAW_ACK)
        || (I2STAT == I2C_STAT_DATA_TX_ACK)
        || (I2STAT == I2C_STAT_SLAR_ACK);
}

unsigned char I2C_ReadByte(bit ack)
{
    if (ack)
    {
        I2CON |= I2C_BIT_AA;
    }
    else
    {
        I2CON &= ~I2C_BIT_AA;
    }

    I2CON &= ~I2C_BIT_SI;
    I2C_WaitSI();

    return I2DAT;
}

/* ---------------------------------------------------------------------- */
bit I2C_WriteReg(unsigned char devAddr7, unsigned char reg, unsigned char dat)
{
    bit ok = 0;

    if (I2C_Start())
    {
        if (I2C_SendByte((unsigned char)(devAddr7 << 1)))
        {
            if (I2C_SendByte(reg))
            {
                ok = I2C_SendByte(dat);
            }
        }
    }

    I2C_Stop();
    return ok;
}

#ifdef I2C_ENABLE_BLOCK_WRITE
bit I2C_WriteBlock(unsigned char devAddr7, unsigned char startReg, unsigned char *pDat, unsigned char len)
{
    unsigned char i;
    bit ok = 0;

    if (I2C_Start())
    {
        if (I2C_SendByte((unsigned char)(devAddr7 << 1)))
        {
            if (I2C_SendByte(startReg))
            {
                ok = 1;

                for (i = 0; i < len; i++)
                {
                    if (!I2C_SendByte(pDat[i]))
                    {
                        ok = 0;
                        break;
                    }
                }
            }
        }
    }

    I2C_Stop();
    return ok;
}
#endif /* I2C_ENABLE_BLOCK_WRITE */

bit I2C_ReadBlock(unsigned char devAddr7, unsigned char startReg, unsigned char *pDat, unsigned char len)
{
    unsigned char i;
    bit ok = 0;

    if (I2C_Start())
    {
        if (I2C_SendByte((unsigned char)(devAddr7 << 1)))
        {
            if (I2C_SendByte(startReg))
            {
                if (I2C_Start())    /* repeated start into read mode */
                {
                    if (I2C_SendByte((unsigned char)((devAddr7 << 1) | 0x01)))
                    {
                        ok = 1;

                        for (i = 0; i < len; i++)
                        {
                            pDat[i] = I2C_ReadByte((bit)(i < (len - 1)));
                        }
                    }
                }
            }
        }
    }

    I2C_Stop();
    return ok;
}

#ifdef I2C_ENABLE_SCAN_BUS
unsigned char I2C_ScanBus(unsigned char *foundAddrs, unsigned char maxFound)
{
    unsigned char addr;
    unsigned char count = 0;

    for (addr = 0x08; addr <= 0x77; addr++)
    {
        if (I2C_Start() && I2C_SendByte((unsigned char)(addr << 1)))
        {
            if (count < maxFound)
            {
                foundAddrs[count] = addr;
            }
            count++;
        }

        I2C_Stop();
    }

    return count;
}
#endif /* I2C_ENABLE_SCAN_BUS */
