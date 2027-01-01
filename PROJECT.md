# Design

What the driver is built on, its design goals, and how UAC2 differs from UAC1. The API and the driver's internals are in [llms.txt](llms.txt), the research from before the implementation in [docs/ref-research.md](docs/ref-research.md).

## Layers

| Layer | Part |
|---|---|
| Application | For example minidsp-open, which plays measurement sweeps |
| `usb_host_uac2` (this driver) | Descriptor parsing, clock, streams, volume and mute |
| USB Host Library | Component `usb` in ESP-IDF 5.x, `espressif/usb` on 6.x |
| Host controller driver (DWC_OTG) | Scatter/gather DMA |
| ESP32-S3 USB OTG | Full Speed (12 Mbit/s), 8 host channels, 1024 bytes of FIFO |
| ESP32-P4 USB OTG | High Speed (480 Mbit/s), 16 host channels, 4096 bytes of FIFO |

## Design goals

1. Claim only the audio streaming interface in use. Other class drivers can use the rest of a composite device, such as the miniDSP's HID interface.
2. Support playback (isochronous OUT) and capture (isochronous IN).
3. Take rates, bit depths and channel counts from the device. The application picks one.
4. Offer blocking read and write over a ring buffer, as Espressif's UAC1 driver does.
5. Tell the application exactly when the first audio went out (`uac2_host_device_get_audio_start_time()`), for measurements.
6. Report every UAC2 streaming interface by USB address and interface number, and let the application decide what to open. There is no VID/PID list.
7. Keep only the transfers in internal DMA memory. The ring buffer comes from `malloc()` and can lie in PSRAM.

## UAC2 compared with UAC1

| | UAC1 | UAC2 |
|---|---|---|
| `bInterfaceProtocol` | 0x00 | 0x20 (IP_VERSION_02_00) |
| Clock | None in the descriptors | Clock source, selector and multiplier entities |
| Set the sample rate | SET_CUR on the endpoint, 3 bytes little-endian | CUR on the clock source, 4 bytes little-endian |
| Supported rates | In the Format Type I descriptor (`bSamFreqType`, `tSamFreq[]`) | RANGE request to the clock source |
| Control requests | SET_CUR, GET_CUR, GET_MIN, GET_MAX, GET_RES, SET_MEM, GET_MEM | CUR (0x01) and RANGE (0x02), direction in `bmRequestType` |
| Format Type I descriptor | `bSamFreqType` and the rates | `bSubslotSize` and `bBitResolution` |
| AudioControl header | Lists the streaming interfaces (`baInterfaceNr[]`), `bcdADC` 0x0100 | No list, `bCategory`, `bcdADC` 0x0200 |
| Feature unit controls | 1 or 2 bytes per channel | 4 bytes per channel |
| Feedback at Full Speed | 3-byte 10.14 | 4-byte 16.16 from XMOS devices, 3-byte 10.14 from others |

XMOS firmware can present UAC1 at Full Speed (`XUA_AUDIO_CLASS_FS=1`), and some XMOS devices offer UAC1 as a second configuration. The miniDSP 2x4 HD presents UAC2. This driver handles UAC2 only: [docs/TODO-uac1-coexistence.md](docs/TODO-uac1-coexistence.md) says why.

## Clock requests

Clock entities in the AudioControl interface:

| Entity | Subtype | Content |
|---|---|---|
| Clock source | 0x0A | The oscillator. `bmAttributes`: external, or internal and fixed, variable or programmable. `bmControls`: rate and validity |
| Clock selector | 0x0B | Picks one of `bNrInPins` clocks (`baCSourceID[]`) |
| Clock multiplier | 0x0C | Multiplies the clock `bCSourceID` by a numerator and divides it by a denominator |

Input and output terminals name their clock in `bCSourceID`. The host follows selectors and multipliers to the clock source, as Linux does in `__uac_clock_find_source()` (`sound/usb/clock.c`), and sends its requests there:

| Field | Set the rate | Read the supported rates |
|---|---|---|
| `bmRequestType` | 0x21 (class, interface, OUT) | 0xA1 (class, interface, IN) |
| `bRequest` | 0x01 (CUR) | 0x02 (RANGE) |
| `wValue` | 0x0100 (SAM_FREQ_CONTROL << 8) | 0x0100 |
| `wIndex` | (clock source ID << 8) + AudioControl interface number | The same |
| `wLength` | 4 | 194 in this driver, room for 16 ranges |
| Data | Rate in Hz, 4 bytes little-endian | `wNumSubRanges` (2 bytes), then `dMIN`, `dMAX` and `dRES` (4 bytes each) per range |

## Streaming

- Start order: claim the interface, set the clock, SET_INTERFACE, submit transfers. Linux snd-usb-audio uses the same order for UAC2.
- At Full Speed, one packet goes out per 1 ms frame. The USB FIFO limits its size: [llms.txt](llms.txt), Hardware Constraints.
- Isochronous packets are never sent again. The status of each packet has to be checked.
