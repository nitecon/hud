"""A code editor layout drawn by hud, driven from Python.

    python3 host.py [--hud PATH]           opens the window
    python3 host.py [--hud PATH] --check   sends everything to a headless hud,
                                           exits 1 if hud rejected any of it

hud is a child process. Every message is one line of JSON-RPC 2.0: requests
go to its stdin, and replies and events come back on its stdout.
"""
import argparse
import io
import json
import keyword
import os
import re
import shutil
import subprocess
import sys
import textwrap
import tokenize

HERE = os.path.dirname(os.path.abspath(__file__))
SAMPLE = os.path.join(HERE, "sample")
FIRST_FILE = "tasks.py"

EXTENSIONS = [
    ("hud.palette", "Calm Colours", "Quiet colours for long days"),
    ("hud.list-tree", "Outline View", "Lists a file's functions"),
    ("hud.language", "Spell Check", "Marks words it doesn't know"),
    ("hud.git-branch", "Branch Badge", "Shows the current branch"),
]

# Canned exchanges for the agent panel: the first is shown at start, and each
# press of Send adds the next one.
CHAT = [
    ("What does tasks.py do?",
     "It keeps a to-do list in memory. TaskList.add checks the priority, open_tasks sorts what is "
     "left with the highest priority first, and the bottom of the file runs a short example."),
    ("Could open_tasks keep the order stable?",
     "It already does: Python's sorted is stable, so tasks with the same priority stay in the "
     "order they were added."),
    ("What would you test first?",
     "That add rejects an unknown priority, and that finish returns False for a title that is "
     "not in the list."),
]
WRAP = 36  # hud has no wrapping text yet, so messages are broken into lines here

hud = None     # the hud process
next_id = 0    # every request gets an id, so that hud answers it and reports any error
open_tabs = []  # paths of the open files, in the order of their tabs
selected = None
chat_sent = 1  # CHAT[0] is shown at start


def send(method, **params):
    global next_id
    next_id += 1
    message = {"jsonrpc": "2.0", "id": next_id, "method": method, "params": params}
    hud.stdin.write(json.dumps(message).encode() + b"\n")
    hud.stdin.flush()


def patch(*ops):
    """One view.patch is applied all at once, or not at all."""
    send("view.patch", window="main", ops=list(ops))


def set_props(node, **props):
    return {"op": "set", "node": node, "props": props}


# ---- Syntax colour: each line becomes a list of (text, style) runs ----------

def python_spans(text):
    """(row, column, end row, end column, style) for each coloured token; rows count from 1."""
    previous = ""
    for tok in tokenize.generate_tokens(io.StringIO(text).readline):
        kind = tokenize.tok_name[tok.type]
        style = None
        if kind == "STRING" or kind.startswith("FSTRING"):
            style = "string"
        elif kind == "COMMENT":
            style = "comment"
        elif kind == "NUMBER":
            style = "number"
        elif kind == "NAME" and keyword.iskeyword(tok.string):
            style = "keyword"
        elif kind == "NAME" and previous in ("def", "class"):
            style = "name"
        if style:
            yield tok.start[0], tok.start[1], tok.end[0], tok.end[1], style
        previous = tok.string


# Later rules win where they overlap, so a number inside a string stays a string.
RULES = {
    ".json": [(r"-?\d+(\.\d+)?", "number"), (r"\b(true|false|null)\b", "keyword"),
              (r'"[^"]*"', "string"), (r'"[^"]*"(?=\s*:)', "name")],
    ".md": [(r"^\s*([-*>]|\d+\.)\s", "number"), (r"\*\*[^*]+\*\*|\*[^*]+\*", "name"),
            (r"`[^`]+`", "string"), (r"^#.*", "keyword")],
}


def colour(path, text):
    lines = text.split("\n")
    marks = [[None] * len(line) for line in lines]  # a style for every character
    if path.endswith(".py"):
        for row, start, end_row, end, style in python_spans(text):
            for r in range(row - 1, end_row):  # a token may span lines
                first = start if r == row - 1 else 0
                last = end if r == end_row - 1 else len(lines[r])
                marks[r][first:last] = [style] * (last - first)
    else:
        for pattern, style in RULES.get(os.path.splitext(path)[1], []):
            for r, line in enumerate(lines):
                for m in re.finditer(pattern, line):
                    marks[r][m.start():m.end()] = [style] * (m.end() - m.start())
    runs = []
    for line, styles in zip(lines, marks):
        row = []
        for i, ch in enumerate(line):
            if row and row[-1][1] == styles[i]:
                row[-1][0] += ch
            else:
                row.append([ch, styles[i]])
        runs.append(row)
    return runs


