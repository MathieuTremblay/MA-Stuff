#!/usr/bin/env python3
"""TouchFX Media: the media server's own DMX fixture (0.9.8): a Master (media master dimmer + the 4 OUTPUT FX
slots) and 4 Layers (layer 1 on top), like a media server's layer fixtures, in one GDTF.

Writes:
  gdtf/TouchFX@TouchFX_Media.gdtf  GDTF fixture file (import into grandMA3, patch it next to TouchFX)
  src/dmx_media.inc                the channel table TouchFX reads
  docs/DMX-Media.md                the DMX chart

Run from the touchfx folder:  python3 tools/dmx_media_profile.py

Every value channel has a "clip's own" range (0): the clip plays with the settings saved with it, and DMX only
overrides a setting while its channel is above 0 (a live override: nothing saved with the clip changes).
"""
import os
import zipfile
import xml.etree.ElementTree as ET
from datetime import datetime, timezone

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VERSION = "0.9.8"
FIXTURE_ID = "7C1E5A60-2B4F-4E1D-9B3A-6D2F0C9E4B17"

SLOT_START, SLOT_END = 10, 249


def slot_ranges(n):
    size = (SLOT_END - SLOT_START + 1) // n
    return [(SLOT_START + i * size, SLOT_START + (i + 1) * size - 1) for i in range(n)]


# id, attribute, bytes, name, kind, extra
#   kinds: dimmer, index (0 keep, 1..255 = number), trig (ranges of 40 from 10), choice (0-9 own, slots, 250+ own),
#          value (0 = clip's own, 1..max = lo..hi), centred (0 = own, 1..max = lo..hi with the middle = mid)
OUTFX = ["Pixelate", "RGB split", "Mirror", "Blur / glow", "Colour", "Trails", "Wave", "Scanlines", "Posterize", "Edges"]

# the Master: media master dimmer, then per OUTPUT FX slot: effect (or off), its mode, amount, setting A, B, beat
MASTER = [("MDIMMER", "Dimmer", 1, "Media master", "dimmer", {})]
for k in range(1, 5):
    MASTER += [
        (f"FX{k}_EFFECT", f"Effects{k + 5}", 1, f"FX {k} effect", "choice", {"items": ["Off"] + OUTFX, "own": "keep"}),
        (f"FX{k}_MODE", f"Effects{k + 5}Adjust1", 1, f"FX {k} mode", "choice",
         {"items": ["Mode 1", "Mode 2", "Mode 3", "Mode 4"], "own": "keep"}),
        (f"FX{k}_AMOUNT", f"Effects{k + 5}Adjust2", 1, f"FX {k} amount", "value", {"lo": 0, "hi": 100, "unit": "%", "own": "keep"}),
        (f"FX{k}_A", f"Effects{k + 5}Adjust3", 1, f"FX {k} setting A", "value", {"lo": 0, "hi": 100, "unit": "%", "own": "keep"}),
        (f"FX{k}_B", f"Effects{k + 5}Adjust4", 1, f"FX {k} setting B", "value", {"lo": 0, "hi": 100, "unit": "%", "own": "keep"}),
        (f"FX{k}_BEAT", f"Effects{k + 5}Adjust5", 1, f"FX {k} pulse on beat", "choice", {"items": ["Off", "On"], "own": "keep"}),
    ]

