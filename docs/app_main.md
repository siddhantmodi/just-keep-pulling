# app_main design

How `app_main`'s interfaces, classes, modules and drivers fit together, and what each offers. Keep this diagram in step with the code: a change to an interface or a new component updates it in the same commit.

Conventions: `<<interface>>` classes are the seams that tests mock; a solid arrow is a reference held by an object, a dashed arrow is a call or use. Methods return `fw::Result` (`Result~T~` here) unless shown otherwise. Mocks (`hal::mocks::MockLoadCellAdc`, `MockBatteryCharger`, `MockFuelGauge`, `MockPowerOff`, `load_cell_svc::MockLoadCell`, `ble_svc::MockClient`, `pmic_svc::MockPmic`) implement each interface for unit tests and are left out to keep the diagram readable.

```mermaid
classDiagram
    direction TB

    class main {
        <<entry point>>
        main()
        tells the UI the first boot after an update
        confirms a new image once BLE is up
    }

    namespace device_manager {
        class device_manager_thread {
            <<manager thread>>
            +start()
            runs device_model::Device
            settles CONFIG_APP_DEVICE_MANAGER_SETTLE_MS
        }
    }

    namespace measurement_manager {
        class Measurement {
            <<manager thread>>
            +start()
            +handle(Event) Result
            +measuring() bool
            +mode() sampling::Mode
            +sample() Result
            +dropped_batches() uint32
        }
        class Event {
            <<tagged union>>
            command: progressor::Command
            ble: BleState
            config_command: ConfigCommand
            tare_request: from the device
            device_mode: DeviceMode
        }
        class SampleStats {
            <<logged when a measurement stops>>
            +add(ForceSample)
            rate, longest gap
            raw mean, sd, min, max; mean kg
        }
    }

    namespace power_manager {
        class Power {
            <<manager thread: battery>>
            +check(now) Result
            +on_restart() Result
            +next_check() milliseconds
            is_low(BatteryStatus) bool
        }
        class Gauge {
            <<manager thread: fuel gauge state>>
            +update(BatteryStatus, elapsed) Result~percent~
            +save() Result
            settings key power/gauge
        }
        class CurveGauge {
            <<native_sim>>
            voltage curve, no state
        }
        class Activity {
            <<manager thread: inactivity>>
            +on_command(Opcode)
            +on_configuration()
            +on_client_connection(bool)
            +on_measurement()
            +on_pull()
            +on_button()
            +on_update()
            +on_power_off()
            +on_external_power(bool)
            +check()
            +idle() seconds
            warns one check before the timeout
        }
        class Shutdown {
            <<manager thread: powering off>>
            +start(PowerStatus)
            +on_client_connection(bool)
            +on_external_power(bool)
            +check() Result
            +next_check() optional~milliseconds~
            +active() bool
            grace, disconnect, ship mode; stops on USB; still running is a failure
        }
    }

    namespace ui_manager {
        class ui_manager_thread {
            +start(after_update_boot)
            starts LVGL, then its only caller
            runs LVGL's timers and the Ui's deadline
        }
        class Ui {
            +Ui(version)
            +start(after_update)
            +on_mode(Mode, now), on_action(Action, now)
            +on_ble(bool), on_battery(Battery)
            +on_calibrating(bool, now)
            +on_tare_started(now), on_tare_finished(tared, now)
            +on_force(kg, peak_kg)
            +on_auto_off_warning(now), on_auto_off_cancelled(now)
            +on_power_off(now), on_battery_low(now), on_power_off_failed(now)
            +on_update_progress(percent), on_update_finished(ok, now)
            +on_deadline(now), deadline() ms?
            ui_model::Flow, the screen showing
            settings key ui/unit
        }
        class ChargingScreen {
            +ChargingScreen(screen)
            +set_percent(percent)
            +status() StatusBar
        }
        class UnitSplashScreen {
            +UnitSplashScreen(screen, Unit)
            +set_unit(Unit)
        }
        class MessageScreen {
            +MessageScreen(screen, first, second)
            +status() StatusBar
        }
        class UpdatingScreen {
            +UpdatingScreen(screen)
            +set_percent(percent)
            +status() StatusBar
        }
        class screens {
            <<free functions>>
            +intro(screen, version)
            +power_off_hold(screen, fill)
            +gg(screen), off(screen), battery_low(screen)
        }
        class LiveScreen {
            +LiveScreen(screen)
            +set_unit(Unit), set_value(kg), set_peak(kg)
            +count_peak_to(kg)
            +status() StatusBar
            +show_band(BandText), slide_band_in(BandText), set_band_text(BandText)
            +hide_band(), slide_band_out()
            +set_band_bar(fraction?), run_band_bar(from, to, duration)
        }
        class StatusBar {
            +StatusBar(parent)
            +set(Status)
            +blink(on)
        }
        class widgets {
            <<free functions>>
            +blank(screen)
            +text(parent, font, Align, x, baseline) label
            +rect(parent, colour, x, y, w, h), image(parent, icon, x, y)
        }
    }

    class debug_shell {
        <<debug builds only>>
        jkp id [set hex]
        jkp rate [set SPS]
        jkp battery
        jkp tare, jkp measure s
        jkp calibrate kg|reset
    }

    class emulated_load {
        <<emulated_adc or display_sim builds>>
        sw0 held: ramp up to the peak, released: back down
        emul raw code, emul button
    }

    namespace button_svc {
        class ButtonService {
            <<no thread: input callback, system work queue>>
            key events from the jkp,button chosen device
            gesture::Recognizer, deadline on a delayable work item
        }
    }

    namespace update_svc {
        class UpdateService {
            <<no thread: MCUmgr and Bluetooth callbacks>>
            image upload events, disconnections
            marks the image for a test boot, restarts 2 s later
        }
    }

    namespace identity_svc {
        class IIdentity {
            <<interface>>
            +init() Result
            +id() DeviceId
            +set_id(DeviceId) Result
        }
        class Identity {
            -DeviceId id_
        }
        class DeviceId {
            <<6 bytes, MSB first>>
            parse_device_id(hex) Result~DeviceId~
            format_device_id(DeviceId) text
        }
    }

    namespace load_cell_svc {
        class ILoadCell {
            <<interface>>
            +init() Result
            +sample_rate() SampleRate
            +set_sample_rate(SampleRate) Result
            +start(SampleRate) Result
            +read(timeout) Result~ForceSample~
            +stop() Result
            +lost_samples() uint32
            +set_zero(raw)
            +add_calibration_point(kg) Result~size_t~
            +remove_calibration_point(index) Result~size_t~
            +reset_calibration() Result
            +calibration_points() span~Point~
            +calibration_factor() float
        }
        class LoadCell {
            -int32 zero_
            -float factor_
            -optional~SampleRate~ running_rate_
            -atomic~SampleRate~ configured_rate_
            -Point points_[20]
            -average_raw(SampleRate, duration) Result~double~
        }
        class ForceSample {
            +float kg
            +uint64 timestamp_us
            +int32 raw
        }
    }

    namespace ble_svc {
        class IClient {
            <<interface>>
            +send_progressor(bytes) Result
            +att_mtu() uint16
            +set_streaming(bool) Result
            +disconnect() Result
        }
        class Client {
            <<core: stack, advertising, connection>>
            advertised_name(DeviceId) Progressor_NNNN
        }
        class TindeqService {
            <<GATT service>>
            Progressor service 7e4e1701
            data point 7e4e1702: notify
            control point 7e4e1703: write
        }
        class BatteryService {
            <<GATT service: Zephyr BAS>>
            level: battery.percent
            Device Information: Kconfig only
        }
        class JkpService {
            <<GATT service>>
            JustKeepPulling service a6bd0001
            calibration a6bd0002: read, notify
            add calibration point a6bd0003: write kg
            reset calibration a6bd0004: write 0x01
            sample rate a6bd0005: read, write
            device ID a6bd0006: read
        }
        class jkp_protocol {
            <<pure>>
            encode_calibration(status, points, factor) bytes
            decode_calibration_kg(bytes) Result~float~
            decode_reset_calibration(bytes) Result
            encode_sample_rate(SampleRate) bytes
            decode_sample_rate(bytes) Result~SampleRate~
        }
    }

    namespace pmic_svc {
        class IPmic {
            <<interface>>
            +init() Result
            +read_battery() Result~BatteryStatus~
            +ship_mode() Result
            +watch_external_power(on_change) Result
        }
        class Pmic
    }

    namespace channels {
        class progressor_command {
            <<zbus>>
            progressor::Command
        }
        class ble {
            <<zbus>>
            bool connected
        }
        class battery {
            <<zbus>>
            hal::BatteryStatus status
            uint8 percent
        }
        class measurement_state {
            <<zbus>>
            bool measuring
        }
        class pull {
            <<zbus>>
            float kg
        }
        class force {
            <<zbus>>
            float kg, peak_kg
        }
        class tare_state {
            <<zbus>>
            running, tared, failed
        }
        class button {
            <<zbus>>
            gesture::Gesture gesture
        }
        class device_mode {
            <<zbus>>
            device_model::Mode mode
        }
        class device_action {
            <<zbus>>
            device_model::Action action
        }
        class config_command {
            <<zbus>>
            add_calibration_point, reset_calibration, set_sample_rate
        }
        class calibration_state {
            <<zbus>>
            status, points, factor
        }
        class power_state {
            <<zbus>>
            on, auto_off_warning, powering_off, battery_low, power_off_failed
            power_off_grace, battery_low_grace
        }
        class update {
            <<zbus>>
            firmware_update::State: running percent, restarting, failed
        }
    }

    namespace modules {
        class calibration {
            <<module, pure>>
            default_factor = 0.109 g per code
            to_kg(raw, tare, factor) float
            fit_factor(Point[]) Result~float~
            is_plausible(factor) bool
        }
        class gesture {
            <<module, pure>>
            Recognizer(Timing)
            on_press(now), on_release(now), on_deadline(now) Gesture?
            deadline() ms?
            single, double_press, long_started, long_cancelled, long_completed
        }
        class number_format {
            <<module, pure>>
            format(kg, Unit) Text, symbol(Unit)
            kg, lb
        }
        class ui_model {
            <<module, pure>>
            status(StatusInput) Status
            Band(BandTiming): tare, calibration, auto-off warning
            bar_fraction(BandBar, now) float
            Flow(FlowTiming, BandTiming): which Screen shows, the Unit
        }
        class tare {
            <<module, pure>>
            Search(Config): start(), cancel(), searching() bool
            on_sample(kg, raw, timestamp) Result?
            Result: steady, zero
        }
        class firmware_update {
            <<module, pure>>
            Tracker: on_started(), on_chunk(received, size), on_uploaded() State?
            on_stopped(), on_disconnected() State?
            running percent, restarting, failed
        }
        class pull_tracker {
            <<module, pure>>
            Tracker(Config)
            on_sample(kg, timestamp) bool, on_tare()
            peak() float, pulling() bool
        }
        class sampling {
            <<module, pure>>
            Pacer(Config)
            on_live(bool), on_reading(kg, timestamp), on_tare(timestamp)
            mode(busy, peak_on_show, now) Mode: off, idle, full
        }
        class device_model {
            <<module, pure>>
            Device(Timing): Mode, gestures to Actions
        }
        class progressor {
            <<module, pure>>
            decode_command(bytes) Result~Command~
            encode_weight_measurements(Sample[]) Result~Packet~
            encode_battery_voltage(mV) Packet
            encode_app_version(text) Packet
            encode_progressor_id(id) Packet
            encode_low_power_warning() Packet
            encode_calibration_factor(g) Packet
            encode_calibration_point(raw, kg) Packet
            encode_sample_rate(sps) Packet
            encode_battery_status(percent, charging) Packet
            encode_calibration_point_removed(bool) Packet
            samples_per_packet(att_mtu) size_t
        }
    }

    namespace hal {
        class ILoadCellAdc {
            <<interface>>
            +init() Result
            +start(SampleRate) Result
            +read(timeout) Result~LoadCellSample~
            +lost_samples() uint32
            +stop() Result
        }
        class SampleRate {
            <<enumeration>>
            sps20
            sps45
            sps90
            sps175
            sps330
            sps600
            sps1000
        }
        class LoadCellSample {
            +int32 raw
            +uint64 timestamp_us
        }
        class Ads1220 {
            <<hal::zephyr>>
            -device* dev_
        }
        class IBatteryCharger {
            <<interface>>
            +init() Result
            +read() Result~BatteryStatus~
            +watch_external_power(on_change) Result
        }
        class BatteryStatus {
            +uint32 millivolts
            +int32 microamps
            +int32 die_millicelsius
            +ChargeState charge
            +bool external_power
            +charging() bool
        }
        class IFuelGauge {
            <<interface>>
            +init(BatteryStatus, saved_state) Result
            +update(BatteryStatus, elapsed) Result~float~
            +state_size() size_t
            +save_state(span) Result
        }
        class NrfFuelGauge {
            <<hal::zephyr>>
            Nordic nRF Fuel Gauge, LP602760 model
        }
        class IPowerOff {
            <<interface>>
            +init() Result
            +power_off() Result
        }
        class Npm13xxCharger {
            <<hal::zephyr>>
            Zephyr nPM13xx charger sensor
            USB events from the MFD's callbacks
        }
        class RegulatorShipMode {
            <<hal::zephyr>>
            regulator_parent_ship_mode()
        }
    }

    namespace drivers {
        class ads1220_driver {
            <<C driver, jkp,ads1220>>
            ads1220_start(dev, sps) int
            ads1220_read(dev, sample*, timeout) int
            ads1220_lost_samples(dev) uint32
            ads1220_stop(dev) int
        }
        class ads1220_emul {
            <<native_sim, or emulated_adc builds>>
            emulates the chip on the SPI emulator bus
            ads1220_emul_set_raw(raw)
            ads1220_emul_set_source(fn)
        }
        class npm13xx_shphld {
            <<jkp,npm13xx-shphld>>
            SHPHLD press and release events as an input key
            on the MFD's callbacks (host-int-gpios)
        }
        class npm1300_emul {
            <<native_sim only>>
            nPM1300 registers on the I2C emulator bus
            events drive the emulated host-int-gpios
            ship mode: ignored on VBUS, may end the sim
            the jkp,usb-key input toggles VBUS
            npm1300_emul_set_battery_mv(mV)
            npm1300_emul_set_charging(bool)
            npm1300_emul_set_vbus(bool)
            npm1300_emul_shphld(pressed)
        }
    }

    class fw_settings {
        <<lib/fw>>
        init() Result
        load~T~(key) Result~T~
        save(key, value) Result
        erase(key) Result
    }

    IIdentity <|.. Identity
    ILoadCell <|.. LoadCell
    IClient <|.. Client
    ILoadCellAdc <|.. Ads1220
    IPmic <|.. Pmic
    IBatteryCharger <|.. Npm13xxCharger
    IPowerOff <|.. RegulatorShipMode

    main ..> IIdentity : identity()
    main ..> ILoadCell : load_cell()
    main ..> fw_settings : init
    main ..> Client : ble_svc init()
    main ..> Measurement : measurement_manager start()
    main ..> IPmic : pmic() init
    main ..> Power : power_manager start()
    main ..> ui_manager_thread : start(after_update_boot)
    debug_shell ..> IIdentity
    debug_shell ..> ILoadCell : rate only
    debug_shell ..> battery : reads
    debug_shell ..> progressor_command : publishes tare, start, stop
    debug_shell ..> config_command : publishes calibration

    Identity ..> fw_settings : "identity/id"
    Identity ..> DeviceId
    LoadCell --> ILoadCellAdc : adc_
    LoadCell ..> calibration
    LoadCell ..> fw_settings : "load_cell/factor", "load_cell/points", "load_cell/rate"
    Ui ..> fw_settings : "ui/unit"
    LoadCell ..> ForceSample
    ILoadCellAdc ..> SampleRate
    ILoadCellAdc ..> LoadCellSample
    Measurement --> ILoadCell : load_cell_
    Measurement --> IClient : client_
    Measurement ..> progressor : encode responses and samples
    Measurement ..> Event
    Measurement --> SampleStats : stats_
    Measurement ..> battery : reads for 0x6F, 0x77
    Power --> IPmic : pmic_
    IPmic ..> Power : USB came or went, read in 0.1 s, queue
    Power --> IClient : low-power warning
    Power ..> battery : publishes
    Power --> Shutdown : starts, battery_low
    Power --> Gauge : gauge_, save before a restart
    Shutdown --> Gauge : save before ship mode
    Gauge --> IFuelGauge : gauge_
    IFuelGauge <|.. NrfFuelGauge
    IFuelGauge <|.. CurveGauge
    battery ..> Activity : USB, listener, queue
    Activity --> Shutdown : starts, powering_off
    Activity ..> power_state : publishes the warning
    Shutdown --> IPmic : USB, then ship mode
    Shutdown --> IClient : disconnect after the grace
    Shutdown ..> power_state : publishes
    ble ..> Shutdown : disconnection, listener, queue
    power_state ..> device_manager_thread : listener, queue
    progressor_command ..> Activity : listener, queue
    ble ..> Activity : listener, queue
    measurement_state ..> Activity : listener, queue
    Measurement ..> measurement_state : publishes
    Measurement ..> pull_tracker : every sample
    Measurement --> sampling : pacer_, every sample
    Measurement ..> pull : publishes while pulling, at most every 10 s
    Measurement ..> force : publishes, every 100 ms or idle reading
    Measurement ..> tare : every sample during a tare
    Measurement ..> tare_state : publishes
    device_action ..> Event : tare, listener, queue
    device_mode ..> Event : with a UI, listener, queue
    tare_state ..> device_manager_thread : listener, queue
    tare_state ..> ui_manager_thread : listener, queue
    pull ..> Activity : listener, queue
    button ..> Activity : listener, queue
    button ..> device_manager_thread : listener, queue
    battery ..> device_manager_thread : USB, listener, queue
    calibration_state ..> device_manager_thread : measuring, listener, queue
    device_manager_thread ..> device_model
    device_manager_thread ..> device_mode : publishes
    device_manager_thread ..> device_action : publishes
    device_action ..> Activity : power_off, listener, queue
    ButtonService ..> gesture : recognizer
    ButtonService ..> button : publishes
    UpdateService ..> firmware_update : tracker
    UpdateService ..> update : publishes
    update ..> Activity : listener, queue
    update ..> device_manager_thread : listener, queue
    update ..> ui_manager_thread : listener, queue
    ButtonService ..> npm13xx_shphld : key events, the XIAO's jkp,button
    Pmic --> IBatteryCharger : charger_
    Pmic --> IPowerOff : power_off_
    IBatteryCharger ..> BatteryStatus
    npm1300_emul ..> Npm13xxCharger : answers Zephyr's drivers over I2C
    npm1300_emul ..> npm13xx_shphld : SHPHLD events, in the hal tests
    progressor_command ..> Event : listener, queue
    ble ..> Event : listener, queue
    Client --> TindeqService : notifies its data point
    TindeqService ..> progressor : decode_command
    TindeqService ..> progressor_command : publishes
    Client ..> ble : publishes
    Client ..> IIdentity : name from id()
    JkpService ..> jkp_protocol : check writes, encode values
    JkpService ..> config_command : publishes
    JkpService ..> IIdentity : id()
    JkpService ..> ILoadCell : rate only
    calibration_state ..> JkpService : listener, notify
    config_command ..> Event : listener, queue
    config_command ..> Activity : listener, queue
    Measurement ..> calibration_state : publishes
    battery ..> BatteryService : listener, level
    Ads1220 ..> ads1220_driver
    ads1220_emul ..> ads1220_driver : answers its SPI
    emulated_load ..> ads1220_emul : set_source
    ui_manager_thread ..> Ui : events, deadline
    device_mode ..> ui_manager_thread : listener, queue
    device_action ..> ui_manager_thread : listener, queue
    ble ..> ui_manager_thread : listener, queue
    battery ..> ui_manager_thread : listener, queue
    calibration_state ..> ui_manager_thread : measuring, listener, queue
    force ..> ui_manager_thread : listener, queue
    power_state ..> ui_manager_thread : listener, queue
    Ui ..> ui_model : Flow, status
    Ui ..> screens : intro, power-off
    Ui *-- LiveScreen
    Ui *-- ChargingScreen
    Ui *-- UnitSplashScreen
    Ui *-- MessageScreen : power off failed, update messages
    Ui *-- UpdatingScreen
    ChargingScreen *-- StatusBar
    MessageScreen *-- StatusBar
    MessageScreen ..> widgets
    UpdatingScreen *-- StatusBar
    UpdatingScreen ..> widgets
    UnitSplashScreen ..> widgets
    UnitSplashScreen ..> number_format : symbol
    screens ..> widgets
    LiveScreen *-- StatusBar
    LiveScreen ..> widgets
    LiveScreen ..> number_format
    LiveScreen ..> ui_model : BandText
    StatusBar ..> ui_model : Status
    ui_model ..> device_model : follows
    ui_model ..> number_format : Unit
```

