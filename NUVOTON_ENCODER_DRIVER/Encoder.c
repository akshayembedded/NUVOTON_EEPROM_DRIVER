/*----------------------------------------------------------------------------
  Encoder.c

  Table-based quadrature decoder: indexes by (previous 2-bit AB state,
  current 2-bit AB state) and yields -1/0/+1. Invalid/no-change
  transitions (including bounce) resolve to 0, so noisy edges are simply
  ignored rather than mis-counted.

  Sampling is driven by a Timer0 interrupt (see ENCODER_TIMER_RELOAD in
  encoder_userconfig.h) rather than by the caller's main loop, so it runs
  at a fixed rate no matter how long other work (LCD/I2C writes, etc.)
  takes in a given main-loop iteration. Because of that, encAccum is
  shared between interrupt context (Encoder_Poll, via the ISR) and normal
  context (Encoder_GetDelta) - Encoder_GetDelta briefly disables the
  Timer0 interrupt while it touches encAccum so it never reads/writes it
  mid-update from the ISR.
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

    /* Timer0, mode 1 (16-bit timer, manually reloaded on each overflow -
       see the ISR below). State above must be initialized before TR0
       starts the timer, since the ISR touches it on the very first tick.
       Clear Timer0's whole nibble (GATE0/C-T0/M1/M0) first, leaving
       Timer1's untouched, then set mode 1 - split into two statements
       (instead of one "(TMOD & 0xF0) | 0x01") so each half is a separate
       step to single-step through/inspect on a debugger. */
    TMOD &= 0xF0;
    TMOD |= 0x01;
    TL0 = (unsigned char)(ENCODER_TIMER_RELOAD & 0xFF);
    TH0 = (unsigned char)(ENCODER_TIMER_RELOAD >> 8);
    ET0 = 1;
    EA  = 1;
    TR0 = 1;
}

static void Encoder_Poll(void)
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

/* Timer0 overflow - fixed-rate tick that drives Encoder_Poll(), independent
   of whatever the main loop is doing (see the file header comment). Mode 1
   has no auto-reload, so TL0/TH0 are reloaded here on every tick; TF0 is
   cleared by hardware on interrupt entry. */
void Encoder_Timer0_ISR(void) interrupt 1
{
    TL0 = (unsigned char)(ENCODER_TIMER_RELOAD & 0xFF);
    TH0 = (unsigned char)(ENCODER_TIMER_RELOAD >> 8);
    Encoder_Poll();
}

int Encoder_GetDelta(void)
{
    /* encAccum holds raw qtable[] counts (4 per detent on a standard
       mechanical encoder - see ENCODER_COUNTS_PER_DETENT). Only whole
       detents are reported; any leftover count stays in encAccum so a
       detent split across two poll windows isn't lost or double-counted.
       ET0 is held off for this whole read-modify-write since encAccum is
       also written by the Timer0 ISR - without this, a tick landing
       mid-update here could tear or lose a count. */
    int detents;

    ET0 = 0;
    detents = (int)(encAccum / ENCODER_COUNTS_PER_DETENT);
    encAccum = (int)(encAccum - detents * ENCODER_COUNTS_PER_DETENT);
    ET0 = 1;

    return detents;
}

#ifdef ENCODER_HAS_BUTTON
bit Encoder_ButtonPressed(void)
{
    /* Same read-then-clear race as Encoder_GetDelta(): without pausing
       ET0, an ISR tick between the read and the clear could set
       btnEdgeFlag for a new press and have it wiped out below, silently
       dropping that press. */
    bit p;

    ET0 = 0;
    p = btnEdgeFlag;
    btnEdgeFlag = 0;
    ET0 = 1;

    return p;
}

bit Encoder_ButtonDown(void)
{
    return btnLevel;
}
#endif
