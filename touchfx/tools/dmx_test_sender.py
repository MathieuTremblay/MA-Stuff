#!/usr/bin/env python3
"""Sends test DMX to TouchFX over sACN and Art-Net (no console needed).

  python3 tools/dmx_test_sender.py [target_ip] [seconds] [--poll]

Default target 127.0.0.1 (same PC). Sends at 40 Hz, both protocols at once:
  sACN universe 100  and  Art-Net universe 99 (same data)
  Advanced mode at address 1:   Lasers / Tunnel, DMX colours red-green-blue, two cursors circling, 128 BPM
  Basic mode at address 101:    Sparkles, palette 7, quad mirror, shutter strobe, 80% dimmer
"""
import math
import os
import socket
import struct
import sys
import time
import uuid

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dmx_profile import (ADVANCED, BASIC, F, FX2, SLOT_START, choice_dmx_default, layout, layout2,  # noqa: E402
                         param_dmx_default, slot_ranges, slot_size)

ARGS = [a for a in sys.argv[1:] if not a.startswith("--")]
POLL = "--poll" in sys.argv  # also act like a console doing Art-Net discovery, and print TouchFX's reply
V2 = "--v2" in sys.argv  # Full v2 at address 1 instead (a scripted sequence, see v2_frame)
MEDIA = any(a.startswith("--media") for a in sys.argv)  # the TouchFX Media fixture at 101 (see media_frame)
# --media=N holds step N (0..3) instead of cycling through them every 3 seconds
MEDIA_HOLD = next((int(a.split("=")[1]) for a in sys.argv if a.startswith("--media=")), -1)
TARGET = ARGS[0] if len(ARGS) > 0 else "127.0.0.1"
DURATION = float(ARGS[1]) if len(ARGS) > 1 else 1e9
SACN_UNIVERSE, ARTNET_UNIVERSE = 100, 99
CID = uuid.uuid4().bytes


def slot(index, count):
    size = slot_size(count)
    return SLOT_START + index * size + size // 2


def put(frame, mode, address, values):
    lay, _ = layout(mode)
    for fid, _geo, off in lay:
        if fid not in values:
            continue
        v = int(values[fid])
        a = address - 1 + off
        if F[fid]["bytes"] == 2:
            frame[a], frame[a + 1] = (v >> 8) & 255, v & 255
        else:
            frame[a] = v & 255


def bpm16(bpm):
    return 256 + int((bpm - 20) / 280 * (65535 - 256))


def sacn_packet(seq, data):
    n = len(data)
    pkt = bytearray()
    pkt += struct.pack("!HH12s", 0x0010, 0x0000, b"ASC-E1.17\x00\x00\x00")
    pkt += struct.pack("!HI16s", 0x7000 | (110 + n), 0x00000004, CID)
    pkt += struct.pack("!HI64sBHBBH", 0x7000 | (88 + n), 0x00000002, b"TouchFX test sender".ljust(64, b"\0"), 100, 0,
                       seq & 255, 0, SACN_UNIVERSE)
    pkt += struct.pack("!HBBHHH", 0x7000 | (11 + n), 0x02, 0xA1, 0x0000, 0x0001, n + 1)
    pkt += b"\x00" + bytes(data)
    return bytes(pkt)


def artnet_packet(seq, data):
    return b"Art-Net\x00" + struct.pack("<H", 0x5000) + struct.pack("!H", 14) + bytes(
        [seq & 255, 0, ARTNET_UNIVERSE & 255, (ARTNET_UNIVERSE >> 8) & 0x7F]) + struct.pack("!H", len(data)) + bytes(data)


def poll_socket():
    """Art-Net replies go to port 6454 of the poller. On the same PC, bind a second loopback address so
    the reply reaches this script and not TouchFX itself."""
    p = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    p.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    p.bind(("127.0.0.2" if TARGET.startswith("127.") else "0.0.0.0", 6454))
    p.setblocking(False)
    return p


def art_poll():
    return b"Art-Net\x00" + struct.pack("<H", 0x2000) + struct.pack("!H", 14) + bytes([0x02, 0x00])


def art_poll_reply_console():
    r = bytearray(239)
    r[0:8] = b"Art-Net\x00"
    r[8:10] = struct.pack("<H", 0x2100)
    r[26:26 + 18] = b"grandMA3".ljust(18, b"\0")
    r[44:44 + 64] = b"grandMA3 onPC (test)".ljust(64, b"\0")
    return bytes(r)