The measurement manager's thread takes `Event`s off its queue (fed by a zbus listener on its five channels; the device's mode only with a UI) and calls `sample()` between them as `mode()` says (below). While measuring, each `ForceSample` becomes a `progressor::Sample` with its time since the measurement started, and batches of up to 50 ms (at most what one notification carries) go out through `ble_svc::client()`. It also applies configuration requests from the JustKeepPulling service (`channels::config_command`: a calibration point, a calibration reset, the sample rate) and publishes how calibration went on `channels::calibration_state`, which the service reads and notifies. The same calibration, sample rate and battery state are also on the Progressor control point, as the Crimpdeq commands its app uses (0x69, 0x72, 0x74-0x78): those answer with the calibration (the factor, then each point), and with the rate or battery state. Replies to commands wait up to 1 s for room in the notification queue, since a calibration is up to 21 notifications; streamed samples are dropped instead. The power manager does not count the status polls (0x6F, 0x76, 0x77) as activity. It is the only caller of `ILoadCell`'s single-threaded operations; the JustKeepPulling service and the debug shell only read the thread-safe sample rate. For bring-up, the debug shell publishes the same tare, start, stop and calibration commands a client would, and each measurement's `SampleStats` (the rate it really ran at, gaps, lost samples, the spread of the raw codes) are logged when it stops.

