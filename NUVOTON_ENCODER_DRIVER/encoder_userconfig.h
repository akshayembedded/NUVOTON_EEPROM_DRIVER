/*----------------------------------------------------------------------------
  encoder_userconfig.h

  Per-board configuration for the generic polled quadrature encoder driver
  (Encoder.H / Encoder.C). EDIT THIS FILE when porting to a new board.
----------------------------------------------------------------------------*/
#ifndef __ENCODER_USERCONFIG_H__
#define __ENCODER_USERCONFIG_H__

#ifndef __MS51_32K_INCLUDED__
#define __MS51_32K_INCLUDED__
#include "MS51_32K.H"
#endif

/* Quadrature A/B channel pins - any bit-addressable GPIO pin (they do not
   need to share a port - A and B are read and combined independently). */
sbit ENC_A  = P3^0;
sbit ENC_B  = P1^7;

/* Comment out if this encoder has no integrated push-button. */
#define ENCODER_HAS_BUTTON
sbit ENC_SW = P2^1;   /* doubles as the "MENU" button in the UI */
#define ENCODER_BUTTON_ACTIVE_LOW   1   /* 1 = switch pulls the pin low when pressed */

/* Board has external pull-ups on ENC_A/ENC_B, kept as input-only
   (floating, no internal pull-up) for those two. ENC_SW turned out to be
   electrically coupled to BTN_DOWN through the external pull-up wiring
   (confirmed on hardware: releasing BTN_DOWN made ENC_SW's pin read as
   pressed even though they're on fully independent debounce logic in
   software) - switched to the MS51's quasi-bidirectional mode instead,
   which enables an internal pull-up, so ENC_SW no longer depends on that
   external network at all. Called once from Encoder_Init().

   P2M1/P2M2 alias TMOD/TL0's addresses (0x89/0x8A) on SFR Page 0 -
   Nuvoton puts P2M1/P2M2 on SFR Page 1 instead at those same addresses
   (MS51 TRM "SFR Page Selection", register SFRS at 0x91). Without
   switching to page 1 first, this write never reaches Port 2's mode
   register - it silently corrupts Timer0's TMOD/TL0 instead. This
   didn't visibly break anything here only because Encoder_Init() sets up
   Timer0 *after* this macro runs, overwriting the corruption - but it
   did mean ENC_SW's pin was never actually put into quasi-bidirectional
   mode, so the BTN_DOWN-coupling fix described above never really took
   effect either. SFRS is TA-protected, hence TA=0xAA/0x55 before each
   write - see the TRM's documented page-switch sequence. */
#ifdef ENCODER_HAS_BUTTON
#define ENCODER_CONFIGURE_PINS() \
    do { \
        P3M1 |= 0x01; P3M2 &= ~0x01;         /* ENC_A  P3.0 -> input-only */ \
        P1M1 |= 0x80; P1M2 &= ~0x80;         /* ENC_B  P1.7 -> input-only */ \
        TA = 0xAA; TA = 0x55; SFRS = 0x01;   /* switch to SFR page 1 for P2M1/P2M2 */ \
        P2M1 &= ~0x02; P2M2 &= ~0x02;        /* ENC_SW P2.1 -> quasi-bidirectional (internal pull-up) */ \
        TA = 0xAA; TA = 0x55; SFRS = 0x00;   /* back to page 0 - TMOD/TCON/etc. need this to resolve normally */ \
    } while (0)
#else
#define ENCODER_CONFIGURE_PINS() \
    do { \
        P3M1 |= 0x01; P3M2 &= ~0x01;   /* ENC_A P3.0 -> input-only */ \
        P1M1 |= 0x80; P1M2 &= ~0x80;   /* ENC_B P1.7 -> input-only */ \
    } while (0)
#endif

/* Sampling ENC_A/ENC_B from the main loop (once per iteration) turned out
   to be inconsistent: whenever an adjustment redraws the LCD or writes to
   the TDA7419 over I2C, that iteration runs long, so several real
   quadrature transitions can pass unsampled (undercounting - takes extra
   clicks to register a step) while quiet stretches poll tightly enough to
   pick up A/B contact bounce (overcounting - a step registers early). To
   get a fixed, jitter-free sample rate regardless of what the main loop is
   doing, Encoder_Init() instead sets up Timer0 to fire an interrupt every
   ENCODER_POLL_PERIOD_MS and samples A/B (and ENC_SW) from that ISR - see
   ENCODER_TIMER_RELOAD below. The debounce window below is in units of
   those timer ticks, not main-loop iterations. */
#define ENCODER_BUTTON_DEBOUNCE_POLLS   4

/* ---------------------------------------------------------------------------
   Timer0-driven sampling rate
   Assumes Timer0 is left in its power-on-reset clock mode (CKCON.T0M = 0,
   the standard 8051-compatible Fsys/12 divide) rather than switched to this
   1T core's faster 1T timer mode - confirm against the MS51PC0AE datasheet's
   Timer chapter if CKCON is ever touched elsewhere in this project, since
   that would change the reload value below.
   ENCODER_MCU_CLOCK_HZ must match this board's Fsys (same value as
   LCD_MCU_CLOCK_HZ in lcd_userconfig.h - kept separate so this driver
   doesn't depend on the LCD driver's config).
----------------------------------------------------------------------------*/
#define ENCODER_MCU_CLOCK_HZ      24000000UL
#define ENCODER_POLL_PERIOD_MS    1

#define ENCODER_TIMER_RELOAD \
    ((unsigned int)(65536UL - ((ENCODER_MCU_CLOCK_HZ / 12UL / 1000UL) * ENCODER_POLL_PERIOD_MS)))

/* This is a standard mechanical detent encoder: one physical click walks
   the quadrature state through a full A/B cycle, i.e. 4 counts from
   qtable[] per detent. Reporting the raw count from Encoder_GetDelta()
   made one click move volume/tone by 4 instead of 1 - this divides it
   back down to one step per detent. Change to 2 if a given board's
   encoder instead lands on a detent every half-cycle. */
#define ENCODER_COUNTS_PER_DETENT   4

#endif /* __ENCODER_USERCONFIG_H__ */
