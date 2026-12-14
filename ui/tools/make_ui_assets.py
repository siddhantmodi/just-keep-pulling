#!/usr/bin/env python3
"""JustKeepPulling display UI, v3: negative display (white on black), unit fixed beside the number.

usage: python3 make_ui_assets.py <out_dir> <font_dir>
font_dir must contain BarlowCondensedTNUM-Bold.ttf, BarlowTNUM-SemiBold.ttf and OFL.txt (see freeze_tnum.py).
Writes screens/ (mockups, contact sheet, motion.gif), png/ (icons), lvgl/ (icons as C + layout header),
fonts/ (TTFs, licence, make_fonts.sh) and manifest.json.
Mockups are drawn "paper = 0 / ink = 1" and inverted at the end, so the whole UI is one negative image.
"""
import json, math, os, random, shutil, sys
from PIL import Image, ImageDraw, ImageFont

OUT, FONT_DIR = sys.argv[1], sys.argv[2]
BIG_TTF, TXT_TTF = "BarlowCondensedTNUM-Bold.ttf", "BarlowTNUM-SemiBold.ttf"
BIG_PX, TXT_PX, SMALL_PX = 55, 16, 12
F = {"big": ImageFont.truetype(os.path.join(FONT_DIR, BIG_TTF), BIG_PX),
     "text": ImageFont.truetype(os.path.join(FONT_DIR, TXT_TTF), TXT_PX),
     "small": ImageFont.truetype(os.path.join(FONT_DIR, TXT_TTF), SMALL_PX)}
W = H = 128
FG, BG = 0, 1            # drawing convention inside this script: 0 = ink (white on the panel), 1 = background (black)

def adv(s, font): return F[font].getlength(s)
def put(c, s, font, x, base, align="left", color=FG):
    a = adv(s, font); x0 = {"left": x, "center": x - a / 2, "right": x - a}[align]
    g = Image.new("L", c.size, 255); ImageDraw.Draw(g).text((round(x0), base), s, font=F[font], fill=0, anchor="ls")
    c.paste(color, (0, 0), g.point(lambda v: 255 if v < 128 else 0).convert("1"))   # 50 % threshold = 1 bpp font

# ------------------------------------------------------------------ icons
def bmp(rows):
    i = Image.new("1", (len(rows[0]), len(rows)), BG)
    for y, r in enumerate(rows):
        for x, ch in enumerate(r):
            if ch == "#": i.putpixel((x, y), FG)
    return i
ICONS = {
    # Bluetooth rune, hand-pixelled: 45-degree strokes, 2 px weight, X crossing on the stem
    "icon_bt": bmp(["...##....", "...###...", "...####..", "...##.##.", "...##..##", "##.##.##.", ".######..", "..####...", "...##....",
                    "..####...", ".######..", "##.##.##.", "...##..##", "...##.##.", "...####..", "...###...", "...##...."]),
    # charging bolt, from Material Symbols "bolt" (rounded, wght 600) at 13 px
    "icon_bolt": bmp([".....#...", "....##...", "....##...", "...###...", "..####...", "..#######", ".########", "########.",
                      "#######..", "...###...", "..###....", "..##.....", "..##....."]),
}
BATT_FILL_MAX = 16
def batt(fill):
    """Phone-style battery 23x12: rounded 1 px shell, 2 px nub, solid fill 0..16 px wide."""
    i = Image.new("1", (23, 12), BG); d = ImageDraw.Draw(i)
    d.rounded_rectangle((0, 0, 19, 11), radius=3, outline=FG, width=1)
    d.rectangle((21, 4, 22, 7), fill=FG); d.point((21, 3), FG); d.point((21, 8), FG)
    if fill > 0: d.rounded_rectangle((2, 2, 1 + fill, 9), radius=1, fill=FG)
    return i
for n in range(BATT_FILL_MAX + 1): ICONS[f"icon_batt_{n:02d}"] = batt(n)
def big_batt(frac=0.12):
    i = Image.new("1", (66, 32), BG); d = ImageDraw.Draw(i)
    d.rounded_rectangle((0, 0, 59, 31), radius=7, outline=FG, width=3); d.rounded_rectangle((61, 10, 65, 21), radius=2, fill=FG)
    d.rounded_rectangle((6, 6, 6 + max(4, round(47 * frac)), 25), radius=2, fill=FG); return i
