/*----------------------------------------------------------------------------
  Button.c

  Per-button debounce: a button's debounced state only flips once its raw
  reading has been stable and different from the current debounced state
  for BUTTON_DEBOUNCE_POLLS consecutive polls.
----------------------------------------------------------------------------*/
#include "Button.H"

static unsigned char debouncedState;
static unsigned char pressEdgeFlags;
static unsigned char debounceCount[BUTTON_COUNT];

void Button_Init(void)
{
    unsigned char i;

    BUTTON_CONFIGURE_PINS();

    debouncedState = 0;
    pressEdgeFlags = 0;

    for (i = 0; i < BUTTON_COUNT; i++)
    {
        debounceCount[i] = 0;
    }
}

void Button_Poll(void)
{
    unsigned char raw = BUTTON_READ_RAW();
    unsigned char i;
    unsigned char mask = 0x01;

    for (i = 0; i < BUTTON_COUNT; i++)
    {
        bit rawDown = (bit)((raw & mask) != 0);
        bit curDown = (bit)((debouncedState & mask) != 0);

        if (rawDown == curDown)
        {
            debounceCount[i] = 0;
        }
        else if (++debounceCount[i] >= BUTTON_DEBOUNCE_POLLS)
        {
            debounceCount[i] = 0;

            if (rawDown)
            {
                debouncedState |= mask;
                pressEdgeFlags |= mask;
            }
            else
            {
                debouncedState &= (unsigned char)~mask;
            }
        }

        mask <<= 1;
    }
}

bit Button_IsDown(unsigned char idx)
{
    return (bit)((debouncedState & (unsigned char)(1 << idx)) != 0);
}

bit Button_WasPressed(unsigned char idx)
{
    unsigned char mask = (unsigned char)(1 << idx);
    bit p = (bit)((pressEdgeFlags & mask) != 0);

    pressEdgeFlags &= (unsigned char)~mask;
    return p;
}