It runs every tare: the client's tare command, and the device's `tare` action (a single press, the boot tare, and unplugging USB if no tare has set the zero yet). A tare samples at the configured rate if nothing else is sampling, and feeds every sample to a `tare::Search` until the reading holds within 20 g (`tare_steady_kg`, to tune on hardware) for 200 ms, then zeroes the load cell at the mean code (`ILoadCell::set_zero`). Readings keep flowing against the old zero meanwhile. With no steady reading within 2 s, the zero and the peak are unchanged. It publishes `channels::tare_state`: `running`, then `tared` or `failed`; a tare during a tare is ignored, a calibration point cancels one (`failed`), and a client disconnecting doesn't. The client isn't told: it sees the readings drop to zero.

With a UI, it also samples for the live screen, as a `sampling::Pacer` decides (UI spec: Sample rates). In the normal mode, with nothing going on, it takes an idle reading every 200 ms: the load cell starts (closing the bridge's low-side switch; the driver drops the first conversion while the input settles), one conversion is read, and it stops (POWERDOWN, opening the switch), so the bridge only draws current for about two conversions per reading. Each idle reading goes to the display as it is. A reading more than 0.3 kg from the one at the last change, or a tare, switches to full rate (the configured rate, continuously), and it drops back to idle after 10 s without such a change, once no pull or peak is on show. Measurements and tares run at full rate in any mode, as before; any mode but normal (booting, charging, updating, powering off) stops the idle readings. The pacer's clock is the samples' timestamps, but the thread paces idle readings in kernel time: on the nRF54L, the ADC's timestamps (the GRTC's raw counter) may not count from the kernel's zero. Five failed reads in a row stop all sampling until something asks again: a tare, a measurement, or the live screen coming back.

The power manager's thread reads the battery every 5 s (its timer posts an `Event`), and 0.1 s after the PMIC says USB came or went (its interrupt line, through Zephyr's MFD driver: one reading for a bouncing connector), feeds the reading to the fuel gauge (`Gauge`), and publishes both on `channels::battery`: the measurement manager answers 0x6F with the voltage, and the Battery service uses the state of charge. On the XIAO the gauge is Nordic's nRF Fuel Gauge with the model of the LiPol LP602760 (a 1000 mAh cell like the one fitted), given the nPM1300's voltage, current (200 mA discharge limit, for 0.22 mA steps), charger state and die temperature (no battery thermistor); on native_sim, `CurveGauge` maps the voltage to a typical LiPo curve. The gauge's state is saved to settings every 10 minutes, before ship mode and when a firmware update restarts the device (`channels::update` says `restarting`), and resumed at boot, so any other reset or the power switch costs at most 10 minutes of tracking. A reading at or below 3.3 V with no charging or USB power is confirmed 1 s later; then the client gets the 0x04 low-power warning and `Shutdown` powers off (below), saying `battery_low`. It is the only caller of `IPmic`.

The same thread tracks inactivity (`Activity`), if the PMIC started: a 10 s timer counts idle time, and commands (except battery and sample-rate polls), configuration requests, connections, a measurement starting or stopping, pulls, button gestures and a firmware upload's progress reset it. The measurement manager publishes a pull (`channels::pull`) while its `pull_tracker` sees one (from above 2 kg until below 1 kg for 300 ms), at most every 10 s, with the app or, from the live screen's readings, without it, so a measurement nobody pulls on (e.g. the app left open) idles like any connection. 10 s before 5 minutes idle (10 with a client connected), `channels::power_state` says `auto_off_warning`, and activity in those 10 s cancels it (`on`). At the timeout, or on the device manager's `power_off` (a long press, 3 s), `Shutdown` powers off, saying `powering_off`. Neither happens on USB power (the battery readings' `external_power`): the device is charging, and unplugging restarts the count. On the XIAO, device runtime PM keeps the unused on-board NOR flash in deep power-down.

