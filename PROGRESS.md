# Progress

What was tested, what is open, and measurements that still matter, as of 2026-12-31 (version 0.3.1). For the changes per version read the [CHANGELOG](components/usb_host_uac2/CHANGELOG.md), for limits and known issues the [component README](components/usb_host_uac2/README.md#limits).

## Status

- 0.3.0 was released on 2026-12-28 (commit `94acd10`, tag `v0.3.0`) on GitHub and in the ESP Component Registry. All 15 CI jobs passed.
- The published package was checked in two projects: a new ESP-IDF 6.0.3 project from the registry example builds without warnings with `espressif/usb` 1.7.0, and minidsp-open builds and runs with it.
- Since the release, only documentation has changed. The registry shows the README of the release until the next version. That README lacks the [gaps with WiFi](components/usb_host_uac2/README.md#known-issues).

## Tested on hardware

All runs used one device, a miniDSP 2x4 HD (XMOS firmware 1.85, 1.86 in the runs of 0.3.1; DSP firmware 2.0 since 0.3.0), on an ESP32-S3-DevKitC-1. "Audible" means recorded with a UMIK-1 measurement microphone.

| Version, date | Build | Result |
|---|---|---|
| 0.3.1, 2026-12-31 | minidsp-open, ESP-IDF 6.0.3, `espressif/usb` 1.7.0 | False timeout at a stop, with the moment in which it can happen stretched to 12 ms: 7 of 8 stops with the code of 0.3.0, 0 of 20 with 0.3.1. The Linux tests can't show it, because they run on one core |
| 0.3.0, 2026-12-28 | Harness, smoke profile, ESP-IDF 5.4.0, 44.1 and 48 kHz | Every test passes, no missed frame. Every tone audible from start to end, 27 to 42 dB over the room |
| 0.3.0, 2026-12-28 | Harness, duplex profile, ESP-IDF 6.0.3, `espressif/usb` 1.7.0 | Every test passes, every tone audible. 30 s of playback with capture missed 11 frames in the first second and none after it |
| 0.3.0, 2026-12-28 | `basic_playback`, ESP-IDF 6.0.3 | 24 bits in 3-byte slots, steady tone, no warnings. Cable pulled twice during playback: streaming again within 0.2 s of the replug |
| 0.3.0, 2026-12-29 | The program in the component README, ESP-IDF 6.0.3 | 40 s of playback without an error, with the miniDSP muted |
| 0.3.0, 2026-12-28 | minidsp-open, ESP-IDF 6.0.3, `espressif/usb` 1.7.0 | Measurement sweeps with the cable pulled in between: sound comes back by itself. Audio start time checked with the microphone |
| 0.2.0, 2026-10-30 | Harness, smoke profile, ESP-IDF 5.4.0 and 6.1 | Every test passes, every tone audible. On 6.1, `stop()` takes 10.9 to 11.0 ms. Unplugged during playback: stopped in 0.6 ms, no memory lost |
| 0.2.0, 2026-10-30 | Harness, duplex profile, ESP-IDF 6.1, 30 s | 3010 writes for 3001 expected, capture 287,992 of 288,000 bytes/s. Audible throughout, normal playback afterwards |
| 0.2.0, 2026-10-30 | minidsp-open, 10 minutes | 50 of 50 sweeps, no transfer errors. `stop()` takes 7 to 22 ms (median 11) |
| 0.1.3, 2026-10-29 | Harness, duplex profile, ESP-IDF 6.1, 600 s | 60,009 writes for 60,000 expected, capture 287,996 bytes/s. Then 600 s of playback without an error |
| 0.1.3, 2026-10-29 | Harness, heap trace profile, ESP-IDF 5.4.0 and 6.0.3, unplugged while streaming | The driver holds no memory after a disconnect |
| 0.1.3, 2026-10-29 | minidsp-open, 10 minutes recorded | 24 of 24 sweeps complete, feedback 48.0000 or 48.0009. No glitch in the recording, where a dropped 1 ms would show |

Not run on hardware:

- Rates above 48 kHz and samples in 4-byte slots. The 2x4 HD has neither at Full Speed.
- 0.3.0 on ESP-IDF 6.1. CI builds it.
- 3-byte feedback, adaptive endpoints, the move to the next alternate setting, and a refused master control. No other device is available, so only the driver tests against a simulated USB host cover them.
- Synchronous endpoints. The driver treats them like adaptive ones, and no test on `main` covers them. A test exists on the `esp32p4-high-speed` branch, at High Speed.
- Two streams racing the check for a second direction, and transfers whose every packet fails. This hardware can't produce them. The code was only reviewed.

Parser fuzzer: 12.2 million runs without a failure on 2026-12-10, about 750 million before 0.1.3.

## Open

None of these items is part of what 0.3.0 promises: they are test gaps, extensions and upstream faults.

### Tests

- [ ] Run the harness against the miniDSP simulator, once per profile. Needs a second ESP32-S3. [Expected results](simulators/minidsp-2x4hd/README.md#test-profiles).
- [ ] The harness's tones are about 6 dB quieter at the microphone than their -12 dBFS predicts, compared with a 0 dBFS sweep from minidsp-open, with 24 and 16 bits. The driver sends the bytes unchanged (Linux tests), so this is a question about the test signal.

### Driver

- [ ] ESP32-P4 and High Speed: branch `esp32p4-high-speed` (2026-12-28, contains 0.3.0). Its 79 Linux tests pass, and the harness boots on a Waveshare ESP32-P4-ETH. It was not run with an audio device: the board's High Speed port needs a cable from a 4-pin MX1.25 plug to USB-A. The branch needs `espressif/usb` 1.6.1. [Issue #2](https://github.com/Averyy/esp-uac2-host/issues/2) asks for it with a Focusrite Scarlett Solo 3rd Gen. The ESP32-S31 is a preview target in ESP-IDF 6.1.
- [ ] A second UAC2 audio function with its own AudioControl interface, entities and clock, and more than 8 alternate settings (a Lenovo 17aa:3507 has 46).
- [ ] Control requests: a separate error per transfer status, and up to 3 attempts for failed or short reads within one deadline. Never repeat a request that is still pending. Poll the clock's validity after a rate change: Linux reads it once, MOTU devices need up to 5 s.
- [ ] Feature units behind mixers, selectors, and effect, processing, extension or sample-rate converter units: take the one nearest to the streaming terminal that covers every path, and report ambiguity instead of guessing. Examples: ASUS Xonar U7 (selector), Razer Seiren V3 (mixer with monitoring), Vestax VCI-400 (extension units). Estimate: 2 to 3 days.
- [ ] Channel layout through a new function. Don't extend `uac2_host_dev_alt_param_t`, because minidsp-open mirrors it. Estimate: 0.5 to 1 day.
- [ ] Helpers: wait until everything has played, and report why an endpoint doesn't fit the FIFO. Then partial writes. On demand: channel mapping, volume curves, a pause that keeps the clock. A second feedback transfer and other volume encodings only with a measurement or a real device. Reconnecting stays the application's job.
- [ ] `CONFIG_USB_HOST_CLIENT_EVENT_HANDLING_ALL_CLIENTS` (`espressif/usb` 1.7.0): one task handles the events of all class drivers with `usb_host_common_clients_handle_events()`. The driver doesn't compile with it. It would save tasks in an application with several class drivers.
- [ ] ESP-IDF 5.4.3 has `fifo_settings_custom` and `peripheral_map` (read in its `usb_host.h`). Kconfig, `uac2_host.h` and the harness's duplex check still ask for 5.5. Change them together with a duplex build on 5.4.3.
- [ ] `espressif/usb` 1.6.0 supports ESP-IDF 5.5.3 and newer. The manifest could add it from there instead of from 6.0, after a test.

Not planned: [UAC1](docs/TODO-uac1-coexistence.md) and [more than one clock per device](docs/TODO-multiclock.md).

### Upstream (esp-usb)

- [#627](https://github.com/espressif/esp-usb/issues/627), the lost USB channel. The driver reports it since 0.3.0, but can't prevent it ([known issues](components/usb_host_uac2/README.md#known-issues)).
- [#633](https://github.com/espressif/esp-usb/issues/633), reported 2026-10-30, waiting on Espressif: `_pipe_cmd_halt()` waits without a timeout, and a channel error doesn't wake it. A fix must also clear `waiting_halt` and the HAL's `halt_requested`, or the channel's next completion asserts. Pull request 577 (open on 2026-10-30) removes halts on periodic pipes. The driver has avoided such halts since 0.2.0.
- Not reported yet: a failed root-port reset leaves the port in RESETTING, and `root_port_recycle()` can later call `abort()` (read in the source on 2026-10-30). It needs a way to reproduce it.
- [#173](https://github.com/espressif/esp-usb/issues/173#issuecomment-6510933805): the driver was offered on 2026-10-29, waiting on Espressif.

## Silent miniDSP 2x4 HD

After a hardware reset of the ESP32 (RST button, EN pin, flashing) during a stream, with 5 V still on the port, the device sometimes accepts USB audio and plays nothing.

- Frequency on 2026-10-30, with minidsp-open before and after the reset and its recovery off: 2 of 8.
  - Version 0.2.0, just before its release: 1 of 5, resets after 5, 5, 15, 15 and 25 s of playback, silent after the one at 25 s.
  - Version 0.1.3: 1 of 3, resets after 2, 5 and 15 s, silent after the one at 15 s.
  - With different firmware before and after the reset: 0 of 3. One more case that morning came after about 8 to 13 s, so there is no clear threshold.
- Everything a host can read stays normal: enumeration, 48 kHz, clock valid, feedback 48.0009, mute off, volume 0 dB, HID memory 0xF000 to 0xFFFF. The driver can't detect the state.
- It is cleared by a power cycle or by the device's own HID reboot command, `POST /devices/0/reboot` in minidsp-open (3 of 3).
- It is not cleared by new streams, other formats, SET_INTERFACE, a new enumeration, an ESP32 reset, or HID changes of source, mute and preset. Replugging USB doesn't reset the miniDSP, because it has its own power supply.
- Not causes: `esp_restart()` during a stream (2 of 2 stayed audible; it doesn't reset the USB controller), a reset without a stream, unplugging the cable during playback, capture, playback with capture, rate changes, a driver reinstall.
- XMOS firmware 1.85 (`bcdDevice` 0x0185) was the latest release in December 2025, so an update is no fix. A miniDSP forum thread reports the same symptom with Raspberry Pi and Mac hosts.
- minidsp-open recovers with a flag that survives the reset and a HID reboot before the next audio.

## Other measurements

- A USB frame lasts 21 ppm longer than 1 ms of `esp_timer`: ESP-IDF sets HFIR to 48000 PHY clocks, and the controller takes one more. Linux's dwc2 driver sets 47999. `missed_frames` allows for it by finding the timing anew every 128 transfers.
- Some plays start 1 ms late on the 2x4 HD without `UAC2_FLAG_STREAM_RESET_DEVICE_BUFFER`. In XMOS's lib_xua v0.2.1 and v1.0.0, only a change to another alternate setting resets the playback FIFO. Otherwise its write position carries over, and when it wraps during the prefill, playback starts one packet later. The flag also restarts lib_xua's audio hub, which may interrupt a capture stream (not tried).
- Opening and closing a stream makes no sound above the room noise.
- The capture stream of the 2x4 HD carries its processed outputs. Its analog input can't be recorded while USB audio plays, because the DSP takes one source at a time (miniDSP forum, April 2026).
- The Synaptics CX31993 needs its clock set before SET_INTERFACE. The driver does this for every device.
