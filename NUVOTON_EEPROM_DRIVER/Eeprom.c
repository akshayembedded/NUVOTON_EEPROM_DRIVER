/*----------------------------------------------------------------------------
  Eeprom.c

  IAP-based Data Flash read/write. The TA (Timed Access) unlock sequence,
  CHPCON.IAPEN, IAPUEN.APUEN, IAPTRG.IAPGO and the page-erase/byte-program
  command codes below follow Nuvoton's own MS51 IAP sample driver.
----------------------------------------------------------------------------*/
#include "Eeprom.H"

#define IAP_CMD_BYTE_PROGRAM   0x21
#define IAP_CMD_PAGE_ERASE     0x22

static unsigned char xdata eeprom_page_buf[EEPROM_PAGE_SIZE];

/* Unlock and enable IAP on Data Flash/APROM. Every write to a
   TA-protected register must happen within a few cycles of the 0xAA/0x55
   sequence, with interrupts held off so nothing else lands in between. */
static void Eeprom_EnableIAP(void)
{
    bit savedEA;

    SFRS = 0;
    savedEA = EA;
    EA = 0;
    TA = 0xAA;
    TA = 0x55;
    CHPCON |= 0x01;         /* CHPCON.IAPEN */
    EA = savedEA;

    savedEA = EA;
    EA = 0;
    TA = 0xAA;
    TA = 0x55;
    IAPUEN |= 0x01;         /* IAPUEN.APUEN */
    EA = savedEA;
}

static void Eeprom_DisableIAP(void)
{
    bit savedEA;

    savedEA = EA;
    EA = 0;
    TA = 0xAA;
    TA = 0x55;
    IAPUEN &= 0xFE;
    EA = savedEA;

    SFRS = 0;
    savedEA = EA;
    EA = 0;
    TA = 0xAA;
    TA = 0x55;
    CHPCON &= 0xFE;
    EA = savedEA;
}

static void Eeprom_IAPTrigger(void)
{
    bit savedEA;

    SFRS = 0;
    savedEA = EA;
    EA = 0;
    TA = 0xAA;
    TA = 0x55;
    IAPTRG |= 0x01;         /* IAPTRG.IAPGO - blocks until the operation completes */
    EA = savedEA;
}

/* Erase+rewrite the single page containing addr with pDat merged in at the
   right offset, preserving the rest of the page. Returns the number of
   bytes actually written (<= len, clipped to not cross a page boundary) so
   the caller can loop for multi-page writes. */
static unsigned char Eeprom_WriteOnePage(unsigned int addr, const unsigned char *pDat, unsigned char len)
{
    unsigned char i, offset, roomInPage;
    unsigned char code *pCode;
    unsigned int pageBase;

    offset = (unsigned char)(addr & (EEPROM_PAGE_SIZE - 1));
    roomInPage = (unsigned char)(EEPROM_PAGE_SIZE - offset);

    if (len > roomInPage)
    {
        len = roomInPage;
    }

    pageBase = addr & ~(unsigned int)(EEPROM_PAGE_SIZE - 1);
    pCode = (unsigned char code *)pageBase;

    for (i = 0; i < EEPROM_PAGE_SIZE; i++)
    {
        eeprom_page_buf[i] = pCode[i];
    }

    for (i = 0; i < len; i++)
    {
        eeprom_page_buf[offset + i] = pDat[i];
    }

    Eeprom_EnableIAP();

    IAPAL = (unsigned char)(pageBase & 0xFF);
    IAPAH = (unsigned char)(pageBase >> 8);
    IAPFD = 0xFF;
    IAPCN = IAP_CMD_PAGE_ERASE;
    Eeprom_IAPTrigger();

    IAPCN = IAP_CMD_BYTE_PROGRAM;

    for (i = 0; i < EEPROM_PAGE_SIZE; i++)
    {
        IAPAL = (unsigned char)((pageBase + i) & 0xFF);
        IAPAH = (unsigned char)((pageBase + i) >> 8);
        IAPFD = eeprom_page_buf[i];
        Eeprom_IAPTrigger();
    }

    Eeprom_DisableIAP();

    return len;
}

/* ---------------------------------------------------------------------- */
void Eeprom_ReadBlock(unsigned int addr, unsigned char *pDat, unsigned char len)
{
    unsigned char i;
    unsigned char code *pCode = (unsigned char code *)(EEPROM_BASE_ADDR + addr);

    for (i = 0; i < len; i++)
    {
        pDat[i] = pCode[i];
    }
}

bit Eeprom_WriteBlock(unsigned int addr, unsigned char *pDat, unsigned char len)
{
    unsigned int absAddr = EEPROM_BASE_ADDR + addr;
    unsigned char written;

    while (len > 0)
    {
        written = Eeprom_WriteOnePage(absAddr, pDat, len);

        if (written == 0)      /* should not happen; avoids ever looping forever */
        {
            return 0;
        }

        absAddr += written;
        pDat    += written;
        len     -= written;
    }

    return 1;
}
