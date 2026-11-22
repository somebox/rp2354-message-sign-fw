#pragma once
// The power-side pins: PORT_EN_N, BUS_SENSE and PSENSE.
//
// A 2 kHz timer reads BUS_SENSE and raises PORT_EN_N itself the moment the bus sags below the off threshold,
// so the ports go Hi-Z within 0.5 ms whatever the main loop is doing (carrier review: within about 1 ms).
// Turning the ports on is left to the main loop, which also restarts the scan.

#include <cstdint>

namespace hw {

// PORT_EN_N high (ports off) first, then the ADC, PSENSE pins and the BUS_SENSE timer.
void power_begin(float off_v);

float bus_pin_volts();         // latest BUS_SENSE reading, at the pin (the bus is twice this)
bool ports_on();
// Ports on (PORT_EN_N low) only if the last reading is at or above min_v; returns whether they are on.
bool set_ports(bool on, float min_v = 0.0f);
// Times the timer turned the ports off since boot.
uint32_t bus_trips();

// Reads PSENSE. Call only with the ports off (Hi-Z): on RP2350 A2 silicon the input buffer is enabled just
// for the read (erratum E9), with the pull-downs on.
uint8_t read_presence();

}  // namespace hw
