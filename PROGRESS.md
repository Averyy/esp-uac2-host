# Progress

What was tested, what is open, and measurements that still matter, as of 2026-12-31 (version 0.3.1). For the changes per version read the [CHANGELOG](components/usb_host_uac2/CHANGELOG.md), for limits and known issues the [component README](components/usb_host_uac2/README.md#limits).

## Status

- 0.3.0 was released on 2026-12-28 (commit `94acd10`, tag `v0.3.0`) on GitHub and in the ESP Component Registry. All 15 CI jobs passed.
- The published package was checked in two projects: a new ESP-IDF 6.0.3 project from the registry example builds without warnings with `espressif/usb` 1.7.0, and minidsp-open builds and runs with it.
- 0.3.1 followed on 2026-12-31 with one fix.
- Not released yet: the ESP32-P4 and High Speed, the start guard, the address guard, and the driver's own ring buffer.

## Tested on hardware

All runs used one device, a miniDSP 2x4 HD (XMOS firmware 1.85, 1.86 in the runs from 0.3.1 on; DSP firmware 2.0 since 0.3.0).

### ESP32-S3, Full Speed

Board: ESP32-S3-DevKitC-1. "Audible" means recorded with a UMIK-1 measurement microphone.

| Version, date | Build | Result |
|---|---|---|
| After 0.3.1, 2027-01-01 | Harness, smoke and duplex profiles on ESP-IDF 6.0.3, smoke profile on 5.4.0 | Every test passes, no missed frame in any playback test. Playback with capture misses 12 frames in the first second, because the harness's task runs above the driver's and fills an empty ring buffer, and none after it |
| After 0.3.1, 2027-01-01 | Test program that compares every recorded sample with the tone it played, ESP-IDF 6.0.3, 48 kHz / 24 bits with capture, HID commands and log output, while two tasks read flash and PSRAM, 30 minutes | No packet lost, none of 180,010 blocks with a fault |
| After 0.3.1, 2027-01-01 | The same program: 44.1 kHz / 16 bits, 1,426 starts, 100 random starts, stops, suspends and resumes, 30 disconnects by switching the port off | No fault, no memory lost. While one recording runs, the tone comes the same time after `get_audio_start_time()` in every start, to 0.06 ms |
| After 0.3.1, 2027-01-01 | The same load for 10 minutes with ESP-IDF's default optimization (`-Og`) | No packet lost, none of 60,011 blocks with a fault |
| After 0.3.1, 2027-01-01 | The same program with 2 transfers of 1 ms, 48 and 44.1 kHz, 20 s each under the same load | None lost, 2 ms in flight. From `write()` to the same audio in `read()` through the 2x4 HD: 13.7 to 14.7 ms |
| After 0.3.1, 2027-01-01 | The same program: playback and capture after every connection, 140 connections by switching the port off and on | Every stream ran. ESP-IDF skipped the addresses 16, 32, ... 112. Without the address guard, playback sent nothing at these 7 ([details](docs/bug-usb-address-16.md)) |
| After 0.3.1, 2026-12-31 | The same program: HID transfers submitted on purpose so that they start at the end of a USB frame | 0.3.1 lost the HID endpoint in 5 of 12 runs. With the start guard, none in 18 runs with 188,000 transfers ([details](docs/bug-usb-channel-start.md)) |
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

### ESP32-P4, High Speed

Board: Waveshare ESP32-P4-ETH, chip revision 3.2. ESP-IDF 6.1, `espressif/usb` 1.7.0, driver after 0.3.1 with its own ring buffer, 2026-12-31. No speakers were connected: the 2x4 HD's capture stream carries its four outputs, and a test program compared every recorded sample with the two tones it played. "Lost" means packets lost in either direction.

| Test | Result |
|---|---|
| Harness, smoke and duplex profiles | Every test passes. 30 s of playback with capture, none lost |
| `basic_playback` | Plays, 24 bits in 4-byte slots |
| 44.1, 48, 88.2, 96, 176.4 and 192 kHz, each with 24 and 16 bits and 4-channel capture, 3 s each | 12 of 12 without a fault, none lost |
| 48 kHz / 24 bits with capture and HID commands, 15 minutes | None lost, no underrun, none of 89,992 blocks of 10 ms with a fault. All 449,937 HID commands answered. Feedback 48.0010 to 48.0020 |
| 192 kHz / 24 bits with capture, HID and log output, while two tasks keep reading flash and PSRAM, 5 minutes | None lost, none of 29,992 blocks with a fault. All 75,025 HID commands answered |
| The same load for 30 minutes | None lost, none of 179,993 blocks with a fault. All 444,725 HID commands answered. Before the start guard, all of USB stopped after 334 s |
| The same load with the USB code compiled with ESP-IDF's default `-Og` instead of `-O2`, 5 minutes | None lost, none of 29,992 blocks with a fault |
| The same load with the USB interrupt handler in flash (`CONFIG_UAC2_USB_ISR_IN_IRAM=n`), 20 to 100 s | Packets lost in 4 of 4 runs, up to 8 per second |
| Feedback transfers submitted on purpose so that they start at a microframe boundary, 192 kHz | Without the start guard, USB stopped in 15 of 17 runs. With it, it never did in 209,474 such submits ([details](docs/bug-usb-channel-start.md)) |
| 100 random starts, stops, suspends and resumes | No error, no memory lost. `start()` takes up to 43 ms for both directions, `stop()` up to 24 ms |
| 120 starts at 192 kHz next to a running capture | None lost. With `esp_ringbuf` the capture lost 22 packets in 120 starts |
| 24 to 30 starts each at 48, 96 and 192 kHz | The delay from `get_audio_start_time()` to the recorded tone varies by 0.16, 0.04 and 0.4 ms |
| Playback and capture after every connection | At High Speed, 40 of 40 connections fine with the address guard and without it. With 24 bits at Full Speed, playback sent nothing at address 16 without it, and 34 of 34 connections were fine with it ([details](docs/bug-usb-address-16.md)) |
| 16 disconnects by switching the port off, idle, playing, and with capture | `DISCONNECTED` within 0.3 ms, usable again 0.4 s after power returns, no memory lost |
| 10 hardware resets and 8 `esp_restart()` during playback with capture | Sound again every time |
| 2 transfers of 1 ms (`CONFIG_UAC2_NUM_ISOC_URBS=2`, `CONFIG_UAC2_NUM_PACKETS_PER_URB=1`), 48 and 192 kHz, 20 s each with the CPU, the log and HID busy | None lost, 2 ms in flight, `stop()` takes 6 ms |
| From `write()` to the same audio in `read()` through the 2x4 HD at 48 kHz | 11.6 ms with 2 transfers of 1 ms, 20.8 ms with the default options. The 2x4 HD takes about 7.5 ms of it (3.8 ms at 192 kHz) |
| The 2x4 HD treated as a synchronous device without feedback, like a Focusrite Scarlett Solo 3rd Gen: 48, 44.1 and 96 kHz, 12 to 15 s | None lost. The 2x4 HD isn't such a device: without feedback its own clock drifts by 27 ppm, and it skips 30 samples every 23 s |
| The port limited to Full Speed: 44.1 and 48 kHz, 24 and 16 bits, 2-channel capture | 4 of 4 without a fault |
| Flash erases during playback, to check the counters | Gaps in the recording, and `missed_frames` counts them |

Not run on hardware:

- A device other than the 2x4 HD. [Issue #2](https://github.com/Averyy/esp-uac2-host/issues/2) asks for a Focusrite Scarlett Solo 3rd Gen at High Speed. The Linux tests use its descriptors.
- High Speed devices whose data endpoints have a `bInterval` above 1. Only the Linux tests cover them.
- 3-byte feedback, adaptive endpoints, the move to the next alternate setting, and a refused master control. No other device is available, so only the driver tests against a simulated USB host cover them.
- Synchronous endpoints. The driver treats them like adaptive ones. The Linux tests cover them at High Speed.
- A stream that runs for more than 25 days, where the count of lost packets used to stop. The fix (64-bit packet numbers) was only reviewed.
- Two streams racing the check for a second direction, and transfers whose every packet fails. This hardware can't produce them. The code was only reviewed.

Parser fuzzer: 12.2 million runs without a failure on 2026-12-10, about 750 million before 0.1.3.

## Open

These are test gaps, extensions and upstream faults, nothing the documentation promises.

### Tests

- [ ] Run the harness against the miniDSP simulator, once per profile. Needs a second ESP32-S3. [Expected results](simulators/minidsp-2x4hd/README.md#test-profiles).
- [ ] The harness's tones are about 6 dB quieter at the microphone than their -12 dBFS predicts, compared with a 0 dBFS sweep from minidsp-open, with 24 and 16 bits. The driver sends the bytes unchanged (Linux tests), so this is a question about the test signal.

### Driver

- [ ] ESP32-P4: its Full Speed controller (`peripheral_map`) was not tried.
- [ ] The ESP32-S31 is a preview target in ESP-IDF 6.1, with High Speed.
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

- [#627](https://github.com/espressif/esp-usb/issues/627), the lost USB channel, and [#681](https://github.com/espressif/esp-usb/issues/681), whose registers look like the complete stop of the ESP32-P4. The start guard avoids both ([cause and measurements](docs/bug-usb-channel-start.md)). Remove it once ESP-IDF has a fix.
- Not reported: the addresses to which the USB controller sends no playback packets ([cause and measurements](docs/bug-usb-address-16.md)). Remove the address guard once ESP-IDF skips them itself.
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
- With an ESP32-P4 at High Speed: 0 of 10 on 2026-12-31.
- Not causes: `esp_restart()` during a stream (2 of 2 stayed audible; it doesn't reset the USB controller), a reset without a stream, unplugging the cable during playback, capture, playback with capture, rate changes, a driver reinstall.
- XMOS firmware 1.85 (`bcdDevice` 0x0185) was the latest release in December 2025, so an update is no fix. A miniDSP forum thread reports the same symptom with Raspberry Pi and Mac hosts.
- minidsp-open recovers with a flag that survives the reset and a HID reboot before the next audio.

## Frozen miniDSP 2x4 HD

The device keeps the rate of its USB clock until another host sets one or its power is cut (then it is 48 kHz). If it is above 48 kHz and the device is reset at Full Speed, its USB side freezes, and only a power cut brings it back. Seen on 2026-12-31 with the ESP32-P4's port limited to Full Speed.

| Clock before the reset | Set to 48 kHz after the reset | Frozen |
|---|---|---|
| 48 kHz | no | never |
| 192 kHz | no | 2 of 2 |
| 192 kHz | after 30 ms | 1 of 1 |
| 88.2, 96, 176.4 and 192 kHz | after 1 to 2 ms | 0 of 38 |

- The USB Host Library sends its first request 30 ms after the reset, so a class driver comes too late.
- minidsp-open resets the port itself and sends the request 1 ms later: [cause and fix](https://github.com/Averyy/minidsp-open/blob/main/docs/bug-usb-clock-freeze.md). Such a request for one product doesn't belong into this driver.

## Other measurements

- A USB frame lasts 21 ppm longer than 1 ms of `esp_timer`: ESP-IDF sets HFIR to 48000 PHY clocks, and the controller takes one more. Linux's dwc2 driver sets 47999. `missed_frames` allows for it by finding the timing anew every 128 transfers.
- Some plays start 1 ms late on the 2x4 HD without `UAC2_FLAG_STREAM_RESET_DEVICE_BUFFER`. In XMOS's lib_xua v0.2.1 and v1.0.0, only a change to another alternate setting resets the playback FIFO. Otherwise its write position carries over, and when it wraps during the prefill, playback starts one packet later. The flag also restarts lib_xua's audio hub. At High Speed, a running capture stream loses nothing by it, but carries about 1 ms of noise, up to full scale, 23 to 26 ms after `start()` is called. The outputs stay clean. At Full Speed the same noise comes 1 to 5 ms after `start()` returns, and without the flag in 3 of 866 starts as well.
- Opening and closing a stream makes no sound above the room noise.
- The capture stream of the 2x4 HD carries its processed outputs. Its analog input can't be recorded while USB audio plays, because the DSP takes one source at a time (miniDSP forum, April 2026).
- The Synaptics CX31993 needs its clock set before SET_INTERFACE. The driver does this for every device.