def v2_put(frame, address, values):
    lay, _ = layout2()
    for c, off in lay:
        if c["id"] not in values:
            continue
        v = int(values[c["id"]])
        a = address - 1 + off
        if c["bytes"] == 2:
            frame[a], frame[a + 1] = (v >> 8) & 255, v & 255
        else:
            frame[a] = v & 255


def mid(i, n):
    a, b = slot_ranges(n)[i]
    return (a + b) // 2


def fx_index(name):
    return [f[1] for f in FX2].index(name)


def v2_frame(t):
    """0-8 s: Lasers (fan, random swing, 12 beams) over a Starfield background, 4 cursors, palette 3.
    8-16 s: LED grid plasma, DMX colours (red / green / blue), background off, glow up.
    16 s: song 1, cue 2 (DMX 20). 20 s: cue command GO. 22 s: idle."""
    f = [0] * 512
    n = len(FX2)
    v = {"M_DIMMER": 255, "M_BPM": 128, "M_GLOW": 140}
    for k in range(4):
        a = t * (0.7 + k * 0.25) + k * 1.57
        v[f"C{k + 1}_DIM"] = 255
        v[f"C{k + 1}_X"] = 32768 + 20000 * math.cos(a)
        v[f"C{k + 1}_Y"] = 32768 + 15000 * math.sin(a)
    if t < 8:
        v.update({"F_EFFECT": mid(fx_index("Lasers"), n), "F_MODE": mid(0, 6), "F_OPT2": mid(3, 4),
                  "F_P1": round((12 - 1) / 31 * 255), "F_P4": 200, "F_P5": 160, "F_PALETTE": mid(2, 10),
                  "B_LEVEL": 160, "B_EFFECT": mid(fx_index("Starfield"), n)})
    elif t < 16:
        v.update({"F_EFFECT": mid(fx_index("LED grid"), n), "F_MODE": mid(5, 10), "F_PALETTE": 252, "B_LEVEL": 0,
                  "LOW_R": 255, "MID_G": 255, "HIGH_B": 255, "M_GLOW": 220})
    else:
        v.update({"M_SONG": 1, "M_CUE": 20})
        if 20 <= t < 22:
            v["M_CUECMD"] = 30  # GO
    # everything else at the GDTF defaults, like a console with the fixture patched
    full = {}
    for c, _ in layout2()[0]:
        full[c["id"]] = c.get("default", 0)
    for layer in ("F", "B"):
        eff = v.get(f"{layer}_EFFECT")
        if eff is None:
            continue
        fx = FX2[next(i for i, (a, b) in enumerate(slot_ranges(n)) if a <= eff <= b)]
        for i, pr in enumerate(fx[5]):
            full[f"{layer}_P{i + 1}"] = param_dmx_default(pr)
        for key, ch in (("MODE", fx[2]), ("OPT1", fx[3]), ("OPT2", fx[4])):
            if ch:
                full[f"{layer}_{key}"] = choice_dmx_default(ch)
    full.update(v)
    v2_put(f, 1, full)
    return f