# each Layer
CH = [
    ("DIMMER", "Dimmer", 1, "Dimmer", "dimmer", {}),
    ("BLEND", "Effects5", 1, "Blend", "choice", {"items": ["Normal", "Add", "Screen", "Multiply"]}),
    ("FOLDER", "MediaFolder1", 1, "Folder", "index", {"what": "folder"}),
    ("CLIP", "MediaContent1", 1, "Clip", "index", {"what": "clip (in the folder)"}),
    ("CONTROL", "Control1", 1, "Control", "trig", {"items": ["Restart", "Stop (black)", "Live input"]}),
    ("PLAYMODE", "PlayMode", 1, "Play mode", "choice", {"items": ["Loop", "Once + hold", "Once + black", "Bounce"]}),
    ("SPEED", "PlaySpeed", 2, "Speed", "value", {"lo": 0, "hi": 400, "unit": "%"}),
    ("REVERSE", "Effects2", 1, "Reverse", "choice", {"items": ["Forward", "Reverse"]}),
    ("BEATSYNC", "Effects3", 1, "Beat sync", "choice",
     {"items": ["Off", "1 beat", "2 beats", "4 beats", "8 beats", "16 beats", "32 beats", "64 beats"]}),
    ("IN", "PlayBegin", 2, "In", "value", {"lo": 0, "hi": 100, "unit": "% of the clip"}),
    ("OUT", "PlayEnd", 2, "Out", "value", {"lo": 0, "hi": 100, "unit": "% of the clip"}),
    ("TRANSITION", "Effects4", 1, "Transition", "choice", {"items": ["Cut", "Crossfade", "Through black"]}),
    ("TRANSTIME", "Effects1Fade", 1, "Transition time", "value", {"lo": 0, "hi": 10, "unit": "s"}),
    ("SCALE", "Zoom", 2, "Scale", "value", {"lo": 0, "hi": 400, "unit": "%"}),
    ("SCALEX", "Effects1Adjust1", 2, "Scale X", "value", {"lo": 0, "hi": 400, "unit": "%"}),
    ("SCALEY", "Effects1Adjust2", 2, "Scale Y", "value", {"lo": 0, "hi": 400, "unit": "%"}),
    ("POSX", "Pan", 2, "Position X", "centred", {"lo": -100, "hi": 100, "unit": "% (centre = middle)"}),
    ("POSY", "Tilt", 2, "Position Y", "centred", {"lo": -100, "hi": 100, "unit": "% (centre = middle)"}),
    ("ROTATION", "Effects1Adjust3", 2, "Rotation", "centred", {"lo": -180, "hi": 180, "unit": "degrees"}),
    ("GAMMA", "Effects1Adjust4", 1, "Gamma", "centred", {"lo": 0.2, "hi": 3.0, "mid": 1.0, "unit": ""}),
    ("HUE", "Effects1Adjust5", 1, "Hue", "centred", {"lo": -180, "hi": 180, "unit": "degrees"}),
    ("SATURATION", "VideoSaturation", 1, "Saturation", "centred", {"lo": 0, "hi": 200, "mid": 100, "unit": "%"}),
    ("BLUR", "Focus1", 1, "Blur", "value", {"lo": 0, "hi": 100, "unit": "%"}),
]

ATTRS = {  # attribute: (feature group, feature, pretty, physical unit)
    "Dimmer": ("Dimmer", "Dimmer", "Dim", "None"),
    "Effects5": ("Beam", "Beam", "Blend", "None"),
    "MediaFolder1": ("Gobo", "Media", "Folder", "None"),
    "MediaContent1": ("Gobo", "Media", "Clip", "None"),
    "Control1": ("Control", "Control", "Control", "None"),
    "PlayMode": ("Gobo", "Media", "Play mode", "None"),
    "PlaySpeed": ("Gobo", "Media", "Speed", "Percent"),
    "PlayBegin": ("Gobo", "Media", "In", "Percent"),
    "PlayEnd": ("Gobo", "Media", "Out", "Percent"),
    "Effects2": ("Beam", "Beam", "Reverse", "None"),
    "Effects3": ("Beam", "Beam", "Beat sync", "None"),
    "Effects4": ("Beam", "Beam", "Transition", "None"),
    "Effects1Fade": ("Beam", "Beam", "Transition time", "Time"),
    "Zoom": ("Focus", "Focus", "Scale", "None"),
    "Focus1": ("Focus", "Focus", "Blur", "None"),
    "Effects1Adjust1": ("Beam", "Beam", "Scale X", "None"),
    "Effects1Adjust2": ("Beam", "Beam", "Scale Y", "None"),
    "Effects1Adjust3": ("Beam", "Beam", "Rotation", "Angle"),
    "Effects1Adjust4": ("Color", "HSBC_Shift", "Gamma", "None"),
    "Effects1Adjust5": ("Color", "HSBC_Shift", "Hue", "Angle"),
    "VideoSaturation": ("Color", "HSBC_Shift", "Saturation", "Percent"),
    "Pan": ("Position", "PanTilt", "Position X", "None"),
    "Tilt": ("Position", "PanTilt", "Position Y", "None"),
}


for _k in range(1, 5):  # the Master's OUTPUT FX slots use their own attribute families (Effects6..9)
    ATTRS[f"Effects{_k + 5}"] = ("Beam", "Beam", f"FX {_k}", "None")
    for _j, _n in enumerate(["mode", "amount", "A", "B", "beat"], 1):
        ATTRS[f"Effects{_k + 5}Adjust{_j}"] = ("Beam", "Beam", f"FX {_k} {_n}", "None")

