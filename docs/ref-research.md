# Research from April 2026

Findings from before the driver was written: which UAC2 host implementations existed, how the miniDSP 2x4 HD behaves at Full Speed, USB bandwidth, and useful reference code. Statements about other projects are from April 2026 unless they have another date. For the protocol itself, read [PROJECT.md](../PROJECT.md).

## miniDSP 2x4 HD at Full Speed

The miniDSP 2x4 HD presents UAC2 at Full Speed and has no UAC1 mode.

- A descriptor dump from an Arduino with a Full Speed USB host ([USB_Host_Shield_2.0#594](https://github.com/felis/USB_Host_Shield_2.0/issues/594)) shows VID 0x2752, PID 0x0011, `bDeviceClass` 0xEF (composite device with IAD), 2 configurations, `bInterfaceProtocol` 0x20 and `bMaxPacketSize0` 64.
- `wMaxPacketSize` is 294 bytes (0x0126) at alternate setting 1 (48 kHz / 24-bit stereo), and 196 bytes (0x00C4) at 2 (48 kHz / 16-bit stereo).
- The fallback to UAC1 is a compile-time option of XMOS firmware: `AUDIO_CLASS_FALLBACK`, called `XUA_AUDIO_CLASS_FS` since lib_xua 5.1.0. Its default, 2, means UAC2 at High Speed and Full Speed ([lib_xua documentation](https://github.com/xmos/lib_xua/blob/develop/doc/rst/opt_audio_class.rst)).
- miniDSP doesn't document UAC1 support. A [forum question](https://www.minidsp.com/community/threads/minidsp-hd-uac1-support.18916/) about it had no reply. Owners who want to use the device with a PS5, which needs UAC1, use an external bridge.

The descriptors captured later from a real device are in [ref/minidsp_2x4hd_descriptors.h](../ref/minidsp_2x4hd_descriptors.h).

## Other UAC2 host implementations

No open-source UAC2 host driver for an ESP32 was found on GitHub, Gitee, the ESP forums, diyAudio, Hackaday or Reddit, or in the USB stacks for embedded systems.

| Project | Host audio |
|---|---|
| Espressif `usb_host_uac` | UAC1 only (v1.3.3; still so in 1.5.1 of 2026-12-04). [esp-usb#173](https://github.com/espressif/esp-usb/issues/173) asks for UAC2, without a date |
| Espressif `usb_stream` | UAC1 only, older |
| CherryUSB `usbh_audio` | UAC1 only, see below |
| TinyUSB | None. It has UAC1 and UAC2 for devices (`tud_audio`), but no `tuh_audio` |
| NuttX on ESP32 | None (HID, MSC and CDC only) |
| Zephyr on ESP32 | None (UAC2 for devices) |
| USBX (Eclipse ThreadX) | UAC2, but the driver needs the ThreadX RTOS |
| PANAPROD, ESP32-P4 | Works according to [esp-idf#18235](https://github.com/espressif/esp-idf/issues/18235), not published |
| An RP2xxx implementation | Claimed on esp-usb#173 on 2026-03-13, not published. The author's other projects are USB audio devices, so it is probably not a host |

CherryUSB:

- `usbh_audio.c` (about 550 lines) is open source and handles UAC1 only: UAC1 requests, 3-byte rates, `bInterfaceProtocol` 0x00. No UAC2 host code was found in the repository, its forks, the Bouffalo and Beken SDKs or the Gitee mirrors.
- The commercial part is the isochronous transfer layer in some controller drivers (EHCI, DWC2, MUSB), not the class driver.
- `usb_audio.h` has complete UAC2 descriptor structs. `usbd_audio.c` shows the CUR and RANGE handling and the clock source from the device's side.
- There is no host audio demo. `demo/usb_host.c` tests only CDC, HID and MSC.

## Bandwidth at Full Speed

- UAC2 doesn't need High Speed.
- XMOS limits at Full Speed, for UAC1 and UAC2: 2 channels per direction, 96 kHz with one direction, 48 kHz with both.
- 48 kHz / 24-bit stereo is 288 bytes per 1 ms frame. With about 10 bytes of protocol and worst-case bit stuffing it takes about 348 of about 1,308 available bytes, about 25%.
- Both directions together take about 597 bytes before bit stuffing, about 50%.
- 96 kHz / 24-bit stereo is 576 bytes per frame.

Source: [USB-IF whitepaper](https://www.usb.org/sites/default/files/bwpaper2.pdf).

## Chips

| | ESP32-S2 | ESP32-S3 | ESP32-P4 |
|---|---|---|---|
| USB host | Full Speed | Full Speed | High Speed and Full Speed |
| Host channels | 8 | 8 | 16 |
| USB FIFO | 1024 bytes | 1024 bytes | 4096 bytes (High Speed controller) |
| CPU | 1 x 240 MHz LX7 | 2 x 240 MHz LX7 | 2 x 400 MHz RISC-V |
| WiFi | Yes | Yes | No, needs a second chip |

The ESP32-S3 was chosen first: it has WiFi and enough bandwidth. ESP32-P4 support followed in December 2026.

- Each active endpoint takes a host channel.
- [esp32-rtp](https://github.com/netham45/esp32-rtp) streams 48 kHz / 16-bit stereo continuously on an ESP32-S3 with `usb_host_uac`.
- Disabling an isochronous channel (`HCCHAR.ChDis`) doesn't work during a sudden disconnect. The controller then needs a soft reset.
- On an ESP32-P4, isochronous USB together with Ethernet corrupted DMA data ([esp-idf#18235](https://github.com/espressif/esp-idf/issues/18235)). Espressif traced it to cache operations under heavy memory load, on every P4 revision, and fixed it in ESP-IDF's master in May 2026 (commit `fff1564`). The ESP32-S3 isn't affected.

## Reference code

| Source | Useful for |
|---|---|
| [Espressif `usb_host_uac`](https://github.com/espressif/esp-usb/tree/master/host/class/uac/usb_host_uac), copy in `ref/espressif-uac1/` | Structure of this driver: `uac_device_t` for the physical device and `uac_iface_t` per interface, the stream states, 3 transfers of 3 packets, ring buffers |
| [USBX `ux_class_audio20.h`](https://github.com/eclipse-threadx/usbx/blob/master/common/core/inc/ux_class_audio20.h) (MIT), copy in `ref/usbx-uac2/` | UAC2 descriptor structs, control selectors, RANGE responses |
| [CherryUSB `class/audio`](https://github.com/cherry-embedded/CherryUSB/tree/master/class/audio) (Apache-2.0), copy of `usb_audio.h` in `ref/cherryusb-uac2/` | UAC1 and UAC2 descriptor structs |
| Linux `sound/usb/`: [`clock.c`](https://github.com/torvalds/linux/blob/master/sound/usb/clock.c), `stream.c`, `endpoint.c`, `quirks-table.h` (GPL, for reading only) | Clock walk, descriptor parsing, start order, device quirks |
| [XMOS lib_xua](https://github.com/xmos/lib_xua) and the XMOS USB Audio design guide | Behavior of the device side |
| [USB Audio Class 2.0 specification with errata](https://www.usb.org/sites/default/files/Audio2_with_Errata_and_ECN_through_Apr_2_2025.pdf) | The protocol |
