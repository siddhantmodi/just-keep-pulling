# JustKeepPulling: display UI spec (v4)

This is the brief for the firmware/LVGL side, and the single source of truth for the display UI.

The display is a Sharp LS013B7DH03: 128×128 px, 1 bit, reflective. We drive it with LVGL v9.

The UI is **negative**: white ink on a black screen. The panel looks light when it's unpowered or off.

`screens/contact_sheet.png` shows every screen. `screens/motion.gif` shows the animations at their real timings, except that the 5 s peak-reset wait is shortened. The GIF covers a tare, a pull, the peak reset, a unit change, a failed tare and a power-off.

## Folder contents

| Path | What it is |
|---|---|
| `screens/` | Each screen at 128×128 and at 4×, plus `contact_sheet.png` and `motion.gif` |
| `fonts/` | The two TTFs, `OFL.txt`, and `make_fonts.sh`, which generates the LVGL fonts with `lv_font_conv` |
| `lvgl/jkp_ui_icons.c/.h` | The icons as LVGL v9 images, the font declarations, and every layout number as a `#define` |
| `lvgl/jkp_font_*.c` | The three fonts, from `fonts/make_fonts.sh` |
| `png/` | The icons as 1-bit PNGs (white on black) |
| `manifest.json` | Layout, font metrics, text widths and number-format examples, machine-readable |
| `tools/make_ui_assets.py` | Regenerates everything above. Run: `python3 make_ui_assets.py <out> <font_dir>` |
| `tools/freeze_tnum.py` | Builds the "TNUM" fonts from stock Barlow (see Fonts) |

## Rendering setup

- **Colours:** set the screen background to black. Text, rules and icons are white.
  Whether a 1 bit on the panel means black or white is the display driver's concern; the UI only uses those two colours.
- **Icons:** `LV_COLOR_FORMAT_I1`, with palette [0] = transparent and [1] = white. Rows are MSB-first and stride = ceil(w/8).
  I decoded the arrays back against the PNGs: 0 mismatched pixels.
- **Orientation:** image top should be the glass edge opposite the FPC. If the first board shows it upside down, rotate 180° in the driver or LVGL, not in the assets.
- **Refresh:** a full frame is only 2 KB. Animations run at about 25 fps, and the short 200 ms moves stay clean on a memory LCD.
- **DISP pin:** C9 (100 nF to ground) is Sharp's recommended DISP capacitor, and it holds DISP low at power-on. Firmware should drive DISP low as early as it can, clear the panel memory, and only then set DISP high.

## Fonts

All three fonts are Barlow, under the SIL Open Font License. Run `fonts/make_fonts.sh` to generate the `.c` files into `lvgl/`. It needs Node; `npx` fetches `lv_font_conv`.

| LVGL font | Source | Size, bpp | Glyphs | Used for |
|---|---|---|---|---|
| `jkp_font_big_55` | BarlowCondensedTNUM-Bold | 55 px, 1 bpp | `0-9 . - k g l b O V E R %` | live value, charge %, unit splash, `OVER`, `gg` |
| `jkp_font_text_16` | BarlowTNUM-SemiBold | 16 px, 1 bpp | printable ASCII | unit, peak row, bands, messages, intro |
| `jkp_font_text_12` | BarlowTNUM-SemiBold | 12 px, 1 bpp | space, `+ - .`, `0-9`, `a-z` | the intro's firmware version |

Stock Barlow has proportional digits; the "1" is much narrower than the others. `lv_font_conv` ignores OpenType features, so the "TNUM" files have the font's own tabular digits baked in. Every digit has the same width: 27.4 px big and 8.6 px small.

That means **the number never jitters as the value changes**. Its width only changes when the number of characters changes.

The big font is built with `--no-kern`. The family was renamed, as the OFL requires for a modified font.

## Layout (128×128, origin top-left)

