# RF protocol: 24 bits + 1 sync (EV1527 / PT2260 / PT2262 / PT2240B)

Summary of the research on the encoding used by the "chinese" fixed-code and
learning-code remote controls, and how IDEAA Lab's
[rf_library](https://github.com/ideaalab/rf_library) decodes it. This analyzer
replicates those rules exactly.

## The frame

A complete frame is **24 data bits + 1 sync pulse**. Remotes transmit the frame
repeatedly in bursts while the button is held down.

Each symbol is **one pulse** (high part followed by low part) and is
distinguished by its duty cycle:

| Symbol | Shape | Duty |
|---|---|---|
| ZERO | `‾__ ` short high, long low | ~25% |
| ONE | `‾‾_` long high, short low | ~75% |
| SYNC | `‾___________` short high, very long low | ~3.125% (1/32) |

### Timings per encoder (from rf_tx.c)

With α = base period of the encoder oscillator:

| Encoder | Short pulse | Long pulse | Sync (low part) |
|---|---|---|---|
| PT2262 / PT2264 | 4α | 12α | 124α |
| PT2240B | 32α | 96α | 992α |
| PT2260 | 128α | 348α | 3968α |

Concrete values currently used by `rf_tx.c` (what the IDEAA Lab transmitter
sends and what this analyzer's simulator generates):

- short pulse = **382 us**
- long pulse = **1149 us**
- sync low = **11904 us**
- → bit period ≈ 1531 us, sync period ≈ 12286 us ≈ **8× the bit period**

## Decoding rules (rf_library, version V2)

From `DataFrameComplete()` in `rf_rx.c`:

- Pulses with a period < `MIN_PULSE` (300 us) are discarded → noise, resets the frame.
- **SYNC**: `period/64 < duty < period/16`. Also the sync lasts at least 8 bit periods.
- **ZERO**: `duty < period/2`.
- **ONE**: `duty >= period/2`.
- The SYNC marks the **start** of the frame (V2). Learning-code remotes (EV1527)
  send the sync before the data; on fixed-code ones (PT2260) that send it at the
  end, only the first frame of the burst is lost.

## Bit order (important)

`rf_rx.c` inserts each received bit with `shift_right(&rfBuffer, 3, bit)`: the bit
enters through the MSB of the 3-byte buffer and shifts right. After 24 bits, **the
first received bit ends up in bit 0** (LSB of the `Lo` byte).

That is, received bit *i* = bit *i* of the 24-bit value:

```
received bits:    b0 b1 b2 ... b23
rfRemote.Bytes.Lo = b7..b0     (bits 0-7)
rfRemote.Bytes.Mi = b15..b8    (bits 8-15)
rfRemote.Bytes.Hi = b23..b16   (bits 16-23)
rfRemote.Gen.Addr = Mi:Lo      (bits 0-15)
rfRemote.Gen.Dat  = Hi         (bits 16-23)
```

The analyzer uses this convention by default ("rf_library, first bit = LSB") so
the bytes match what the PIC firmware sees. Other tools (rc-switch, Flipper Zero)
show the first bit as the MSB; to compare with them there is the "Over-the-air
(first bit = MSB)" setting.

## Ternary encoding (fixed-code remotes)

On PT2260/PT2262 each address/data pin is a "trit" transmitted as a **bit pair**
(in reception order):

| Pin | Pair |
|---|---|
| to GND | `0 0` → symbol `0` |
| to VDD | `1 1` → symbol `1` |
| floating | `0 1` → symbol `F` |

The data table shows the `ternary` column with the 12 symbols of each frame
(`?` if the invalid pair `1 0` appears).

## Typical remote structures (from rf_remotes.h)

- **4ch / 8ch**: 16 address bits (A0-A7) + 8 data bits (D3 D2 D1 D0, pairs).
- **6ch**: 12 address bits + 12 data bits (D5..D0).
- **Special**: 12 address bits + 4 type bits + 4 data bits + 4 command bits.
- **Sensor**: 12 address bits + 4 type bits + 8 value bits.

In all of them the physical frame is the same (24 bits + sync); only the
interpretation changes, which is why the analyzer shows the 3 raw bytes and
leaves the interpretation to the user.
