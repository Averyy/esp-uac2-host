# USB stops when a transfer starts at a frame boundary

Why the USB controller of the ESP32-S3 and ESP32-P4 can lose an endpoint or stop
completely, and how the driver prevents it since 0.4.0. Read it before you change
`components/usb_host_uac2/uac2_usb_start_guard.c` or the version of `espressif/usb`.

## What happens

USB time is divided into frames of 1 ms, and at High Speed into microframes of 125 µs. To
start an isochronous or interrupt transfer, ESP-IDF fills in a channel's registers and sets
its enable bit (`usb_dwc_hal_chan_activate()`). If a frame ends at that moment, the
controller (Synopsys DWC2) can fail. No status and no interrupt reports it.

| | ESP32-S3, Full Speed | ESP32-P4, High Speed |
|---|---|---|
| What stops | That endpoint. The others go on | Everything, control requests included |
| Which starts | Any isochronous or interrupt start | A feedback transfer that is resubmitted so late that it starts at the end of the microframe before its turn |
| The channel | Stays enabled, is never served | All stay enabled, none is served, the receive FIFO isn't emptied |
| Cure | Power-cycle the root port | Power-cycle the root port |
| Reports | [esp-usb#627](https://github.com/espressif/esp-usb/issues/627) | [esp-usb#681](https://github.com/espressif/esp-usb/issues/681) has the same registers with a camera |

`espressif/usb` 1.7.0 has no fix.

## Measured on the ESP32-P4

With a miniDSP 2x4 HD at 192 kHz, playback and capture at once, on ESP-IDF 6.1.

Ordinary timing, with HID commands, logging and two tasks that read flash and PSRAM:

| Driver | Result |
|---|---|
| Without the guard, interrupt handler in flash | Stopped after 4 s and after 16 s, other runs passed |
| Without the guard, handler in RAM | Stopped after 40 s and after 334 s |
| With the guard, handler in RAM | 30 minutes without a stop or a lost packet |

On purpose, by submitting each feedback transfer just before the microframe ends that
precedes its turn:

| Driver | Result |
|---|---|
| Without the guard | 15 of 17 runs stopped, after 11 to 22,521 such submits |
| With the guard, handler in RAM, `-O2` | 69,881 submits, no stop, no lost packet |
| With the guard and the default options (application `-Og`, USB code `-O2` in RAM) | 122,181 submits, no stop, no lost packet |
| With the guard, handler in flash, `-O2` | 17,412 submits, no stop, no lost packet |

## Measured on the ESP32-S3

The same device at 48 kHz, driver with and without the guard, on ESP-IDF 6.0.3. On purpose,
by submitting the transfers of each HID command so that they start at the end of a frame,
up to 6,000 commands per run:

| Driver | Result |
|---|---|
| 0.3.1, without the guard | 5 of 12 runs lost the HID endpoint, after 22 to 5,729 commands |
| With the guard | 18 runs, 188,000 submits, no loss |

Only that endpoint stopped: the device stayed connected, and every further command timed out.

## What happens at a stop

On the ESP32-P4, the feedback channel's descriptor index was 8 further than that of
the audio channels: the controller had run its next entry at the wrong time. A start that
is aimed at a boundary but isn't late doesn't stop USB: 152,007 isochronous starts in their
own turn, most of them feedback.

What it isn't:

- The size of the FIFOs: USB stopped with 256, 256 and 512 lines for receive, non-periodic and periodic transfers, and with 131, 64 and 701. The receive FIFO is busy for 7 µs at most.
- The cache: the descriptor lists in RAM were right, and ESP-IDF 6.1 has the write-back fix.
- The packets per frame (`EC` in `HCCHAR`), which ESP-IDF leaves at 0: on the ESP32-S3, the endpoint was lost at 3 of 45 start moments with `EC` set to 1, and at 2 of 45 without.

## Fix

`uac2_usb_start_guard.c` wraps `usb_dwc_hal_chan_activate()` with the linker's `--wrap`
option. Isochronous and interrupt channels wait until the frame is far enough from its
start and its end:

| | Before the end | After the start | Longest wait |
|---|---|---|---|
| High Speed, `CONFIG_UAC2_USB_ISR_IN_IRAM` on (default) | 20 µs | 5 µs | 25 µs |
| High Speed, off | 40 µs | 5 µs | 45 µs |
| Full Speed and Low Speed | 100 µs | 20 µs | 120 µs |

- Longest start under memory load: 8 µs from RAM, 25 µs from flash.
- `CONFIG_UAC2_USB_ISR_IN_IRAM` also compiles the USB Host Library, its hardware layer and the driver with `-O2`. ESP-IDF's default (`-Og`) doesn't inline four helpers, and `CONFIG_USB_HOST_ISR_HANDLER_IN_IRAM` of `espressif/usb` 1.7.0 leaves them in flash. One of them runs between the guard's check and the start, which then took up to 21 µs.
- A wider margin costs packets: a start that has to wait for the next microframe has lost its first packet. In a minute under memory load, a build with `-Og` started nine capture transfers later than 85 µs into a microframe, one of them later than 105 µs.
- The wait runs with interrupts off, like the library's own code around it. Most starts don't wait.
- While the frame counter stands still, as in the moment after an unplug, the wait ends after 4,096 reads: 0.4 ms on the ESP32-S3 at 240 MHz, 0.2 ms on the ESP32-P4 at 400 MHz.
- It covers every USB class driver in the application.
- `HFNUM` counts down in ticks of the PHY clock: 30 per µs on the ESP32-P4's High Speed port (measured at High Speed and Full Speed), 48 on the ESP32-S3, 6 at Low Speed. The ESP32-P4's Full Speed port is taken to be like the ESP32-S3 and wasn't measured.
- An application that wraps the same function has to set `CONFIG_UAC2_USB_START_GUARD=n` and pass `--wrap` itself. With two wrappers in one build the linker reports nothing (the driver's is a weak symbol). It uses the application's only if something else in the application already needs that object file.

When `espressif/usb` or ESP-IDF gets its own fix, remove the file, its lines in
`CMakeLists.txt` and the option.

## Checking it again

Wrap `usb_host_transfer_submit()` in a test program. For the feedback transfer, read its
channel's next slot (`HCTSIZ` bits 7:0), wait for the microframe before it and for 290 to
400 ticks left in `HFNUM`, and then submit. The submit takes about 290 ticks until the
channel starts, with `-Og` about 450, so wait for 440 to 550 there. Without the guard, USB
stops within a minute in most runs.
