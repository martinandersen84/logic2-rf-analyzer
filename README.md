# RF Analyzer for Saleae Logic 2

Custom Low Level Analyzer (C++) for **Saleae Logic 2** that decodes RF remote control
signals from encoders like **EV1527 / PT2260 / PT2262 / PT2240B**: frames of
**24 bits + 1 sync pulse**, using the same decoding rules as the
[rf_library](https://github.com/ideaalab/rf_library) PIC library from IDEAA Lab.

There is also a PulseView / sigrok version with the same rules:
[pulseview-rf-decoder](https://github.com/martinandersen84/pulseview-rf-decoder).

## Features

- **Waveform markers**: `0` / `1` on every data pulse, plus a start arrow on each SYNC.
- **Bubbles**: one per SYNC and one per byte (`Lo`, `Mi`, `Hi`) showing the value and its
  binary form (e.g. `Lo: 0x12 [00010010]`), so you can read the 3 bytes independently
  and every individual bit.
- **Data table (FrameV2)**:
  - `frame`: one row per complete frame with `lo`, `mi`, `hi`, `code` (Hi:Mi:Lo, as hex
    text, e.g. `0x563412`), `addr` (Mi:Lo, 16 bits, as hex text), `dat` (Hi, 8 bits) and `ternary` — the 12 PT2262-style ternary
    symbols (`0`/`1`/`F`, where `F` = floating pin).
  - `byte`: one row per byte.
  - `bit`: one row per bit with its index (0-23) and value (can be disabled in settings).
  - `sync`: one row per sync pulse with its period in µs.
  - `incomplete`: one row when a started frame is discarded before completing its 24 bits,
    with the number of bits received and the reason (`noise` or `unexpected sync`).
    Only frames that look real are reported (at least one byte, with bit periods that
    agree): when a burst ends the receiver outputs noise that now and then looks like
    a SYNC plus some bits of random length, and that would add a warning after every
    burst.
- **CSV export**: `Time, Lo, Mi, Hi, Addr, Dat, Ternary` per frame.
- **Built-in simulation**: works in Logic 2 demo mode without hardware.
- Emits **FrameV2**, and the included **"RF Decoder" HLA** (in `hla/`) stacks on top of it
  to group repeated frames into button presses, decode which button is pressed
  (4ch/8ch/6ch-iRF mappings from `rf_remotes.h`), and report the **total frame time**
  (SYNC + 24 pulses), treating the SYNC as the start of the frame — e.g. `0x563412  D0  x7  (49.03ms)`.
  Load `hla/extension.json` via Extensions → Load existing extension, and keep the LLA bit
  order on `rf_library`.

## Installation

### Option A: prebuilt binary

1. Download the archive for your platform from the [latest release](../../releases/latest)
   (`RFAnalyzer-windows-x64`, `RFAnalyzer-linux-x64`, `RFAnalyzer-macos-arm64` or
   `RFAnalyzer-macos-x64`) and extract the shared library
   (`RFAnalyzer.dll` / `libRFAnalyzer.so` / `libRFAnalyzer.dylib`).
2. Put it in any folder (e.g. `C:\SaleaeAnalyzers`).
3. Open Logic 2 → **Edit → Settings** (`Ctrl+,`).
4. Under **Custom Low Level Analyzers**, select that folder.
5. Restart Logic 2.

Release binaries are built automatically for Windows, Linux and macOS (arm64 + x64)
by GitHub Actions on every tag.

### Option B: build from source

Requires Visual Studio 2019+ on Windows (the CMake bundled with VS is enough),
or CMake + GCC/Clang on Linux/macOS:

```
cmake -B build -G "Visual Studio 16 2019" -A x64
cmake --build build --config Release
```

The analyzer is generated at `build/Release/RFAnalyzer.dll`. Then follow steps 2-5 above.

## Usage

1. Capture the data output of your RF receiver module on any digital channel
   (a sample rate of 50 kHz or more is plenty; pulses are in the 300-12000 µs range).
2. Add the analyzer **"RF 24 bits + Sync (EV1527/PT2260)"** and select the channel.
3. Read the decoded frames on the waveform, in the data table, or export them as CSV.

No hardware? Start Logic 2 in demo mode: the analyzer generates its own simulated
signal (code `Lo=0x12, Mi=0x34, Hi=0x56` with real-world timings from `rf_tx.c`).

### Settings

| Setting | Description |
|---|---|
| **RF** | Channel connected to the RF receiver data output. |
| **Min pulse (us)** | Minimum valid pulse period (default 300, same as `MIN_PULSE` in rf_library). Shorter pulses are treated as noise and reset the frame in progress. |
| **Bit order** | `rf_library (first bit = LSB)` *(default)*: bytes match `rfBuffer.Bytes.Lo/Mi/Hi` on the PIC. `Over-the-air (first bit = MSB)`: first received bit is the MSB, useful to compare with rc-switch, Flipper Zero, etc. |
| **Bits in table** | Enable/disable the per-bit rows in the data table. |

## How decoding works

Same rules as `DataFrameComplete()` V2 in rf_library (sync marks the **start** of a frame):

1. Every bit is one pulse (high part + low part), classified by duty cycle:
   - **SYNC**: `period/64 < duty < period/16` and `period >= 8 × minimum pulse`
   - **ZERO**: `duty < period/2` (~25%)
   - **ONE**: `duty >= period/2` (~75%)
2. A valid SYNC starts the frame; the next 24 bits complete it.
3. Pulses shorter than the minimum period are noise: the frame in progress is discarded.
4. Pulses without a preceding SYNC are ignored (for remotes that send the sync at the
   end, like PT2260, only the first frame of each burst is lost — same as the library).
5. Special case: the last bit of a burst gets its low part stretched by the pause until
   the next burst. If a sync-shaped pulse has a duty comparable to the bits already
   received, it is classified as a data bit using the frame's typical period (otherwise
   a trailing ONE would look like a SYNC and the whole frame would be lost).

See [docs/PROTOCOL.md](docs/PROTOCOL.md) for the full protocol research,
including encoder timings and the bit-order mapping to rf_library structures.

## "RF Decoder" HLA: read the frames at a glance

`hla/` contains a **High Level Analyzer (Python)** that stacks on top of the analyzer and
turns the raw frames into remote-control information:

- Groups repeated frames of the same code into a **press**, with a repeat counter and the
  **total frame time** (`0x563412  D0  x7  (49.03ms)`). The counter resets when the code
  changes or after a pause longer than the configured gap.
- Treats the **SYNC as the start of the frame**: each press spans SYNC + 24 pulses, which is
  the total time reported (`duration`, `duration_us` and `sync_us` fields in the data table).
- Decodes **which button is pressed** per the `rf_remotes.h` structures:
  - `4 channel`: buttons `D0`-`D3` (Ch4.Dat)
  - `8 channel`: buttons `1`-`8` (Ch8.Dat)
  - `6 channel / iRF`: `D0 (pause)` ... `D5 (vol+)` (Dat12 = DatHi:DatLo)
  - `EV1527 (learning)`: 20-bit chip ID as the address and the `K0`-`K3` button bits
    (e.g. `K0+K2`)
  - `raw`: shows the data byte in binary, uninterpreted

To install: Logic 2 → **Extensions** → **+** → **Load Existing Extension** → select
`hla/extension.json`, then add the **"RF Decoder"** analyzer with the
**"RF 24 bits + Sync (EV1527/PT2260)"** analyzer as its input.

> The LLA must be on **Bit order = rf_library** (the default), because the button mapping
> follows the PIC structures.

## Why an LLA (C++) and not just an HLA (Python)?

Logic 2 supports two kinds of custom analyzers. A Python HLA **cannot read raw channel
data** — it only consumes frames produced by another analyzer, and no built-in analyzer
understands RF pulses. The C++ Low Level Analyzer is the only option that decodes the
raw signal, and also the most flexible one (waveform markers, bubbles, simulation). The
HLA above then stacks on its FrameV2 output.

## Tests

The decoder is covered by automated tests built on the official AnalyzerSDK test
harness (no Logic app or hardware needed). They feed the analyzer a signal with the
real `rf_tx.c` timings and verify decoded bytes, markers, both bit orders, bubble text
and noise rejection:

```
cmake -B build -G "Visual Studio 16 2019" -A x64 -DRF_BUILD_TESTS=ON
cmake --build build --config Release --target RFAnalyzerTest
build\Release\RFAnalyzerTest.exe
```

> Note: `AnalyzerSDK/` is a vendored copy of
> [saleae/AnalyzerSDK](https://github.com/saleae/AnalyzerSDK) with one minimal patch in
> `testlib/SettingsStubs.cpp` (a missing `#include <stdexcept>` upstream).

## Project structure

```
CMakeLists.txt                  DLL and test builds
src/RFAnalyzer.*                decoding state machine
src/RFAnalyzerSettings.*        settings (channel, min pulse, bit order, bits in table)
src/RFAnalyzerResults.*         bubbles, data table and CSV export
src/RFSimulationDataGenerator.* simulated signal for demo mode
hla/                            "RF Decoder" HLA (press grouping + button decoding)
tests/                          tests against the SDK harness
docs/PROTOCOL.md                protocol research
AnalyzerSDK/                    official Saleae SDK (vendored)
```
