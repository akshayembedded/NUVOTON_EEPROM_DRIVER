# TDA7419 Complete Configuration Reference

Source: STMicroelectronics TDA7419 datasheet, *3-band car audio processor*.

This document lists every documented I2C-programmable configuration in the TDA7419, including normal audio controls, routing, spectrum-analyzer controls, subaddress flags, reset behavior, and factory test selections.

## 1. I2C interface

| Item | Value |
|---|---|
| 7-bit I2C address | `0x44` |
| Write address byte | `0x88` |
| Read address byte | `0x89` |
| Maximum clock rate | 500 kbit/s |
| Logic compatibility | 3.3 V compatible |
| Readback | Main-channel soft-mute activity/status |

### 1.1 Subaddress byte

```text
D7       D6       D5       D4:D0
TS       AZ       AI       Register address
```

| Bit | Function | `0` | `1` |
|---|---|---|---|
| D7 | TS - test mode | Off | On |
| D6 | AZ - AutoZero remain | Off | On; retain previous AutoZero value |
| D5 | AI - auto increment | Off | On; advance to the next register after each data byte |
| D4:D0 | Register address | Selects register `0x00` through `0x11` | - |

Normally, changing the main source starts an AutoZero operation that takes up to approximately 0.3 ms. The audio is temporarily muted during alignment. Setting `AZ=1` prevents a new alignment and retains the old correction value. This is useful during an I2C refresh that does not actually change the source.

### 1.2 Read/transmission mode

When the device is read, bit 0 reports the main-channel soft-mute activity:

| Read bit | Meaning |
|---|---|
| SM = `1` | Main-channel soft-mute action is active |
| SM = `0` | Soft-mute action is not active |

The read value is automatically updated after every acknowledge, so reading may continue without sending a new chip address.

## 2. Register map

| Decimal | Hex | Register |
|---:|---:|---|
| 0 | `0x00` | Main source selector |
| 1 | `0x01` | Main loudness |
| 2 | `0x02` | Soft-mute / clock generator |
| 3 | `0x03` | Main volume |
| 4 | `0x04` | Treble filter |
| 5 | `0x05` | Middle filter |
| 6 | `0x06` | Bass filter |
| 7 | `0x07` | Second source selector |
| 8 | `0x08` | Subwoofer / middle / bass configuration |
| 9 | `0x09` | Mixing / gain effect |
| 10 | `0x0A` | Left-front speaker attenuator |
| 11 | `0x0B` | Right-front speaker attenuator |
| 12 | `0x0C` | Left-rear speaker attenuator |
| 13 | `0x0D` | Right-rear speaker attenuator |
| 14 | `0x0E` | Mixing-level control |
| 15 | `0x0F` | Subwoofer attenuator |
| 16 | `0x10` | Spectrum analyzer / clock source / coupling mode |
| 17 | `0x11` | Audio processor testing |

## 3. Register `0x00` - Main source selector

```text
D7           D6:D3          D2:D0
AutoZero     Input gain     Source
```

### Source selection - D2:D0

| D2:D0 | Selection |
|---|---|
| `000` | QD/SE pins in quasi-differential mode |
| `001` | SE1 stereo input |
| `010` | SE2 stereo input |
| `011` | SE3 stereo input |
| `100` | QD/SE pins in single-ended mode |
| `101` | Mute |
| `110` | Mute |
| `111` | Mute |

### Main input gain - D6:D3

| Code | Gain |
|---|---:|
| `0000` | 0 dB |
| `0001` | +1 dB |
| `0010` | +2 dB |
| ... | 1 dB increments |
| `1110` | +14 dB |
| `1111` | +15 dB |

### Main-path AutoZero - D7

| D7 | Configuration |
|---|---|
| `0` | AutoZero on |
| `1` | AutoZero off |

AutoZero exists only in the main signal path, not in the second-source path.

## 4. Register `0x01` - Main loudness

```text
D7          D6           D5:D4              D3:D0
Soft-step   High boost   Center frequency   Attenuation
```

