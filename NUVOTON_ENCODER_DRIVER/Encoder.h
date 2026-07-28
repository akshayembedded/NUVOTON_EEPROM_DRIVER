/*----------------------------------------------------------------------------
  Encoder.h

  Generic *polled* quadrature rotary encoder driver (no external
  interrupts - Encoder_Poll() must be called on a regular tick from the
  main loop). Board-specific pins live in encoder_userconfig.h.
----------------------------------------------------------------------------*/
#ifndef __ENCODER_H__
#define __ENCODER_H__

#include "encoder_userconfig.h"

void Encoder_Init(void);

/* Call on a regular tick (e.g. every 1-2ms) - samples A/B (and the button,
   if present) once and updates internal state. */
void Encoder_Poll(void);

/* Returns net steps (+/-) accumulated since the last call, then resets the
   accumulator to 0. */
int Encoder_GetDelta(void);

#ifdef ENCODER_HAS_BUTTON
bit Encoder_ButtonPressed(void);   /* edge-triggered: true once per debounced press, then auto-clears */
bit Encoder_ButtonDown(void);      /* current debounced level */
#endif

#endif /* __ENCODER_H__ */