NLAYERS = 4
MASTER_SIZE = sum(c[2] for c in MASTER)
LAYER_SIZE = sum(c[2] for c in CH)


def layout():
    """[(channel, geometry, offset)], footprint: the Master, then Layer 1..4."""
    out, off = [], 0
    for c in MASTER:
        out.append((c, "Master", off))
        off += c[2]
    for n in range(1, NLAYERS + 1):
        for c in CH:
            out.append((c, f"Layer {n}", off))
            off += c[2]
    return out, off


def dmx(v, nb):
    return f"{v}/{nb}"


def sub(parent, tag, **attrs):
    return ET.SubElement(parent, tag, {k: str(v) for k, v in attrs.items() if v is not None})


def functions(lc, c):
    cid, attr, nb, name, kind, x = c
    mx = 255 if nb == 1 else 65535
    if kind == "dimmer":
        sub(lc, "ChannelFunction", Name="Dimmer", Attribute=attr, DMXFrom=dmx(0, nb), Default=dmx(0, nb),
            PhysicalFrom=0, PhysicalTo=1)
    elif kind == "index":
        cf = sub(lc, "ChannelFunction", Name=name, Attribute=attr, DMXFrom=dmx(0, nb), Default=dmx(0, nb),
                 PhysicalFrom=0, PhysicalTo=255)
        sub(cf, "ChannelSet", Name="Keep", DMXFrom=dmx(0, nb))
        for i in range(1, 256):
            sub(cf, "ChannelSet", Name=f"{name} {i}", DMXFrom=dmx(i, nb))
    elif kind == "trig":
        cf = sub(lc, "ChannelFunction", Name=name, Attribute=attr, DMXFrom=dmx(0, nb), Default=dmx(0, nb))
        sub(cf, "ChannelSet", Name="Nothing", DMXFrom=dmx(0, nb))
        for i, it in enumerate(x["items"]):
            sub(cf, "ChannelSet", Name=it, DMXFrom=dmx(10 + i * 40, nb))
        sub(cf, "ChannelSet", Name="Nothing 2", DMXFrom=dmx(10 + len(x["items"]) * 40, nb))
    elif kind == "choice":
        cf = sub(lc, "ChannelFunction", Name=name, Attribute=attr, DMXFrom=dmx(0, nb), Default=dmx(0, nb))
        own = "Keep" if x.get("own") == "keep" else "Clip's own"
        sub(cf, "ChannelSet", Name=own, DMXFrom=dmx(0, nb))
        for it, (a, b) in zip(x["items"], slot_ranges(len(x["items"]))):
            sub(cf, "ChannelSet", Name=it, DMXFrom=dmx(a, nb))
        last = slot_ranges(len(x["items"]))[-1][1] + 1
        if last < 250:
            sub(cf, "ChannelSet", Name=own + " 2", DMXFrom=dmx(last, nb))
        sub(cf, "ChannelSet", Name=own + " 3", DMXFrom=dmx(250, nb))
    else:  # value / centred: 0 = the clip's own setting (or keep), 1..max = the range
        own = "Keep" if x.get("own") == "keep" else "Clip's own"
        sub(lc, "ChannelFunction", Name=own, Attribute=attr, DMXFrom=dmx(0, nb), Default=dmx(0, nb),
            PhysicalFrom=0, PhysicalTo=0)
        sub(lc, "ChannelFunction", Name=name, Attribute=attr, DMXFrom=dmx(1, nb), Default=dmx(1, nb),
            PhysicalFrom=x["lo"], PhysicalTo=x["hi"])
    del mx


