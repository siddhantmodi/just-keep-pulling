"""Bake the OpenType 'tnum' feature into the cmap so every digit has the same advance
(lv_font_conv / LVGL do not apply OpenType features). Also renames the family (OFL)."""
import sys
from fontTools.ttLib import TTFont
src, dst, suffix = sys.argv[1], sys.argv[2], " TNUM"
t = TTFont(src); gsub = t["GSUB"].table
idx = [i for fr in gsub.FeatureList.FeatureRecord if fr.FeatureTag == "tnum" for i in fr.Feature.LookupListIndex]
m = {}
for i in idx:
    for st in gsub.LookupList.Lookup[i].SubTable:
        st = getattr(st, "ExtSubTable", st)
        m.update(getattr(st, "mapping", {}))
n = 0
for tab in t["cmap"].tables:
    for cp, g in list(tab.cmap.items()):
        if g in m: tab.cmap[cp] = m[g]; n += 1
for rec in t["name"].names:
    if rec.nameID in (1, 3, 4, 6, 16, 18):
        s = rec.toUnicode()
        s = s.replace("Barlow Condensed", "Barlow Condensed" + suffix).replace("BarlowCondensed", "BarlowCondensed" + suffix.strip()) if "Condensed" in s \
            else s.replace("Barlow", "Barlow" + suffix, 1)
        rec.string = s
t.save(dst)
cm = t.getBestCmap(); print(dst, n, "cmap entries remapped;", [t["hmtx"][cm[ord(c)]][0] for c in "0123456789."])
