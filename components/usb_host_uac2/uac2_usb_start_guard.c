/*
 * SPDX-FileCopyrightText: 2026 Avery Levitt
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file uac2_usb_start_guard.c
 * @brief Keeps isochronous and interrupt channels from starting at a USB frame
 *        boundary, where the controller can lose them or stop altogether
 *        (docs/bug-usb-channel-start.md)
 */

#include "sdkconfig.h"

#if CONFIG_UAC2_USB_START_GUARD

#include <stdint.h>
#include "esp_attr.h"
#include "hal/usb_dwc_hal.h"
#include "hal/usb_dwc_ll.h"

// Microseconds to stay away from the end and the start of a (micro)frame. Under
// memory load a start took up to 8 us with its code in IRAM, and 25 us from flash.
#if CONFIG_UAC2_USB_ISR_IN_IRAM
#define HS_BEFORE_END_US    20
#else
#define HS_BEFORE_END_US    40
#endif
#define HS_AFTER_START_US   5
#define HS_FRAME_US         125
#define FS_BEFORE_END_US    100
#define FS_AFTER_START_US   20
#define FS_FRAME_US         1000
// Ends the wait if the frame clock stands still
#define MAX_READS           4096

void __real_usb_dwc_hal_chan_activate(usb_dwc_hal_chan_t *chan, void *qtd_list, int num_qtds, int first_qtd);
void __wrap_usb_dwc_hal_chan_activate(usb_dwc_hal_chan_t *chan, void *qtd_list, int num_qtds, int first_qtd);

FORCE_INLINE_ATTR uint32_t frame_ticks_per_us(usb_dwc_dev_t *dev, usb_dwc_speed_t speed)
{
#if CONFIG_IDF_TARGET_ESP32P4
    if (dev == &USB_DWC_HS) {
        return 30;
    }
#endif
    return speed == USB_DWC_SPEED_LOW ? 6 : 48;
}

FORCE_INLINE_ATTR void wait_for_mid_frame(usb_dwc_dev_t *dev)
{
    usb_dwc_speed_t speed = usb_dwc_ll_hprt_get_speed(dev);
    uint32_t ticks = frame_ticks_per_us(dev, speed);
    bool hs = speed == USB_DWC_SPEED_HIGH;
    uint32_t min_left = ticks * (hs ? HS_BEFORE_END_US : FS_BEFORE_END_US);
    uint32_t max_left = ticks * (hs ? HS_FRAME_US - HS_AFTER_START_US : FS_FRAME_US - FS_AFTER_START_US);
    for (int i = 0; i < MAX_READS; i++) {
        uint32_t left = usb_dwc_ll_hfnum_get_frame_time_rem(dev);
        if (left >= min_left && left <= max_left) {
            return;
        }
    }
}

// Weak, so that an application can have its own wrapper
IRAM_ATTR __attribute__((weak)) void __wrap_usb_dwc_hal_chan_activate(usb_dwc_hal_chan_t *chan, void *qtd_list,
                                                                     int num_qtds, int first_qtd)
{
    if (chan->type == USB_DWC_XFER_TYPE_ISOCHRONOUS || chan->type == USB_DWC_XFER_TYPE_INTR) {
        // A controller's channel registers are in the first 4 KB of its registers
        wait_for_mid_frame((usb_dwc_dev_t *)((uintptr_t)chan->regs & ~(uintptr_t)0xFFF));
    }
    __real_usb_dwc_hal_chan_activate(chan, qtd_list, num_qtds, first_qtd);
}

#endif // CONFIG_UAC2_USB_START_GUARD