ICONS["big_battery_low"] = big_batt()
def batt_fill(pct): return 0 if pct <= 0 else max(1, min(BATT_FILL_MAX, round(BATT_FILL_MAX * pct / 100)))

# ------------------------------------------------------------------ layout
CAP_BIG = -F["big"].getbbox("8", anchor="ls")[1]
UNIT_W = max(adv(u, "text") for u in ("kg", "lb"))
L = dict(
    status_cy=10,                                   # status icons are centred on this row
    bt_x=4, bt_y=10 - ICONS["icon_bt"].height // 2,
    batt_x=W - 4 - 23, batt_y=10 - 6,
    bolt_x=W - 4 - 23 - 4 - ICONS["icon_bolt"].width, bolt_y=10 - ICONS["icon_bolt"].height // 2,
    rule1_y=20, rule2_y=101, rule_x0=2, rule_x1=125,
    value_baseline=round((20 + 101) / 2 + CAP_BIG / 2), value_right=round(124 - UNIT_W - 4),
    unit_baseline=round((20 + 101) / 2 + CAP_BIG / 2), unit_right=124,
    peak_baseline=121, peak_label_x=4, peak_value_right=124,
    toast_y=102, toast_h=26, toast_baseline=122,
    tare_bar_y=105, tare_bar_x0=4, tare_bar_x1=123,
    splash_baseline=82, msg_baseline=92, gg_baseline=78, intro_baseline=70, intro_version_baseline=88,
    upd_title_baseline=48, upd_bar_y=57, upd_pct_baseline=90, msg2_a_baseline=58, msg2_b_baseline=82,
)

def fmt(v):
    """One decimal below 100; whole numbers from 100 up (and from -10 down). Never shows -0.0 or -0."""
    r1 = round(v, 1)
    s = f"{v:.0f}" if (abs(r1) >= 100 or r1 <= -10) else f"{r1:.1f}"
    return s[1:] if s in ("-0.0", "-0") else s

# ------------------------------------------------------------------ screens
def status(c, bt=True, pct=72, chg=False):
    if bt: c.paste(ICONS["icon_bt"], (L["bt_x"], L["bt_y"]))
    c.paste(ICONS[f"icon_batt_{batt_fill(pct):02d}"], (L["batt_x"], L["batt_y"]))
    if chg: c.paste(ICONS["icon_bolt"], (L["bolt_x"], L["bolt_y"]))
    ImageDraw.Draw(c).line((L["rule_x0"], L["rule1_y"], L["rule_x1"], L["rule1_y"]), fill=FG)
def toast_band(c, text, off=0, bar=None):
    """off = 0 fully shown ... toast_h hidden (slides up from the bottom edge).
    bar = fraction of the 2 s tare window remaining (None = no bar); drawn as a 2 px line at the top of the band."""
    if off >= L["toast_h"]: return
    b = Image.new("1", (W, L["toast_h"]), FG); put(b, text, "text", W / 2, L["toast_baseline"] - L["toast_y"], "center", BG)
    if bar is not None and bar > 0:
        y = L["tare_bar_y"] - L["toast_y"]; w = round((L["tare_bar_x1"] - L["tare_bar_x0"] + 1) * bar)
        ImageDraw.Draw(b).rectangle((L["tare_bar_x0"], y, L["tare_bar_x0"] + w - 1, y + 1), fill=BG)
    c.paste(b.crop((0, 0, W, L["toast_h"] - off)), (0, L["toast_y"] + off))
def live(v, peak, unit="kg", over=False, toast=None, off=0, bar=None, **st):
    c = Image.new("1", (W, H), BG); status(c, **st); d = ImageDraw.Draw(c)
    if over: put(c, "OVER", "big", W / 2, L["value_baseline"], "center")
    else:
        put(c, v if isinstance(v, str) else fmt(v), "big", L["value_right"], L["value_baseline"], "right")
        put(c, unit, "text", L["unit_right"], L["unit_baseline"], "right")
    d.line((L["rule_x0"], L["rule2_y"], L["rule_x1"], L["rule2_y"]), fill=FG)
    put(c, "peak", "text", L["peak_label_x"], L["peak_baseline"])
    put(c, peak if isinstance(peak, str) else fmt(peak), "text", L["peak_value_right"], L["peak_baseline"], "right")
    if toast: toast_band(c, toast, off, bar)
    return c
