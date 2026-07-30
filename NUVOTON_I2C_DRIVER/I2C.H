/*----------------------------------------------------------------------------
  I2C.H

  Generic I2C master driver using the MS51-family hardware I2C peripheral
  (I2CON/I2DAT/I2STAT/I2ADDR/I2CLK). Implements the standard Philips-style
  I2C-bus status-code state machine (the same status codes used across most
  8051-family hardware I2C controllers).

  This file and I2C.C are board-agnostic - do not edit them to port to a
  new board. All board-specific details (MCU header, clock divider, wait
  timeout) live in i2c_userconfig.h.
----------------------------------------------------------------------------*/
#ifndef __I2C_H__
#define __I2C_H__

#include "i2c_userconfig.h"

#if !defined(I2C_CLK_DIV)
#error "i2c_userconfig.h must define I2C_CLK_DIV"
#endif

#if !defined(I2C_TIMEOUT_LOOPS)
#error "i2c_userconfig.h must define I2C_TIMEOUT_LOOPS"
#endif

/* ---- low-level bus primitives ------------------------------------------ */
void I2C_Init(void);
bit  I2C_Start(void);
void I2C_Stop(void);
bit  I2C_SendByte(unsigned char dat);
unsigned char I2C_ReadByte(bit ack);

/* ---- register-oriented convenience API ---------------------------------
   devAddr7 is the 7-bit slave address (unshifted, e.g. 0x44) - the R/W bit
   is added internally. All return 1 on success (every expected ACK
   received within the timeout), 0 on any NACK/timeout/bus error. */
bit I2C_WriteReg(unsigned char devAddr7, unsigned char reg, unsigned char dat);
bit I2C_ReadBlock(unsigned char devAddr7, unsigned char startReg, unsigned char *pDat, unsigned char len);

/* I2C_WriteBlock and I2C_ScanBus are optional extras, opt-in via
   I2C_ENABLE_BLOCK_WRITE / I2C_ENABLE_SCAN_BUS (define in
   i2c_userconfig.h before this header is first included). On an 8051
   target with only 128 bytes of DATA space, a compiled-but-uncalled
   function still costs DATA - Keil's linker only overlays (reuses)
   locals between functions it can prove are actually called, so dead
   code's locals sit at fixed, unshared addresses and can overflow DATA
   on a project that doesn't need these. */
#ifdef I2C_ENABLE_BLOCK_WRITE
bit I2C_WriteBlock(unsigned char devAddr7, unsigned char startReg, unsigned char *pDat, unsigned char len);
#endif

#ifdef I2C_ENABLE_SCAN_BUS
/* ---- bus scan ------------------------------------------------------------
   Probes every 7-bit address in the standard scan range (0x08-0x77;
   0x00-0x07 and 0x78-0x7F are reserved by the I2C-bus spec) with a bare
   SLA+W and looks for an ACK. Addresses that ACK are written into
   foundAddrs (up to maxFound entries - extras are still counted but not
   stored). Returns the total number of devices found. */
unsigned char I2C_ScanBus(unsigned char *foundAddrs, unsigned char maxFound);
#endif

#endif /* __I2C_H__ */
