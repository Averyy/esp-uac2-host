| Supported Targets | ESP32-S3 | ESP32-P4 |
| ----------------- | -------- | -------- |

# UAC2 basic playback example

Waits for a UAC2 playback interface, starts a 48 kHz / 24-bit stereo stream and plays a 1 kHz sine wave until the device is unplugged. It starts again when a device is plugged in.

What `main/main.c` shows:

- installing the USB Host Library and the UAC2 driver with its background task
- handing the interface from `UAC2_HOST_DRIVER_EVENT_TX_CONNECTED` to a playback task. If several devices connect while one is still being closed, the latest is played next
- writing the sample layout that the stream reports: 24 bits in 3-byte or 4-byte slots
- closing the interface after a disconnect, and repeating the close until it succeeds

The example has no error recovery. After `UAC2_HOST_DEVICE_EVENT_STREAM_ERROR` it closes the interface and waits for the next connection. The program in the [component README](https://github.com/Averyy/esp-uac2-host/blob/main/components/usb_host_uac2/README.md#example) restarts the stream.

Run on hardware with a miniDSP 2x4 HD: 3-byte slots on an ESP32-S3, 4-byte slots on an ESP32-P4.

## Hardware

- An ESP32-S3 or ESP32-P4 board whose USB OTG port supplies 5 V. Without 5 V nothing enumerates, not even a self-powered device.
  - ESP32-S3-DevKitC-1: bridge the `USB-OTG` solder pads on the back.
  - Waveshare ESP32-P4-ETH: the port is the 4-pin MX1.25 connector labelled USB, not the Type-C connector.
- A UAC 2.0 playback device with a 48 kHz / 24-bit stereo format.

## Build and flash

Create a project from the published example:

```sh
idf.py create-project-from-example "averyy/usb_host_uac2^0.4.0:basic_playback"
cd basic_playback
```

Or use this folder in a copy of the repository. Its manifest points to the local component with `override_path`. Then, with ESP-IDF 5.4 or newer (ESP32-P4: 6.x):

```sh
idf.py set-target esp32s3    # or esp32p4
idf.py build
idf.py -p PORT flash monitor
```

`sdkconfig.defaults` sets `CONFIG_USB_HOST_HW_BUFFER_BIAS_PERIODIC_OUT=y` and `CONFIG_USB_HOST_CONTROL_TRANSFER_MAX_SIZE=512`. Raise the second to 1024 for composite headsets such as Apple USB-C EarPods. Set `CONFIG_USB_HOST_HUBS_SUPPORTED=y` for a device behind a hub.

## Output

```
I (318) uac2_basic_playback: Installing USB Host Library
I (348) uac2_basic_playback: UAC2 basic playback example ready, waiting for device
I (938) uac2_basic_playback: TX interface connected: addr=1 iface=1
I (948) uac2_basic_playback: Opening playback interface addr=1 iface=1
I (1168) uac2_basic_playback: Playback started: 48000 Hz, 24-bit in 3-byte slots, 2 channels
...
I (15302) uac2_basic_playback: Stopping playback
I (15312) uac2_basic_playback: All USB devices freed
```

## Troubleshooting

| Log | Cause |
|---|---|
| `device_start failed: ESP_ERR_NOT_FOUND` | The device has no 48 kHz / 24-bit stereo format. Set `PLAYBACK_BIT_RESOLUTION` (16, 24 or 32) or `PLAYBACK_SAMPLE_RATE` in `main/main.c` to a format it has. `uac2_host_device_print_info()` lists them |
| `device_start failed: ESP_ERR_NOT_SUPPORTED` | The device doesn't advertise 48 kHz, or its endpoint doesn't fit the chip's USB FIFO |
| `The stream has ended` | 10 transfers in a row failed, or none has completed for about half a second. The component README's [known issues](https://github.com/Averyy/esp-uac2-host/blob/main/components/usb_host_uac2/README.md#known-issues) describe the causes |
| No `TX interface connected` | No 5 V on the USB port, or the device isn't UAC 2.0. The driver logs a UAC 1.0 device at INFO level. Such devices need Espressif's `usb_host_uac` |