All numbers below are `#define JKP_*` in `jkp_ui_icons.h`. `*_BASELINE` is the text baseline y, and `*_RIGHT` is the right edge of right-aligned text.

To put an LVGL label on a baseline:
`label_y = baseline - (font->line_height - font->base_line)`

For right alignment, give the label a fixed width ending at the `*_RIGHT` x and use `LV_TEXT_ALIGN_RIGHT`.

| Element | Spec |
|---|---|
| Bluetooth | `icon_bt` 9×17 at (4, 2) |
| Battery | `icon_batt_NN` 23×12 at (101, 4) |
| Charging bolt | `icon_bolt` 9×13 at (88, 4), only while USB is connected |
| Rule 1 | y = 20, x 2…125, 1 px |
| **Live value** | big font, **right-aligned to x = 103**, baseline 80. It grows to the left; the last digit never moves |
| **Unit** (`kg` / `lb`) | text font, right edge x = 124, baseline 80 (the same baseline as the value). Fixed in place |
| Rule 2 | y = 101, x 2…125 |
| `peak` label | text font, left x = 4, baseline 121 |
| Peak value | text font, right edge x = 124, baseline 121 |
| **Band** | white rect, y 102…127 (h 26), full width. Black text, centred, baseline 122. It covers the peak row and slides up from the bottom edge (see Motion). Used for tare, calibration and the auto-off warning |
| Band bar | inside the band, black, 2 px tall at y 105–106, starting at x = 4, up to 120 px wide. It shrinks for countdowns (tare, auto-off) and grows for progress (calibration) |
| Over range | `OVER` in the big font, **centred** at x = 64, baseline 80; the unit is hidden |
| Unit splash | `kg` / `lb` in the big font, centred, baseline 82, alone on screen |
| `gg` | big font, centred, baseline 78, alone on screen |
| Intro | `JustKeepPulling` in the text font, centred, baseline 70; under it `fw v<version>` in the 12 px font, centred, baseline 88 |
| Charging | status bar; the charge % as a whole number in the big font, right-aligned to x = 103, baseline 80, with `%` in the text font in the unit slot; rule 2; `unplug to use` centred at baseline 121 |
| Updating | status bar; title centred at baseline 48; progress bar (100×14 px, rounded, at x 14, y 57); `NN%` centred at baseline 90; rule 2; `keep phone close` centred at baseline 121 |
| Two-line message | status bar; line 1 centred at baseline 58, line 2 at 82 (restarting, update complete, update failed) |
| Hold-to-off | `hold to turn off` at baseline 50, the same progress bar at y 59, `release to cancel` at baseline 94 |

### Number format (live value and peak use the same rule)

- Show **one decimal below 100** and **whole numbers from 100 up**:
  `0.0`, `9.9`, `42.3`, `99.9`, `100`, `129`, `331`.
  Decide on the value rounded to one decimal, so 99.96 shows as `100`.
  This keeps the big value within 99 px, so it never collides with the unit. The widest strings are `99.9` at 94 px and `330` at 82 px.
- **Negative drift** shows as `-0.3`, down to `-9.9`. Below that it shows whole numbers, like `-12`.
  Never show `-0.0` or `-0`.
- **Capacity** is 150 kg (330.7 lb). Above it, show `OVER` and keep updating the peak.

### Sample rates and what the screen shows

- **Idle:** readings arrive 4–5 times a second, and the screen shows each one directly.
- **Full rate:** 175 SPS by default. It starts when:
  - the reading changes by more than 0.3 kg,
  - a tare starts, or
  - an app is streaming.
- **At full rate,** the big value shows a 100 ms moving average, redrawn at 10 Hz, so the last digit doesn't flicker. The peak comes from the full-rate samples, not from the averaged display value.
- **The first ~250 ms of a pull from idle** is read at the idle rate. That doesn't affect the peak.
- **Back to idle** after 10 s with no move of more than 0.3 kg, once no pull or peak is showing. A tare counts as a move.
- **Nothing is sampled** while the live screen isn't up (booting, charging, updating, powering off), apart from tares and app measurements.

