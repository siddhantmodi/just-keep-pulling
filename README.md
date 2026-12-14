# just_keep_pulling

Zephyr RTOS based firmware for a dynamometer for measuring finger strength for rock climbers. Based on the open-source Crimpdeq.

Built on the nRF Connect SDK (NCS) for the Seeed XIAO nRF54LM20A, in C++23, with GoogleTest unit tests and Bumble BLE integration tests that run on `native_sim`.

The firmware is `app_main`: a finger-strength dynamometer for the Seeed XIAO nRF54LM20A with an ADS1220 load-cell ADC, compatible with the Tindeq Progressor app (Bluetooth protocol as implemented by [Crimpdeq](https://github.com/crimpdeq)). It advertises as `Progressor_NNNN` and answers the Progressor commands: tare, start/stop measurement (streaming timestamped samples), app version, Progressor ID, battery voltage (from the nPM1300 PMIC) and shutdown. It also answers the Crimpdeq commands that the [Crimpdeq app](https://app.crimpdeq.com) uses for a linear calibration, the sample rate and the battery state (below). Calibration, the sample rate and the full device ID are also on our own JustKeepPulling service, beside the standard Device Information and Battery services. On a low battery it sends the Progressor low-power warning and puts the PMIC in ship mode. After 5 minutes idle (10 with the app connected, even while measuring if nobody pulls) it powers off (the PMIC's ship mode) until the button is pressed or USB is plugged in; a press in the last 10 s keeps it on, without a tare. Holding the button for 3 s powers it off too. A press tares, as do boot and unplugging USB: like the app's tare, it waits up to 2 s for a steady reading. A double press switches the display between kg and lb, remembered across power cycles. On USB it only charges, and stays on. The battery level comes from Nordic's nRF Fuel Gauge on the nPM1300's readings; the power-off stays on the voltage (3.3 V). OTA updates are still to come; see `docs/architecture.md` for the patterns it follows and `docs/app_main.md` for how its parts connect.

## Bluetooth services

| Service | UUID | For |
|---|---|---|
| Tindeq Progressor | `7e4e1701-1ea6-40c9-9dcc-13d34ffead57` | The Tindeq app: tare, measurements, battery voltage, ID, version. The Crimpdeq app: also calibration, sample rate, battery state |
| JustKeepPulling | `a6bd0001-a614-4d5e-b412-e86a44627954` | Calibration, sample rate, device ID: any GATT client (e.g. nRF Connect) |
| Device Information, Battery | standard | Firmware version and battery level in generic apps |

JustKeepPulling characteristics (values little-endian; each has a user description, which nRF Connect shows as its name):

| UUID | Name | Access | Value |
|---|---|---|---|
| `a6bd0002-…` | Calibration | read, notify | status `u8` (0 ok, 1 measuring, 2 full, 3 fit rejected, 4 failed), points `u8`, factor `f32` (g per ADC code) |
| `a6bd0003-…` | Add calibration point (kg) | write | the load in kg, `f32` (≥ 0) |
| `a6bd0004-…` | Reset calibration | write | `01` |
| `a6bd0005-…` | Sample rate (SPS) | read, write | `u16`: 20, 45, 90, 175, 330, 600 or 1000; used from the next measurement, saved |
| `a6bd0006-…` | Device ID | read | 6 bytes, as displayed (the Progressor ID sends them reversed) |

A malformed write gets an ATT error: Invalid Attribute Value Length for a wrong size, Value Not Allowed for a bad value.

Crimpdeq commands on the Progressor control point (its firmware before calibration models, so its app offers the linear model only). A command's value follows the opcode directly, as the Crimpdeq app writes it, or after a length byte. Responses are code, length, value, as the Progressor's:

| Opcode | Command | Value | Response |
|---|---|---|---|
| `69` | Add calibration point | the load in kg, `f32` | `05` factor `f32`, then `06` per point: raw code before the tare `f32`, kg `f32` |
| `72` | Get calibration | | as `69` |
| `74` | Default calibration | | as `69`: the default factor, no points |
| `78` | Remove calibration point | index `u8` | as `69` if removed; then `09`: removed `u8` |
| `75` | Set sample rate | `u16` SPS | `07`: the rate in use, `u16` (unchanged for an unsupported one) |
| `76` | Get sample rate | | `07` |
| `77` | Get battery status | | `08`: charge `u8` %, charging `u8` |

### Calibrating with the Crimpdeq app

Open [app.crimpdeq.com](https://app.crimpdeq.com) in Chrome (desktop or Android; not iOS), or the Crimpdeq app on Android, connect to `Progressor_NNNN` and use the calibration tools: it waits for a steady reading of each known load, adds the point, and shows each point's residual against the factor. Calibration models (quadratic, piecewise) are not supported: the app offers the linear model.

### Calibrating with nRF Connect

1. Connect to `Progressor_NNNN`, open the JustKeepPulling service and enable notifications on **Calibration**.
2. Optionally start over: write `01` to **Reset calibration** (back to the default factor; the saved one is erased).
3. With nothing on the load cell, write `00 00 00 00` (0 kg) to **Add calibration point (kg)**. Calibration notifies `01` (measuring, about 1.25 s, keep it still), then `00` with one point.
4. Hang a known load and write its weight as a little-endian float: 5 kg `00 00 A0 40`, 10 kg `00 00 20 41`, 20 kg `00 00 A0 41` (any other: `struct.pack("<f", kg).hex()` in Python). From the second different load on, the factor is refitted and saved; a repeated weight (e.g. 0 kg twice) is just kept.
5. Add more loads for a better fit (up to 20 points; status `02` means full, reset to start over). Status `03` means the new point gave an implausible factor: it was dropped, and the other points and the factor kept.

The factor and the points are saved, so they survive a reboot and the next point refits with all of them, as in Crimpdeq.

## Repository layout

```
west.yml              West manifest: sdk-nrf (allowlisted) and googletest, fetched into ../deps
west_setup.sh         Initialize/update the west workspace and apply zephyr/patches.yml (run by the devcontainer and CI)
zephyr/module.yml     This repo is a Zephyr module, so lib/, drivers/ and dts/ are available to every app and test
zephyr/patches.yml    Upstreamable patches to dependencies (zephyr/patches/), applied by west_setup.sh (west patch)
lib/
  fw/                 Header-only C++ helpers: fw::Result, fw::ChannelRef (zbus), fw::QueueRef (k_msgq), fw::ScopedLock, fw::settings
  hal/                Hardware capability interfaces (<hal/...>), Zephyr implementations (<hal/zephyr/...>), GoogleMocks (<hal/mocks/...>)
  gtest/              GoogleTest/GoogleMock as a Zephyr library (CONFIG_GTEST), test-only
drivers/              Repo-owned Zephyr drivers and emulators: ADS1220 load-cell ADC (+ chip emulator), nPM1300 PMIC emulator
include/jkp/          Their headers; dts/bindings/ holds their devicetree bindings
ui/                   The display UI spec (ui/README.md) and its assets: screens, fonts (Barlow, SIL OFL), LVGL icons and layout (CONFIG_JKP_UI_ASSETS)
docs/architecture.md  Design rules, layers, why C++, and when to revisit them
docs/app_main.md      app_main's class diagram (Mermaid): interfaces, implementations, modules, drivers
app_main/             The dynamometer firmware (XIAO nRF54LM20A; native_sim for tests)
  boards/             Devicetree overlays per board (aliases load-cell-adc, pmic-charger, pmic-regulators: the real parts or emulated ones)
  debug.conf          Debug build variant: adds logging and the shell
  src/main.cpp
  src/channels/       zbus channels: the message contracts shared by every layer
  src/managers/       Own a thread and an event queue (device_manager, measurement_manager, power_manager, ui_manager)
  src/services/       One subsystem or peripheral each (identity_svc, load_cell_svc, ble_svc and its GATT services, pmic_svc, button_svc, update_svc)
  src/modules/        Pure logic, no Zephyr (calibration, progressor)
  src/debug_shell/    "jkp" shell commands, debug builds only
  src/emulated_load/  Emulated pulls on the user button, emulated-ADC and display_sim builds only
    <component>/      Each component:
      inc/            Public API
      src/            Implementation
      mocks/          GoogleMock of its interface, for consumers' tests
      test/           GoogleTest unit test (its own small native_sim app)
  integration/        pytest + Bumble tests of the whole app over BLE, acting as the Tindeq app and as a generic GATT client (app_main/testcase.yaml)
pylib/zephyr_bumble/  Reusable pytest plugin: Bumble virtual central for native_sim BLE apps
requirements-test.txt Python dependencies of the integration tests (installed by west_setup.sh)
scripts/              check_format.sh, check_layering.sh, run_clang_tidy.py
.github/workflows/    CI
```

Other applications (factory, calibration, samples) go in their own top-level `app_<name>/` directories, with the same layout.

The west workspace topdir is the **parent** of this repo; dependencies live in `../deps/`. In the devcontainer that is `/home/user/workspace`, with this repo at `/home/user/workspace/just-keep-pulling`.

## Patterns

- **Errors:** anything that can fail returns `fw::Result<T>` (`std::expected<T, std::errc>`). Zephyr return codes are converted with `fw::err::check()` / `fw::err::from_zephyr()`.
- **C++:** C++23, no exceptions, no RTTI.
- **Interfaces at every layer:** a component's public header holds an interface (`load_cell_svc::ILoadCell`) and an accessor to its production instance (`load_cell_svc::load_cell()`). Logic classes take interfaces in their constructors (hardware ones from `lib/hal`, e.g. `hal::ILoadCellAdc`), so unit tests inject GoogleMocks; each component's production file binds the real hardware (`hal::zephyr::Ads1220` on `load-cell-adc`). See `app_main/src/services/load_cell_svc/`.
- **Kernel, zbus, settings:** used for real in unit tests (the tests run on `native_sim`), wrapped only where it removes C boilerplate. See [docs/architecture.md](docs/architecture.md) for the rules.
- **Managers and zbus:** a manager thread is the only caller of single-threaded services. zbus listeners copy messages into its event queue (see `app_main/src/managers/measurement_manager/` and [docs/architecture.md](docs/architecture.md)).
- **Unit tests:** GoogleTest, built for `native_sim` and run by Twister (`harness: gtest`). A test's `prj.conf` sets `CONFIG_GTEST=y`; tests are tagged `unit`.
- **Integration tests:** the real app on `native_sim`, driven over BLE by a Bumble virtual central (`harness: pytest`, `pylib/zephyr_bumble`); tagged `integration`.

## Building

From the workspace topdir (`/home/user/workspace` in the devcontainer):

On the XIAO, every build includes MCUboot, and `west flash` writes it and the signed app. Local builds, and CI's debug builds and pull requests, are signed with MCUboot's public development key; CI signs release builds pushed to `main` with ours (the `MCUBOOT_SIGNING_KEY` secret, whose public half is `.github/mcuboot-release-key.pub.pem`). A board accepts updates signed with the key its MCUboot was built with, so switching between development and release images means flashing over the debug port.

Updates over Bluetooth use the standard SMP service, e.g. from nRF Connect Device Manager with `dfu_application.zip` or `app_main/zephyr/zephyr.signed.bin`. A new image runs on trial: `main()` confirms it once Bluetooth is up, and if it fails before that, MCUboot goes back to the previous image at the next reset.

XIAO builds include Memfault for nRF Cloud: nRF Connect Device Manager reads the device's serial (its device ID), version (`app_main/VERSION`) and Memfault project key over SMP, and offers the updates published in nRF Cloud. While connected, it also forwards Memfault's diagnostics (crash reports and reboot reasons) to nRF Cloud, without pairing. There are no metrics: Device Manager is only opened for updates. Local builds have no project key unless given one (`-- -Dapp_main_CONFIG_MEMFAULT_PROJECT_KEY=\"<key>\"`); CI's release builds pushed to `main` get the `MEMFAULT_PROJECT_KEY` secret. A build with a key warns that the deprecated `CONFIG_MEMFAULT_NCS_PROJECT_KEY` is set: NCS defaults it to the key and Memfault's MCUmgr group reads it, so leave it.

```sh
# Release build (no logging, no shell)
west build -b xiao_nrf54lm20a/nrf54lm20a/cpuapp -d build/app_main just-keep-pulling/app_main
west flash -d build/app_main

# Debug build: adds logging and the shell on the console UART, with "jkp" commands:
# id, rate, battery, and tare, measure <s> and calibrate <kg>|reset, which act as the app would and log the results
west build -b xiao_nrf54lm20a/nrf54lm20a/cpuapp -d build/app_main-debug just-keep-pulling/app_main -- -DEXTRA_CONF_FILE=debug.conf

# Debug build without the ADC fitted: the ADS1220 emulator stands in; holding the user button pulls 25 kg,
# and the shell's "emul raw <code>" holds a fixed ADC code ("emul button" goes back)
west build -b xiao_nrf54lm20a/nrf54lm20a/cpuapp -d build/app_main-emul just-keep-pulling/app_main -- \
  -DEXTRA_CONF_FILE="debug.conf;sim/emulated_adc.conf" -DEXTRA_DTC_OVERLAY_FILE=sim/emulated_adc.overlay

# Battery tests: logs every reading and never sleeps when idle; record with scripts/battery_log.py <port> <csv>
west build -b xiao_nrf54lm20a/nrf54lm20a/cpuapp -d build/app_main-batlog just-keep-pulling/app_main -- \
  -DEXTRA_CONF_FILE="debug.conf;battery_log.conf"
```

It also builds and runs on `native_sim/native/64`, with an emulated ADS1220 and a dummy display.

To see the display, run it in an SDL window (128 x 128, shown 4x). It needs an X server; the devcontainer points `DISPLAY` at the host's display 0 over TCP. On a Mac, with XQuartz:

1. In XQuartz's settings, under Security, enable "Allow connections from network clients", then restart XQuartz.
2. From XQuartz's own terminal (Applications > Terminal), run `xhost +localhost`. Repeat after each XQuartz restart.

```sh
west build -b native_sim/native/64 -d build/app_main-display just-keep-pulling/app_main -- \
  -DEXTRA_CONF_FILE="debug.conf;sim/display_sim.conf" -DEXTRA_DTC_OVERLAY_FILE=sim/display_sim.overlay
build/app_main-display/app_main/zephyr/zephyr.exe --uart_stdinout
```

The logs and the debug shell are in the terminal. A click in the window is the button, U plugs USB in or out, and holding P pulls: up to 35 kg over 3 s, and back down as you let go. Powering off closes the window, as the device switches off.

To connect a phone, give the sim a USB Bluetooth dongle running Zephyr's `hci_usb` sample (`2fe3:000b`). Bumble serves the dongle on a TCP port; leave it running while you rebuild and rerun the sim:

```sh
# Terminal 1 (without BUMBLE_LOGLEVEL, it logs every HCI packet)
BUMBLE_LOGLEVEL=warning bumble-hci-bridge tcp-server:_:9000 usb:2fe3:000b
# Terminal 2
build/app_main-display/app_main/zephyr/zephyr.exe --uart_stdinout --bt-dev=127.0.0.1:9000
```

Settings are kept across runs in `flash.bin` in the current directory; `-flash_erase` starts afresh.

## Testing and checks

Run these from this repo's directory; CI runs the same commands.

```sh
# Unit tests (add --coverage --coverage-tool gcovr --enable-asan --enable-ubsan as CI does)
west twister -T . -p native_sim/native/64 --tag unit --inline-logs

# Screenshot tests: rewrite the golden PNGs (ui_manager/test/screens), then check them by eye against ui/screens
JKP_UPDATE_SCREENS=1 west twister -T app_main/src/managers/ui_manager/test -p native_sim/native/64

# Integration tests: the app on native_sim against a Bumble virtual BLE central
west twister -T . -p native_sim/native/64 --tag integration --inline-logs

# Formatting (--fix to reformat in place)
scripts/check_format.sh

# Include rules (HAL interface headers are Zephyr-free; managers -> services -> modules)
scripts/check_layering.sh

# clang-tidy: builds an app (default app_main; --app <app>) for native_sim with clang, then analyzes it
scripts/run_clang_tidy.py
```

## CI

`.github/workflows/ci.yml` runs in the devcontainer image (`ghcr.io/siddhantmodi/zephyr-dev-nordic`). Two caches speed it up: the west dependencies (`../deps`, keyed on `west.yml`, which pins `sdk-nrf` to a tag) and a ccache per job (Zephyr builds use it automatically; each job prints its hit rate at the end).

| Job | What it does |
|---|---|
| `format` | `scripts/check_format.sh` and `scripts/check_layering.sh` |
| `unit` | Twister unit tests on `native_sim/native/64` with coverage, ASan and UBSan, then the Zephyr tests that come with `zephyr/patches.yml`; uploads results and the coverage report |
| `integration` | Twister integration tests (Bumble over BLE) on `native_sim/native/64` after `unit`; uploads results and app logs |
| `tidy` | `scripts/run_clang_tidy.py` for each app |
| `build` | Builds each app for its boards once the checks pass (release, and debug for `app_main`; fails if a release build has the shell). Release builds pushed to `main` are signed with the `MCUBOOT_SIGNING_KEY` secret and get the `MEMFAULT_PROJECT_KEY` one (and fail if either is missing or MCUboot has the development key); debug builds and pull requests use MCUboot's development key. Uploads MCUboot and the app merged into one `.hex` (for the debug port), the update (`-update.bin`, `-update.zip`), the `.elf`, `.config` and checksums |

## Releases

`.github/workflows/release.yml` is run by hand (Actions → Release → Run workflow, or `gh workflow run release.yml --ref main`) and releases the head commit of the branch picked in "Use workflow from" as `v<version>` from `app_main/VERSION` (a pre-release if `EXTRAVERSION` is set). It stops if the tag exists, or if CI's push run for that commit did not pass. It then checks that the release firmware from that run is signed with the release key, has that version, and that MCUboot in its merged `.hex` holds the release key. If so, it uploads the update and its `.elf` (for decoding crash reports) to nRF Cloud as a release for the version, hardware and software type in the build's `.config`. It needs the `MEMFAULT_ORG_TOKEN` secret (an Organization Auth Token) and the `MEMFAULT_ORG` and `MEMFAULT_PROJECT` variables (the slugs). Then it tags the commit and publishes the files with notes from the commits since the last release. CI keeps its files for 90 days, so release from a recent run. Devices are offered the release only once it is activated in nRF Cloud for their cohort (`dev` or `prod`).
