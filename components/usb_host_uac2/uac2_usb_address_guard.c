/*
 * SPDX-FileCopyrightText: 2026 Avery Levitt
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file uac2_usb_address_guard.c
 * @brief Keeps the USB Host Library from giving a device an address that is a
 *        multiple of 16, where the controller sends no playback packets
 *        (docs/bug-usb-address-16.md)
 */

#include "sdkconfig.h"

#if CONFIG_UAC2_USB_ADDRESS_GUARD

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "usb/usb_types_stack.h"

esp_err_t __real_enum_process(void);
esp_err_t __real_usbh_devs_open(uint8_t dev_addr, usb_device_handle_t *dev_hdl);
esp_err_t __real_usbh_dev_close(usb_device_handle_t dev_hdl);
esp_err_t __wrap_enum_process(void);
esp_err_t __wrap_usbh_devs_open(uint8_t dev_addr, usb_device_handle_t *dev_hdl);
esp_err_t __wrap_usbh_dev_close(usb_device_handle_t dev_hdl);

static TaskHandle_t s_enum_task;    // the task that is enumerating a device, or NULL

// Stands for a device that seems to have such an address already
#define DEVICE_AT_BAD_ADDRESS   ((usb_device_handle_t)&s_enum_task)

esp_err_t __wrap_enum_process(void)
{
    s_enum_task = xTaskGetCurrentTaskHandle();
    esp_err_t ret = __real_enum_process();
    s_enum_task = NULL;
    return ret;
}

// To see whether an address is free, the enumeration opens the device that has it,
// closes that again and tries the next address
esp_err_t __wrap_usbh_devs_open(uint8_t dev_addr, usb_device_handle_t *dev_hdl)
{
    esp_err_t ret = __real_usbh_devs_open(dev_addr, dev_hdl);
    if (ret == ESP_ERR_NOT_FOUND && dev_addr != 0 && dev_addr % 16 == 0 &&
        s_enum_task == xTaskGetCurrentTaskHandle()) {
        *dev_hdl = DEVICE_AT_BAD_ADDRESS;
        return ESP_OK;
    }
    return ret;
}

esp_err_t __wrap_usbh_dev_close(usb_device_handle_t dev_hdl)
{
    return dev_hdl == DEVICE_AT_BAD_ADDRESS ? ESP_OK : __real_usbh_dev_close(dev_hdl);
}

#endif // CONFIG_UAC2_USB_ADDRESS_GUARD
