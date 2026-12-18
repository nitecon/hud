"""Checks that text in hud's own style sheet, assets/hud.json, has a contrast
of at least 4.5:1 with what it is drawn on, in both themes (WCAG 2)."""
import json
import os
import sys

SHEET = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "hud.json")

# Text tokens, and the tokens they are drawn on.
PAIRS = [
    ("text", "background"), ("text", "surface"),
    ("text", "surface-hover"), ("text", "surface-pressed"),
    ("muted", "background"), ("muted", "surface"), ("muted", "surface-hover"),
    ("accent", "background"), ("danger", "background"),
    ("accent-text", "accent"), ("accent-text", "accent-hover"), ("accent-text", "accent-pressed"),
]


def luminance(color):
    channels = [int(color[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    linear = [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in channels]
    return 0.2126 * linear[0] + 0.7152 * linear[1] + 0.0722 * linear[2]


def main():
    with open(SHEET, encoding="utf-8") as f:
        sheet = json.load(f)
    failed = False
    for theme in ("light", "dark"):
        tokens = dict(sheet["tokens"])
        tokens.update(sheet.get("themes", {}).get(theme, {}))
        for text, background in PAIRS:
            for name in (text, background):
                if len(tokens[name]) != 7:
                    print("%s: %s must be opaque" % (theme, name))
                    failed = True
            a, b = luminance(tokens[text]), luminance(tokens[background])
            ratio = (max(a, b) + 0.05) / (min(a, b) + 0.05)
            print("%s: %s on %s is %.2f:1" % (theme, text, background, ratio))
            if ratio < 4.5:
                failed = True
    sys.exit(1 if failed else 0)


main()
