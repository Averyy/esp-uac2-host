# Simple UAC2 device simulator

ESP32-S3 firmware (TinyUSB) for a minimal UAC2 playback device, modeled on the playback path of a miniDSP 2x4 HD. Use it to test the driver between two boards without audio hardware. The [miniDSP 2x4 HD simulator](../minidsp-2x4hd/README.md) adds 16-bit audio, HID and fault injection.

## Device

| | Simulator | Real miniDSP 2x4 HD |
|---|---|---|
| VID, PID | 0x2752, 0x9999 | 0x2752, 0x0011 |
| Sample rates | 44.1 and 48 kHz | The same |
| Playback | Alternate setting 1: stereo, 24 bits in 3-byte slots, endpoint 0x01, asynchronous, 294 bytes | The same, and alternate setting 2 with 16 bits |
| Feedback | Endpoint 0x81, 4 bytes, `bInterval` 4 (every 8 ms). Reports the nominal rate as 3-byte 10.14 | Reports its own clock as 4-byte 16.16 |
| Volume | -90 to 0 dB in 1 dB steps | -127 to 0 dB in 1 dB steps |
| Capture | None | Interface 2: stereo, 24 bits, endpoint 0x82 |
| DFU, HID | None | Interfaces 3 and 4 |

- Entities: clock source 41 (internal, programmable), clock selector 40 with source 41 as its only input, input terminal 2 (USB streaming, stereo), feature unit 10 (mute and volume for the master and 2 channels), output terminal 20 (speaker).
- It answers CUR and RANGE requests for the sample rate, clock validity, clock selector, mute and volume.
- It logs the number of frames and bytes it received.

## Building

The Build workflow, started by hand, builds it with ESP-IDF 5.4. `PORT` is the board's UART port.

```sh
cd simulators/simple
idf.py set-target esp32s3
idf.py build
idf.py -p PORT flash monitor
```

## Wiring

Both simulators need two ESP32-S3-DevKitC-1 boards and three USB-C cables. On each board, the right connector is the UART (CH340, VID 0x1A86) for power, flashing and the log. The left one is the USB OTG port (GPIO 19 and 20).

| Cable | From | To |
|---|---|---|
| 1 | Computer | Host board, right connector |
| 2 | Computer | Simulator board, right connector |
| 3 | Host board, left connector | Simulator board, left connector |

## Testing the driver

1. Flash this firmware to the simulator board.
2. Flash the [test harness](../../README.md#building) to the host board, and connect cable 3.
3. Watch the host board's log. It enumerates the device, queries the clock and runs its tests. While it streams, it logs "N sec" every second.

## Changing the firmware

`tud_audio_rx_done_isr()` runs in the USB interrupt, in both simulators. Log there with `ESP_DRAM_LOGI` and a `DRAM_ATTR` tag. `ESP_LOGI` takes a lock and aborts.
