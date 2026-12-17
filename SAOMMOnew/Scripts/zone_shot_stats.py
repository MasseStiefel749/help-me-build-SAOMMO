"""Zone-screenshot luminance meter (follow-up to backlog #39b).

Pure stdlib (no PIL/numpy - the UE Python env has neither), decodes the
8-bit RGB PNGs that zone_shots.py writes and prints, per file:

  mean      mean luminance (Rec.709) in 0..255
  clipped   % of pixels at/above 250 (blown out, no detail left)
  black     % of pixels at/below 5 (crushed)
  p5/p50/p95 luminance percentiles

Why: the 2026-12-10 zone shots are visibly blown out and the per-zone
tone of the atmosphere pass cannot be judged from them. This turns "looks
bright" into a number the tuning loop can be driven by (Band 6 section 20:
evidence, not impressions).

Usage:
  python Scripts/zone_shot_stats.py [screenshotDir]
Default dir: <repo>/SAOMMOnew/Saved/Screenshots
Exit code 0 always - this measures, it never gates.
"""
import os
import struct
import sys
import zlib


def read_png_rgb(path):
    """Return (width, height, bytearray of RGB triplets, row stride)."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG: %s" % path)
    pos = 8
    idat = []
    width = height = depth = ctype = None
    while pos + 8 <= len(data):
        (length,) = struct.unpack(">I", data[pos:pos + 4])
        tag = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if tag == b"IHDR":
            width, height, depth, ctype = struct.unpack(">IIBB", chunk[:10])
        elif tag == b"IDAT":
            idat.append(chunk)
        elif tag == b"IEND":
            break
    if depth != 8:
        raise ValueError("unsupported bit depth %s in %s" % (depth, path))
    if ctype not in (2, 6):
        raise ValueError("unsupported color type %s in %s" % (ctype, path))
    channels = 3 if ctype == 2 else 4
    stride = width * channels
    raw = zlib.decompress(b"".join(idat))

    out = bytearray(height * stride)
    prev = bytearray(stride)
    p = 0
    for y in range(height):
        filt = raw[p]
        p += 1
        line = bytearray(raw[p:p + stride])
        p += stride
        if filt == 1:      # Sub
            for i in range(channels, stride):
                line[i] = (line[i] + line[i - channels]) & 0xFF
        elif filt == 2:    # Up
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 0xFF
        elif filt == 3:    # Average
            for i in range(stride):
                left = line[i - channels] if i >= channels else 0
                line[i] = (line[i] + ((left + prev[i]) >> 1)) & 0xFF
        elif filt == 4:    # Paeth
            for i in range(stride):
                a = line[i - channels] if i >= channels else 0
                b = prev[i]
                c = prev[i - channels] if i >= channels else 0
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                if pa <= pb and pa <= pc:
                    pr = a
                elif pb <= pc:
                    pr = b
                else:
                    pr = c
                line[i] = (line[i] + pr) & 0xFF
        elif filt != 0:
            raise ValueError("unknown PNG filter %d in %s" % (filt, path))
        out[y * stride:(y + 1) * stride] = line
        prev = line

    if channels == 4:
        rgb = bytearray(width * height * 3)
        for i in range(width * height):
            rgb[i * 3:i * 3 + 3] = out[i * 4:i * 4 + 3]
        out = rgb
        stride = width * 3
    return width, height, out, stride


def stats(path):
    width, height, px, stride = read_png_rgb(path)
    n = width * height
    lums = bytearray(n)
    clipped = black = 0
    for i in range(n):
        o = i * 3
        # Rec.709 luma, integer approximation (0.2126*77 + 0.7152*150 +
        # 0.0722*29)/256
        l = (77 * px[o] + 150 * px[o + 1] + 29 * px[o + 2]) >> 8
        lums[i] = l
        if l >= 250:
            clipped += 1
        elif l <= 5:
            black += 1
    ordered = sorted(lums)
    return {
        "w": width, "h": height,
        "mean": sum(ordered) / float(n),
        "clipped": 100.0 * clipped / n,
        "black": 100.0 * black / n,
        "p5": ordered[int(0.05 * n)],
        "p50": ordered[int(0.50 * n)],
        "p95": ordered[int(0.95 * n)],
    }


def main(argv):
    if len(argv) > 1:
        out_dir = argv[1]
    else:
        here = os.path.dirname(os.path.abspath(__file__))
        out_dir = os.path.join(here, "..", "Saved", "Screenshots")
    files = sorted(f for f in os.listdir(out_dir) if f.lower().endswith(".png")) \
        if os.path.isdir(out_dir) else []
    if not files:
        print("no PNGs in %s" % os.path.normpath(out_dir))
        return 0
    print("%-26s %6s %6s %7s %7s %7s %5s %5s %5s" % (
        "file", "w", "h", "mean", "clip%", "blk%", "p5", "p50", "p95"))
    for name in files:
        try:
            s = stats(os.path.join(out_dir, name))
        except Exception as exc:
            print("%-26s ERROR %s" % (name, exc))
            continue
        print("%-26s %6d %6d %7.1f %7.2f %7.2f %5d %5d %5d" % (
            name, s["w"], s["h"], s["mean"], s["clipped"], s["black"],
            s["p5"], s["p50"], s["p95"]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
