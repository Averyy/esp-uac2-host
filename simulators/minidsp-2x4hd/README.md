# miniDSP 2x4 HD simulator

ESP32-S3 firmware (TinyUSB) that enumerates as a miniDSP 2x4 HD, with UAC2 audio and the HID control interface. Use it to test the driver, or software that controls a miniDSP over HID, between two boards without the real device.

## Compared with the real device

| | Simulator | Real miniDSP 2x4 HD |
|---|---|---|
| VID, PID, `bcdDevice` | 0x2752, 0x0011, 0x0185 | The same |
| Configuration descriptor | 373 bytes, byte-identical to the captured one (checked at boot) | 373 bytes |
| `bNumConfigurations` | 1 | 2. ESP-IDF uses the first |
| Interfaces | 0 AudioControl, 1 playback, 2 capture, 3 DFU (stub), 4 HID | The same |
| Playback | Alternate setting 1 with 24 bits, 2 with 16 bits, 44.1 and 48 kHz | The same |
| Feedback | Endpoint 0x81, 4-byte 16.16, the active sample rate | The same format, its own clock |
| Capture | Descriptors only. The firmware never sends audio | Stereo, 24 bits |
| Volume | -90 to 0 dB in 1 dB steps | -127 to 0 dB in 1 dB steps |

The playback path is input terminal 2, feature unit 10, output terminal 20. The capture path is input terminal 1, feature unit 11, output terminal 22.

## HID commands

Interface 4 exchanges 64-byte vendor reports. Its 28-byte report descriptor is the one captured from a real device.

- It answers 20 commands: `0x03` Reset, `0x04` WriteFlash, `0x05` ReadFlash, `0x13` WriteDSP, `0x14` ReadFloats, `0x17` SetMute, `0x19` BypassFilter, `0x1A` SetDisplayBrightness, `0x1B` SetDisplayIdleTime, `0x1E` SetDRE, `0x25` SetConfig, `0x27` CopyPreset, `0x30` WriteBiquad, `0x31` ReadHardwareId, `0x34` SetSource, `0x39` FirLoadStart, `0x3A` FirLoadData, `0x3B` ReloadDspParam, `0x3F` DiracBypass, `0x42` SetVolume.
- It keeps the preset, source, volume, mute, serial number, mod tokens and DSP ID in a simulated EEPROM.
- ReadFloats returns the values that WriteDSP and WriteBiquad stored.

## Building

`PORT` is the board's UART port. [Wiring](../simple/README.md#wiring) is the same as for the simple simulator.

```sh
cd simulators/minidsp-2x4hd
idf.py set-target esp32s3
idf.py build
idf.py -p PORT flash monitor
```

## Test profiles

| Profile | Product string | What differs from the default build |
|---|---|---|
| `no-feedback` | `miniDSP 2x4HD [sim no-fb]` | No feedback endpoints, adaptive playback endpoints, no capture alternate setting |
| `channel-only` | `miniDSP 2x4HD [sim ch-only]` | Playback mute and volume only on channels 1 and 2, not on the master |
| `ep0-hang` | `miniDSP 2x4HD [sim ep0-hang]` | Never answers the first clock-valid request after boot. 12 s later it disconnects for 1 s, and then behaves normally until the next reboot |
| `fb-drift` | `miniDSP 2x4HD [sim fb-drift]` | Feedback 2 Hz above the nominal rate (about 42 ppm) |

Build a profile in its own folder with its own `sdkconfig`. After a change to a `.defaults` file, delete that `sdkconfig` first: the defaults only fill a new one.

```sh
cd simulators/minidsp-2x4hd
idf.py -B build-no-feedback -DSDKCONFIG=sdkconfig.no-feedback \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.no-feedback.defaults" build
idf.py -B build-no-feedback -p PORT flash monitor
```

The Build workflow, started by hand, builds the default and every profile with ESP-IDF 5.4.

The [test harness](../../README.md#test-harness) recognizes a profile by the product string, and checks that the descriptors match it. What it expects:

- `no-feedback`: tests 4 and 10 stream at 44.1 kHz, and test 7 can start 44.1 kHz with 16 bits. These streams are too short for the packet sizing check, so only the 48 kHz streams are checked (48.0000).
- `channel-only`: `mute_ch_map` and `volume_ch_map` without the master channel.
- `ep0-hang`: on the first connection, the clock-valid request times out after 5 s, the next request is refused while it is pending, `close()` succeeds and a reopen is refused. After the simulator's disconnect the host frees the device (`ALL_FREE`) and enumerates it again. That connection runs the full suite.
- `fb-drift`: the packet sizing check shows about 48.0020 samples per packet in the 48 kHz streams.

## Packet sizing check

Every 10 s of playback, the simulator logs `PACKET SIZING CHECK PASS` or `FAIL`, once the stream has 5000 packets. It compares the host's average samples per packet with the rate it asks for (its feedback, or the nominal rate without a feedback endpoint). The limit is 0.0005.

## Serial console

| Key | Effect |
|---|---|
| `1` | Switch on or off: discard received audio for 4.5 s after a HID SetConfig. The test harness never sends one |
| `2` | Switch on or off: answer HID commands with an empty response |
| `3` | Drop the next 3 HID commands without an answer |
| `4` | Switch on or off: carry out HID commands but never answer them |
| `s` | Show the state |
| `h` | Show the keys |

These faults act above the USB level. Every packet is still acknowledged on the bus, so none of them produces a NAK.
