#include "hw/power_io.h"

#include <hardware/adc.h>
#include <hardware/gpio.h>
#include <hardware/sync.h>
#include <pico/time.h>

#include "hw/board.h"

namespace hw {

namespace {

repeating_timer_t g_timer;
volatile float g_bus_v = 0.0f;
volatile bool g_on = false;
volatile uint32_t g_trips = 0;
float g_off_v = 2.2f;

bool on_timer(repeating_timer_t*) {
  adc_select_input(board::kBusSenseAdc);
  float v = adc_read() * (board::kAdcVref / 4096.0f);
  g_bus_v = v;
  if (g_on && v < g_off_v) {
    gpio_put(board::kPortEnN, 1);
    g_on = false;
    g_trips = g_trips + 1;
  }
  return true;
}

}  // namespace

void power_begin(float off_v) {
  g_off_v = off_v;
  // The 10k pull-up holds PORT_EN_N high until now; drive it high before anything else.
  gpio_init(board::kPortEnN);
  gpio_put(board::kPortEnN, 1);
  gpio_set_dir(board::kPortEnN, GPIO_OUT);
  g_on = false;

  for (uint8_t pin : board::kPsense) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_down(pin);
    gpio_set_input_enabled(pin, false);
  }

  adc_init();
  adc_gpio_init(board::kBusSense);  // digital input and pulls off
  adc_select_input(board::kBusSenseAdc);
  g_bus_v = adc_read() * (board::kAdcVref / 4096.0f);
  add_repeating_timer_us(-500, on_timer, nullptr, &g_timer);
}

float bus_pin_volts() { return g_bus_v; }

bool ports_on() { return g_on; }

bool set_ports(bool on, float min_v) {
  uint32_t irq = save_and_disable_interrupts();
  if (on && g_bus_v >= min_v) {
    g_on = true;
    gpio_put(board::kPortEnN, 0);
  } else if (!on) {
    g_on = false;
    gpio_put(board::kPortEnN, 1);
  }
  bool result = g_on;
  restore_interrupts(irq);
  return result;
}

uint32_t bus_trips() { return g_trips; }

uint8_t read_presence() {
  uint8_t mask = 0;
  for (int p = 0; p < board::kPortsOnBoard; ++p) gpio_set_input_enabled(board::kPsense[p], true);
  busy_wait_us(2);
  for (int p = 0; p < board::kPortsOnBoard; ++p) {
    if (gpio_get(board::kPsense[p])) mask |= 1u << p;
  }
  for (int p = 0; p < board::kPortsOnBoard; ++p) gpio_set_input_enabled(board::kPsense[p], false);
  return mask;
}

}  // namespace hw
