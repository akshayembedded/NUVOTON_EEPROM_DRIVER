/*----------------------------------------------------------------------------
  button_userconfig.h

  Per-board configuration for the generic polled/debounced button driver
  (Button.H / Button.C). EDIT THIS FILE when porting to a new board or
  changing the number of buttons.
----------------------------------------------------------------------------*/
#ifndef __BUTTON_USERCONFIG_H__
#define __BUTTON_USERCONFIG_H__

#ifndef __MS51_32K_INCLUDED__
#define __MS51_32K_INCLUDED__
#include "MS51_32K.H"
#endif

sbit BTN_UP   = P2^5;
sbit BTN_DOWN = P2^2;
sbit BTN_SCR  = P1^5;

/* Index constants for Button_IsDown()/Button_WasPressed() - keep in sync
   with the bit order in BUTTON_READ_RAW() below. */
#define BUTTON_IDX_UP     0
#define BUTTON_IDX_DOWN   1
#define BUTTON_IDX_SCR    2

/* Board has external pull-ups on all three buttons, but BTN_DOWN turned
   out to be electrically coupled to ENC_SW through that external pull-up
   wiring (confirmed on hardware). Switched all three buttons to the
   MS51's quasi-bidirectional mode instead of input-only, which enables
   an internal pull-up per pin - each button now has its own guaranteed
   path to VCC independent of the external network. Called once from
   Button_Init(). */
#define BUTTON_CONFIGURE_PINS() \
    do { \
        P1M1 &= ~0x20; P1M2 &= ~0x20;   /* BTN_SCR  P1.5 -> quasi-bidirectional (internal pull-up) */ \
        P2M1 &= ~0x24; P2M2 &= ~0x24;   /* BTN_UP P2.5, BTN_DOWN P2.2 -> quasi-bidirectional (internal pull-up) */ \
    } while (0)

#define BUTTON_COUNT        3     /* must match the number of BTN_x pins below */
#define BUTTON_ACTIVE_LOW   1     /* 1 = pin reads 0 when pressed (pull-up + switch to GND) */

#if BUTTON_ACTIVE_LOW
#define BTN_PRESSED(pin)    ((pin) == 0)
#else
#define BTN_PRESSED(pin)    ((pin) == 1)
#endif

/* Bit i of the result is button i's raw (undebounced) pressed state.
   Add/remove BTN_PRESSED(...) terms here if you change BUTTON_COUNT. */
#define BUTTON_READ_RAW() \
    ((unsigned char)( \
        (BTN_PRESSED(BTN_UP)   ? 0x01 : 0x00) | \
        (BTN_PRESSED(BTN_DOWN) ? 0x02 : 0x00) | \
        (BTN_PRESSED(BTN_SCR)  ? 0x04 : 0x00) ))

/* Button_Poll() must be called on a regular tick (e.g. every 1-2ms) from
   the main loop - this window is in units of Button_Poll() calls. */
#define BUTTON_DEBOUNCE_POLLS   4

#endif /* __BUTTON_USERCONFIG_H__ */
