# rp2354-message-sign-fw: notes for agents

Firmware for the RP2354 message sign: PlatformIO, arduino-pico (earlephilhower core) on a Pico 2. Text and
drawing come from the marquee library (PixelTheater/marquee, pinned to a tag in `lib_deps`; README says how to
link a local checkout instead).

## Rules
- **Never flash a device, upload or open the serial monitor.** Jeremy has the hardware; ask him.
- **The board repo is the source of truth for the hardware**:
  - `somebox/rp2354-message-sign` on GitHub (private), checked out on Jeremy's machine: DESIGN.md §0b, §3,
    D1/D3/D15, the carrier section, and `docs/reviews/`. Ask where the checkout is if you can't find it.
  - Read it, but don't change it from here.
  - When a pin, a bit order or a power rule changes there, change `src/hw/board.h`, `src/sign/module.h` or
    `src/sign/power.h` here, with the reason in the commit.
- **`src/sign/` is pure logic:**
  - no Arduino, no pico-sdk;
  - it builds on the desktop and is tested in `test/test_sign/`;
  - anything that can be computed (packing, timing, power decisions, parsing) goes here, with a test.
- **`src/hw/` is the hardware.**
  - `scan.pio` holds the PIO programs. The platform runs pioasm at build time; `scan.pio.h` is generated and
    git-ignored.
- **The power duties are safety rules**, not features:
  - PORT_EN_N high until BUS_SENSE is up;
  - off within 1 ms of a sag;
  - PSENSE only with the ports Hi-Z;
  - a full latch before OE goes low;
  - the per-port cap.
  - Don't weaken them to make something else work.

## Checks
- `pio test -e native`
- `pio run -e pico2` without warnings in `src/`.
- Text or drawing changes belong in marquee, with its own tests and preview.

## Commits
Imperative, with an area prefix: `scan:`, `ports:`, `display:`, `console:`, `demo:`, `build:`, `test:`, `docs:`.
