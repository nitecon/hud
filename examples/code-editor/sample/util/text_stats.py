"""Counts words and lines in a piece of text."""
import re
from collections import Counter

WORD = re.compile(r"[A-Za-z']+")


def words(text):
    return [w.lower() for w in WORD.findall(text)]


def summary(text, top=3):
    """Returns the line count, word count and most common words."""
    found = words(text)
    common = Counter(found).most_common(top)
    return {
        "lines": text.count("\n") + 1,
        "words": len(found),
        "common": common,
        "average": round(sum(map(len, found)) / max(len(found), 1), 2),
    }


SAMPLE = """The quick brown fox
jumps over the lazy dog.
The dog sleeps; the fox runs."""

if __name__ == "__main__":
    stats = summary(SAMPLE)
    print("lines:", stats["lines"])
    print("words:", stats["words"])
    for word, count in stats["common"]:
        print("  %-8s %d" % (word, count))
    print("average length: %.2f" % stats["average"])