## Screens

| File | When |
|---|---|
| 01_intro | boot, about 1.2 s, with the firmware version |
| 02_live | the default screen |
| 03_live_lb_bt_blink | lb, widest value, Bluetooth icon in the "off" half of its blink |
| 04_taring | tare in progress, first 0.5 s |
| 05_taring_hold_still | tare still waiting after 0.5 s |
| 06_tared | tare succeeded |
| 07_tare_not_steady | no steady reading within 2 s |
| 08_calibrating | an app is measuring a calibration point |
| 09_unit_change_lb | splash shown during a unit change |
| 10_auto_off_warning | the last 10 s before auto-off |
| 11_power_off_hold | button held for off |
| 12_gg | the last frame before off |
| 13_off | off: the panel is cleared to white, which matches how it looks unpowered |
| 14_battery_low | battery at 3.3 V |
| 15_over_range | above capacity |
| 16_negative_drift | a small negative reading after a tare |
| 17_charging | USB connected |
| 18_charged | USB connected, charging complete |
| 19_updating | an app is uploading a firmware update |
| 20_updating_charging | the same, with USB connected (bolt shown) |
| 21_update_restarting | update received; shown while the device reboots |
| 22_update_complete | after the intro, following a successful update |
| 23_update_failed | the update was aborted or rejected |

## Boot

Boot always follows a button press or a USB plug-in.

1. Show `01_intro` for about 1.2 s while the load cell settles.
2. If this boot follows a firmware update, show `22_update_complete` for 2 s. Line 2 is `firmware v<version>`.
3. **USB connected:** go to the charging screen.
   **Otherwise:** go to the live screen and run the boot tare. It looks like any other tare (see Tare).
4. The press that woke the device is never a gesture: it doesn't tare, and it doesn't start a long press.

## Tare

A tare can come from three places, and all three look identical on the screen:
- **Boot:** often happens while someone is handling the device.
- **The app:** it sends a tare command. The app is never told the result; it just sees the readings drop to zero. So the screen is the only feedback, and it shows the same band.
- **The button:** a single press.

The firmware's tare process:
1. Wait for a steady reading: about 200 ms with less than about 20 g of variation.
2. Wait at most 2 s.
3. Live readings keep flowing during the wait, still against the old zero.
4. When a steady reading is found, switch to the new zero.

| State | Screen |
|---|---|
| **Taring** (up to 2 s) | The band slides up showing `taring`, with the bar shrinking from full to empty over 2 s. If still waiting at **0.5 s**, the text changes to `hold still`, telling the user to hold still or let go. The bar keeps going. The big value keeps showing live readings against the old zero |
| **Tared** | The text changes to `zeroed` and the bar disappears. The value snaps to `0.0` and the peak clears. Hold 1.0 s, then the band slides out |
| **Not steady** | The text changes to `not steady` and the bar disappears. The zero and the peak are unchanged. Hold 1.5 s, then the band slides out |

Notes:
- A tare that finds a steady reading quickly shows `taring` for about 0.25 s and then `zeroed`. `hold still` appears only when the wait drags on, so it never flashes during a normal tare.
- A tare request during a tare (any source) is ignored.
- A new tare during the `zeroed` / `not steady` hold starts straight away, reusing the band that's already showing.
- The peak clears only on **Tared**.

## Calibration

An app measures calibration points, about 1.25 s per point.

- **Where it shows:** in the band, so it looks like a tare: `calibrating`, with the bar **growing** from empty to full over 1.25 s for each point.
- **Back-to-back points:** the band stays up and the bar restarts for each point. 200 ms after the last point, the band slides out. The app shows the results, so there's no result text on the device.
- **The value** keeps showing live readings.
- **The peak** is frozen: no pull detection and no peak updates while calibrating, so the calibration weights never count as a pull.
- **Buttons** are ignored while calibrating.

## Charging (USB connected)

