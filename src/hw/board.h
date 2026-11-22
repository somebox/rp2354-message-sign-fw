#pragma once
// Pin map. The Pico carrier v1.1 uses the same GPIO numbers as the RP2354A controller v1.0.4
// (board repo: DESIGN §3 and the carrier's section), so this file serves both; the controller adds the pins
// marked "controller".

#include <cstdint>

namespace board {

// The data lanes: `out pins, 4` from GPIO2. DATA0/DATA1 are the carrier's two ports; DATA2/DATA3 (GPIO2/3)
// are free on the carrier (wire pads on J6), so driving them is harmless.
constexpr uint8_t kDataBase = 2;   // GPIO2 DATA2, GPIO3 DATA3, GPIO4 DATA1, GPIO5 DATA0
constexpr uint8_t kClk = 10;       // side-set of the data machine
constexpr uint8_t kOe = 11;        // side-set of the timing machine, bit 0 (high = LEDs off)
constexpr uint8_t kLe = 12;        // side-set of the timing machine, bit 1

constexpr uint8_t kPortEnN = 6;    // '245 /OE, 10k pull-up: high = ports Hi-Z
constexpr uint8_t kBusSense = 27;  // ADC1, the 5 V bus through a 1:2 divider
constexpr uint8_t kBusSenseAdc = 1;
constexpr float kAdcVref = 3.3f;

// PSENSE: each port's OE line (connector side) through 1k. Reads high with the ports Hi-Z when a powered
// module's OE pull-up is there.
constexpr uint8_t kPsense[] = {13, 14};  // ports 0 and 1; controller adds PSENSE2/3 on GPIO8/7
constexpr int kPortsOnBoard = 2;

}  // namespace board
