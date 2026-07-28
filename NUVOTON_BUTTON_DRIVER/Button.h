/*----------------------------------------------------------------------------
  Button.h

  Generic *polled*, debounced button driver for up to 8 buttons packed
  into a single-byte state mask. Board-specific pin count/map lives in
  button_userconfig.h.
----------------------------------------------------------------------------*/
#ifndef __BUTTON_H__
#define __BUTTON_H__

#include "button_userconfig.h"

#if !defined(BUTTON_COUNT)
#error "button_userconfig.h must define BUTTON_COUNT"
#endif

#if (BUTTON_COUNT < 1) || (BUTTON_COUNT > 8)
#error "BUTTON_COUNT must be between 1 and 8 (packed into a single byte bitmask)"
#endif

void Button_Init(void);

/* Call on a regular tick (e.g. every 1-2ms) - samples all buttons once and
   updates debounced state. */
void Button_Poll(void);

bit Button_IsDown(unsigned char idx);       /* current debounced level, idx = 0..BUTTON_COUNT-1 */
bit Button_WasPressed(unsigned char idx);   /* edge-triggered: true once per debounced press, auto-clears */

#endif /* __BUTTON_H__ */