The device manager's thread runs `device_model::Device`: the device's mode and what the button's gestures do, with or without a display. A zbus listener copies button gestures, USB from the battery readings, whether a calibration point is being measured, how a tare goes, the power manager's state and firmware uploads into its queue, and a timer fires at the model's deadline. It publishes the mode on `channels::device_mode` when it changes, and each action on `channels::device_action`: the measurement manager runs `tare`, the UI takes `toggle_unit` and the hold, and the power manager acts on `power_off`. It boots for 1.2 s while the load cell settles, then asks for the boot tare, or charges if USB is connected; `start()` reads the battery channel the power manager has just filled, so it knows. Unplugging keeps the zero, and tares only if no tare has set it since boot (it booted on USB, or the tare failed). Gestures do nothing while booting, charging, updating, calibrating, during the auto-off warning (so the press that cancels it doesn't tare) or powering off, and double and long presses wait for a running tare.

`Shutdown` powers off: it says why on `channels::power_state`, waits for the display's last screens (`power_off_grace`, 0.6 s, or `battery_low_grace`, 3.1 s), disconnects the client, and on the disconnection (or 2 s without one) saves the gauge and puts the PMIC in ship mode; the button (SHPHLD) or USB power starts the device again from reset. The PMIC holds off ship mode while on USB, so USB coming first stops it, and it says `on`: at the reading USB brings, and, in case that comes late, by reading the PMIC itself before disconnecting and before ship mode. If ship mode fails, or the device is still running 1 s later, it says `power_off_failed`. Either way the device manager goes back to normal (or charging), and inactivity counts from zero again. Its own one-shot timer runs each step's wait.

