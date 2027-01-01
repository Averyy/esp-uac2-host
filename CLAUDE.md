# esp-uac2-host

USB Audio Class 2.0 host driver for the ESP32-S3 (Full Speed) and the ESP32-P4 (High Speed). An ESP-IDF component in C, published in Espressif's registry as `averyy/usb_host_uac2`.

## Rules

- Public repository. No serial numbers, port names, LAN addresses or names of private projects in files, commits or pull requests.
- The driver works with any UAC2 device: no product list and no code for one product.
- Test on real hardware before a push to `main` or a release: the harness in `main/`, then minidsp-open. Successful USB transfers don't prove that anything can be heard.
- minidsp-open declares the API by hand in Rust (`app-esp32/src/usb_audio.rs` there). Changes to `uac2_host.h` must keep it working: add functions, don't extend `uac2_host_dev_alt_param_t`.
- `components/usb_host_uac2/CHANGELOG.md`, Unreleased: what users notice, as short bullets. `PROGRESS.md`: test results and open items.
- `ref/` is read-only.

## Commands

Activate ESP-IDF first (`README.md`, "Building").

- Parser: `IDF_PATH=~/esp/esp-idf test/host/run.sh`
- Driver on a simulated USB bus: `test/host/driver/run.sh`, needs ESP-IDF 5.x
- Harness on a board: `idf.py -p PORT build flash monitor`, for the ESP32-P4 see `README.md`
- All firmware builds in CI: `gh workflow run build.yml --ref BRANCH`. A push starts only two of them.
- Release: `docs/TODO-publish-component-registry.md`

## Traps

- Build for the ESP32-P4 with ESP-IDF 6.1. 5.4 doesn't know the board's chip revision.
- Delete an old `sdkconfig` after a Kconfig change. It lacks the new options.
- Don't flash or reset a board while it streams to a miniDSP 2x4 HD. The device can stay silent until it restarts (`PROGRESS.md`).
- While it is a USB host, the ESP32-S3's USB port can't be used for the log or for flashing. Use its UART connector.

## Where to look

- `components/usb_host_uac2/README.md`: setup, options and known issues. `llms.txt`: API and internals. `PROJECT.md`: design
- `docs/`: `bug-*` causes and fixes, `ref-*` research, `TODO-*` open work
- `CLAUDE.local.md` (not in git): the maintainer's boards, ports and tool folders
