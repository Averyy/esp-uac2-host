# USB Host UAC2 driver

[![Component Registry](https://components.espressif.com/components/averyy/usb_host_uac2/badge.svg)](https://components.espressif.com/components/averyy/usb_host_uac2)

`averyy/usb_host_uac2` is an ESP-IDF component in C. It plays audio to and records audio from USB Audio Class 2.0 (UAC2) devices such as USB DACs, audio interfaces and miniDSP processors on an ESP32-S3 (Full Speed) or ESP32-P4 (High Speed).

This file describes how to use version 0.3.1. [uac2_host.h](include/usb/uac2_host.h) documents every function, [CHANGELOG.md](CHANGELOG.md) lists the changes, and [llms.txt](https://github.com/Averyy/esp-uac2-host/blob/main/llms.txt) holds the API reference and the driver's internals.

## Supported hardware and formats

| | |
|---|---|
| Chip | ESP32-S3, USB OTG port at Full Speed (12 Mbit/s). ESP32-P4, USB OTG port at High Speed (480 Mbit/s), which also takes Full Speed devices |
| ESP-IDF | ESP32-S3: 5.4 or newer, tested on hardware with 5.4.0 and 6.0.3. ESP32-P4: 6.x, tested with 6.1. 5.4.0 doesn't know P4 chips of revision 3 |
| Devices | UAC 2.0 (`bInterfaceProtocol` 0x20) with one clock. Only a device's first UAC2 audio function is used |
| Samples | Signed integer PCM, little-endian, 1 to 4 bytes per sample, channels interleaved. Float, DSD and unsigned PCM8 formats are ignored |
| Sample rates | The rates the device advertises, if 1 ms of audio fits the endpoint and the [USB FIFO](#usb-fifo) |
| Direction | Playback, capture, or [both at once](#playback-and-capture-at-once). On the ESP32-S3, both at once needs an option and a FIFO split |
| Feedback | 4-byte 16.16 and 3-byte 10.14. Adaptive and synchronous endpoints need no feedback |

Tested on hardware with one device, a miniDSP 2x4 HD (XMOS, VID 0x2752, PID 0x0011):

| Board | Playback, stereo | Capture during playback |
|---|---|---|
| ESP32-S3, Full Speed | 48 kHz with 24 and 16 bits, 44.1 kHz with 24 bits | 2 channels, 48 kHz / 24 bits |
| ESP32-P4, High Speed | 44.1, 48, 88.2, 96, 176.4 and 192 kHz with 24 and 16 bits | 4 channels, 24 bits, at every one of these rates |
| ESP32-P4, device at Full Speed | 44.1 and 48 kHz with 24 and 16 bits | 2 channels, 24 bits, at both rates |

The 2x4 HD puts its 24-bit samples in 3-byte slots at Full Speed and in 4-byte slots at High Speed.

Not tested with a real device: other products, 3-byte feedback, adaptive and synchronous endpoints, capture without playback. The [Linux tests](https://github.com/Averyy/esp-uac2-host#tests-without-hardware) cover 3-byte feedback, adaptive endpoints, and the synchronous endpoints of a Focusrite Scarlett Solo 3rd Gen at High Speed.

## Install

```sh
idf.py set-target esp32s3    # or esp32p4
idf.py add-dependency "averyy/usb_host_uac2^0.3.1"
```

Add this to `sdkconfig.defaults` for playback ([Configuration](#configuration) has the other options):

```
CONFIG_USB_HOST_HW_BUFFER_BIAS_PERIODIC_OUT=y
CONFIG_USB_HOST_CONTROL_TRANSFER_MAX_SIZE=1024
```

- ESP-IDF 5.4: use the latest 5.4.x. 5.4.2 to 5.4.4 fix USB Host Library bugs in interface release, device close (a mutex leak), transfer sizes under heap poisoning, the ESP32-S3's host channel count and external hubs.
- ESP-IDF 6.x: the USB Host Library is the [`espressif/usb`](https://components.espressif.com/components/espressif/usb) component. This component's manifest adds it (1.7.0 or newer). It also fixes a root-port disconnect race that 5.x still has.
- The board must supply 5 V on the USB port. Without it nothing enumerates, not even a self-powered device.
  - ESP32-S3-DevKitC-1: bridge the `USB-OTG` solder pads on the back.
  - Waveshare ESP32-P4-ETH: the High Speed port is the 4-pin MX1.25 connector labelled USB (5 V, D-, D+, GND). The Type-C connector only powers and flashes the board.

To track unreleased changes, depend on the repository. For a local copy, use `path:` with the folder's path and no `git:`, or add the folder to `EXTRA_COMPONENT_DIRS`.

```yaml
dependencies:
  averyy/usb_host_uac2:
    git: https://github.com/Averyy/esp-uac2-host.git
    path: components/usb_host_uac2
```

## Call sequence

1. `usb_host_install()`, and a task that keeps calling `usb_host_lib_handle_events()`.
2. `uac2_host_install()`. With `create_background_task`, it starts the driver's event task.
3. The driver callback reports each streaming interface with its device address and interface number: `UAC2_HOST_DRIVER_EVENT_TX_CONNECTED` for playback, `UAC2_HOST_DRIVER_EVENT_RX_CONNECTED` for capture. Devices attached before the install are reported too. Pass both numbers to a task of your own.
4. `uac2_host_device_open()` opens one interface and returns its handle. A device with playback and capture has one handle for each.
5. Optional: `uac2_host_device_get_info()`, `uac2_host_get_device_alt_param()` and `uac2_host_device_get_sample_rate_range()` return the formats and rates. `uac2_host_device_print_info()` logs them.
6. `uac2_host_device_start()` picks an alternate setting for the format, sets the device's clock and starts the transfers. `channels` 0 matches any count, `bit_resolution` 0 takes the highest depth that fits. `sample_freq` is required.
7. `uac2_host_device_get_stream_info()` returns the sample layout to use: `sub_slot_size` bytes per sample, with `bit_resolution` valid bits at the top of the slot.
8. `uac2_host_device_write()` for playback, `uac2_host_device_read()` for capture.
9. `uac2_host_device_stop()`, or `uac2_host_device_suspend()` and `uac2_host_device_resume()` to pause without a new allocation.
10. `uac2_host_device_close()`, also after a disconnect. `uac2_host_uninstall()` works once every interface is closed.

## Example

This complete program plays a 1 kHz tone on one playback interface at a time. It restarts a stream that failed, and recovers from an unplug and from a [lost USB channel](#known-issues).

```c
#include <math.h>
#include <stdatomic.h>
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "usb/usb_host.h"
#include "usb/uac2_host.h"

#define SAMPLE_RATE   48000
#define CHANNELS      2
#define CHUNK_FRAMES  480
#define TONE_PERIOD   48

static const char *TAG = "player";

typedef struct {
    uint8_t addr;
    uint8_t iface_num;
} connection_t;

static QueueHandle_t s_connections;
static atomic_bool s_disconnected;

static void device_event_cb(uac2_host_device_handle_t dev,
                            const uac2_host_device_event_t event, void *arg)
{
    if (event == UAC2_HOST_DEVICE_EVENT_DISCONNECTED) {
        atomic_store(&s_disconnected, true);
    }
}

static void driver_event_cb(uint8_t addr, uint8_t iface_num,
                            const uac2_host_driver_event_t event, void *arg)
{
    if (event == UAC2_HOST_DRIVER_EVENT_TX_CONNECTED) {
        connection_t conn = { .addr = addr, .iface_num = iface_num };
        xQueueOverwrite(s_connections, &conn);
    }
}

static size_t fill_tone(uint8_t *out, const uac2_host_stream_info_t *info)
{
    const float amplitude = 0.1f * (float)(1u << (info->bit_resolution - 1));
    const int shift = info->sub_slot_size * 8 - info->bit_resolution;
    uint8_t *p = out;
    for (int frame = 0; frame < CHUNK_FRAMES; frame++) {
        float value = amplitude * sinf(2.0f * (float)M_PI * (frame % TONE_PERIOD) / TONE_PERIOD);
        uint32_t slot = (uint32_t)(int32_t)value << shift;
        for (int ch = 0; ch < CHANNELS; ch++) {
            for (int byte = 0; byte < info->sub_slot_size; byte++) {
                *p++ = (uint8_t)(slot >> (8 * byte));
            }
        }
    }
    return p - out;
}

static void write_until_stream_ends(uac2_host_device_handle_t dev)
{
    static uint8_t pcm[CHUNK_FRAMES * CHANNELS * 4];
    uac2_host_stream_info_t info;
    if (uac2_host_device_get_stream_info(dev, &info) != ESP_OK) {
        return;
    }
    size_t size = fill_tone(pcm, &info);
    esp_err_t err;
    do {
        err = uac2_host_device_write(dev, pcm, size, 1000);
    } while (err == ESP_OK || err == ESP_ERR_TIMEOUT);
}

static void close_interface(uac2_host_device_handle_t dev)
{
    bool port_off = false;
    esp_err_t err;
    while ((err = uac2_host_device_close(dev)) != ESP_OK && err != ESP_ERR_INVALID_ARG) {
        if (err == ESP_ERR_TIMEOUT && !port_off && !atomic_load(&s_disconnected)) {
            port_off = usb_host_lib_set_root_port_power(false) == ESP_OK;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    while (port_off && usb_host_lib_set_root_port_power(true) != ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

static void play(const connection_t *conn)
{
    const uac2_host_device_config_t open_cfg = {
        .addr = conn->addr,
        .iface_num = conn->iface_num,
        .callback = device_event_cb,
    };
    const uac2_host_stream_config_t stream_cfg = {
        .channels = CHANNELS,
        .bit_resolution = 0,
        .sample_freq = SAMPLE_RATE,
    };
    uac2_host_device_handle_t dev;

    atomic_store(&s_disconnected, false);
    esp_err_t err = uac2_host_device_open(&open_cfg, &dev);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "open: %s", esp_err_to_name(err));
        return;
    }
    do {
        err = uac2_host_device_start(dev, &stream_cfg);
        if (err == ESP_OK) {
            write_until_stream_ends(dev);
            err = uac2_host_device_stop(dev);
        }
    } while (err == ESP_OK && !atomic_load(&s_disconnected));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "start or stop: %s", esp_err_to_name(err));
    }
    close_interface(dev);
}

static void player_task(void *arg)
{
    connection_t conn;
    while (xQueueReceive(s_connections, &conn, portMAX_DELAY) == pdTRUE) {
        play(&conn);
    }
}

static void usb_host_task(void *arg)
{
    const usb_host_config_t host_cfg = {
        .intr_flags = ESP_INTR_FLAG_LEVEL1,
    };
    ESP_ERROR_CHECK(usb_host_install(&host_cfg));
    xTaskNotifyGive((TaskHandle_t)arg);
    while (true) {
        uint32_t flags;
        usb_host_lib_handle_events(portMAX_DELAY, &flags);
        if (flags & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) {
            usb_host_device_free_all();
        }
    }
}

void app_main(void)
{
    s_connections = xQueueCreate(1, sizeof(connection_t));
    xTaskCreate(usb_host_task, "usb_host", 4096, xTaskGetCurrentTaskHandle(), 21, NULL);
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    xTaskCreate(player_task, "player", 4096, NULL, 19, NULL);

    const uac2_host_driver_config_t driver_cfg = {
        .create_background_task = true,
        .task_priority = 20,
        .stack_size = 6144,
        .core_id = tskNO_AFFINITY,
        .callback = driver_event_cb,
    };
    ESP_ERROR_CHECK(uac2_host_install(&driver_cfg));
}
```

- With WiFi running, set `task_priority` to 24 ([Tasks](#tasks-priorities-and-cores)).
- The player task and its queue exist before the driver is installed, because an attached device is reported at once.
- `write()` returns `ESP_ERR_INVALID_STATE` as soon as the stream has ended for any reason, so the loop needs no other check.
- This program builds with ESP-IDF 5.4.0 and 6.0.3 and was run on an ESP32-S3 with a miniDSP 2x4 HD, without an unplug or a stream error. [basic_playback](examples/basic_playback) is a similar project, built for both chips before a release.

## Buffers

- `start()` allocates a ring buffer of `buffer_size` bytes, and `stop()` frees it. 0 means about 100 ms: 28,800 bytes for 48 kHz / 24-bit stereo in 3-byte slots, 153,600 for 192 kHz in 4-byte slots.
- `start()` returns `ESP_ERR_NO_MEM` when that doesn't fit into one free block. On the ESP32-P4, 176.4 and 192 kHz need PSRAM or a smaller `buffer_size`: playback and 4-channel capture at 192 kHz take 460 KB with the defaults.
- `buffer_size` must be at least the endpoint's `ep_max_packet_size`, and `buffer_threshold` at most `buffer_size`. Otherwise `start()` returns `ESP_ERR_INVALID_SIZE`. A threshold of 0 means half the buffer.
- `write()` copies its data into the ring buffer, all of it or nothing. It returns once the data is queued, not when it has been played.
  - `ESP_ERR_TIMEOUT`: the buffer stayed full, and nothing was queued. Write the same data again.
  - `ESP_ERR_INVALID_SIZE`: the data is larger than the whole buffer.
  - `ESP_ERR_INVALID_STATE`: the stream is not running.
- A write may end inside a sample frame. The driver keeps the rest until the next write completes the frame.
- Write from one task, and read from one task. A second writer waits until the first has queued its data, and can time out although its own data would fit.
- When the ring buffer is empty, the driver sends silence and the stream stays active.
- `read()` returns between 1 and `size` bytes. When the ring buffer is full, new captured audio is dropped.
- `stop()`, `suspend()` and `close()` discard the audio in the ring buffer. Audio in submitted transfers (about 9 ms by default) is still sent.
- Timeouts are rounded down to RTOS ticks. At ESP-IDF's default of 100 Hz, a timeout below 10 ms does not wait at all.
- The ring buffer's storage comes from `malloc()` and can lie in PSRAM. The transfers need internal DMA memory: 3 transfers of 3 ms by default.

`uac2_host_device_get_buffer_status()` reports the state of a running stream:

| Field | Meaning |
|---|---|
| `ring_bytes`, `ring_us` | Audio in the ring buffer, as bytes and as time |
| `ring_capacity` | Size of the ring buffer in bytes |
| `in_flight_us` | Audio in submitted transfers. `ring_us + in_flight_us` is about the delay from `write()` to the bus |
| `underrun_bytes` | Playback: silence sent because the ring buffer was empty, after the first written audio |
| `dropped_bytes` | Capture: bytes lost because the ring buffer was full |
| `missed_frames` | 1 ms USB frames that went without their packet, and failed packets. Each is a gap in the audio. At High Speed, lost packets of 125 µs are added up and rounded up to whole milliseconds, and a gap under 0.75 ms counts only if the USB Host Library reports its packets as lost. A gap shows up after about 12 ms. The count can go down again, because late news from the event task looks like a late packet |

To play everything before stopping, wait until the ring buffer is empty:

```c
esp_err_t drain_and_stop(uac2_host_device_handle_t dev)
{
    uac2_host_buffer_status_t status;
    while (uac2_host_device_get_buffer_status(dev, &status) == ESP_OK && status.ring_bytes > 0) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return uac2_host_device_stop(dev);
}
```

### Low latency

`CONFIG_UAC2_NUM_ISOC_URBS=2` and `CONFIG_UAC2_NUM_PACKETS_PER_URB=1` keep 2 ms of audio in submitted transfers instead of 9 ms. Keep the ring buffer nearly empty as well: write small pieces, each only when `ring_us` shows that it is needed.

From `write()` to the same audio in `read()`, measured on an ESP32-P4 through a miniDSP 2x4 HD at 48 kHz:

| Transfers | Ring buffer kept at | Delay |
|---|---|---|
| 3 of 3 ms (default) | 4 ms. 2 ms is too little and causes underruns | 20.8 ms |
| 2 of 1 ms | 0.5 ms | 11.6 ms |

The device takes about 7.5 ms of that. On an ESP32-S3 with 2 transfers of 1 ms, the delay was 13.7 to 14.7 ms.

Short transfers tolerate less delay of the USB interrupt: none was lost in 20 s with the CPU, the log and HID busy.

## Events and recovery

| Device event | Meaning | What to do |
|---|---|---|
| `UAC2_HOST_DEVICE_EVENT_TX_DONE` | The ring buffer fell below `buffer_threshold`. Comes once until the next `write()` | Write, unless a task already writes in a loop |
| `UAC2_HOST_DEVICE_EVENT_RX_DONE` | The ring buffer holds at least `buffer_threshold` bytes. Comes with every transfer while it does | Read |
| `UAC2_HOST_DEVICE_EVENT_TRANSFER_ERROR` | A transfer failed. Its audio is lost, and the stream goes on | Nothing. `missed_frames` counts it |
| `UAC2_HOST_DEVICE_EVENT_STREAM_ERROR` | The stream has ended: 10 transfers failed in a row, or none has completed for about half a second | `stop()`, then `start()` |
| `UAC2_HOST_DEVICE_EVENT_DISCONNECTED` | The device is gone | `close()`. The driver callback reports the device again when it comes back |

- Both callbacks run on the driver's event task. They must not block and must not call driver functions: signal a task instead.
- `close()` leaves the handle valid when it returns an error. Call it again until it returns `ESP_OK`, or the interface can't be reopened and the driver can't be uninstalled. `ESP_ERR_INVALID_ARG` means it was already closed.

If `stop()`, `suspend()` or `close()` returns `ESP_ERR_TIMEOUT` while the device is connected, the USB controller has most likely [lost a channel](#known-issues). Only power-cycling the port brings it back:

1. `usb_host_lib_set_root_port_power(false)`. Every device on the port disconnects. Don't call it once `DISCONNECTED` has come: the USB Host Library then aborts when the device is closed (read in its source, not tested).
2. Wait for `DISCONNECTED`, and call `close()` on every open interface until it returns `ESP_OK`.
3. `usb_host_lib_set_root_port_power(true)`. Repeat it while it returns `ESP_ERR_INVALID_STATE`: the library is still releasing the port.
4. The device enumerates again, and the driver callback reports its interfaces.

## Tasks, priorities and cores

| Task | Priority |
|---|---|
| USB Host Library (`usb_host_lib_handle_events()`) | 21 in the examples |
| Driver's event task (`task_priority`) | 20, or 24 (`configMAX_PRIORITIES - 1`) when WiFi runs. The [known issues](#known-issues) say why |
| Your task that calls `write()` or `read()` | Below the driver's task. 19 is enough |

- The driver's task moves the audio between the ring buffer and the bus. A task with a higher priority that never blocks, for example one that calls `write()` with a timeout of 0 in a loop, stalls the stream and `close()`.
- `core_id` takes a core number or `tskNO_AFFINITY`. ESP-IDF runs the WiFi task on core 0 by default, and the measurements with WiFi were made with the driver's task on core 1.
- The examples and the tests use a `stack_size` of 6144.
- With `create_background_task = false`, call `uac2_host_handle_events()` in a loop from one task for as long as the driver is installed. Go on after `ESP_OK` and `ESP_ERR_TIMEOUT`. `ESP_FAIL` means that an uninstall has started: stop calling it.

## Configuration

USB Host Library options:

| Option | Setting |
|---|---|
| `CONFIG_USB_HOST_HW_BUFFER_BIAS_PERIODIC_OUT` | `y` for playback. See [USB FIFO](#usb-fifo) |
| `CONFIG_USB_HOST_ISR_HANDLER_IN_IRAM` | The driver turns it on for the ESP32-P4. On the ESP32-S3 it isn't needed |
| `CONFIG_USB_HOST_CONTROL_TRANSFER_MAX_SIZE` | 1024. A device whose configuration descriptor is larger does not enumerate. ESP-IDF's default of 256 is too small for the miniDSP 2x4 HD (373 bytes), and 512 for composite headsets such as Apple USB-C EarPods |
| `CONFIG_USB_HOST_HUBS_SUPPORTED` | `y` for a device behind a hub, including a hub inside the device (some Bose headsets) |
| `CONFIG_USB_HOST_CLIENT_EVENT_HANDLING_PER_CLIENT` | Keep this default of `espressif/usb` 1.7.0. The driver does not compile with `CONFIG_USB_HOST_CLIENT_EVENT_HANDLING_ALL_CLIENTS` |

Driver options (menu "UAC2 Host Driver"):

| Option | Default | Range | Effect |
|---|---|---|---|
| `CONFIG_UAC2_NUM_ISOC_URBS` | 3 | 2 to 8 | Transfers in flight |
| `CONFIG_UAC2_NUM_PACKETS_PER_URB` | 3 | 1 to 8 | Milliseconds of audio per transfer: that many packets at Full Speed, 8 times as many at High Speed with `bInterval` 1. More tolerate a later interrupt, and add latency and memory |
| `CONFIG_UAC2_USB_ISR_IN_IRAM` | on | | ESP32-P4 only: make the USB interrupt handler fast enough for High Speed ([known issues](#known-issues)). Turns on `CONFIG_USB_HOST_ISR_HANDLER_IN_IRAM` and compiles the USB Host Library, its hardware layer and the driver with `-O2`. Takes about 5 KB of RAM |
| `CONFIG_UAC2_USB_START_GUARD` | on | | Keep isochronous and interrupt transfers from starting at a frame boundary, where the USB controller can stop ([known issues](#known-issues)) |
| `CONFIG_UAC2_USB_ADDRESS_GUARD` | on | | Skip the USB addresses to which the controller sends no playback packets ([known issues](#known-issues)) |
| `CONFIG_UAC2_CTRL_XFER_TIMEOUT_MS` | 5000 | 1000 to 30000 | Timeout of a control request |
| `CONFIG_UAC2_CTRL_XFER_MAX_SIZE` | 256 | 194 to 1024 | Largest class-specific control request, in bytes |
| `CONFIG_UAC2_MAX_CONSECUTIVE_ERRORS` | 10 | 1 to 100 | Failed transfers in a row that end a stream with `STREAM_ERROR` |
| `CONFIG_UAC2_ALLOW_DUPLEX` | off | | Allow [playback and capture at once](#playback-and-capture-at-once) on the ESP32-S3. The ESP32-P4 always allows it |
| `CONFIG_UAC2_ALLOW_UNADVERTISED_RATES` | off | | Send rates outside the device's advertised ranges with a warning instead of refusing them |
| `CONFIG_UAC2_STOP_STREAMS_ON_RESTART` | off | | Stop running streams before `esp_restart()`, for devices that misbehave otherwise. The miniDSP 2x4 HD isn't known to need it. Uses one of ESP-IDF's five shutdown handlers |

### USB FIFO

The ESP32-S3's USB controller has 800 bytes of FIFO for all directions. The USB Host Library refuses an endpoint whose `wMaxPacketSize` doesn't fit, and `start()` then returns `ESP_ERR_NOT_SUPPORTED`. The limits per setting, calculated from the library's source:

| Setting | Playback endpoint up to | Capture endpoint up to |
|---|---|---|
| `CONFIG_USB_HOST_HW_BUFFER_BIAS_PERIODIC_OUT` | 600 bytes, or 596 with `espressif/usb` 1.6.1 and newer | 128 bytes |
| `CONFIG_USB_HOST_HW_BUFFER_BIAS_BALANCED` (default) | 128 bytes | 408 bytes |
| `CONFIG_USB_HOST_HW_BUFFER_BIAS_IN` | 128 bytes | 600 bytes |
| Split for playback and capture (below) | 360 bytes | 368 bytes |

Bytes per 1 ms packet at Full Speed: 192 at 48 kHz / 16-bit stereo, 288 at 48 kHz / 24-bit stereo in 3-byte slots, 384 in 4-byte slots, 576 at 96 kHz / 24-bit stereo in 3-byte slots. Endpoints usually allow one sample frame more: 294 bytes on the miniDSP 2x4 HD at 24 bits.

The ESP32-P4's High Speed controller has 3,584 bytes, enough for playback and capture at once:

| Setting | Playback endpoint up to | Capture endpoint up to |
|---|---|---|
| `CONFIG_USB_HOST_HW_BUFFER_BIAS_PERIODIC_OUT` | 1,024 bytes | 516 bytes |
| `CONFIG_USB_HOST_HW_BUFFER_BIAS_BALANCED` (default) | 512 bytes | 1,024 bytes |

Bytes per 125 µs packet in 4-byte slots: 48 at 48 kHz stereo, 192 at 192 kHz stereo, 384 at 192 kHz with 4 channels.

### Playback and capture at once

The ESP32-P4 needs no setting for it. On the ESP32-S3 the driver refuses a stream while one in the other direction runs (`ESP_ERR_NOT_SUPPORTED`). To allow it:

1. Set `CONFIG_UAC2_ALLOW_DUPLEX=y`.
2. Install the USB Host Library with a FIFO split that fits both endpoints. The field needs ESP-IDF 5.5 or newer. 5.4.3 has it too, but was not tried.

```c
usb_host_config_t host_config = {
    .intr_flags = ESP_INTR_FLAG_LEVEL1,
    .fifo_settings_custom = {
        .nptx_fifo_lines = UAC2_HOST_DUPLEX_FIFO_NPTX_LINES,
        .ptx_fifo_lines = UAC2_HOST_DUPLEX_FIFO_PTX_LINES,
        .rx_fifo_lines = UAC2_HOST_DUPLEX_FIFO_RX_LINES,
    },
};
ESP_ERROR_CHECK(usb_host_install(&host_config));
```

- The device must support both directions at once. The miniDSP 2x4 HD does. On an ESP32-S3 at 48 kHz, no packet was lost in 30 minutes, with HID commands running and two tasks reading flash and PSRAM.
- Keep tasks that write or read below the priority of the driver's task. One that runs above it and fills an empty ring buffer can keep the driver from sending for longer than the 9 ms that are on their way.
- Both streams must use the same sample rate, because they share the device's clock.
- Stopping one stream while the other runs can take up to 10 RTOS ticks longer, inside `usb_host_interface_release()` (ESP-IDF 5.5.4 and newer, and 6.x).

## Playback time

To line playback up with a recording or another clock, read `uac2_host_device_get_audio_start_time()`: the `esp_timer_get_time()` value at which the first written audio went out on the bus. It returns 0 until then, and gets more exact during the first second. On an ESP32-S3 with little else to do it is 10 to 20 µs late.

- Don't add a constant to `uac2_host_device_get_start_time()` instead. That is the time of the first submitted transfer. The audio follows 12 to 13 ms later with the default options, a random error of up to 1 ms.
- The time the device takes to play what it received is not included. If it must be the same in every play, start with `.flags = UAC2_FLAG_STREAM_RESET_DEVICE_BUFFER`. The miniDSP 2x4 HD needs it at Full Speed: measured with a microphone, 11 of 40 plays came 1 ms late without the flag, and all 35 plays with it were exact to 0.02 ms.
- At High Speed, leave the flag out for the 2x4 HD: in 24 plays each at 48 kHz, the delay varied by 0.16 ms without it and by 1.5 ms with it.

## Volume and mute

- Channel 0 is the master, 1 and up are single channels. Volumes are in 1/256 dB. `uac2_host_device_get_volume_range()` returns the range.
- `uac2_host_device_set_volume_percent()` maps 0 to 100 linearly to the range in dB.
- `uac2_host_device_set_volume_all_channels()` and `uac2_host_device_set_mute_all_channels()` set the master and every channel, and go on when the device refuses the master control.
- `ESP_ERR_NOT_SUPPORTED` means that the control is missing or read-only, or that no feature unit is directly connected to the stream's terminal.
- Muting before `start()` and unmuting once audio flows avoids start-up noise on some DACs.

## Upgrading from 0.2.0

- Recompile. `uac2_host_buffer_status_t` has a new last field, `missed_frames`. Update hand-written bindings, such as Rust FFI, before calling `uac2_host_device_get_buffer_status()`.
- Handle `STREAM_ERROR` and `ESP_ERR_TIMEOUT` from `stop()`, `suspend()` and `close()` as described in [Events and recovery](#events-and-recovery). When the USB controller lost a channel, 0.2.0 sent no event, only `write()` timed out, and these three functions hung.
- A stream now goes on after a failed transfer and reports `TRANSFER_ERROR`. 0.2.0 ended it without an event.
- Replace `uac2_host_device_get_start_time()` plus a constant with `uac2_host_device_get_audio_start_time()`.
- `uac2_host_install()` returns `ESP_ERR_NO_MEM` when its task can't be created. 0.2.0 returned `ESP_OK`.
- Alternate settings with float, DSD or unsigned PCM8 samples, or an invalid `bSubslotSize`, are no longer listed or picked.

From 0.1.x, also read the Breaking Changes of 0.1.3 and 0.2.0 in the [CHANGELOG](CHANGELOG.md).

## Limits

- One clock per device. A clock selector is followed through its first input, and the driver neither reads nor changes the active one.
- `uac2_host_device_set_sample_rate()` returns `ESP_ERR_INVALID_STATE` while a stream on the device is started or suspended. `start()` sets the stream's own rate.
- 44.1 kHz on an asynchronous playback endpoint needs its feedback endpoint. Implicit feedback is not supported.
- Data endpoints must use `bInterval` 1 at Full Speed, and 1 to 6 at High Speed (a packet every 125 µs to 4 ms). Only a device's first 8 PCM streaming alternate settings are used.
- At High Speed, an endpoint gets one transaction per microframe (up to 1,024 bytes), because the USB Host Library doesn't program more. An alternate setting whose packets don't fit into one is skipped.
- UAC 1.0 devices are ignored with an INFO log line. Espressif's [`usb_host_uac`](https://components.espressif.com/components/espressif/usb_host_uac) drives them and can run alongside:
  - Use 1.5.1 or newer. Older versions crash in `uac_host_device_open()` when a device's first AudioControl interface is UAC2 ([esp-usb#650](https://github.com/espressif/esp-usb/issues/650)).
  - Its connect callback also reports UAC2 interfaces. Open only interfaces whose `bInterfaceProtocol` is 0 from it. A VID/PID list can't separate a device that has both kinds.
  - On such a device, 1.5.1 refuses every interface with `ESP_ERR_NOT_SUPPORTED`, UAC1 ones included.

## Known issues

- **USB stops when a transfer starts at a frame boundary.** If ESP-IDF starts an isochronous or interrupt transfer just as a USB frame ends, the controller can fail without an error. On the ESP32-S3, that endpoint stops ([esp-usb#627](https://github.com/espressif/esp-usb/issues/627)). On the ESP32-P4 at High Speed, all of USB stops.
  - The driver prevents it with `CONFIG_UAC2_USB_START_GUARD`, which is on by default. It wraps `usb_dwc_hal_chan_activate()` with the linker's `--wrap` option, holds such a start back for up to 25 µs at High Speed or 120 µs at Full Speed, and covers every USB class driver in the application. [Cause and measurements](https://github.com/Averyy/esp-uac2-host/blob/main/docs/bug-usb-channel-start.md).
  - If your application wraps that function itself, turn the option off and do the same in your wrapper. The linker would otherwise use one of the two without a message.
  - Without the guard: when playback or capture stops, `STREAM_ERROR` comes after about half a second, and `stop()` and `close()` return `ESP_ERR_TIMEOUT`. When only the feedback endpoint stops, playback goes on at the last reported rate, and `stop()` returns `ESP_ERR_TIMEOUT` after about a second. Then power-cycle the root port ([Events and recovery](#events-and-recovery)).
- **No playback after every 16th connection.** The controller sends no isochronous or interrupt OUT packets to an address that is a multiple of 16 when the endpoint's maximum packet size is above 64 bytes (ESP32-S3) or 256 bytes (High Speed port of the ESP32-P4). ESP-IDF gives every new connection the next address.
  - The driver prevents it with `CONFIG_UAC2_USB_ADDRESS_GUARD`, which is on by default: ESP-IDF then skips these addresses. It wraps three functions of the USB Host Library with the linker's `--wrap` option and covers every USB class driver in the application. [Cause and measurements](https://github.com/Averyy/esp-uac2-host/blob/main/docs/bug-usb-address-16.md).
- **Gaps when the USB interrupt is late.** A flash write or erase, a long critical section, or `uxTaskGetSystemState()` with many tasks can hold it up. At Full Speed:
  - More than about 0.7 ms late: the audio has a gap.
  - About 3 ms or more, when all packets of the next transfer have passed: the audio stands still for 64 ms, and the USB Host Library reports no error.
  - `missed_frames` counts both. Keep flash writes away from running streams. If you can't, set `CONFIG_UAC2_NUM_PACKETS_PER_URB=8`: the interrupt then has a deadline every 8 ms, and only a delay of about 8 ms or more costs the 64 ms.
  - `CONFIG_USB_HOST_ISR_HANDLER_IN_IRAM` (`espressif/usb` 1.7.0 or newer) makes the interrupt faster, but it still waits for a flash write to finish.
- **Lost packets at High Speed (ESP32-P4).** Between two transfers, the USB interrupt has less than 125 µs to start the next one. When it is later, the first packet is lost, which is audible as a tick ([esp-usb#654](https://github.com/espressif/esp-usb/issues/654)). When it is about 3 ms late, the audio stands still for 8 ms.
  - `CONFIG_UAC2_USB_ISR_IN_IRAM`, on by default, prevents it. Measured at 192 kHz with capture, while two tasks kept reading flash and PSRAM: none was lost in 30 minutes. With the handler in flash, packets were lost within seconds.
  - Critical sections of your own, and queues or ring buffers that copy large blocks inside one (`xRingbufferSend()` with 15 KB in PSRAM takes up to 0.4 ms), have the same effect. So have flash writes.
  - The driver logs a warning with the number of lost packets, and `missed_frames` counts them.
- **Gaps with WiFi.** While the network is busy, playback can have gaps of 3 to 6 ms unless `task_priority` is 24.
  - Cause: when the WiFi task (priority 23) waits for a lock, FreeRTOS lends its priority to the task that holds it, often lwIP's (18). After the lock is free, that task can keep its core until it blocks, although the driver's task is ready: ESP-IDF 6.0.3 doesn't look for a waiting task when a priority drops back and the task that wanted the lock belongs to the other core.
  - Measured with the driver's task on core 1 and web pages loading during playback: at priority 20 the task started up to 4 ms late about 25 times a minute, and about one play in 60 had a gap. At 24 it was never more than 0.5 ms late, and none of 200 plays had such a gap.
- **Silent miniDSP 2x4 HD.** When the ESP32 is hardware-reset (reset pin, flashing) during a stream with 5 V still on the port, the device sometimes accepts USB audio but plays nothing until it is power-cycled or rebooted with its own HID command. The driver can't detect it. 2 of 8 such resets did it in controlled tests with an ESP32-S3. `esp_restart()`, a reset without a running stream and unplugging the cable did not. On an ESP32-P4 at High Speed, the device played again after 10 of 10 hardware resets during a stream.
- **Frozen miniDSP 2x4 HD.** The device keeps the rate of its USB clock until its power is cut. When a computer or an ESP32-P4 has used it above 48 kHz and a Full Speed host such as the ESP32-S3 resets it next, it stops answering on USB until its power is cut (3 of 3 at 192 kHz).
  - The driver can't prevent it, because the freeze comes before the first request of the USB Host Library.
  - Before you move the device to an ESP32-S3, set 48 kHz with `uac2_host_device_set_sample_rate()` or cut its power.
  - An application can send the request itself right after the reset: [minidsp-open](https://github.com/Averyy/minidsp-open/blob/main/docs/bug-usb-clock-freeze.md) does.

## Reporting a problem

[Open an issue](https://github.com/Averyy/esp-uac2-host/issues), also to report a device that works. Include:

- the device's name and VID:PID, and its descriptors if you can get them (`lsusb -v -d VID:PID` on Linux)
- the ESP-IDF version and the USB Host settings from `sdkconfig`
- the driver's log, including the output of `uac2_host_device_print_info()`
- what you expected and what happened

## Acknowledgements

The driver's structure (install/uninstall lifecycle, device discovery, reference-counted interfaces, ring-buffered isochronous streaming) follows Espressif's UAC1 driver, [`usb_host_uac`](https://github.com/espressif/esp-usb/tree/master/host/class/uac/usb_host_uac) (Apache-2.0).
