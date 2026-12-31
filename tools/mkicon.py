"""Makes the macOS icon (.icns) and the Linux one (.png) from launcher/app.ico, with nothing but Python: the .ico holds PNG
pictures, and an .icns is a list of PNG pictures too.
usage: python mkicon.py <app.ico> <out.icns | out.png>      (.png: the largest picture)"""
import struct
import sys

# the pictures of an .icns by width: 128 and 256 points, and the double-density ones of 16, 32 and 128 points
TYPES = {32: [b"ic11"], 64: [b"ic12"], 128: [b"ic07"], 256: [b"ic08", b"ic13"]}


def pictures(ico):
    data = open(ico, "rb").read()
    zero, kind, count = struct.unpack("<HHH", data[:6])
    if zero != 0 or kind != 1 or not count:
        raise SystemExit("mkicon: not an .ico: " + ico)
    res = {}
    for i in range(count):
        size, at = struct.unpack("<II", data[6 + 16 * i + 8:6 + 16 * i + 16])
        png = data[at:at + size]
        if len(png) != size or png[:8] != b"\x89PNG\r\n\x1a\n":
            raise SystemExit("mkicon: a picture of %s is not a PNG" % ico)
        width, height = struct.unpack(">II", png[16:24])
        if width == height:
            res[width] = png
    return res


def main(ico, out):
    pngs = pictures(ico)
    if out.endswith(".png"):
        data = pngs[max(pngs)]
    else:
        parts = b"".join(t + struct.pack(">I", 8 + len(pngs[w])) + pngs[w] for w in sorted(TYPES) if w in pngs for t in TYPES[w])
        if 256 not in pngs:
            raise SystemExit("mkicon: no 256x256 picture in " + ico)
        data = b"icns" + struct.pack(">I", 8 + len(parts)) + parts
    with open(out, "wb") as f:
        f.write(data)
    print("mkicon: %s, %d bytes" % (out, len(data)))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    main(sys.argv[1], sys.argv[2])
