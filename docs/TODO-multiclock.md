# TODO: devices with more than one clock

Open work, not planned for a version. Read this before you change how the driver finds or sets a device's clock.

## Limit in 0.3.0

`resolve_clock_source()` picks one clock source per device and stores it in `dev->clock_source_id`. It starts at the first output terminal that names a clock, and follows a clock selector through its first input pin, because it can't ask for the active one at that point. Every interface uses that clock.

This is right for the miniDSP 2x4 HD. It is wrong for devices with:

- separate clocks for playback and capture
- several output paths with different clocks
- selectors or multipliers that lead to different clocks per terminal

## Work

1. Resolve the clock per interface from its terminal link in `uac2_host_device_open()`, and store it in `uac2_iface_t`. The device-wide clock data stays as parsed descriptor data only.
2. Use the interface's clock in `uac2_host_device_get_sample_rate()`, `uac2_host_device_set_sample_rate()`, `uac2_host_device_get_sample_rate_range()`, `uac2_host_device_get_clock_valid()`, `uac2_host_device_start()` and `uac2_host_device_resume()`.
3. Refuse a second sample rate only for interfaces that share a clock source. `device_has_stream_at_other_rate()` refuses it for the whole device today. Two interfaces can share a clock directly, or through selectors and multipliers.
4. Keep the rate and any cached ranges per clock source.
5. Log the resolved clock of each interface.
6. Remove `dev->clock_source_id` when nothing uses it.

## Tests

- One clock: the harness on a miniDSP 2x4 HD, and the simulator with its default, `no-feedback` and `channel-only` profiles, all unchanged.
- Several clocks, on a real or simulated device with separate playback and capture clocks: each interface's clock functions address its own clock, `start()` and `resume()` set the right one, and interfaces that share a clock behave as today.

Remove the single-clock limit from the documents only after a complete run on a real device with more than one clock.