# ---- Building nodes ---------------------------------------------------------

def read(path):
    with open(os.path.join(SAMPLE, path), encoding="utf-8") as f:
        return f.read().rstrip("\n")


def code_view(path):
    """One row per line: a line number, then one text node per coloured run.
    Text nodes are one line and one colour, and gap 0 joins the runs."""
    lines = colour(path, read(path))
    width = len(str(len(lines)))
    rows = []
    for number, runs in enumerate(lines, 1):
        texts = [{"type": "text", "text": str(number).rjust(width) + "   ", "style": "code.line-number"}]
        texts += [{"type": "text", "text": t, "style": "code." + s if s else "code"} for t, s in runs]
        rows.append({"type": "row", "gap": 0, "children": texts})
    return {"type": "scroll", "grow": 1, "children": [
        {"type": "column", "padding": 10, "gap": 2, "children": rows}]}


def icon_for(name):
    return "hud.file-text" if name.endswith(".md") else "hud.file-code"


def tree_items(folder, prefix=""):
    """Tree items for a real folder. An item's ID is its path under sample/."""
    items = []
    names = sorted(os.listdir(folder), key=lambda n: (not os.path.isdir(os.path.join(folder, n)), n))
    for name in names:
        path = prefix + name
        full = os.path.join(folder, name)
        is_dir = os.path.isdir(full)
        item = {"type": "tree_item", "id": path, "children": [
            {"type": "image", "image": "hud.folder" if is_dir else icon_for(name), "width": 16,
             "color": "$hud.muted"},
            {"type": "text", "text": name, "size": 13}]}
        if is_dir:
            item["open"] = True
            item["children"] += tree_items(full, path + "/")
        items.append(item)
    return items


def files_view():
    return {"type": "column", "id": "side-body", "gap": 0, "grow": 1, "children": [
        {"type": "text", "text": "FILES", "style": "title", "margin": 10},
        {"type": "scroll", "grow": 1, "children": [
            {"type": "tree", "id": "files", "on": ["activated"], "children": tree_items(SAMPLE)}]}]}


def extensions_view():
    rows = [{"type": "row", "children": [
        {"type": "image", "image": icon, "width": 24, "color": "$hud.accent"},
        {"type": "column", "gap": 2, "children": [
            {"type": "text", "text": name, "size": 13},
            {"type": "text", "text": about, "style": "small"}]}]}
        for icon, name, about in EXTENSIONS]
    return {"type": "column", "id": "side-body", "padding": 10, "gap": 14, "grow": 1, "children": [
        {"type": "text", "text": "EXTENSIONS", "style": "title"}] + rows}


def bubble(text, user):
    """A message: lines of text in a panel, pushed right or left by a growing box."""
    lines = [{"type": "text", "text": line, "size": 13} for line in textwrap.wrap(text, WRAP)]
    body = {"type": "panel", "style": "bubble.user" if user else "bubble.agent", "children": [
        {"type": "column", "gap": 2, "children": lines}]}
    space = {"type": "box", "grow": 1}
    return {"type": "row", "gap": 0, "children": [space, body] if user else [body, space]}


# ---- Reacting to the user ---------------------------------------------------

def tab_id(path):
    return "tab:" + path  # IDs are unique in a window, and the tree item has the path


def status():
    if selected is None:
        text = "No file open"
    else:
        text = "%s    %d lines" % (selected, len(read(selected).split("\n")))
    return set_props("status-file", text=text)


def open_file(path):
    global selected
    ops = []
    if path not in open_tabs:
        open_tabs.append(path)
        ops.append({"op": "insert", "parent": "editors", "node": {
            "type": "tab", "id": tab_id(path), "title": os.path.basename(path),
            "icon": icon_for(path), "closable": True, "children": [code_view(path)]}})
    selected = path
    # Selecting from the host sends no `selected` event back.
    ops.append(set_props("editors", selected=tab_id(path)))
    patch(*ops, status())


def close_file(path):
    """hud only asks; the tab goes when the host removes it. hud would pick the
    next tab itself, without telling us, so we pick it here and say so."""
    global selected
    i = open_tabs.index(path)
    open_tabs.remove(path)
    ops = [{"op": "remove", "node": tab_id(path)}]
    if selected == path:
        selected = open_tabs[min(i, len(open_tabs) - 1)] if open_tabs else None
        if selected:
            ops.append(set_props("editors", selected=tab_id(selected)))
    patch(*ops, status())


