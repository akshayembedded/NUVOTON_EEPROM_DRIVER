/*----------------------------------------------------------------------------
  Encoder.h

  Generic quadrature rotary encoder driver. Sampling is self-driven: once
  Encoder_Init() runs, an internal Timer0 interrupt (see
  ENCODER_TIMER_RELOAD in encoder_userconfig.h) samples A/B (and the
  button, if present) on a fixed schedule - the caller does not poll it.
  Board-specific pins live in encoder_userconfig.h.
----------------------------------------------------------------------------*/
#ifndef __ENCODER_H__
#define __ENCODER_H__

#include "encoder_userconfig.h"

void Encoder_Init(void);

/* Returns net steps (+/-) accumulated since the last call, then resets the
   accumulator to 0. */
int Encoder_GetDelta(void);

#ifdef ENCODER_HAS_BUTTON
bit Encoder_ButtonPressed(void);   /* edge-triggered: true once per debounced press, then auto-clears */
bit Encoder_ButtonDown(void);      /* current debounced level */
#endif

#endif /* __ENCODER_H__ */