The device can't turn off while USB is connected. While USB is connected, only two kinds of screen are possible: the charging screen, or the firmware-update screens.

- **Charging screen:** the charge % as a whole number with `%` in the unit slot, and `unplug to use` in the bottom row. The bolt and battery show in the status bar.
- **Charged:** the same screen at `100%`, with the bolt still shown.
- **Bluetooth** stays on, so an app can connect and start an update while charging. The Bluetooth icon behaves as usual.
- **Buttons** are ignored.
- **Auto-off** doesn't apply.
- **Plugging in** while on: switch straight to the charging screen, dropping any band. A tare or calibration point already running finishes unseen.
- **Unplugging:** go to the live screen, keeping the zero. Tare only if no tare has set the zero since boot (it booted on USB, or the tare failed).

## Firmware update

- **During the upload:** `19_updating`, with the title `updating`, the progress bar and `NN%` from firmware. With USB connected, the bolt shows in the status bar (`20_updating_charging`). Bluetooth is solid, because a phone is connected. Buttons are ignored, and auto-off is paused.
- **Upload done, rebooting:** show `21_update_restarting` (`restarting` / `one moment`). The device restarts into the new firmware 2 s after the upload, or sooner if the phone resets it.
  The panel keeps its image while the MCU resets, so this stays visible through MCUboot. Don't clear the panel until the intro.
  EXTCOMIN isn't toggled while MCUboot runs; that's fine for a few seconds.
- **After the reboot:** intro, then `22_update_complete` (`update complete` / `firmware v1.4.0`) for 2 s, then the live or charging screen.
- **Failure** (upload aborted or image rejected): `23_update_failed` (`update failed` / `still old firmware`) for 3 s, then back to whatever was showing before.
- **Reverted:** new firmware that resets before confirming itself boots back into the old one, with no message; the intro's version shows which runs.

## Motion

All of these use `lv_anim`. Ease-out is `lv_anim_path_ease_out` and ease-in-out is `lv_anim_path_ease_in_out`.

| Event | Animation |
|---|---|
| Band in | the band's y goes 128 → 102 over **200 ms**, ease-out |
| Band text | swap the label text with no animation (for example `taring` → `hold still` → `zeroed`) |
| Band bar | width changes linearly: shrinks for tare (2 s) and auto-off (10 s), grows for calibration (1.25 s per point) |
| Band hold | `zeroed`: **1.0 s**. `not steady`: **1.5 s** |
| Band out | y goes 102 → 128 over **200 ms**, ease-in-out |
| Peak reset | **5 s** after a pull ends, the peak counts down from its value to 0 over **500 ms**, ease-in-out. Format each step with the normal rule |
| Unit change | push the live screen out to the left and the splash in from the right, **200 ms**, ease-in-out (`lv_screen_load_anim(..., LV_SCR_LOAD_ANIM_MOVE_LEFT, 200, 0, false)`). Hold **0.6 s**, then push to the live screen in the new unit the same way. A band that was showing is dropped |
| Hold-to-off bar | fills linearly over 2 s |
| Live value | no animation: show the reading directly |

## Peak logic

- **A pull starts** when the force rises above 2.0 kg.
- **It ends** when the force stays below 1.0 kg for 300 ms.
- **During a pull:** `peak = max(peak, force)`.
- **5 s after a pull ends,** the peak counts down to 0 (see Motion). That is the only visible change after a pull.
- **If a new pull starts inside those 5 s,** cancel the reset and keep accumulating, so back-to-back pulls show the best of the set.
- **A successful tare** also clears the peak.
- **As a weighing scale:** a hanging weight is one long "pull". The peak equals the weight and resets 5 s after it's removed.

## Button gestures (one button)