### Loudness attenuation - D3:D0

| Code | Attenuation |
|---|---:|
| `0000` | 0 dB |
| `0001` | -1 dB |
| `0010` | -2 dB |
| ... | 1 dB increments |
| `1110` | -14 dB |
| `1111` | -15 dB |

### Loudness center frequency - D5:D4

| D5:D4 | Selection |
|---|---:|
| `00` | Flat |
| `01` | 400 Hz |
| `10` | 800 Hz |
| `11` | 2.4 kHz |

In flat mode, the loudness stage acts as a normal 0 to -15 dB attenuator without frequency shaping.

### High-frequency boost - D6

| D6 | Configuration |
|---|---|
| `0` | On |
| `1` | Off |

### Loudness soft-step - D7

| D7 | Configuration |
|---|---|
| `0` | On |
| `1` | Off |

## 5. Register `0x02` - Soft-mute / clock generator

```text
D7          D6:D4           D3:D2          D1              D0
Fast clock  Soft-step time  Soft-mute time Pin influence   Soft-mute
```

### Soft-mute - D0

| D0 | Configuration |
|---|---|
| `0` | Soft-mute on |
| `1` | Soft-mute off |

### Hardware MUTE pin influence - D1

| D1 | Control source |
|---|---|
| `0` | Hardware MUTE pin and I2C |
| `1` | I2C only |

### Soft-mute time - D3:D2

| D3:D2 | Time |
|---|---:|
| `00` | 0.48 ms |
| `01` | 0.96 ms |
| `10` | 123 ms |
| `11` | 123 ms |

A mute or demute action that has started always completes and cannot be interrupted halfway.

### Soft-step time - D6:D4

| D6:D4 | Time per step |
|---|---:|
| `000` | 0.160 ms |
| `001` | 0.321 ms |
| `010` | 0.642 ms |
| `011` | 1.28 ms |
| `100` | 2.56 ms |
| `101` | 5.12 ms |
| `110` | 10.24 ms |
| `111` | 20.48 ms |

### Clock fast mode - D7

| D7 | Configuration |
|---|---|
| `0` | On |
| `1` | Off |

## 6. Common level/attenuator format

The following registers share the same format:

| Address | Level control |
|---:|---|
| `0x03` | Main volume |
| `0x0A` | Left-front speaker |
| `0x0B` | Right-front speaker |
| `0x0C` | Left-rear speaker |
| `0x0D` | Right-rear speaker |
| `0x0E` | Mixing level |
| `0x0F` | Subwoofer level |

```text
D7          D6:D0
Soft-step   Gain/attenuation
```

### Gain/attenuation - D6:D0

| Code | Level |
|---|---:|
| `0x00` | +0 dB |
| `0x01` | +1 dB |
| `0x02` | +2 dB |
| ... | 1 dB increments |
| `0x0F` | +15 dB |
| `0x10` | -0 dB |
| `0x11` | -1 dB |
| `0x12` | -2 dB |
| ... | 1 dB increments |
| `0x5E` | -78 dB |
| `0x5F` | -79 dB |
| `0x60` through `0x7F` | Mute |

Every listed level control supports +15 dB to -79 dB in 1 dB steps plus mute.

### Soft-step - D7

| D7 | Configuration |
|---|---|
| `0` | On |
| `1` | Off |

Because the four speaker attenuators are independent, they can implement left/right balance, front/rear fader, independent channel trimming, and independent channel mute.

## 7. Register `0x04` - Treble filter

```text
D7               D6:D5              D4:D0
VREF selection   Center frequency   Gain/attenuation
```

### Treble gain - D4:D0

| D4 | D3:D0 | Result |
|---|---|---|
| `0` | `0000` | 0 dB |
| `0` | `0001` through `1111` | -1 through -15 dB |
| `1` | `0000` | 0 dB |
| `1` | `0001` through `1111` | +1 through +15 dB |

### Treble center frequency - D6:D5

