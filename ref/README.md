# Reference sources

Read-only files from other projects, and descriptors captured from a real device. Don't modify them. The driver isn't built from them: only the tests, the test harness and the simulator include the captured descriptors.

| File | Content | Source |
|---|---|---|
| `minidsp_2x4hd_descriptors.h` | Device descriptor (18 bytes) and configuration descriptors (373 bytes each) of a miniDSP 2x4 HD at Full Speed and High Speed | Captured with an ESP32-S3 on 2026-04-06 and an ESP32-P4 on 2026-12-31 |
| `espressif-uac1/uac_host.c` | Espressif's UAC1 host driver, whose structure this driver follows (Apache-2.0) | https://github.com/espressif/esp-usb/blob/master/host/class/uac/usb_host_uac/uac_host.c |
| `espressif-uac1/uac_descriptors.c` | Its descriptor printout | https://github.com/espressif/esp-usb/blob/master/host/class/uac/usb_host_uac/uac_descriptors.c |
| `espressif-uac1/include/usb/uac_host.h` | Its public header | https://github.com/espressif/esp-usb/blob/master/host/class/uac/usb_host_uac/include/usb/uac_host.h |
| `espressif-uac1/include/usb/uac.h` | Its UAC1 class codes and descriptor structs | https://github.com/espressif/esp-usb/blob/master/host/class/uac/usb_host_uac/include/usb/uac.h |
| `usbx-uac2/ux_class_audio20.h` | USBX's UAC2 descriptor structs and constants (MIT) | https://github.com/eclipse-threadx/usbx/blob/master/common/core/inc/ux_class_audio20.h |
| `cherryusb-uac2/usb_audio.h` | CherryUSB's UAC1 and UAC2 descriptor structs and constants (Apache-2.0) | https://github.com/cherry-embedded/CherryUSB/blob/master/class/audio/usb_audio.h |

- The files from other projects were downloaded on 2026-04-05.
- `espressif-uac1/` was labelled v1.3.3 when it was copied, but its source matches `usb_host_uac` v1.4.0: it has the 64-bit packet sizing, the AC descriptor bounds check, and the core-affinity and PSRAM fixes made after v1.3.3.
- Upstream's fixes up to v1.5.0 were reviewed for this driver's version 0.1.3. Version 1.5.1 (2026-12-04) fixes the crash described in the [component README](../components/usb_host_uac2/README.md#limits).