The UI manager's thread hands events to `Ui`, all that are queued before it draws, and runs LVGL's timers, sleeping until the next event, timer or the `Ui`'s deadline; it is the only thread that calls LVGL. A zbus listener copies the device's mode and actions, the connection, the battery, whether a calibration point is being measured, the tare's progress, the display's readings, the power manager's state and firmware uploads into its queue. `Ui` feeds them to `ui_model::Flow` and draws the screen it asks for: the intro while the device boots, with the firmware version under the name in a 12 px font, then the live screen, or the charging screen on USB. On the first boot after an update, "update complete / firmware v…" follows the intro for 2 s: `main` tells `start()`, from MCUboot's swap type (swapped in and not yet confirmed: an over-the-air update, never a `west flash`). During an update, the updating screen shows the upload's percent on the same bar as the hold screen; a finished upload says "restarting / one moment", and a failed one "update failed / still old firmware" for 3 s before the mode's screen. The status bar shows `ui_model::status()`, an LVGL timer blinking its icons at 1 Hz when they should. The band slides in and out (200 ms) and runs its bar as the `Band` says, for tares, calibration points and the auto-off warning, which `on` slides out. Holding the button shows the power-off hold screen, its bar (an `lv_bar`) filling over the 2 s to the long press's end; releasing goes back. `powering_off` shows gg for 0.5 s, then white, and `battery_low` "charge me" for 3 s, then white, both within the power manager's grace before ship mode. If the power-off stops (USB), the mode's screen comes back; if it fails, "power off failed / hold 10 s to reset" shows for 3 s first. The measurement manager publishes the display's reading on `channels::force` while it samples: each idle reading as it is, at full rate the mean of about 100 ms of samples, and the `pull_tracker`'s peak, which comes from every sample, and 0 for both after a tare. A peak that falls has reset, and counts down over 500 ms; after a tare, the band hides the countdown. `toggle_unit` switches kg ↔ lb on the live screen: the unit splash pushes in from the right (200 ms), holds 0.6 s, and the live screen pushes back in the new unit; a second toggle meanwhile switches back and holds again. `Flow` owns the unit and `Ui` saves it (settings key `ui/unit`), so it survives a power cycle. LVGL deletes each replaced screen itself, once a push has finished or been cut short.

