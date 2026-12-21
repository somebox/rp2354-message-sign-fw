# rp2354-message-sign-fw

Firmware for the RP2354 LED message sign. The boards are in
[somebox/rp2354-message-sign](https://github.com/somebox/rp2354-message-sign), which is not public yet:
references here and in the source to DESIGN.md, PRODUCTION.md, decisions (D1, D3) and review findings (F8, F11)
are to that repo.
For now it targets a **Raspberry Pi Pico 2 on the Pico carrier v1.1**, driving 5×7 modules v1.0.1
(9 characters each): one on each of its two ports or chained, side by side or stacked in lines. The RP2354A controller v1.0.4 uses the same GPIO numbers and comes later.

Text, fonts, transitions and animations come from [marquee](https://github.com/PixelTheater/marquee), the shared library. This repo holds the
hardware side:
- the PIO/DMA scan of the TM5020A + 74AHC595 modules;
- the port power rules;
- the current cap;
- a USB serial console.

**Status (2026-12-21):** builds and passes its host tests. The first 5×7 modules and Pico carriers arrived on
2026-12-03, but **nothing has run on hardware yet**: the carriers are still to be built. See
[Untested on hardware](#untested-on-hardware).

## Build

```bash
pio run -e pico2          # .pio/build/pico2/firmware.uf2
pio test -e native        # host tests of src/sign/
```

To flash: hold BOOTSEL while plugging the Pico in, then copy `firmware.uf2` to the drive that appears. Or use
`pio run -e pico2 -t upload`.

marquee comes from GitHub at tag v0.1.1 (`lib_deps` in `platformio.ini`). To change marquee and the firmware
together, check marquee out next to this repo and set `lib_deps = symlink://../marquee`; put a tag back once
marquee has a release with the change.

## How it works

1. **Picture.** Every 4 ms (`sign::kPictureMs`) marquee's `Player` draws the current message into a canvas,
   which includes the unlit gap column between characters. A scroll moves a pixel at a time and can only step
   on a picture, so pictures come often: at 16 ms a 7 cps scroll stepped every 16 or 32 ms, alternating.
2. **Duty.** Each module's 315 LEDs become 8-bit PWM duties through marquee's `LevelMap`: user brightness, then
   gamma 2.2, then a floor of 1 so anything lit stays visible. A FastLED display uses the same map, so a level
   looks the same on both. Then a safety factor, the lowest of three:
   - the ramp after the ports come on;
   - a back-off while the bus sags (10% every 16 ms, recovering 0.01 every 16 ms, whatever the picture rate);
   - the 1.1 A per-port cap, from a current estimate (12 mA per lit column, so one module at full white is
     0.54 A at 5 V).
3. **Packing** (`src/sign/frame.cpp`). The duties become two word streams.
   - **Data:** for each row and bit-plane, 56 bits per module, 4 ports shifted in parallel:
     - per module, U203 OUT15 first, then U202 and U201, then the '595 QH..QA, with the farthest module in a
       chain first;
     - columns map to driver outputs through the board's `col_to_out()`.
   - **Timing:** OE and LE cycle counts per plane.
   - **Scan order** follows D1/D3: row by row, planes in the order 0, 2, 3, 4, 5, 6, 7, 1. A row change gets
     ≥ 2 µs of OE high before its LE and ≥ 3 µs after it.
4. **Scan** (`src/hw/scan.pio`, `scan.cpp`). Two state machines on pio0.
   - The data machine shifts a plane with `out pins, 4` from GPIO2 and side-set CLK on GPIO10 (12.5 MHz), then
     raises IRQ 0.
   - The timing machine pulses LE (GPIO12), raises IRQ 1 and holds OE (GPIO11) low for the plane's time.
   - The next plane shifts while the current one is lit, but never before its latch.
   - Four DMA channels loop both streams without the CPU. A new picture shows from the next pass.
   - At a 1 µs LSB, one module refreshes at about 530 Hz (`lsb 100` gives about 2.6 kHz).
5. **Ports** (`src/sign/power.cpp`, `src/hw/power_io.cpp`), as the carrier review's firmware duties:
   - PORT_EN_N stays high until BUS_SENSE has read ≥ 2.25 V (bus 4.5 V) for 200 ms, so the ports are never on
     with USB power alone.
   - A 2 kHz timer raises PORT_EN_N the moment BUS_SENSE drops below 2.2 V (bus 4.4 V).
   - PSENSE is read once a second with the ports briefly Hi-Z, using the pull-downs, with the input buffer on
     only for the read (RP2350 A2 erratum E9).
   - A port that was live and reads absent (a tripped PTC, which BUS_SENSE can't see) turns the ports off until
     it comes back.
   - Every start of the scan shifts and latches a full plane before OE goes low, starting from a blank frame
     (all rows off) whenever the ports come on.
6. A 1 s watchdog.

## Serial console

Connect at any baud rate and send `help`.

| Command | Does |
|---|---|
| `msg <markup>` | show a message, looping (marquee markup: `msg {tr:flip}Hello {b}WORLD{/b}`) |
| `add <markup>` | add a message to the loop |
| `demo` | back to the demo |
| `bright <0-255>` | brightness (perceptual: 128 looks half as bright as 255; it starts at 128) |
| `gamma <1-3>` | the level-to-duty curve (2.2) |
| `floor <0-64>` | the lowest duty anything lit gets (1): raise it if faint text flickers or vanishes |
| `test cols` / `rows` / `cells` / `levels` / `fill` / `tiles` / `gaps` / `off` | bring-up patterns; `fill` lights every LED, the most current the sign draws; `tiles` and `gaps` check the layout |
| `layout auto` / `layout <modules>` | the modules by port, in reading order (see below) |
| `gap <0-20>` | unlit rows between lines: 5 for butted 5×7 boards |
| `mirror none` / `x` / `y` / `xy` | flip columns or rows, if the module turns out to run the other way |
| `lsb <ns>` | bit-plane 0's time (≥ 100 ns) |
| `cap <amps>` | the per-port cap (1.0 A if the enclosure reaches 60 °C, review F8) |
| `ports on` / `off` | `on` clears a fault or a hold |
| `status` | bus voltage, port state, presence, layout, refresh, current, time to make a picture, chip version |

The BOOTSEL button: a short press skips to the next message, a long press steps through the test patterns.

At boot the layout comes from PSENSE: one module per present port, side by side, port 0 on the left. `layout`
lists the modules by port in reading order, with `/` between lines, `r` after a module mounted upside down, and
`.n` for a chain position other than the next one on that port:

| Layout | Modules |
|---|---|
| `layout 0 1` | port 0 on the left, port 1 on the right |
| `layout 0 0` | two chained on port 0, the nearer one on the left |
| `layout 0 / 1` | port 0 on top, port 1 below |
| `layout 0 / 1r` | the same, with the lower module upside down (for the cable) |
| `layout 0 1 / 0 1` | two lines of two, the lower modules chained from the upper ones |
| `layout 0.1 0` | two chained on port 0, the farther one on the left |

marquee draws the whole display as one picture, lines and the gaps between them included, and each module reads
its LEDs through marquee's tiling, turned if it is upside down. `status` prints the layout in the same form.
`layout`, `gap` and `mirror` last until the next boot: nothing is saved.

## Bring-up

With the module plugged in and the bus supply current-limited (PRODUCTION.md's bring-up sections):

1. `status`: the bus reads about 5 V, PSENSE shows the module, the ports come on.
2. `test cells`: one character cell at a time, left to right. If it runs right to left, `mirror x`.
3. `test cols`: one LED column at a time, all 45 in order, skipping the gaps.
4. `test rows`: rows top to bottom. If they run bottom to top, `mirror y`.
5. `test levels`: a smooth ramp, dark on the left. Each step should look evenly brighter than the one before; if
   the dark end bunches up or the bright end flattens, try `gamma 2.0` or `gamma 2.5`. Then
   `msg {b}88{b:normal}88{b:dim}88{b:faint}88` should show four distinct levels, bright to faint.
6. With two modules: `test tiles` lights each in turn with its number and an arrow pointing up. If they come on in
   the wrong order, change the order in `layout`; if a number is upside down at the wrong end, add or remove that
   module's `r`. Stacked, `test gaps` then sweeps a line across every column and down every row at an even pace,
   gaps included: if it stalls or jumps where the lines meet, change `gap` until it doesn't.
7. `bright 40`, then the demo. Raise the brightness while watching the supply current against `status`.

## Untested on hardware

- the column mapping, the row order and their direction (`mirror` is there in case);
- the chain order and the lane-to-port mapping (DATA0 on GPIO5, DATA1 on GPIO4);
- stacked and upside-down modules: the 5-row gap for butted boards comes from the board outline (29.74 mm tall,
  2.54 mm pitch), not from a stack; whether `r` and `mirror` together cover every way a module can be mounted;
- the PIO timing at 12.5 MHz over the cables, and that the DMA loop never starves;
- D1/D3 ghosting at the row change (the blanks are 2.5 µs and 3.5 µs; F11 suggests 5–9 µs if the LED
  capacitance turns out high);
- the BUS_SENSE thresholds against a meter, and the 0.5 ms trip;
- PSENSE readings with and without a module, and the A2 workaround;
- whether the brief Hi-Z for PSENSE once a second shows;
- the current estimate against a meter;
- gamma 2.2 and the floor on these LEDs: whether the levels step evenly and whether duty 1 shows evenly at a
  1 µs LSB. At low brightness 8-bit duties run out: at `bright 40` the four levels are 4, 2, 1 and 1;
- refresh and flicker, by eye and on camera;
- the time to make a picture against the 4 ms period (`status` shows the average and the worst);
- the BOOTSEL button's effect on the scan.

## Where it came from

The demo's long messages are PixelTheater/retrotext's (`src/messages.cpp` at `56046f3`, some shortened), shown as
retrotext showed them: smooth scroll, ALL-CAPS words bright. retrotext was the firmware for the earlier
IS31FL3737 sign, on an ESP32 over I2C.

Its fonts, scroll styles and meteor animation are now in marquee, along with RGB-message-block's transitions and
space animation. marquee's README gives the commits and what changed. The WiFi clock is not carried over: the
Pico 2 has no WiFi.

## Next

- An `rp2354a` environment for the controller:
  - VREG HIZ and never low-power mode, there only (D5);
  - the 4 A total from IMON;
  - PSENSE2/3;
  - the MENU, NEXT and ENTER buttons and the status LEDs.
- The 6×8 module: its wiring is in `sign::k6x8`, with `classic8` as its font; the layout needs a way to select it.

## License

MIT: see [LICENSE](LICENSE).