def media_frame(t):
    """TouchFX Media at 101 (TouchFX in Basic at 1 only gets its dimmer up). Steps of 3 s, cycling (or --media=N):
    0 layer 1: folder 1 clip 1 as it is; 1 layer 1: clip 2, scale 50 %, position X +40 %, hue +90;
    2 layer 1: clip 1 at 300 % speed, rotated 30 degrees, dimmer 50 %; 3 layer 1 Control = Stop;
    4 layer 1 clip 1 + layer 2 clip 2 small on the right (layer 1 on top); 5 = 4 + output FX 1 pixelate (dots)."""
    from dmx_media_profile import layout as mlayout, slot_ranges, OUTFX
    frame = [0] * 512
    put(frame, BASIC, 1, {"DIMMER": 255})  # the TouchFX fixture in Basic at 1: only its dimmer up
    master = {"MDIMMER": 255}
    l1 = {"DIMMER": 255, "FOLDER": 1, "CLIP": 1}
    l2 = {}
    steps = 6
    t = (MEDIA_HOLD * 3 + 1) if MEDIA_HOLD >= 0 else t % (3 * steps)
    if 3 <= t < 6:
        l1.update({"CLIP": 2, "SCALE": 1 + int(0.5 / 4 * 65534), "POSX": 1 + int(0.7 * 65534), "HUE": 1 + int(270 / 360 * 254)})
    elif 6 <= t < 9:
        l1.update({"SPEED": 1 + int(3 / 4 * 65534), "ROTATION": 1 + int(210 / 360 * 65534), "DIMMER": 128})
    elif 9 <= t < 12:
        l1.update({"CONTROL": 60})
    elif t >= 12:
        l1.update({"SCALE": 1 + int(0.6 / 4 * 65534), "POSX": 1 + int(0.3 * 65534)})
        l2 = {"DIMMER": 255, "FOLDER": 1, "CLIP": 2, "SCALE": 1 + int(0.5 / 4 * 65534), "POSX": 1 + int(0.75 * 65534)}
        if t >= 15:
            items = ["Off"] + OUTFX
            master.update({"FX1_EFFECT": slot_ranges(len(items))[1][0] + 2, "FX1_MODE": slot_ranges(4)[1][0] + 2,
                           "FX1_AMOUNT": 120})
    lay, _ = mlayout()
    for c, geo, off in lay:
        vals = master if geo == "Master" else (l1 if geo == "Layer 1" else (l2 if geo == "Layer 2" else {}))
        v = int(vals.get(c[0], 0))
        a = 100 + off
        if c[2] == 2:
            frame[a], frame[a + 1] = (v >> 8) & 255, v & 255
        else:
            frame[a] = v & 255
    return frame


def main():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    ps = poll_socket() if POLL else None
    last_poll = 0
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    t0 = time.time()
    seq = 0
    print(f"Sending to {TARGET}: sACN universe {SACN_UNIVERSE}, Art-Net universe {ARTNET_UNIVERSE}")
    while time.time() - t0 < DURATION:
        t = time.time() - t0
        frame = [0] * 512
        if MEDIA:
            frame = media_frame(t)
        elif V2:
            frame = v2_frame(t)
        else:
            put(frame, ADVANCED, 1, {
            "DIMMER": 255, "EFFECT": slot(3, 6), "FXMODE": slot(4, 8), "PALETTE_ADV": 255, "MIRROR": slot(0, 6),
            "BPM": bpm16(128), "SHUTTER": 0, "PARAM1": 140, "PARAM2": 160, "PARAM3": 90, "PARAM4": 70, "GLOW": 190,
            "SATURATION": 170, "LOW_R": 255, "LOW_G": 0, "LOW_B": 0, "MID_R": 0, "MID_G": 255, "MID_B": 0,
            "HIGH_R": 0, "HIGH_G": 60, "HIGH_B": 255,
            "CUR1_DIM": 255, "CUR1_X": 32768 + 18000 * math.cos(t * 1.3), "CUR1_Y": 32768 + 15000 * math.sin(t * 1.3),
            "CUR2_DIM": 255, "CUR2_X": 32768 + 22000 * math.cos(-t * 0.9 + 2), "CUR2_Y": 32768 + 12000 * math.sin(-t * 0.9 + 2),
        })
            put(frame, BASIC, 101, {
            "DIMMER": 204, "EFFECT": slot(5, 6), "PALETTE": slot(6, 10), "MIRROR": slot(3, 6), "BPM": 0,
            "SHUTTER": 60, "PARAM1": 220, "GLOW": 160,
        })
        if ps and time.time() - last_poll > 2:
            last_poll = time.time()
            ps.sendto(art_poll_reply_console(), (TARGET, 6454))
            ps.sendto(art_poll(), (TARGET, 6454))
        if ps:
            try:
                data, addr = ps.recvfrom(1024)
                if data[:8] == b"Art-Net\x00" and struct.unpack("<H", data[8:10])[0] == 0x2100:
                    short = data[26:44].split(b"\0")[0].decode()
                    report = data[108:172].split(b"\0")[0].decode()
                    print(f"ArtPollReply from {addr[0]}: {short!r}, ip {'.'.join(map(str, data[10:14]))}, "
                          f"net {data[18]} sub {data[19]} uni {data[190]}, report {report!r}", flush=True)
            except BlockingIOError:
                pass
        s.sendto(sacn_packet(seq, frame), (TARGET, 5568))
        s.sendto(artnet_packet(seq, frame), (TARGET, 6454))
        seq += 1
        time.sleep(0.025)


if __name__ == "__main__":
    main()