`update_svc` follows firmware uploads over MCUmgr (Bluetooth, the XIAO only): MCUmgr's image callbacks (each chunk, start, image in, write failure) and Bluetooth disconnections feed a `firmware_update::Tracker` under a mutex, which publishes `channels::update` when something changes, at most once per percent. MCUmgr doesn't notice a phone leaving halfway, so a disconnection then is a failure; a resumed upload runs again. Once the image is in, it's marked for a test boot (`boot_request_upgrade( BOOT_UPGRADE_TEST )`) at once, before the phone's own test command, which MCUboot then ignores; `channels::update` says `restarting`, and the device restarts 2 s later unless the phone resets it first. The new image confirms itself in `main` once Bluetooth is up, so one that resets before goes back to the old. The device manager puts the device in `updating` (gestures ignored) and back on a failure, and the UI shows the progress.

## zbus channels

The channels are defined in `app_main/src/channels`; each observer adds itself with `ZBUS_CHAN_ADD_OBS` next to its own code. Every observer is a listener: the managers' copy the message into their queues, `ble_svc`'s submit a work item. One diagram per concern: publishers above the bus, observers below it (a component can be on both sides), and a dashed arrow for a read of the latest message without observing. Keep these in step with the code too.

### Commands and the connection

```mermaid
flowchart TB
    pub_ble_svc["ble_svc"]:::component
    pub_debug_shell["debug_shell (debug builds)"]:::component
    subgraph zbus [zbus]
        progressor_command([progressor_command]):::channel
        config_command([config_command]):::channel
        ble([ble]):::channel
    end
    obs_measurement_manager["measurement_manager"]:::component
    obs_power_manager["power_manager"]:::component
    obs_ui_manager["ui_manager (with a display)"]:::component
    pub_ble_svc --> progressor_command & config_command & ble
    pub_debug_shell --> progressor_command & config_command
    progressor_command --> obs_measurement_manager & obs_power_manager
    config_command --> obs_measurement_manager & obs_power_manager
    ble --> obs_measurement_manager & obs_power_manager & obs_ui_manager
    classDef component fill:#e5e7eb,stroke:#9ca3af,color:#111827
    classDef channel fill:#3b82f6,stroke:#1d4ed8,color:#ffffff
    style zbus fill:#6d28d9,stroke:#6d28d9,color:#ffffff
```

