/*----------------------------------------------------------------------------
  Eeprom.h

  EEPROM-emulation driver for MS51's Data Flash, accessed via IAP
  (In-Application Programming). MS51 has no true byte-addressable EEPROM -
  Data Flash is a page-aligned (128-byte) region carved out of the top of
  APROM and must be erased a whole page at a time. This driver hides that
  behind a byte-offset read/write API, doing a read-modify-erase-write of
  the affected page(s) under the hood.

  *** IMPORTANT - READ BEFORE USE ***
  Data Flash is not a separate memory from your program's flash - it is a
  region of APROM that the Config Bytes (set via the Nu-Link/ICP
  programming utility - Project Options -> Utilities in Keil, NOT in this
  source file) mark as reserved for data instead of code. Before using
  this driver:
    1. Reserve a Data Flash region in the Config Bytes matching
       EEPROM_BASE_ADDR below (must be 128-byte page aligned).
    2. Shrink the linker's code range (Options for Target -> Target ->
       IROM range, currently 0-0x7FFF for this 32K part) so it stops at
       EEPROM_BASE_ADDR-1, e.g. IROM(0-0x7F7F) to reserve the last page.
  If these don't match, Eeprom_WriteBlock() will erase a page that the
  linker also placed program code in, corrupting your firmware.
----------------------------------------------------------------------------*/
#ifndef __EEPROM_H__
#define __EEPROM_H__

#ifndef __MS51_32K_INCLUDED__
#define __MS51_32K_INCLUDED__
#include "MS51_32K.H"
#endif

/* Last 128-byte page of a 32KB (0x8000) part - VERIFY this matches the
   Data Flash region you actually reserved in the Config Bytes. */
#ifndef EEPROM_BASE_ADDR
#define EEPROM_BASE_ADDR    0x7F80U
#endif

#define EEPROM_PAGE_SIZE    128U

/* addr is a byte offset from EEPROM_BASE_ADDR, not an absolute address. */
void Eeprom_ReadBlock(unsigned int addr, unsigned char *pDat, unsigned char len);
bit  Eeprom_WriteBlock(unsigned int addr, unsigned char *pDat, unsigned char len);

#endif /* __EEPROM_H__ */