def show_side(which):
    """hud has no way to hide a node, so the side panel's content is swapped."""
    patch({"op": "remove", "node": "side-body"},
          {"op": "insert", "parent": "side", "node": files_view() if which == "files" else extensions_view()},
          set_props("act-files", style="activity.on" if which == "files" else "activity.button"),
          set_props("act-ext", style="activity.on" if which != "files" else "activity.button"))


def add_exchange():
    global chat_sent
    question, answer = CHAT[chat_sent % len(CHAT)]
    chat_sent += 1
    patch({"op": "insert", "parent": "messages", "node": bubble(question, True)},
          {"op": "insert", "parent": "messages", "node": bubble(answer, False)},
          # A position past the end means the end, so the newest message shows.
          set_props("chat", scroll={"y": 1000000}))


def show_theme(name):
    patch(set_props("status-theme", text="%s theme" % name))


def handle(event):
    global selected
    kind, node = event.get("type"), event.get("node")
    if kind == "activated" and node == "files" and os.path.isfile(os.path.join(SAMPLE, event["item"])):
        open_file(event["item"])
    elif kind == "selected" and node == "editors":
        selected = event["selected"][len("tab:"):]
        patch(status())
    elif kind == "close" and node == "editors":
        close_file(event["tab"][len("tab:"):])
    elif kind == "click" and node in ("act-files", "act-ext"):
        show_side("files" if node == "act-files" else "extensions")
    elif kind == "click" and node == "send":
        add_exchange()
    elif kind == "theme_changed":
        show_theme(event["theme"])
    elif kind == "close_requested":
        hud.stdin.close()  # hud ends when its input ends


def start():
    """Starts hud with the style sheet, opens the window and sends the view."""
    with open(os.path.join(HERE, "style.json"), encoding="utf-8") as f:
        sheet = json.load(f)
    with open(os.path.join(HERE, "view.json"), encoding="utf-8") as f:
        view = json.load(f)
    # "system" follows the OS's light or dark setting while running.
    send("hud.initialize", protocol=1, app={"id": "example.code-editor", "name": "Code editor"},
         style={"theme": "system", "sheets": [{"name": "editor", "sheet": sheet}], "use": "editor"})
    reply = json.loads(hud.stdout.readline())  # the first line is always this reply
    if "error" in reply:
        sys.exit("hud refused to start: %s" % reply["error"]["message"])
    # Without a title bar the view's header takes its place (window_buttons, drag_window).
    send("window.open", window="main", title="Code editor", width=1180, height=700, title_bar=False)
    send("view.set", window="main", root=view)
    show_theme(reply["result"]["theme"])
    patch({"op": "insert", "parent": "side", "node": files_view()},
          *[{"op": "insert", "parent": "messages", "node": bubble(text, user)}
            for text, user in ((CHAT[0][0], True), (CHAT[0][1], False))])
    open_file(FIRST_FILE)


def main():
    global hud
    parser = argparse.ArgumentParser(description="A code editor layout drawn by hud.")
    parser.add_argument("--hud", help="path to the hud executable (default: hud on PATH)")
    parser.add_argument("--check", action="store_true", help="run headless, send everything, report errors")
    args = parser.parse_args()
    path = os.path.abspath(args.hud) if args.hud else shutil.which("hud")
    if not path:
        sys.exit("hud not found: put it on PATH or pass --hud PATH")
    hud = subprocess.Popen([path] + (["--headless"] if args.check else []),
                           stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    start()
    if args.check:
        # Act as the user would: open a second file, close the first, send a message,
        # and switch the side panel to extensions and back.
        handle({"type": "activated", "node": "files", "item": "util/text_stats.py"})
        handle({"type": "close", "node": "editors", "tab": tab_id(FIRST_FILE)})
        handle({"type": "click", "node": "send"})
        handle({"type": "click", "node": "act-ext"})
        handle({"type": "click", "node": "act-files"})
        hud.stdin.close()
    for line in hud.stdout:
        message = json.loads(line)
        if "error" in message:
            text = "hud rejected request %s: %s" % (message.get("id"), message["error"]["message"])
            if args.check:
                hud.kill()
                sys.exit(text)
            print(text, file=sys.stderr)
        elif message.get("method") == "event" and not args.check:
            handle(message["params"])
    code = hud.wait()
    if code != 0:
        sys.exit("hud ended with code %d" % code)
    if args.check:
        print("check passed: %d requests, no errors" % next_id)


if __name__ == "__main__":
    main()
