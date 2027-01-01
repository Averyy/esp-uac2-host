# TODO: UAC1 devices next to this driver

Why this driver doesn't support USB Audio Class 1.0, what is known about running Espressif's UAC1 driver next to it, and the open work for applications that need both. How to use the two together: [component README](../components/usb_host_uac2/README.md#limits).

## Decision

UAC1 is not added to `usb_host_uac2`:

- Espressif ships a UAC1 host driver, [`usb_host_uac`](https://components.espressif.com/components/espressif/usb_host_uac). It handles UAC1 only. [esp-usb#173](https://github.com/espressif/esp-usb/issues/173) asks Espressif for UAC2.
- UAC1 would change device discovery and descriptor parsing, the code that the miniDSP depends on. Its descriptors and feature-unit requests differ, and the sample rate is set per endpoint instead of on a clock.
- The tested device (miniDSP 2x4 HD) and the main user of the driver (minidsp-open) are UAC2.

## Projects that need both

- `rbouteiller/airplay-esp32`, pull request 89 (closed, June 2026): the author wrote their own UAC1 and UAC2 output instead of using this driver. Reasons they gave: UAC1 support (the Bose QC Ultra 2 is a UAC1 device), a queue-based buffer, and tests with several headsets. The work goes on in `wasdwasd0105/airplay-esp32-usb`.
- `easymcucourse/esp32_music_player`: runs a copy of this driver (v0.1.2) for a Synaptics CX31993 next to Espressif's driver for a Creative Sound Blaster PLAY! 3.

## How the two drivers share a device

- Both register as USB Host clients, and both see every new device.
- This driver reports only interfaces with `bInterfaceProtocol` 0x20, from the device's first UAC2 function. It logs a UAC1 device at INFO level with its VID:PID, and a device with only USB-MIDI at debug level.
- Espressif's connect callback also reports UAC2 streaming interfaces.
- `usb_host_uac` 1.5.1 (2026-12-04) checks only the first AudioControl interface, in `_uac_host_device_add()`:
  - If its `bcdADC` isn't 1.00, it refuses every interface of the device with `ESP_ERR_NOT_SUPPORTED`, UAC1 ones included.
  - If it is 1.00, it opens a UAC2 streaming interface further back and parses it as UAC1. So the application has to filter by `bInterfaceProtocol`.
- 1.5.0 and older crash when they refuse a device: the `fail:` path of `uac_host_device_open()` reads `uac_iface->ringbuf` with `uac_iface` NULL ([esp-usb#650](https://github.com/espressif/esp-usb/issues/650), fixed in 8fee2ec175; the code is in `ref/espressif-uac1/uac_host.c`). With these versions, open only UAC1 devices.
- `CONFIG_UAC_FREQ_NUM_MAX` of `usb_host_uac` defaults to 4 sample rates. A TE7022 (Music Hall pa2.2, UAC1) then loses 48 and 96 kHz if the device lists them after 8, 16, 32 and 44.1 kHz.

## Open

- [ ] Guide for an application with both drivers: which code it writes twice (open, pick a format, start, stop, close with retry, unplug) and how to share it.
- [ ] Optional: an example that plays to whichever kind of device is connected.
- [ ] Check whether the event tasks of the two drivers and the USB Host Library's task disturb each other. The priority rule for this driver's task is in the [component README](../components/usb_host_uac2/README.md#tasks-priorities-and-cores).

## Out of scope

Implicit feedback: playback on an asynchronous endpoint without a feedback endpoint, timed from a capture stream. It is rare on UAC2 devices.