### The measurement

```mermaid
flowchart TB
    pub_measurement_manager["measurement_manager"]:::component
    subgraph zbus [zbus]
        tare_state([tare_state]):::channel
        calibration_state([calibration_state]):::channel
        force([force]):::channel
        pull([pull]):::channel
        measurement_state([measurement_state]):::channel
    end
    obs_device_manager["device_manager"]:::component
    obs_ui_manager["ui_manager (with a display)"]:::component
    obs_ble_svc["ble_svc"]:::component
    obs_power_manager["power_manager"]:::component
    pub_measurement_manager --> tare_state & calibration_state & force & pull & measurement_state
    tare_state --> obs_device_manager & obs_ui_manager
    calibration_state --> obs_device_manager & obs_ui_manager & obs_ble_svc
    force --> obs_ui_manager
    pull --> obs_power_manager
    measurement_state --> obs_power_manager
    classDef component fill:#e5e7eb,stroke:#9ca3af,color:#111827
    classDef channel fill:#3b82f6,stroke:#1d4ed8,color:#ffffff
    style zbus fill:#6d28d9,stroke:#6d28d9,color:#ffffff
```

### Battery and power

```mermaid
flowchart TB
    pub_power_manager["power_manager"]:::component
    subgraph zbus [zbus]
        battery([battery]):::channel
        power_state([power_state]):::channel
    end
    obs_power_manager["power_manager"]:::component
    obs_device_manager["device_manager"]:::component
    obs_ui_manager["ui_manager (with a display)"]:::component
    obs_ble_svc["ble_svc"]:::component
    obs_measurement_manager["measurement_manager"]:::component
    obs_debug_shell["debug_shell (debug builds)"]:::component
    pub_power_manager --> battery & power_state
    battery --> obs_power_manager & obs_device_manager & obs_ui_manager & obs_ble_svc
    battery -.-> obs_measurement_manager & obs_debug_shell
    power_state --> obs_device_manager & obs_ui_manager
    classDef component fill:#e5e7eb,stroke:#9ca3af,color:#111827
    classDef channel fill:#3b82f6,stroke:#1d4ed8,color:#ffffff
    style zbus fill:#6d28d9,stroke:#6d28d9,color:#ffffff
```

### The device: button, mode and updates