def write_gdtf():
    root = ET.Element("GDTF", DataVersion="1.1")
    ft = sub(root, "FixtureType", Name="TouchFX Media", ShortName="TFX Media", LongName="TouchFX media server layer",
             Manufacturer="TouchFX", Description="The TouchFX media server: a Master (media master dimmer, output "
             "effects) and 4 layers, layer 1 on top (folder + clip, playback, transform, colour). Values at 0 leave "
             "the clip's own settings.", FixtureTypeID=FIXTURE_ID,
             Thumbnail="thumbnail", CanHaveChildren="No")
    ad = sub(ft, "AttributeDefinitions")
    sub(ad, "ActivationGroups")
    ag = ad.find("ActivationGroups")
    sub(ag, "ActivationGroup", Name="PanTilt")
    fg = sub(ad, "FeatureGroups")
    groups = {}
    for a, (g, feat, _, _) in ATTRS.items():
        groups.setdefault(g, [])
        if feat not in groups[g]:
            groups[g].append(feat)
    for g, feats in groups.items():
        e = sub(fg, "FeatureGroup", Name=g, Pretty=g)
        for feat in feats:
            sub(e, "Feature", Name=feat)
    at = sub(ad, "Attributes")
    for a, (g, feat, pretty, unit) in ATTRS.items():
        sub(at, "Attribute", Name=a, Pretty=pretty, Feature=f"{g}.{feat}", PhysicalUnit=unit,
            ActivationGroup="PanTilt" if a in ("Pan", "Tilt") else None)
    sub(ft, "Wheels")
    sub(ft, "PhysicalDescriptions")
    sub(ft, "Models")
    geos = sub(ft, "Geometries")
    ident = "{1,0,0,0}{0,1,0,0}{0,0,1,0}{0,0,0,1}"
    body = sub(geos, "Geometry", Name="Body", Position=ident)
    for gname in ["Master"] + [f"Layer {n}" for n in range(1, NLAYERS + 1)]:
        sub(body, "Geometry", Name=gname, Position=ident)
    modes = sub(ft, "DMXModes")
    lay, total = layout()
    m = sub(modes, "DMXMode", Name="Media", Description=f"Master + 4 layers, {total} channels", Geometry="Body")
    chans = sub(m, "DMXChannels")
    for c, geo, off in lay:
        offs = ",".join(str(off + 1 + b) for b in range(c[2]))
        ch = sub(chans, "DMXChannel", DMXBreak=1, Offset=offs, Highlight="None", Geometry=geo)
        lc = sub(ch, "LogicalChannel", Attribute=c[1], Snap="Yes" if c[4] in ("index", "trig", "choice") else "No",
                 Master="Grand" if c[0] in ("DIMMER", "MDIMMER") else "None", MibFade=0, DMXChangeTimeLimit=0)
        functions(lc, c)
    sub(m, "Relations")
    sub(m, "FTMacros")
    rev = sub(ft, "Revisions")
    sub(rev, "Revision", Text=f"TouchFX Media profile {VERSION}",
        Date=datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%S"), UserID=0, ModifiedBy="TouchFX")
    sub(ft, "FTPresets")
    sub(ft, "Protocols")
    ET.indent(root, "  ")
    xml = '<?xml version="1.0" encoding="UTF-8" standalone="no"?>\n' + ET.tostring(root, encoding="unicode") + "\n"
    os.makedirs(os.path.join(ROOT, "gdtf"), exist_ok=True)
    with zipfile.ZipFile(os.path.join(ROOT, "gdtf", "TouchFX@TouchFX_Media.gdtf"), "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("description.xml", xml)
        thumb = os.path.join(ROOT, "res", "touchfx.png")
        if os.path.exists(thumb):
            z.write(thumb, "thumbnail.png")


def write_inc():
    L = ["// Generated by tools/dmx_media_profile.py - do not edit.", "#pragma once", "",
         "enum DmxMediaMasterFn {"]
    L += [f"  DMM_{c[0]}," for c in MASTER]
    L += ["  DMM_COUNT", "};", "", "enum DmxMediaFn {"]
    L += [f"  DM_{c[0]}," for c in CH]
    L += ["  DM_COUNT", "};", "", "struct DmxMediaChannel {", "  int fn, offset, bytes;", "};",
          f"constexpr int kDmxMediaMasterSize = {MASTER_SIZE};",
          f"constexpr int kDmxMediaLayerSize = {LAYER_SIZE};",
          f"constexpr int kDmxMediaLayers = {NLAYERS};",
          f"constexpr int kDmxMediaFootprint = {MASTER_SIZE + NLAYERS * LAYER_SIZE};",
          "// the Master's channels (offset from the fixture's address)",
          "constexpr DmxMediaChannel kDmxMediaMaster[] = {"]
    off = 0
    for c in MASTER:
        L.append(f"    {{DMM_{c[0]}, {off}, {c[2]}}},")
        off += c[2]
    L += ["};", "// each layer's channels (offset from the layer's first channel: address + master + n x layer)",
          "constexpr DmxMediaChannel kDmxMedia[] = {"]
    off = 0
    for c in CH:
        L.append(f"    {{DM_{c[0]}, {off}, {c[2]}}},")
        off += c[2]
    L += ["};", ""]
    with open(os.path.join(ROOT, "src", "dmx_media.inc"), "w") as f:
        f.write("\n".join(L))


def write_doc():
    lay, total = layout()
    L = ["# TouchFX Media - DMX chart", "",
         f"Generated by `tools/dmx_media_profile.py`. GDTF: `gdtf/TouchFX@TouchFX_Media.gdtf`, one mode (**Media**, "
         f"{total} channels): sub-fixtures **Master** ({MASTER_SIZE} ch) and **Layer 1-4** ({LAYER_SIZE} ch each). "
         "**Layer 1 is on top**, then 2 under it, and so on.", "",
         "**Master**: the media master dimmer and the 4 OUTPUT FX slots (the same effects as the LIVE tab's OUTPUT FX; "
         "they apply to everything going out). FX channels at 0 (choices 0-9) **keep** what is set on the panel.", "",
         "A separate fixture for the media server. Turn it on in *SETTINGS → DMX → MEDIA FIXTURE* and patch it at "
         "its address (default **101**, the universe of TouchFX: sACN 100 / Art-Net 99, right after the TouchFX fixture).", "",
         "**Live override:** a channel at **0** leaves the clip's own setting (what was set in the MEDIA window); "
         "above 0 it overrides it while it stays there. Nothing saved with the clip changes. Selecting another "
         "clip keeps the overrides (they belong to the layer, like on a media-server layer).", "",
         "**Folder + Clip:** both at 1 or more play that clip (folder 1 = the first folder in the MEDIA window, clip 1 = "
         "its first clip). Last change wins: the touch screen can still choose clips until the console changes "
         "Folder or Clip again. The media goes on the BACK layer if nothing shows it yet.", "",
         "**Blend**: how the layer mixes onto the layers under it (Normal, Add, Screen, Multiply). "
         "**Dimmer**: the layer's level.", "",
         "Choice channels: **0-9 = clip's own**, then equal slots from 10 to 249, **250-255 = clip's own**. "
         "Control: ranges of 40 from 10, fires once when entering the range.", "",
         "| Ch | Function | Attribute (grandMA3) | Values |", "|---|---|---|---|"]
    for c, geo, off in lay:
        cid, attr, nb, name, kind, x = c
        ch = f"{off + 1}" + (f"-{off + 2}" if nb == 2 else "")
        name = f"{geo}: {name}"
        if kind == "dimmer":
            v = "0-255 = 0-100 %" + (" (everything the media plays)" if geo == "Master" else " (this layer's level)")
        elif kind == "index":
            v = f"0 = keep, 1-255 = {x['what']} number"
        elif kind == "trig":
            v = "0-9 nothing, " + ", ".join(f"{10 + i * 40}-{49 + i * 40} {it}" for i, it in enumerate(x["items"]))
        elif kind == "choice":
            own = "keep" if x.get("own") == "keep" else "clip's own"
            v = f"0-9 {own}, " + ", ".join(f"{a}-{b} {it}" for it, (a, b) in zip(x["items"], slot_ranges(len(x["items"])))) + f", 250-255 {own}"
        elif kind == "value":
            own = "keep" if x.get("own") == "keep" else "clip's own"
            v = f"0 = {own}, 1-{255 if nb == 1 else 65535} = {x['lo']:g}-{x['hi']:g} {x['unit']}".strip()
        else:
            mid = x.get("mid", (x["lo"] + x["hi"]) / 2)
            v = f"0 = clip's own, 1-{255 if nb == 1 else 65535} = {x['lo']:g}-{x['hi']:g} {x['unit']} (middle = {mid:g})".strip()
        L.append(f"| {ch} | {name}{' (16 bit)' if nb == 2 else ''} | {attr} | {v} |")
    L.append("")
    with open(os.path.join(ROOT, "docs", "DMX-Media.md"), "w") as f:
        f.write("\n".join(L))


if __name__ == "__main__":
    write_gdtf()
    write_inc()
    write_doc()
    print(f"TouchFX Media: {layout()[1]} channels")
