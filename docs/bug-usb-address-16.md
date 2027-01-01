# No playback at USB addresses that are a multiple of 16

Every 16th time a device was connected since `usb_host_install()`, playback sent nothing.
`uac2_host_device_start()` succeeded, the stream ended with
`UAC2_HOST_DEVICE_EVENT_STREAM_ERROR` after 0.5 s ("no transfer completed for 500 ms"), and
`uac2_host_device_stop()` and `uac2_host_device_close()` returned `ESP_ERR_TIMEOUT` until
the device was unplugged or the port switched off. After the next connection playback
worked again.

Seen with driver 0.3.1 and older versions. Fixed in 0.4.0 with
`CONFIG_UAC2_USB_ADDRESS_GUARD`, which is on by default.

## Cause

The USB controllers of the ESP32-S3 and ESP32-P4 (Synopsys DWC2) don't send isochronous and
interrupt OUT packets if both are true:

- the device's address is a multiple of 16 (16, 32, ... 112)
- the endpoint's maximum packet size is above 64 bytes on the ESP32-S3, or above 256 bytes on the High Speed port of the ESP32-P4

The channel is enabled and walks through its descriptor list (`HCINT` shows the rollover,
bit 13), but no packet goes out and the channel can't be halted. Channels that come after
it in the frame stop too, such as the one of the feedback endpoint. Channels before it go on.

ESP-IDF gives each new connection the next address, from 1 to 127, and starts over. So the
16th, 32nd, ... connection since `usb_host_install()` hit the fault.

On the ESP32-S3 that is nearly every playback stream: 48 kHz stereo with 16 bits has packets
of 196 bytes. On the ESP32-P4 it is a stream with more than 256 bytes per frame or
microframe, such as 48 kHz stereo with 24 bits at Full Speed (294), or more than two channels
at 192 kHz at High Speed.

## Measured

On 2027-01-01, straight on the controller's registers with a channel that the USB Host
Library didn't use. No device has to answer isochronous OUT packets, so every address and
endpoint can be tried. "Dead" means at all 7 multiples of 16 and at no other address.

ESP32-S3, Full Speed:

| Transfer | Maximum packet size | Result |
|---|---|---|
| Isochronous OUT, addresses 1 to 127, endpoints 1 to 15 | 196 | Dead on every endpoint |
| Isochronous OUT, endpoint 1 | 4, 16, 64 | Fine |
| Isochronous OUT, endpoint 1 | 65, 68, 72, 80, 88, 96, 100, 128, 192, 256, 294 to 596 | Dead |
| Isochronous IN, all endpoints | 196 | Fine |
| Isochronous IN, endpoint 1 | 4, 64, 294, 1023 | Fine |
| Interrupt IN and OUT, all endpoints | 64 | Fine |

ESP32-P4, its High Speed port. Its Full Speed port was not measured:

| Transfer | Maximum packet size | Result |
|---|---|---|
| Isochronous OUT at High Speed | 64, 68, 200 (all endpoints), 201, 224, 248, 255, 256 | Fine |
| Isochronous OUT at High Speed | 257 to 448, 512 (all endpoints), 600, 768, 1024 | Dead |
| Isochronous OUT at Full Speed | 64, 65, 128, 196, 200, 256 | Fine |
| Isochronous OUT at Full Speed | 257, 294, 512, 1023 | Dead |
| Interrupt OUT at High Speed | 64, 200, 256 | Fine |
| Interrupt OUT at High Speed | 257, 512, 1024 | Dead |
| Bulk OUT at High Speed | 64, 256, 257, 512 | Fine |
| Isochronous, interrupt and bulk IN | up to 1024 | Fine |

The number of bytes sent (also 0), the number of packets and the hardware channel make no
difference. On the ESP32-S3, neither do the packets per frame (`EC` in `HCCHAR`), the odd
frame bit, the order in which `HCCHAR` is written, or a later start. When the address of a
dead channel is changed to one that is no multiple of 16, its packets go out at once.

With a miniDSP 2x4 HD, power-cycling the port between connections, with playback and capture
at each address:

| Chip, maximum packet size of playback | Without the guard | With the guard |
|---|---|---|
| ESP32-S3, 294 | 130 connections, no playback at the 7 multiples of 16 | 140 of 140 connections fine |
| ESP32-P4 at Full Speed, 294 | 18 connections, no playback at address 16 | 34 of 34 fine |
| ESP32-P4 at High Speed, 200 | 40 of 40 fine | 40 of 40 fine |

ESP-IDF 5.4.0 and 6.0.3 (`espressif/usb` 1.7.0) pick addresses in the same way. The ESP32-S3's
numbers are from 6.0.3. On 5.4.0, playback failed at the 16th connection without the guard and
worked at 40 of 40 with it. The ESP32-P4 ran ESP-IDF 6.1.

## Fix

`uac2_usb_address_guard.c` makes ESP-IDF skip these addresses. Before the enumeration gives
a device an address, it looks for another device that has it already (`usbh_devs_open()`) and
takes the next address if there is one. During the enumeration, the guard answers that there
is one at every multiple of 16.

It wraps `enum_process()`, `usbh_devs_open()` and `usbh_dev_close()` with the linker's
`--wrap`, and covers every USB class driver in the application. If a later version of the
library renames one of them, the linker reports it as undefined. If that version searches in
another way, or the option is off, the driver logs a warning when a device gets such an
address.
