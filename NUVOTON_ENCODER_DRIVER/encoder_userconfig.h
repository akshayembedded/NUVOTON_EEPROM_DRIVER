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
   external network at all. Called once from Encoder_Init(). */
#ifdef ENCODER_HAS_BUTTON
#define ENCODER_CONFIGURE_PINS() \
    do { \
        P3M1 |= 0x01; P3M2 &= ~0x01;    /* ENC_A  P3.0 -> input-only */ \
        P1M1 |= 0x80; P1M2 &= ~0x80;    /* ENC_B  P1.7 -> input-only */ \
        P2M1 &= ~0x02; P2M2 &= ~0x02;   /* ENC_SW P2.1 -> quasi-bidirectional (internal pull-up) */ \
    } while (0)
#else
#define ENCODER_CONFIGURE_PINS() \
    do { \
        P3M1 |= 0x01; P3M2 &= ~0x01;   /* ENC_A P3.0 -> input-only */ \
        P1M1 |= 0x80; P1M2 &= ~0x80;   /* ENC_B P1.7 -> input-only */ \
    } while (0)
#endif

/* Encoder_Poll() must be called on a regular tick (e.g. every 1-2ms) from
   the main loop - this is a *polled* driver by design (no external
   interrupts used, matching this board's wiring). The debounce window
   below is in units of Encoder_Poll() calls, not milliseconds. */
#define ENCODER_BUTTON_DEBOUNCE_POLLS   4

/* This is a standard mechanical detent encoder: one physical click walks
   the quadrature state through a full A/B cycle, i.e. 4 counts from
   qtable[] per detent. Reporting the raw count from Encoder_GetDelta()
   made one click move volume/tone by 4 instead of 1 - this divides it
   back down to one step per detent. Change to 2 if a given board's
   encoder instead lands on a detent every half-cycle. */
#define ENCODER_COUNTS_PER_DETENT   4

#endif /* __ENCODER_USERCONFIG_H__ */