```mermaid
flowchart TB
    pub_button_svc["button_svc"]:::component
    pub_device_manager["device_manager"]:::component
    pub_update_svc["update_svc"]:::component
    subgraph zbus [zbus]
        button([button]):::channel
        device_mode([device_mode]):::channel
        device_action([device_action]):::channel
        update([update]):::channel
    end
    obs_device_manager["device_manager"]:::component
    obs_power_manager["power_manager"]:::component
    obs_measurement_manager["measurement_manager"]:::component
    obs_ui_manager["ui_manager (with a display)"]:::component
    pub_button_svc --> button
    pub_device_manager --> device_mode & device_action
    pub_update_svc --> update
    button --> obs_device_manager & obs_power_manager
    device_mode --> obs_ui_manager
    device_mode -->|with a UI| obs_measurement_manager
    device_action --> obs_measurement_manager & obs_power_manager & obs_ui_manager
    update --> obs_device_manager & obs_power_manager & obs_ui_manager
    classDef component fill:#e5e7eb,stroke:#9ca3af,color:#111827
    classDef channel fill:#3b82f6,stroke:#1d4ed8,color:#ffffff
    style zbus fill:#6d28d9,stroke:#6d28d9,color:#ffffff
```

Observers also read a channel where they need its message before the next publish: `device_manager` reads `battery` at start, for USB, and `ble_svc` reads `calibration_state` for a GATT read.

## Production wiring

Each component's production file binds the concrete types (see `docs/architecture.md`, Component pattern):

| Accessor | Instance | Bound to |
|---|---|---|
| `identity_svc::identity()` | `Identity` | settings key `identity/id`; on the XIAO, `main` gives the ID to Memfault as the device's serial (`memfault_ncs_device_id_set`) |
| `device_manager::start()` | `device_model::Device` in `device_manager.cpp`, built on first use | the battery channel as `power_manager::start()` left it; the settling time from Kconfig; thread priority 6 |
| `measurement_manager::start()` | `Measurement` in `measurement_manager.cpp`, built on first use | `load_cell()`, `client()`, and the device ID as at boot; thread priority 2. Started only if the load cell did |
| `power_manager::start( pmic_ready )` | `Power` and `Activity` in `power_manager.cpp`, built on first use; `Gauge` on `hal::zephyr::NrfFuelGauge` (`CONFIG_NRF_FUEL_GAUGE`, the XIAO) or `CurveGauge` | `pmic()` (battery checks and power-off only if the PMIC started; otherwise a long press says `power_off_failed`), `client()`; idle timeouts from Kconfig; the charger's current and termination settings from devicetree; thread priority 7 |
| `ui_manager::start( after_update_boot )` | the thread in `ui_manager.cpp`, and `Ui` built on first use in it, with `APP_VERSION_STRING`; the fonts, icons and layout from `ui/lvgl` (`CONFIG_JKP_UI_ASSETS`) | settings key `ui/unit`; the devicetree `zephyr,display` chosen node through Zephyr's LVGL module: on the XIAO, the Sharp LS013B7DH03 (`sharp,ls0xx`) on SPIM22 (SCLK P1.03, SI P1.07, SCS P1.08, DISP P1.30, EXTCOMIN P1.29 at 60 Hz); on native_sim a dummy display (`zephyr,dummy-dc`), or an SDL window with `display_sim.conf` and `display_sim.overlay`; set to 1 bit per pixel (`PIXEL_FORMAT_MONO01`) before `lvgl_init()` (`CONFIG_LV_Z_AUTO_INIT=n`); thread priority 8 |
| none: `button_svc` registers itself (`INPUT_CALLBACK_DEFINE`) | a `gesture::Recognizer` in `button_svc.cpp`, on the system work queue | the devicetree `jkp,button` chosen input device: `gpio-keys` on an emulated GPIO on native_sim, or the SDL window's touch input with `sim/display_sim.overlay` (a click is a press); on the XIAO, the nPM1300's SHPHLD (`jkp,npm13xx-shphld`), its events interrupting on P1.26 (the PMIC's GPIO1); timings from Kconfig (`CONFIG_APP_BUTTON_*_MS`) |
| none: `update_svc` registers itself (`SYS_INIT`, `BT_CONN_CB_DEFINE`) | a `firmware_update::Tracker` in `update_svc.cpp` | MCUmgr's image management (`CONFIG_NCS_SAMPLE_MCUMGR_BT_OTA_DFU`) and MCUboot, the XIAO only (`CONFIG_APP_UPDATE_SVC`) |
| `pmic_svc::pmic()` | `Pmic` on `hal::zephyr::Npm13xxCharger` and `RegulatorShipMode` | devicetree aliases `pmic-charger` and `pmic-regulators`: the XIAO's nPM1300 (bit-banged I2C on P1.18/P1.17), or the emulated chip on native_sim |
| `ble_svc::client()` | `Client` in `ble_svc.cpp`; the GATT services in `tindeq_service.cpp`, `jkp_service.cpp` and `battery_service.cpp` | Bluetooth: advertising as `Progressor_NNNN` (NNNN from the device ID), the Tindeq Progressor, JustKeepPulling (reads `identity()` and `load_cell()`'s sample rate), Device Information and Battery services |
| `load_cell_svc::load_cell()` | `LoadCell` on `hal::zephyr::Ads1220` | devicetree alias `load-cell-adc`: the ADS1220 on the XIAO's SPI as Rev2 wires it (MOSI P1.05 and MISO P1.06, swapped from Seeed's; `/CS` P1.09, `/DRDY` P1.00), or the emulated chip on native_sim |