| D6:D5 | Frequency |
|---|---:|
| `00` | 10.0 kHz |
| `01` | 12.5 kHz |
| `10` | 15.0 kHz |
| `11` | 17.5 kHz |

### Reference-output selection - D7

| D7 | Reference |
|---|---|
| `0` | External VREF, 4 V |
| `1` | Internal VREF, 3.3 V |

## 8. Register `0x05` - Middle filter

```text
D7          D6:D5       D4:D0
Soft-step   Q factor    Gain/attenuation
```

### Middle gain - D4:D0

The middle gain uses the same sign/magnitude format as treble:

- -15 to +15 dB
- 1 dB steps
- Two encodings for 0 dB

### Middle Q factor - D6:D5

| D6:D5 | Q |
|---|---:|
| `00` | 0.50 |
| `01` | 0.75 |
| `10` | 1.00 |
| `11` | 1.25 |

### Middle soft-step - D7

| D7 | Configuration |
|---|---|
| `0` | On |
| `1` | Off |

The middle center frequency is selected separately in register `0x08`.

## 9. Register `0x06` - Bass filter

```text
D7          D6:D5       D4:D0
Soft-step   Q factor    Gain/attenuation
```

### Bass gain - D4:D0

The bass gain uses the same sign/magnitude format as treble:

- -15 to +15 dB
- 1 dB steps
- Two encodings for 0 dB

### Bass Q factor - D6:D5

| D6:D5 | Q |
|---|---:|
| `00` | 1.00 |
| `01` | 1.25 |
| `10` | 1.50 |
| `11` | 2.00 |

### Bass soft-step - D7

| D7 | Configuration |
|---|---|
| `0` | On |
| `1` | Off |

The bass center frequency and Bass DC mode are selected separately in register `0x08`.

## 10. Register `0x07` - Second source selector

```text
D7                    D6:D3          D2:D0
Rear-speaker source   Input gain     Source
```

### Second-source selection - D2:D0

| D2:D0 | Selection |
|---|---|
| `000` | QD/SE pins in quasi-differential mode |
| `001` | SE1 stereo input |
| `010` | SE2 stereo input |
| `011` | SE3 stereo input |
| `100` | QD/SE pins in single-ended mode |
| `101` | Mute |
| `110` | Mute |
| `111` | Mute |

### Second-source input gain - D6:D3

| Code | Gain |
|---|---:|
| `0000` | 0 dB |
| `0001` | +1 dB |
| ... | 1 dB increments |
| `1111` | +15 dB |

### Rear-speaker source - D7

| D7 | Rear-speaker source |
|---|---|
| `0` | Main source |
| `1` | Second source |

This permits the rear speakers to reproduce a different source from the front speakers.

## 11. Register `0x08` - Subwoofer / middle / bass

```text
D7          D6         D5:D4       D3:D2       D1:D0
Smoothing   Bass DC    Bass Fc     Middle Fc   Subwoofer Fc
```

### Subwoofer low-pass cutoff - D1:D0

| D1:D0 | Selection |
|---|---:|
| `00` | Flat |
| `01` | 80 Hz |
| `10` | 120 Hz |
| `11` | 160 Hz |

The filtered selections use a second-order Butterworth low-pass response.

### Middle center frequency - D3:D2

| D3:D2 | Frequency |
|---|---:|
| `00` | 500 Hz |
| `01` | 1.0 kHz |
| `10` | 1.5 kHz |
| `11` | 2.5 kHz |

### Bass center frequency - D5:D4

| D5:D4 | Frequency |
|---|---:|
| `00` | 60 Hz |
| `01` | 80 Hz |
| `10` | 100 Hz |
| `11` | 200 Hz |

### Bass DC mode - D6

| D6 | Configuration |
|---|---|
| `0` | On |
| `1` | Off |

Bass DC mode is intended for cut-only shelving-filter operation. In this mode:

- DC gain increases by approximately 4.4 dB.
- The programmed bass center frequency decreases by 25%.
- The programmed bass Q decreases by 25%.

