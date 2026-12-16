"""Draws a recorded session with the real hud and compares the snapshot, byte
for byte, with the saved one.

    image_test.py HUD NAME SCALE OUTDIR   sends tests/images/NAME.jsonl, then
                                          a window.snapshot of the window
                                          "main" at SCALE, and compares the
                                          PNG with tests/images/NAME@SCALE.png.
                                          A different PNG is saved in OUTDIR.
    image_test.py --update HUD            draws every session at every scale
                                          and saves the PNGs in tests/images
"""
import base64
import glob
import json
import os
import subprocess
import sys

IMAGES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "images")
SCALES = ["1", "1.25", "1.5", "2"]  # the same as in CMakeLists.txt
TIMEOUT = 60


def fail(message):
    sys.exit("image_test: " + message)


def draw(hud, name, scale):
    """Runs hud over the session and a snapshot request, checks that the host
    saw no error, and returns the PNG."""
    with open(os.path.join(IMAGES, name + ".jsonl"), "rb") as session:
        lines = session.read()
    request = {"jsonrpc": "2.0", "id": "snapshot", "method": "window.snapshot",
               "params": {"window": "main", "scale": float(scale)}}
    lines += json.dumps(request).encode() + b"\n"
    result = subprocess.run([hud, "--headless"], input=lines, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            timeout=TIMEOUT)
    if result.returncode != 0:
        fail("%s@%s: exit code %d: %s" % (name, scale, result.returncode,
                                           result.stderr.decode(errors="replace").strip()))
    for line in result.stdout.splitlines():
        reply = json.loads(line)
        if "error" in reply:
            fail("%s@%s: the session got an error: %s" % (name, scale, line.decode(errors="replace")))
        if reply.get("id") == "snapshot":
            return base64.b64decode(reply["result"]["png"], validate=True)
    fail("%s@%s: no reply to the snapshot" % (name, scale))


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--update":
        hud = sys.argv[2]
        for session in sorted(glob.glob(os.path.join(IMAGES, "*.jsonl"))):
            name = os.path.splitext(os.path.basename(session))[0]
            for scale in SCALES:
                path = os.path.join(IMAGES, "%s@%s.png" % (name, scale))
                png = draw(hud, name, scale)
                with open(path, "wb") as f:
                    f.write(png)
                print("saved " + path)
        return

    if len(sys.argv) != 5:
        sys.exit(__doc__)
    hud, name, scale, outdir = sys.argv[1:]
    saved = os.path.join(IMAGES, "%s@%s.png" % (name, scale))
    png = draw(hud, name, scale)
    if not os.path.exists(saved):
        fail("%s does not exist; run image_test.py --update HUD to save it" % saved)
    with open(saved, "rb") as f:
        if f.read() == png:
            return
    os.makedirs(outdir, exist_ok=True)
    new = os.path.join(outdir, "%s@%s.png" % (name, scale))
    with open(new, "wb") as f:
        f.write(png)
    fail("%s@%s differs from the saved PNG. The new one is %s" % (name, scale, new))


main()
