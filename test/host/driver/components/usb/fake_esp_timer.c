/*
 * SPDX-License-Identifier: MIT
 *
 * esp_timer_get_time() for the ESP-IDF Linux target, whose esp_timer
 * component only provides headers. Counts FreeRTOS ticks, as the simulated
 * bus does: real time would run on while a busy computer holds the
 * simulation up, and look like missed frames. A frame is one tick, and lasts a
 * little longer than 1 ms by this clock, as it does on the ESP32-S3.
 */

#include <stdatomic.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "fake_usb.h"

typedef struct {
    TickType_t since;
    int64_t since_us;
    unsigned excess_ppm;
} rate_t;

static rate_t s_rates[2] = {{0, 300, FAKE_FRAME_EXCESS_PPM}};
static _Atomic(const rate_t *) s_rate = &s_rates[0];

int64_t esp_timer_get_time(void)
{
    const rate_t *rate = atomic_load(&s_rate);
    int64_t us = (int64_t)(xTaskGetTickCount() - rate->since) * portTICK_PERIOD_MS * 1000;
    return rate->since_us + us + us * rate->excess_ppm / 1000000;
}

void fake_timer_set_frame_excess(unsigned ppm)
{
    rate_t *next = atomic_load(&s_rate) == &s_rates[0] ? &s_rates[1] : &s_rates[0];
    next->since_us = esp_timer_get_time();
    next->since = xTaskGetTickCount();
    next->excess_ppm = ppm;
    atomic_store(&s_rate, next);
}