Frequency, Q, and DC mode can be selected independently.

### Smoothing filter - D7

| D7 | Configuration |
|---|---|
| `0` | On |
| `1` | Off/bypassed |

## 12. Register `0x09` - Mixing / gain effect

```text
D7:D4          D3                 D2               D1          D0
Effect gain    Subwoofer enable   Mixing enable    RF mix      LF mix
```

### Mixing and subwoofer switches - D3:D0

| Bit | `0` | `1` |
|---|---|---|
| D0 | Mix into left-front speaker on | Off |
| D1 | Mix into right-front speaker on | Off |
| D2 | Mixing stage enabled | Disabled |
| D3 | Subwoofer output enabled | Disabled |

The mix signal has its own level control at register `0x0E`. The mixing stage is placed after the front-speaker attenuators.

### Gain/HPF effect - D7:D4

| D7:D4 | Gain |
|---|---:|
| `0000` | 4 dB |
| `0001` | 6 dB |
| `0010` | 8 dB |
| `0011` | 10 dB |
| `0100` | 12 dB |
| `0101` | 14 dB |
| `0110` | 16 dB |
| `0111` | 18 dB |
| `1000` | 20 dB |
| `1001` | 22 dB |
| `1010` | 0 dB |
| `1011` | 0 dB |
| `1100` through `1111` | 0 dB |

This block can provide a gain effect or form part of an external second-order Butterworth high-pass filter.

## 13. Register `0x10` - Spectrum analyzer / clock / coupling

```text
D7:D6        D5            D4      D3       D2          D1          D0
Coupling     Clock source  Reset   Run      SA source   Reset mode  SA Q
```

### Spectrum-analyzer Q factor - D0

| D0 | Q |
|---|---:|
| `0` | 3.5 |
| `1` | 1.75 |

### Spectrum-analyzer reset mode - D1

| D1 | Reset mode |
|---|---|
| `0` | I2C controlled |
| `1` | Automatic |

### Spectrum-analyzer source - D2

| D2 | Source |
|---|---|
| `0` | Bass-stage output |
| `1` | Input-gain-stage output |

### Spectrum-analyzer run/reset - D4:D3

| Bit | `0` | `1` |
|---|---|---|
| D3 | Spectrum analyzer on/running | Off |
| D4 | Reset on | Reset off |

The analyzer contains seven second-order band-pass filters, rectifiers, and peak-hold capacitors. Their held analog peak levels are presented sequentially on `SAOUT` under control of `SACLK`.

### Clock source - D5

| D5 | Clock source |
|---|---|
| `0` | Internal |
| `1` | External |

### Signal coupling/path mode - D7:D6

| D7:D6 | Configuration |
|---|---|
| `00` | DC coupling without HPF |
| `01` | AC coupling after input gain |
| `10` | DC coupling with HPF |
| `11` | AC coupling after bass |

These modes support external processing through the AC and filter input/output pins.

## 14. Register `0x11` - Audio processor testing

> Warning: This is a factory/debug facility, not a normal audio configuration.

Test output requires both:

1. `TS=1` in the I2C subaddress byte.
2. D0 of register `0x11` set to `1`.

When enabled, the selected internal signal is available on the `SE1R` pin, and that pin's normal 100 kOhm input resistance is disconnected.

```text
D7:D6       D5:D1             D0
Unused      Test multiplexer  Test enable
```

### Test enable - D0

| D0 | Configuration |
|---|---|
| `0` | Off |
| `1` | On |

### Complete test multiplexer - D5:D1

| D5:D1 | Internal signal |
|---|---|
| `00000` | Left In Gain |
| `00001` | Left In Gain |
| `00010` | Left Loudness |
| `00011` | Left Loudness |
| `00100` | Left Volume |
| `00101` | Left Volume |
| `00110` | Left Treble |
| `00111` | Left Treble |
| `01000` | Left Middle |
| `01001` | SMCLK |
| `01010` | Left Bass |
| `01011` | VrefSCR |
| `01100` | VGB1.26 |
| `01101` | SSCLK |
| `01110` | Clock200 |
| `01111` | Mon |
| `1000x` | Ref5V5 |
| `1001x` | BPout<1> |
| `1010x` | BPout<2> |
| `1011x` | BPout<3> |
| `1100x` | BPout<4> |
| `1101x` | BPout<5> |
| `1110x` | BPout<6> |
| `1111x` | BPout<7> |

