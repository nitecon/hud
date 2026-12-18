"""Runs each example's host with --check against the real hud, and checks that
the examples name no other product.

    example_test.py HUD
"""
import os
import re
import subprocess
import sys

EXAMPLES = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "examples")
TIMEOUT = 60
FORBIDDEN = re.compile(r"\b(microsoft|visual studio|vs ?code|jetbrains|intellij|rider)\b", re.IGNORECASE)


def main():
    failed = False
    for folder, _, files in os.walk(EXAMPLES):
        for name in files:
            path = os.path.join(folder, name)
            with open(path, encoding="utf-8") as f:
                for number, line in enumerate(f, 1):
                    found = FORBIDDEN.search(line)
                    if found:
                        print("%s:%d: names %r" % (os.path.relpath(path, EXAMPLES), number, found.group()))
                        failed = True
    host = os.path.join(EXAMPLES, "code-editor", "host.py")
    result = subprocess.run([sys.executable, "-I", host, "--hud", sys.argv[1], "--check"],
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=TIMEOUT)
    print(result.stdout.decode(errors="replace").strip())
    if result.returncode != 0:
        failed = True
    sys.exit(1 if failed else 0)


main()
