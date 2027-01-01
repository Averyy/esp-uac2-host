# esp-uac2-host

[![Component Registry](https://components.espressif.com/components/averyy/usb_host_uac2/badge.svg)](https://components.espressif.com/components/averyy/usb_host_uac2)

USB Audio Class 2.0 (UAC2) host driver for the ESP32-S3 (Full Speed) and the ESP32-P4 (High Speed): the ESP-IDF component `averyy/usb_host_uac2`, written in C. It plays audio to and records audio from USB DACs, audio interfaces and miniDSP processors.

This repository holds the driver, a hardware test harness, two device simulators and the host tests. **To use the driver, read the [component README](components/usb_host_uac2/README.md)**: supported formats, install, a complete program, options, error recovery, limits and known issues.

| Document | Content |
|---|---|
| [Component README](components/usb_host_uac2/README.md) | Using the driver |
| [llms.txt](llms.txt) | API reference (types, functions, rules, error codes) and the driver's internals |
| [CHANGELOG](components/usb_host_uac2/CHANGELOG.md) | Changes per version |
| [PROGRESS.md](PROGRESS.md) | Test results, open work, known faults |
| [PROJECT.md](PROJECT.md) | Design goals, UAC2 compared with UAC1 |

## Status

Version 0.4.0 was released on 2027-01-01. It is tested on a miniDSP 2x4 HD: with an ESP32-S3 on ESP-IDF 5.4.0 and 6.0.3, and with an ESP32-P4 on ESP-IDF 6.1, up to 192 kHz. The most tested path is playing measurement sweeps through that device. No other UAC2 device has been tested. [Reports](components/usb_host_uac2/README.md#reporting-a-problem) are welcome, from devices that work and from those that don't.

## Repository layout

```
components/usb_host_uac2/   the driver: public headers in include/usb/, Kconfig, manifest, example
main/                       hardware test harness
simulators/                 firmware that turns a second ESP32-S3 into a UAC2 device
test/host/                  parser and packet-size tests, parser fuzzer
test/host/driver/           the driver on ESP-IDF's Linux target against a fake USB Host Library
ref/                        read-only reference code and captured descriptors
docs/                       research notes and plans
```

## Hardware

- An ESP32-S3-DevKitC-1:
  - Bridge the `USB-OTG` solder pads on its back. Without them the USB port has no 5 V, and nothing enumerates, not even a self-powered device.
  - The UART connector (CH340, VID 0x1A86, on the right) is for flashing and the log. The audio device goes to the USB OTG connector on the left.
- Or a Waveshare ESP32-P4-ETH (chip revision 3.2):
  - The Type-C connector (CH343, VID 0x1A86) is for power, flashing and the log.
  - The audio device goes to the 4-pin MX1.25 connector labelled USB (1: 5 V, 2: D-, 3: D+, 4: GND), with an MX1.25 to USB-A socket cable. Its 5 V is always on.
- A UAC2 device: a miniDSP 2x4 HD (XMOS XU216, VID 0x2752, PID 0x0011), or a second ESP32-S3 with a [simulator](#simulators).

## Building

Activate ESP-IDF 5.4 or newer, for the ESP32-P4 6.1. On macOS with Homebrew's Python, run `export PATH="/opt/homebrew/bin:$PATH"` first.

```sh
. ~/esp/esp-idf/export.sh
```

Build and flash the test harness from the repository root. `PORT` is the UART port, such as `/dev/cu.usbmodem...`.

```sh
idf.py build
idf.py -p PORT flash monitor
```

For the ESP32-P4, use its own build folder and `sdkconfig`:

```sh
idf.py -B build-p4 -p PORT -DIDF_TARGET=esp32p4 -DSDKCONFIG=build-p4/sdkconfig build flash monitor
```

Don't flash or reset the board while it streams to a miniDSP 2x4 HD. The device can then stay silent until it is power-cycled ([known issues](components/usb_host_uac2/README.md#known-issues)).

## Tests

### Test harness

The firmware in `main/` runs these tests at boot, on the connected UAC2 device:

1. 48 kHz / 24-bit streaming, 10 s
2. Volume and mute while streaming, with readback
3. Stop, 2 s pause, restart
4. 44.1 kHz streaming
5. Start time precision
6. Feedback near the expected value, clock valid
7. 16-bit streaming
8. Nine quick start and stop cycles
9. Volume range, volume and mute per channel
10. Repeated switches between 48 and 44.1 kHz
11. Empty ring buffer and recovery
12. Long run, one hour by default

Live checks follow: suspend and resume, the refusal of a second direction (or playback with capture, in a duplex build and on the ESP32-P4), the refusal of a rate change under a running stream, and a driver reinstall with the device attached.

Options (menu "esp-uac2-host Test App"):

| Option | Default | Effect |
|---|---|---|
| `CONFIG_UAC2_TEST12_DURATION_SEC` | 3600 | Length of test 12 in seconds. 0 skips it |
| `CONFIG_UAC2_TEST_TONES_SUBWOOFER` | off | Plays all tones at 30 to 110 Hz and -12 dBFS, to be heard through a subwoofer |
| `CONFIG_UAC2_DUPLEX_TEST_SEC` | 30 | Length of the duplex check in seconds |
| `CONFIG_UAC2_TEST_RESTART_SEC` | 0 | Calls `esp_restart()` this many seconds into test 12, once per power-on. 0 is off |

Build profiles, added after `sdkconfig.defaults`:

| File | Effect |
|---|---|
| `sdkconfig.smoke.defaults` | Test 12 takes 20 s |
| `sdkconfig.duplex.defaults` | Playback and capture at once on the ESP32-S3. Needs ESP-IDF 5.5 or newer. The ESP32-P4 doesn't need it |
| `sdkconfig.heaptrace.defaults` | Logs the allocations that each connect cycle still holds after teardown |

Give each profile its own build folder and `sdkconfig`. Otherwise an existing `sdkconfig` in the root overrides the profile:

```sh
idf.py -B build-smoke -p PORT -DSDKCONFIG=build-smoke/sdkconfig \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.smoke.defaults" build flash
```

### Tests without hardware

| Command | Tests | Needs |
|---|---|---|
| `IDF_PATH=~/esp/esp-idf test/host/run.sh` | The parser with the captured miniDSP descriptors and malformed variants. Packet sizes of simulated hour-long streams | A C compiler, the ESP-IDF 5.x sources |
| `test/host/driver/run.sh` | 80 tests of the whole driver, 13 of them at High Speed: unplugs, control timeouts, failed endpoints, other descriptors, such as a Focusrite Scarlett Solo 3rd Gen's. They check the bytes on the simulated bus and the rules of the real USB Host Library. Takes about 30 s | ESP-IDF 5.x, activated |
| `IDF_PATH=~/esp/esp-idf test/host/fuzz.sh -max_total_time=600` | Fuzzes the parser for 600 s | clang with libFuzzer (not Apple's), the ESP-IDF 5.x sources |

CI runs the first two and builds the harness for the ESP32-S3 (ESP-IDF 5.4) and the ESP32-P4 (6.1), for every pull request that changes more than documents. A push to `main` starts nothing. The other 14 firmware builds (more ESP-IDF versions, duplex, example, simulators) run only when the Build workflow is started by hand. CI doesn't run the fuzzer.

## Simulators

Each one turns an ESP32-S3 into a UAC2 device, so that the driver can be tested between two boards.

- [simulators/simple](simulators/simple/README.md): a minimal playback device with volume and mute
- [simulators/minidsp-2x4hd](simulators/minidsp-2x4hd/README.md): a miniDSP 2x4 HD with its descriptors and HID commands, fault injection, and profiles for devices without feedback, with drifting feedback or with a hanging control endpoint

## Contributing

Bug reports, device reports and pull requests are welcome. [Reporting a problem](components/usb_host_uac2/README.md#reporting-a-problem) lists what to include.

## Acknowledgements

The driver's structure follows Espressif's UAC1 driver, [`usb_host_uac`](https://github.com/espressif/esp-usb/tree/master/host/class/uac/usb_host_uac) (Apache-2.0). USBX and CherryUSB's UAC2 headers were protocol references.

## License

MIT
