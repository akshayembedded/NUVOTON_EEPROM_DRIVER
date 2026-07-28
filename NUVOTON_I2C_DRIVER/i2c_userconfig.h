/*----------------------------------------------------------------------------
  i2c_userconfig.h

  Per-board configuration for the generic MS51 hardware I2C master driver
  (I2C.H / I2C.C). EDIT THIS FILE when porting to a new board or MCU.

  MS51's I2C0 pins are chosen by the I2CPX bit in I2CON, not by GPIO
  assignment like the LCD driver's bit-banged pins:
      I2CPX=0 (default): I2C0_SCL = P1.3, I2C0_SDA = P1.4  <- this board
      I2CPX=1:           I2C0_SCL = P0.2, I2C0_SDA = P1.6
  I2C_Init() in I2C.C leaves I2CPX at its default (0), matching this
  board's confirmed wiring on P1.3/P1.4. Do not reuse P1.3/P1.4 for any
  other GPIO function.
----------------------------------------------------------------------------*/
#ifndef __I2C_USERCONFIG_H__
#define __I2C_USERCONFIG_H__

#ifndef __MS51_32K_INCLUDED__
#define __MS51_32K_INCLUDED__
#include "MS51_32K.H"
#endif

/* ---------------------------------------------------------------------------
   I2C clock divider (I2CLK register)
   Sets the SCL frequency as a function of system clock. Confirm the exact
   Fscl = f(SYSCLK, I2CLK) formula in the MS51 datasheet's I2C chapter for
   your part revision, then tune this raw register value to hit your target
   rate (100kHz/400kHz). This value is a conservative starting point, not a
   verified 100kHz/400kHz setting - check with a scope/logic analyzer if
   the exact rate matters.
----------------------------------------------------------------------------*/
#define I2C_CLK_DIV         0x28

/* ---------------------------------------------------------------------------
   Bounded wait guard
   Every I2C bus wait (start/stop/byte ack) is polled with this many loop
   iterations before giving up and returning failure. Without a bound, a
   disconnected device or a stuck SDA/SCL line would hang the CPU forever
   waiting for a hardware flag that will never set.
----------------------------------------------------------------------------*/
#define I2C_TIMEOUT_LOOPS   50000U

/* ---------------------------------------------------------------------------
   Pin electrical mode
   I2C is a wired-AND bus - I2C0_SCL/I2C0_SDA must be open-drain, but the
   MS51 hardware I2C peripheral does not switch this automatically. Without
   it the pins stay in the MS51's default quasi-bidirectional mode and the
   bus will not work (every transaction NACKs/times out). Update this macro
   to match whichever pin pair I2CPX selects in I2C_Init().
----------------------------------------------------------------------------*/
#define I2C_CONFIGURE_PINS() \
    do { \
        P1M1 |= 0x18; P1M2 |= 0x18;   /* P1.3 SCL, P1.4 SDA -> open-drain */ \
    } while (0)

#endif /* __I2C_USERCONFIG_H__ */