D7 and D6 are not used. The repeated Left In Gain, Loudness, Volume, and Treble entries are reproduced exactly as shown in ST's table.

## 15. Complete functional configuration summary

The TDA7419 permits all of the following:

- QD/SE input in quasi-differential or single-ended mode.
- Selection among QD/SE, SE1, SE2, and SE3 stereo inputs.
- Separate main and second-source selectors.
- Independent 0 to +15 dB input gain for the main and second sources.
- Rear speakers sourced from either the main or second input.
- Main-source AutoZero offset cancellation.
- AutoZero-remain operation during register refreshes.
- Loudness attenuation from 0 to -15 dB.
- Loudness flat, 400 Hz, 800 Hz, or 2.4 kHz mode.
- Loudness high-frequency boost on/off.
- Main volume from +15 to -79 dB plus mute.
- Bass from -15 to +15 dB, four center frequencies, four Q values, DC mode, and soft-step.
- Middle from -15 to +15 dB, four center frequencies, four Q values, and soft-step.
- Treble from -15 to +15 dB and four center frequencies.
- External 4 V or internal 3.3 V reference selection.
- Independent left-front, right-front, left-rear, and right-rear level/mute control.
- Independent front/rear fader and left/right balance.
- Independently adjustable mixing signal.
- Mix routing to left front, right front, both, or neither.
- Mono subwoofer output with independent level and mute.
- Subwoofer flat, 80 Hz, 120 Hz, or 160 Hz low-pass selection.
- Subwoofer output enable/disable.
- Digitally controlled soft-mute.
- Hardware MUTE plus I2C control, or I2C-only control.
- Three documented soft-mute times.
- Eight soft-step times.
- Soft-step enable/disable on the applicable controls.
- Gain/HPF effect from 0 dB or 4 to 22 dB.
- AC or DC coupling at multiple signal-path positions.
- External high-pass-filter processing.
- Smoothing filter on/bypass.
- Internal or external clock selection.
- Seven-band spectrum analyzer.
- Spectrum-analyzer Q, input source, run, reset, and reset-mode controls.
- I2C auto-increment programming.
- Main soft-mute status readback.
- Factory/debug test-signal routing.

## 16. Reset behavior

A power-on reset occurs when the supply voltage falls below approximately 3.5 V. The datasheet states that every register receives:

```text
11111110b = 0xFE
```

Because `0xFE` has a different interpretation in each register, firmware should write the complete intended configuration after every startup or reset. The TDA7419 does not provide non-volatile storage for application settings.

## 17. Datasheet inconsistencies and cautions

- The feature summary says the middle stage has programmable DC gain, but the register map documents a DC-mode bit only for the bass stage. No middle DC-mode bit is documented.
- The feature description says soft-step has four programmable blend times, while register `0x02` documents eight selections.
- Many controls are active-low: `0` frequently means enabled/on and `1` means disabled/off.
- Test mode should remain disabled during normal audio operation.
- The level-control format has two encodings for 0 dB: `0x00` (+0 dB) and `0x10` (-0 dB).
- Tone controls likewise have two encodings for 0 dB because they use sign/magnitude coding.
- The raw reset value `0xFE` should not be treated as a useful application default.

## 18. Implementation reminder

A safe firmware initialization sequence is:

1. Keep the outputs muted.
2. Configure source routing and coupling mode.
3. Configure bass, middle, treble, loudness, and subwoofer filters.
4. Configure main, speaker, mix, and subwoofer levels.
5. Configure the desired soft-step and soft-mute timing.
6. Release mute after the signal path has stabilized.