def blank(): return Image.new("1", (W, H), BG)
def splash(u):
    c = blank(); put(c, u, "big", W / 2, L["splash_baseline"], "center"); return c
def bar(c, p, y0=59):
    """Rounded progress bar, 100 x 14 px, filled fraction p."""
    d = ImageDraw.Draw(c); d.rounded_rectangle((14, y0, 113, y0 + 13), radius=6, outline=FG, width=2)
    if p > 0: d.rounded_rectangle((17, y0 + 3, 17 + max(6, int(93 * p)), y0 + 10), radius=3, fill=FG)
def power_off(p=0.6):
    c = blank(); put(c, "hold to turn off", "text", W / 2, 50, "center"); bar(c, p)
    put(c, "release to cancel", "text", W / 2, 94, "center"); return c
def gg():
    c = blank(); put(c, "gg", "big", W / 2, L["gg_baseline"], "center"); return c
def off():  # unpowered panel looks light: show it as all white
    return Image.new("1", (W, H), FG)
def intro():
    c = blank(); put(c, "JustKeepPulling", "text", W / 2, L["intro_baseline"], "center")
    put(c, "fw v1.4.0", "small", W / 2, L["intro_version_baseline"], "center"); return c
def battery_low():
    c = blank(); b = ICONS["big_battery_low"]; c.paste(b, ((W - b.width) // 2, 34))
    put(c, "charge me", "text", W / 2, L["msg_baseline"], "center"); return c
def charging(pct, bt=True):
    c = blank(); status(c, bt=bt, pct=pct, chg=True); d = ImageDraw.Draw(c)
    put(c, f"{pct:d}", "big", L["value_right"], L["value_baseline"], "right")
    put(c, "%", "text", L["unit_right"], L["unit_baseline"], "right")
    d.line((L["rule_x0"], L["rule2_y"], L["rule_x1"], L["rule2_y"]), fill=FG)
    put(c, "unplug to use", "text", W / 2, L["peak_baseline"], "center"); return c
def updating(p, title="updating", show_pct=True, chg=False, pct=72):
    c = blank(); status(c, pct=pct, chg=chg); d = ImageDraw.Draw(c)
    put(c, title, "text", W / 2, L["upd_title_baseline"], "center"); bar(c, p, L["upd_bar_y"])
    if show_pct: put(c, f"{round(p * 100)}%", "text", W / 2, L["upd_pct_baseline"], "center")
    d.line((L["rule_x0"], L["rule2_y"], L["rule_x1"], L["rule2_y"]), fill=FG)
    put(c, "keep phone close", "text", W / 2, L["peak_baseline"], "center"); return c
def message2(a, b, chg=False, pct=72):
    c = blank(); status(c, pct=pct, chg=chg)
    put(c, a, "text", W / 2, L["msg2_a_baseline"], "center"); put(c, b, "text", W / 2, L["msg2_b_baseline"], "center"); return c

SCREENS = {
    "01_intro": intro(),
    "02_live": live(42.3, 58.6),
    "03_live_lb_bt_blink": live(330.7, 330.7, "lb", bt=False, pct=100),
    "04_taring": live(0.4, 0.0, toast="taring", bar=0.85),
    "05_taring_hold_still": live(3.8, 0.0, toast="hold still", bar=0.45),
    "06_tared": live(0.0, 0.0, toast="zeroed"),
    "07_tare_not_steady": live(4.6, 0.0, toast="not steady"),
    "08_calibrating": live(20.1, 0.0, toast="calibrating", bar=0.55),
    "09_unit_change_lb": splash("lb"),
    "10_auto_off_warning": live(0.0, 0.0, toast="turning off", bar=0.4),
    "11_power_off_hold": power_off(),
    "12_gg": gg(),
    "13_off": off(),
    "14_battery_low": battery_low(),
    "15_over_range": live(0, 150.0, over=True),
    "16_negative_drift": live(-0.3, 0.0),
    "17_charging": charging(73),
    "18_charged": charging(100),
    "19_updating": updating(0.42),
    "20_updating_charging": updating(0.81, chg=True, pct=88),
    "21_update_restarting": message2("restarting", "one moment"),
    "22_update_complete": message2("update complete", "firmware v1.4.0"),
    "23_update_failed": message2("update failed", "still old firmware"),
}

# ------------------------------------------------------------------ motion preview (same timings as the spec)
FPS = 25
def ease_out(t): return 1 - (1 - t) ** 3
def ease_io(t): return 3 * t * t - 2 * t ** 3
def motion():
    random.seed(3); fr = []; st = dict(unit="kg", peak=0.0, v=0.4)
    def S(**kw): d = dict(st, **kw); d.pop("v0", None); return live(d.pop("v"), d.pop("peak"), d.pop("unit"), **d)
    def hold(sec, **kw): fr.extend([S(**kw)] * int(sec * FPS))
    n = int(0.2 * FPS); th = L["toast_h"]
    def tare(steady_after, wobble):
        """steady_after: seconds until a steady reading (None = never). Band slides in with "taring", says "hold still"
        after 0.5 s, then "zeroed" (success) or "not steady" (2 s timeout)."""
        t = 0.0; dt = 1 / FPS; k = 0
        while True:
            done = steady_after is not None and t >= steady_after; timeout = t >= 2.0
            if done or timeout: break
            st["v"] = st["v0"] + wobble(t); txt = "taring" if t < 0.5 else "hold still"
            fr.append(S(toast=txt, off=round(th * (1 - ease_out(min(1, (k + 1) / n)))), bar=1 - t / 2.0)); t += dt; k += 1
        if done: st["v"] = 0.0; st["peak"] = 0.0; res, hold_s = "zeroed", 1.0
        else: res, hold_s = "not steady", 1.5
        for _ in range(int(hold_s * FPS)):
            if not done: st["v"] = st["v0"] + wobble(t); t += 1 / FPS
            fr.append(S(toast=res, off=0))
        for k in range(n):
            if not done: st["v"] = st["v0"] + wobble(t); t += 1 / FPS
            fr.append(S(toast=res, off=round(th * ease_io((k + 1) / n))))
    st["v0"] = 0.4; hold(0.6)
    tare(0.24, lambda t: random.uniform(-0.01, 0.01))                 # button tare, already steady: ~0.25 s then zeroed
    st["v"] = 0.0; hold(0.5)
    for k in range(int(1.4 * FPS)):                                   # pull to ~105 kg so the 100+ format shows
        st["v"] = max(0, 104.6 * ease_out(k / (1.4 * FPS - 1)) + random.uniform(-.3, .3) * (k > 5)); st["peak"] = max(st["peak"], st["v"]); fr.append(S())
    for k in range(int(1.2 * FPS)):
        st["v"] = 103.0 + 1.4 * math.sin(k / 3) + random.uniform(-.4, .4); st["peak"] = max(st["peak"], st["v"]); fr.append(S())
    v0 = st["v"]
    for k in range(10): st["v"] = max(0.0, v0 * (1 - ease_io((k + 1) / 10)) + random.uniform(-.2, .2)); fr.append(S())
    st["v"] = 0.0; hold(1.6)                                            # 5 s on the device
    p0, n2 = st["peak"], int(0.5 * FPS)
    for k in range(n2): st["peak"] = p0 * (1 - ease_io((k + 1) / n2)); fr.append(S())
    st["peak"] = 0.0; hold(0.6)
    def push(a, b, n=5):
        for k in range(n):
            o = round(W * ease_io((k + 1) / n)); f = Image.new("1", (W, H), BG); f.paste(a, (-o, 0)); f.paste(b, (W - o, 0)); fr.append(f)
    a, b = S(), splash("lb"); push(a, b); fr.extend([b] * int(0.6 * FPS)); st["unit"] = "lb"; push(b, S()); hold(0.8)
    st["v0"] = 0.0; st["v"] = 0.0                                       # being handled: never steady -> not steady, old zero kept
    tare(None, lambda t: 6.0 * math.sin(t * 7) + 3.0 * math.sin(t * 13 + 1) + 4.0)
    st["v"] = 0.0; hold(0.8)
    for k in range(int(2.0 * FPS)): fr.append(power_off(k / (2.0 * FPS - 1)))      # long press: screen appears at 1 s held
    fr.extend([gg()] * int(0.8 * FPS)); fr.extend([off()] * int(1.0 * FPS))       # gg >= 0.5 s, ship mode on release
    return fr

# ------------------------------------------------------------------ write
def panel(img):  # how the panel shows it: ink white, background black (gray-ish for the preview)
    return img.convert("L").point(lambda v: 22 if v else 215)
for sub in ("png", "screens", "lvgl", "fonts"): os.makedirs(os.path.join(OUT, sub), exist_ok=True)
for n, i in ICONS.items():
    i.convert("L").point(lambda v: 0 if v else 255).convert("1").save(os.path.join(OUT, "png", n + ".png"))   # white ink on black
for n, i in SCREENS.items():
    p = panel(i); p.point(lambda v: 255 if v > 128 else 0).convert("1").save(os.path.join(OUT, "screens", n + ".png"))
    p.resize((W * 4, H * 4), Image.NEAREST).save(os.path.join(OUT, "screens", n + "_x4.png"))
cols, gap, sc = 4, 22, 2; rows = (len(SCREENS) + cols - 1) // cols
sheet = Image.new("L", (cols * (W * sc + gap) + gap, rows * (H * sc + gap + 18) + gap), 238); dr = ImageDraw.Draw(sheet)
lf = ImageFont.truetype(os.path.join(FONT_DIR, TXT_TTF), 13)
for k, (n, i) in enumerate(SCREENS.items()):
    x = gap + (k % cols) * (W * sc + gap); y = gap + (k // cols) * (H * sc + gap + 18)
    sheet.paste(panel(i).resize((W * sc, H * sc), Image.NEAREST), (x, y)); dr.text((x, y + H * sc + 3), n, font=lf, fill=60)
sheet.save(os.path.join(OUT, "screens", "contact_sheet.png"))
fr = motion(); g = 16
frames = []
for im in fr:
    f = Image.new("L", (W * 3 + 2 * g, H * 3 + 2 * g), 238); f.paste(panel(im).resize((W * 3, H * 3), Image.NEAREST), (g, g)); frames.append(f.convert("P"))
frames[0].save(os.path.join(OUT, "screens", "motion.gif"), save_all=True, append_images=frames[1:], duration=1000 // FPS, loop=0)

def c_array(img):
    """LV_COLOR_FORMAT_I1, palette [0] transparent, [1] white; 1 bits = ink."""
    w, h = img.size; st = (w + 7) // 8; px = img.load()
    data = [0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF]      # palette as BGRA: index 0 = transparent black, index 1 = opaque white
    for y in range(h):
        for bx in range(st):
            b = 0
            for bit in range(8):
                x = bx * 8 + bit
                if x < w and px[x, y] == FG: b |= 0x80 >> bit
            data.append(b)
    return st, data
c = ["/* Generated by tools/make_ui_assets.py -- do not edit by hand.",
     " * LVGL v9 images, LV_COLOR_FORMAT_I1. Palette: [0] = transparent, [1] = white. Rows MSB-first, stride = ceil(w/8).",
     " * Background pixels are transparent, so the icons sit on the black screen (and could sit on anything else). */",
     '#include "jkp_ui_icons.h"', ""]
h = ["/* Generated by tools/make_ui_assets.py -- do not edit by hand. */", "#pragma once", '#include "lvgl.h"', "",
     "/* Fonts: generate with fonts/make_fonts.sh (lv_font_conv, 1 bpp). */",
     f"LV_FONT_DECLARE(jkp_font_big_{BIG_PX});   /* Barlow Condensed Bold, tabular digits: 0-9 . - k g l b O V E R %, no kerning */",
     f"LV_FONT_DECLARE(jkp_font_text_{TXT_PX});  /* Barlow SemiBold, tabular digits: printable ASCII */",
     f"LV_FONT_DECLARE(jkp_font_text_{SMALL_PX});  /* Barlow SemiBold, tabular digits: space + - . 0-9 a-z */", ""]
for n, img in ICONS.items():
    st, data = c_array(img)
    c += [f"static const uint8_t {n}_map[] = {{"] + ["    " + ", ".join(f"0x{b:02x}" for b in data[i:i + 16]) + "," for i in range(0, len(data), 16)] + ["};",
          f"const lv_image_dsc_t {n} = {{", "    .header.magic = LV_IMAGE_HEADER_MAGIC,", "    .header.cf = LV_COLOR_FORMAT_I1,", "    .header.flags = 0,",
          f"    .header.w = {img.width},", f"    .header.h = {img.height},", f"    .header.stride = {st},", f"    .data_size = sizeof({n}_map),", f"    .data = {n}_map,", "};", ""]
    h.append(f"LV_IMAGE_DECLARE({n});   /* {img.width}x{img.height} */")
h += ["", f"#define JKP_BATT_FILL_MAX {BATT_FILL_MAX}   /* icon_batt_00 .. icon_batt_{BATT_FILL_MAX:02d}: fill width in px */",
      "", "/* Layout, 128x128, origin top-left. *_BASELINE = text baseline y; *_RIGHT = right edge of right-aligned text. */"]
h += [f"#define JKP_{k.upper()} {v}" for k, v in L.items()]
open(os.path.join(OUT, "lvgl", "jkp_ui_icons.c"), "w").write("\n".join(c) + "\n")
open(os.path.join(OUT, "lvgl", "jkp_ui_icons.h"), "w").write("\n".join(h) + "\n")

for f in (BIG_TTF, TXT_TTF, "OFL.txt"): shutil.copy(os.path.join(FONT_DIR, f), os.path.join(OUT, "fonts", f))
open(os.path.join(OUT, "fonts", "make_fonts.sh"), "w").write(f"""#!/bin/sh
# Generate the LVGL fonts. Needs Node; npx fetches lv_font_conv.
set -e
cd "$(dirname "$0")"
npx lv_font_conv --font {BIG_TTF} --size {BIG_PX} --bpp 1 \\
    --range 0x30-0x39 --symbols ".-kglbOVER%" --no-kern \\
    --format lvgl --lv-font-name jkp_font_big_{BIG_PX} -o ../lvgl/jkp_font_big_{BIG_PX}.c
npx lv_font_conv --font {TXT_TTF} --size {TXT_PX} --bpp 1 \\
    --range 0x20-0x7E \\
    --format lvgl --lv-font-name jkp_font_text_{TXT_PX} -o ../lvgl/jkp_font_text_{TXT_PX}.c
npx lv_font_conv --font {TXT_TTF} --size {SMALL_PX} --bpp 1 \\
    --range 0x20,0x2B,0x2D-0x2E,0x30-0x39,0x61-0x7A \\
    --format lvgl --lv-font-name jkp_font_text_{SMALL_PX} -o ../lvgl/jkp_font_text_{SMALL_PX}.c
""")
os.chmod(os.path.join(OUT, "fonts", "make_fonts.sh"), 0o755)
json.dump({"layout": L, "fonts": {k: {"px": {"big": BIG_PX, "text": TXT_PX, "small": SMALL_PX}[k], "ascent": F[k].getmetrics()[0], "descent": F[k].getmetrics()[1],
           "digit_advance": round(adv("0", k), 2), "dot_advance": round(adv(".", k), 2)} for k in F},
           "widths_big": {s: round(adv(s, "big"), 1) for s in ("0.0", "99.9", "-9.9", "330", "OVER", "kg", "lb")},
           "fmt_examples": {str(v): fmt(v) for v in (0, -0.04, -0.3, -12.4, 9.94, 99.94, 99.96, 104.6, 330.7)}},
          open(os.path.join(OUT, "manifest.json"), "w"), indent=1)
print(L); print(len(ICONS), "icons,", len(SCREENS), "screens,", len(fr), "motion frames ->", OUT)