| Gesture | Action |
|---|---|
| **Single press**: released in under 1 s, with no second press within 300 ms | **Tare** (see Tare). It starts once the 300 ms double-press window has closed |
| **Double press**: two presses within 300 ms | **Toggle kg ↔ lb**, with the unit-change animation. Remember the unit across power cycles. Newtons were dropped; the only units are kg and lb |
| **Long press**: held 1 s or more | **Power off.** At 1 s, show `11_power_off_hold`; the bar fills over the next 2 s. Releasing before 3 s cancels (back to the previous screen, no tare). At 3 s, show `gg` for 0.5 s, then blank the screen (white, `13_off`). How and when the firmware enters ship mode is up to the firmware. The release that ends a long press is never a single press |
| **Any press while off** | Turns the device on, then boots (see Boot). That press is not a gesture |

**When gestures are ignored:** while charging, during a firmware update, and while calibrating.

**Deferral during a tare:** a double press or long press that starts while a tare is running waits until the tare finishes (at most 2 s). It does **not** wait for the `zeroed` / `not steady` hold or the slide-out. Once the tare has a result, gestures act immediately. A double press then drops the band as the unit splash pushes in, and a single press starts a new tare.

## Status icons

- **Bluetooth:**
  - solid while a phone is connected;
  - otherwise blinking at 1 Hz (0.5 s on, 0.5 s off). With no phone connected the device is always advertising, so the icon is never hidden.
- **Battery:** draw `icon_batt_NN`, where `NN = round(16 × percent / 100)`. Use at least `01` whenever percent > 0.
  - At **10 % or below**, and not charging, blink the icon at 1 Hz.
- **Charging:** the bolt shows while USB is connected. When charging is complete, show the bolt with `icon_batt_16`.

## Low battery

When the battery reaches **3.3 V** and USB isn't connected:
1. Show `14_battery_low` for 3 s.
2. Clear the panel to white.
3. Enter ship mode.

## Auto-off

Turn off after:
- **5 min** with no phone connected, and no pull, no button press and no app command;
- **10 min** with a phone connected, and no pull, no button press and no app command.

Auto-off doesn't apply while charging or during a firmware update.

**Warning:** for the last **10 s**, the band slides up showing `turning off`, with the bar shrinking from full to empty over 10 s.
- Any button press, a pull starting (force above 2.0 kg), an app command or a phone connecting cancels the warning. The band slides out and the timer restarts.
- The press that cancels is consumed: it doesn't also tare.
- If nothing happens, show `gg` for 0.5 s, clear the panel to white, and enter ship mode.

## Hardware notes: button and PMIC

- **Button:** firmware treats the button as an ordinary input key. This spec only describes gestures; how presses reach the firmware is a firmware detail.
  For reference, in our Zephyr the PMIC events are `NPM13XX_EVENT_SHIPHOLD_PRESS` / `NPM13XX_EVENT_SHIPHOLD_RELEASE`, registered with `mfd_npm13xx_add_callback()`.
  The XIAO's own USR_KEY, on P0.09, is a different button and isn't used.
- **The PMIC interrupt is wired through to the nRF54, so no polling is needed.**
  - On the XIAO nRF54LM20A, nPM1300 **GPIO1 → nRF54 P1.26** carries the interrupt. The firmware's overlay sets `pmic-int-pin = <1>` and `host-int-gpios = <&gpio1 26 GPIO_ACTIVE_HIGH>`.
  - nPM1300 **GPIO0 → P1.25** is also wired and stays free: GPIO0 is the only pin that can do the PMIC's two-button reset.

  - The same interrupt also carries the VBUS-detected/removed and charge-complete events that drive the charging screen and the battery icons.
- **Hardware long-press reset:** leave the nPM1300's one-button long-press reset at its power-up default, about 10 s. It's the recovery path if the firmware hangs: it power-cycles the PMIC and the device reboots. That's well clear of the 3 s off gesture.

## Changing things

Edit `tools/make_ui_assets.py` and re-run it. It regenerates the screens, motion preview, PNGs, C arrays, header and font script together, so they can't drift apart. Layout numbers are in its `L` dictionary.
