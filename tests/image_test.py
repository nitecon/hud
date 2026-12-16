"""Draws a recorded session with the real hud and compares the image, byte for
byte, with the saved one.

    image_test.py HUD NAME SCALE OUTDIR   draws tests/images/NAME.jsonl to
                                          OUTDIR/NAME@SCALE.bmp and compares it
                                          with tests/images/NAME@SCALE.bmp
    image_test.py --update HUD            draws every session at every scale
                                          and saves the images in tests/images
"""
import glob
import os
import struct
import subprocess
import sys

IMAGES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "images")
SCALES = ["1", "1.25", "1.5", "2"]  # the same as in CMakeLists.txt
TIMEOUT = 60


def fail(message):
    sys.exit("image_test: " + message)


def draw(hud, name, scale, path):
    """Runs hud over the session and checks that the host saw no error."""
    with open(os.path.join(IMAGES, name + ".jsonl"), "rb") as session:
        result = subprocess.run([hud, "--image", path, "--scale", scale], stdin=session,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=TIMEOUT)
    if result.returncode != 0:
        fail("%s@%s: exit code %d: %s" % (name, scale, result.returncode,
                                           result.stderr.decode(errors="replace").strip()))
    for line in result.stdout.splitlines():
        if b'"error"' in line:
            fail("%s@%s: the session got an error: %s" % (name, scale, line.decode(errors="replace")))


def read_bmp(path):
    """Returns the width, the height and a function giving the pixel at (x, y)
    from the top as 0xRRGGBB."""
    with open(path, "rb") as f:
        data = f.read()
    start, = struct.unpack_from("<I", data, 10)
    width, height = struct.unpack_from("<ii", data, 18)
    row = (width * 3 + 3) & ~3

    def at(x, y):
        stored = abs(height) - 1 - y if height > 0 else y
        o = start + stored * row + 3 * x
        return data[o + 2] << 16 | data[o + 1] << 8 | data[o]
    return width, abs(height), at


def compare(new, saved):
    """Returns None if the files are the same, otherwise what differs."""
    with open(new, "rb") as a, open(saved, "rb") as b:
        if a.read() == b.read():
            return None
    width, height, got = read_bmp(new)
    saved_width, saved_height, want = read_bmp(saved)
    if (width, height) != (saved_width, saved_height):
        return "the size is %dx%d, not %dx%d" % (width, height, saved_width, saved_height)
    diff = [(x, y) for y in range(height) for x in range(width) if got(x, y) != want(x, y)]
    if not diff:
        return "the pixels are the same but the files differ"
    x, y = diff[0]
    return "%d pixels differ; the first at (%d, %d) is #%06X, not #%06X" % (len(diff), x, y, got(x, y), want(x, y))


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--update":
        hud = sys.argv[2]
        for session in sorted(glob.glob(os.path.join(IMAGES, "*.jsonl"))):
            name = os.path.splitext(os.path.basename(session))[0]
            for scale in SCALES:
                path = os.path.join(IMAGES, "%s@%s.bmp" % (name, scale))
                draw(hud, name, scale, path)
                print("saved " + path)
        return

    if len(sys.argv) != 5:
        sys.exit(__doc__)
    hud, name, scale, outdir = sys.argv[1:]
    os.makedirs(outdir, exist_ok=True)
    new = os.path.join(outdir, "%s@%s.bmp" % (name, scale))
    saved = os.path.join(IMAGES, "%s@%s.bmp" % (name, scale))
    draw(hud, name, scale, new)
    if not os.path.exists(saved):
        fail("%s does not exist; run image_test.py --update HUD to save it" % saved)
    difference = compare(new, saved)
    if difference:
        fail("%s@%s: %s. The new image is %s" % (name, scale, difference, new))


main()
