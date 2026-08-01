/*----------------------------------------------------------------------------
  Encoder.c

  Table-based quadrature decoder: indexes by (previous 2-bit AB state,
  current 2-bit AB state) and yields -1/0/+1. Invalid/no-change
  transitions (including bounce) resolve to 0, so noisy edges are simply
  ignored rather than mis-counted.
----------------------------------------------------------------------------*/
#include "Encoder.H"

static const signed char qtable[16] = {
     0, -1, +1,  0,
    +1,  0,  0, -1,
    -1,  0,  0, +1,
     0, +1, -1,  0
};

static unsigned char encOldState;
static int encAccum;

#ifdef ENCODER_HAS_BUTTON
static unsigned char btnDebounceCount;
static bit btnLevel;
static bit btnEdgeFlag;
#endif

void Encoder_Init(void)
{
    ENCODER_CONFIGURE_PINS();

    encOldState = (unsigned char)(((unsigned char)(ENC_A ? 1 : 0) << 1) | (unsigned char)(ENC_B ? 1 : 0));
    encAccum = 0;

#ifdef ENCODER_HAS_BUTTON
    btnDebounceCount = 0;
    btnLevel = 0;
    btnEdgeFlag = 0;
#endif
}

void Encoder_Poll(void)
{
    unsigned char newState = (unsigned char)(((unsigned char)(ENC_A ? 1 : 0) << 1) | (unsigned char)(ENC_B ? 1 : 0));

    encAccum += qtable[(unsigned char)((encOldState << 2) | newState)];
    encOldState = newState;

#ifdef ENCODER_HAS_BUTTON
    {
        bit rawPressed;

#if ENCODER_BUTTON_ACTIVE_LOW
        rawPressed = (bit)(ENC_SW == 0);
#else
        rawPressed = (bit)(ENC_SW == 1);
#endif

        if (rawPressed == btnLevel)
        {
            btnDebounceCount = 0;
        }
        else if (++btnDebounceCount >= ENCODER_BUTTON_DEBOUNCE_POLLS)
        {
            btnLevel = rawPressed;
            btnDebounceCount = 0;

            if (btnLevel)
            {
                btnEdgeFlag = 1;
            }
        }
    }
#endif
}

int Encoder_GetDelta(void)
{
    /* encAccum holds raw qtable[] counts (4 per detent on a standard
       mechanical encoder - see ENCODER_COUNTS_PER_DETENT). Only whole
       detents are reported; any leftover count stays in encAccum so a
       detent split across two poll windows isn't lost or double-counted. */
    int detents = (int)(encAccum / ENCODER_COUNTS_PER_DETENT);
    encAccum -= detents * ENCODER_COUNTS_PER_DETENT;
    return detents;
}

#ifdef ENCODER_HAS_BUTTON
bit Encoder_ButtonPressed(void)
{
    bit p = btnEdgeFlag;
    btnEdgeFlag = 0;
    return p;
}

bit Encoder_ButtonDown(void)
{
    return btnLevel;
}
#endif
