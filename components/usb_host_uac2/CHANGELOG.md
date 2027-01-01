# Changelog for USB Host UAC2

Changes to `averyy/usb_host_uac2` per version. The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

Short names stand for the full ones: `start()` for `uac2_host_device_start()`, `install()` and `uninstall()` for `uac2_host_install()` and `uac2_host_uninstall()`.

## [0.4.0] - 2027-01-01

### Added

- ESP32-P4 and High Speed (480 Mbit/s): `esp32p4` is a supported target, with ESP-IDF 6.x. Tested with a miniDSP 2x4 HD from 44.1 to 192 kHz, playback and capture at once. Devices that only do Full Speed work on the same port.
- At High Speed, data endpoints with a `bInterval` of 1 to 6. `CONFIG_UAC2_NUM_PACKETS_PER_URB` stands for milliseconds at both speeds.
- `CONFIG_UAC2_USB_ISR_IN_IRAM`, on by default on the ESP32-P4: runs the USB interrupt handler from RAM and compiles it with `-O2`. From flash it is sometimes too late for High Speed, and packets get lost ([esp-usb#654](https://github.com/espressif/esp-usb/issues/654)). The log then has a warning.
- `CONFIG_UAC2_USB_START_GUARD`, on by default: keeps isochronous and interrupt transfers from starting at a USB frame boundary, where the controller can fail without an error. On the ESP32-S3 the endpoint stopped ([esp-usb#627](https://github.com/espressif/esp-usb/issues/627)), on the ESP32-P4 at High Speed all of USB. [Details](https://github.com/Averyy/esp-uac2-host/blob/main/docs/bug-usb-channel-start.md)
- When there is no memory for the ring buffer, the log names its size and the largest free block.

### Changed

- On ESP-IDF 6.x the driver needs `espressif/usb` 1.7.0 or newer. Versions before 1.6.1 can crash when a device is unplugged ([esp-usb#635](https://github.com/espressif/esp-usb/issues/635)), and only 1.7.0 can run its interrupt handler from RAM.
- The driver has its own ring buffer. ESP-IDF's blocks interrupts while it copies, so a large `write()` could cost a packet at High Speed. `read()` now also returns up to `size` bytes where the buffer wraps.
- `get_feedback()` counts samples per 1 ms at both speeds. Full Speed values stay the same.
- `ep_max_packet_size` in `uac2_host_stream_info_t` and `uac2_host_dev_alt_param_t` is the packet size in bytes, without the transaction count that High Speed devices put into bits 11 and 12 of `wMaxPacketSize`.
- `CONFIG_UAC2_ALLOW_DUPLEX` matters only on the ESP32-S3.
- `write()` on a capture handle and `read()` on a playback handle return `ESP_ERR_INVALID_ARG`. They accepted the data or took it from the wrong stream.

### Fixed

- `write()` and `read()` return at once when the stream ends with an error, the device is unplugged, or `stop()` or `suspend()` fails. A waiting call only returned at its timeout.
- `missed_frames` stopped counting in a stream that had run for 25 days.
- Every 16th time a device was connected since `usb_host_install()`, playback sent nothing and ended with a stream error, and `stop()` returned `ESP_ERR_TIMEOUT`. The USB controller sends no playback packets to an address that is a multiple of 16 if the endpoint's maximum packet size is above 64 bytes (ESP32-S3) or 256 bytes (ESP32-P4). `CONFIG_UAC2_USB_ADDRESS_GUARD`, on by default, makes ESP-IDF skip these addresses. [Details](https://github.com/Averyy/esp-uac2-host/blob/main/docs/bug-usb-address-16.md)

### Documentation

- New in the README: options and measured delay for low latency, and a known issue that freezes a miniDSP 2x4 HD when it moves from a High Speed host above 48 kHz to a Full Speed host.

## [0.3.1] - 2026-12-31

### Fixed

- `uac2_host_device_stop()`, `uac2_host_device_suspend()` and closing a stream sometimes failed with `ESP_ERR_TIMEOUT` ("URB callback still running after 2000 ms") after a few milliseconds, although the transfers were fine: about 1 stop in 500 with minidsp-open. The driver looked at the number of running callbacks twice, and the next transfer's callback could start in between.

### Documentation

- With WiFi running, set `task_priority` to 24 (`configMAX_PRIORITIES - 1`). Below that, a busy network can cause gaps of 3 to 6 ms in playback.
- `CONFIG_USB_HOST_CLIENT_EVENT_HANDLING_ALL_CLIENTS` of `espressif/usb` 1.7.0 is not supported. Since 0.3.0, the driver doesn't compile with it.
- The README has a complete playback program and a section on upgrading from 0.2.0.

## [0.3.0] - 2026-12-28

### Breaking Changes

- `uac2_host_buffer_status_t` has a new last field, `missed_frames`. Recompile, and update hand-written bindings (such as Rust FFI) before calling `get_buffer_status()`.

### Added

- `uac2_host_device_get_audio_start_time()`: when the first written audio went out on the bus, to line playback up with a recording.
- `UAC2_FLAG_STREAM_RESET_DEVICE_BUFFER` for `start()`: the same playback delay every time. A miniDSP 2x4 HD plays some streams 1 ms late without it.
- `uac2_host_buffer_status_t.missed_frames`: USB frames since `start()` or `resume()` that went without their packet, and failed packets.
- `STREAM_ERROR` also comes when none of a stream's transfers has completed for about half a second ([esp-usb#627](https://github.com/espressif/esp-usb/issues/627)).

### Changed

- A device whose audio interfaces the driver doesn't use gets an INFO log line with its VID:PID and the reason (was a debug line).
- The `basic_playback` example writes the sample layout the stream reports. It stopped with "Unsupported sample layout" on 24-bit audio in 4-byte slots.

### Fixed

- Alternate settings without signed integer PCM (float, DSD, unsigned PCM8, no Type I format) are ignored. `start()` could pick one and play noise.
- Alternate settings with a `bSubslotSize` of 0 or above 4 are ignored. They were read as 4 bytes per sample.
- `open()` notices a device that is unplugged while it opens. Its handle never reported the disconnect, and blocked the port until it was closed.
- A stream goes on after a failed transfer. It ended without a `STREAM_ERROR`, or kept its last feedback rate for good.
- `install()` returns `ESP_ERR_NO_MEM` when its event task can't be created. It returned `ESP_OK`, and `uninstall()` then hung.
- A `write()` that ends inside a sample frame no longer swaps the channels when the ring buffer then runs dry.
- `TX_DONE` comes again after a `write()` that timed out.
- Transfers go back to the bus before the driver logs or calls the application. A log line takes about 3 ms at 115200 baud.
- `stop()`, `suspend()` and `close()` no longer hang when the USB controller loses a channel ([esp-usb#627](https://github.com/espressif/esp-usb/issues/627)). They return `ESP_ERR_TIMEOUT` after about a second. Power-cycle the root port then, as the README describes.

### Documentation

- `get_start_time()`: the first written audio goes out 12 to 13 ms after it with the default settings, not 9 ms.
- Next to Espressif's `usb_host_uac` for UAC1 devices: use its version 1.5.1 or newer, and open only UAC1 interfaces from it.

## [0.2.0] - 2026-10-30

### Breaking Changes

- `write()` returns `ESP_ERR_INVALID_SIZE` for data larger than the ring buffer. 0.1.3 returned `ESP_ERR_TIMEOUT` every time.
- `start()` returns `ESP_ERR_INVALID_SIZE` for a `buffer_size` smaller than one packet or a `buffer_threshold` above the ring size.
- The mute and volume setters return `ESP_ERR_NOT_SUPPORTED` for read-only controls. The `*_all_channels()` setters skip them.
- The volume setters and `get_volume_percent()` return `ESP_ERR_INVALID_RESPONSE` for a volume range whose maximum is below its minimum.
- Only UAC2 interfaces (`bInterfaceProtocol` 0x20) of the first UAC2 audio function are reported. UAC1 alternate settings and a second UAC2 function are not.
- A clock request that times out in `start()`, `resume()` or `set_sample_rate()` returns `ESP_ERR_TIMEOUT`. 0.1.3 returned `ESP_ERR_INVALID_STATE`.
- `uac2_host_buffer_status_t`, `uac2_feature_unit_t` and `uac2_device_info_t` grew. Recompile, and update hand-written bindings (such as Rust FFI) before calling `get_buffer_status()` or `get_info()`.

### Added

- `uac2_host_buffer_status_t.underrun_bytes` and `.dropped_bytes`: silence sent on an empty ring buffer, and capture bytes dropped on a full one.
- `uac2_feature_unit_t.mute_wr_ch_map` and `.volume_wr_ch_map`: channels whose control can be set.
- `CONFIG_UAC2_STOP_STREAMS_ON_RESTART` (off by default): stop running streams before `esp_restart()`, for devices that need it.

### Fixed

- Asynchronous playback starts with a feedback endpoint of other than 4 bytes, such as the specification's 3-byte 10.14 format.
- Class requests no longer go to the MIDI interface of devices with USB-MIDI after the audio function (MOTU UltraLite AVB, Focusrite 1235:8201).
- `stop()` and `suspend()` no longer hang on a channel error during an endpoint halt (ESP-IDF 5.4 and `espressif/usb` 1.6.0). Submitted audio (about 9 ms) plays out first.
- On ESP-IDF 5.x, the control request right after a STALL no longer fails with `ESP_ERR_INVALID_STATE`. The driver retries for up to 50 ms.
- Control IN requests are rounded up to whole `bMaxPacketSize0` packets, as in Espressif's class drivers.

## [0.1.3] - 2026-10-29

### Breaking Changes

- `start()`, `resume()` and `set_sample_rate()` return `ESP_ERR_NOT_SUPPORTED` for a rate the device doesn't advertise. `CONFIG_UAC2_ALLOW_UNADVERTISED_RATES` sends it anyway, as 0.1.2 did.
- `set_sample_rate()` returns `ESP_ERR_INVALID_STATE` while a stream on the device is started or suspended. `start()` sets the stream's own rate.
- `start()` and `resume()` return `ESP_ERR_INVALID_STATE` for a rate that differs from another running stream on the same device.
- `start()` returns `ESP_ERR_INVALID_STATE` on the handle of an unplugged device, and after a stream that wasn't torn down. Call `stop()` or `close()` first.
- `write()` and `read()` on a closing or closed handle return `ESP_ERR_INVALID_STATE`. 0.1.2 returned `ESP_ERR_INVALID_ARG`.
- `get_sample_rate_range()` and `get_volume_range()` take a non-zero `*num_ranges` as the array's capacity. Set it before the call (0 means the maximum).
- `uac2_device_info_t` is larger (`UAC2_MAX_AS_INTERFACES` is 8, was 4). Recompile, and update hand-written bindings (such as Rust FFI).
- If a device is closed while a timed-out control request is pending, reopening it and `uninstall()` return `ESP_ERR_INVALID_STATE` until the device answers or is unplugged.
- `start()` returns `ESP_ERR_NOT_SUPPORTED` for endpoints the host can't schedule: a data `bInterval` other than 1, or a feedback interval that is too long.
- `get_start_time()` and `get_feedback()` return 0 without an active stream on an attached device. 0.1.2 returned old values.
- On ESP-IDF 6.x, the manifest adds `espressif/usb` 1.6.0 or newer.
- The component moved from `components/uac2_host` to `components/usb_host_uac2`, and its build name is `usb_host_uac2`. Update `path:` dependencies, `EXTRA_COMPONENT_DIRS` and `REQUIRES uac2_host`. Header and function names stay.

### Added

- ESP-IDF 6.x support, with the USB Host Library from the `espressif/usb` component.
- `uac2_host_device_get_stream_info()`: the alternate setting `start()` chose, its sample layout, rate, endpoints and synchronization type.
- `uac2_host_device_get_buffer_status()`: queued and in-flight audio, to report latency or to drain before `stop()`.
- `uac2_host_device_set_mute_all_channels()`.
- Playback and capture at once on the ESP32-S3: `CONFIG_UAC2_ALLOW_DUPLEX` plus `UAC2_HOST_DUPLEX_FIFO_*` in `usb_host_config_t.fifo_settings_custom` (ESP-IDF 5.5+).
- Devices attached before `install()` are reported without a replug.

### Changed

- 44.1 kHz plays on adaptive and synchronous endpoints without a feedback endpoint, with the exact 44/45-frame packet pattern.
- `start()` tries every alternate setting that matches the format, best first, until one can carry the stream.
- The clock is set before SET_INTERFACE, as Linux does for UAC2, and read back. A mismatch is logged.
- Packet sizes follow the device's feedback at every sample rate. 0.1.2 used fixed sizes at whole-kHz rates.
- `set_volume_all_channels()` goes on after a refused master control. `set_volume_percent()` snaps to the device's volume steps.
- Warnings about skipped or failed packets and capture overflow are logged at most once per second.
- Up to 8 streaming alternate settings per device (was 4).

### Fixed

- A control transfer that timed out can no longer touch freed memory or trip an ESP-IDF assert when it completes late.
- Closing a device right after a control transfer no longer trips an assert in `usbh_dev_close()` on ESP-IDF 5.x.
- Teardown waits for transfers in flight. This avoids refused interface releases ([esp-idf#17707](https://github.com/espressif/esp-idf/issues/17707)) and a 100 ms sleep in `espressif/usb`.
- The ring buffer is no longer deleted while a task waits in `write()` or `read()`.
- Several races between disconnect, close and uninstall.
- Polling loops sleep at `CONFIG_FREERTOS_HZ=100` too. `pdMS_TO_TICKS(5)` is 0 there.
- A dead playback endpoint reports `STREAM_ERROR` even while its feedback endpoint works. Transfers whose every packet failed count as errors.
- Malformed configuration descriptors that ESP-IDF's own parser loops on, or reads past, are rejected.
- Alternate settings are used only if ESP-IDF would claim exactly the endpoints that were checked.
- The range queries no longer overflow an array smaller than the maximum.
- `start()` fails cleanly when a transfer can't be allocated. It left a half-built stream, or one without feedback.

### Known issues

- Once, a miniDSP 2x4 HD went silent while USB looked healthy, until it was power-cycled. The README's known issues describe this state.
- Playback and capture at the same time is unverified on that device (verified in 0.2.0).

## [0.1.2] - 2026-04-14

### Fixed

- Valid audio was replaced with silence at the wrap point of the playback ring buffer.
- Dropouts under load (WiFi, HTTP, HID): each transfer now carries several packets (`CONFIG_UAC2_NUM_PACKETS_PER_URB`, default 3), 9 ms in all.

## [0.1.1] - 2026-04-09

### Added

- The clock source is found from the terminal through selectors and multipliers. 0.1.0 used the first clock source.

### Fixed

- Unplugging during playback: the interface is released after the device is gone, and resources are kept until callbacks finish.
- `resume()` claims the interface again and restarts playback.
- Feature-unit requests go to the right interface.

## [0.1.0] - 2026-04-06

First version: driver lifecycle, device discovery, UAC2 descriptor parsing, isochronous playback and capture with ring buffers, asynchronous feedback, clock and feature-unit control, suspend and resume, and handling of unplugged devices.
