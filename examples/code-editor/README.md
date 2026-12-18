# Code editor

A code editor layout built with hud and driven by a short Python program. It is
reference material: a whole window you can read in one sitting, showing how a
host builds a view, reacts to events and patches the view in answer.

What it shows:

- a header in place of the title bar, with the window's own buttons
- an activity strip that switches the side panel between a file tree and a
  list of extensions
- a resizable side panel with a tree of the files in `sample/`
- tabs of read-only, syntax-coloured code: activate a file in the tree to open
  it, or to go to its tab if it is open; close a tab with its X or a middle click
- a resizable agent panel with a conversation; Send adds a canned exchange and
  scrolls to it
- a status bar with the selected file, its line count and the theme

## Running it

You need Python 3 (standard library only) and a hud executable.

```sh
python3 host.py                      # hud on PATH
python3 host.py --hud path/to/hud    # or give its path
python3 host.py --hud path/to/hud --check
```

`--check` runs hud headless, sends everything the example can send (the view,
opening a second file, closing the first, a message, both side panels) and
exits with 1 and hud's message if hud rejected any of it. The build's
`examples` test runs this.

## How it is put together

| File | What it is |
|---|---|
| `host.py` | Starts hud, sends the sheet and view, and answers events |
| `view.json` | The static part of the view: every section, with empty places the host fills |
| `style.json` | The style sheet: imports `hud`, uses its tokens, and adds syntax colours |
| `sample/` | The files the editor opens |

**The protocol.** hud is a child process. Each message is one line of JSON-RPC
2.0 on its stdin, and replies and events come back one per line on its stdout.
`host.py` gives every request an `id`, so hud answers each one and reports any
error, then reads its stdout in a plain loop. Closing hud's stdin ends it.

**Start.** `hud.initialize` carries the style sheet, so it is in place before
the window opens; its reply gives the theme in use. Then `window.open` with
`title_bar: false`, `view.set` with `view.json`, and one `view.patch` that puts
in the file tree and the first messages.

**Parts of the window, and the hud features they use:**

| Part | Features |
|---|---|
| Whole window | `dock` with `top`, `bottom`, `left`, `right` and centre sections, in that order |
| Header | `panel` with `drag_window`, `heading`, `window_buttons` |
| Activity strip | `button`s holding `hud.folder` and `hud.puzzle` icons, the `click` event; the host swaps their `style` to mark the one in use |
| Side panel | a `resizable` section with `min` and `max`; its content is replaced with `remove` and `insert` patches |
| File tree | `tree` and `tree_item`, built by the host from the real folder; the `activated` event opens a file |
| Editor | `tabs` with `closable` `tab`s; `insert` adds a tab, setting `selected` shows it, the `close` event asks the host to `remove` it, and `selected` tells the host when the user picks another |
| Code | a `scroll` holding a `column` of `row`s, one per line, each a line number and one `text` per coloured run in `hud.mono`, with `gap: 0` so the runs join |
| Agent panel | a second `resizable` section; message bubbles are `panel`s pushed right or left by a `box` with `grow`; Send `insert`s two bubbles and sets the scroll's `scroll` to `{"y": 1000000}`, which means the end |
| Status bar | `text` nodes the host `set`s after each change; the theme comes from the initialize reply and the `theme_changed` event |

**Styles.** `style.json` imports hud's sheet as `hud` and uses its tokens
(`$hud.surface`, `$hud.accent`, `$hud.muted` and so on), so the whole window
follows light and dark. Its own tokens are the syntax colours, with a dark
value for each under `themes.dark`. Each kind of token has a style, such as
`code.keyword`, which extends `code` (`hud.mono`, 13) and sets only a colour.
The Send button uses hud's own `hud.button.primary`.

**Syntax colour.** `colour()` in `host.py` gives each character a style, then
joins neighbours with the same style into runs. Python uses the standard
`tokenize` and `keyword` modules (keywords, strings, comments, numbers, and the
name after `def` or `class`). JSON and Markdown use a few regular expressions,
where a later one wins over an earlier one. Leading spaces keep their width, so
indentation needs nothing special.

## Gaps

What this example wanted and hud does not have yet, and what it does instead:

- **No wrapping text.** Messages are broken into lines in the host with
  `textwrap` at 36 characters, so the lines of a bubble are uneven and do not
  follow the panel when it is resized.
- **No text input.** The message box is a static panel styled to look like an
  input, and Send adds a canned exchange.
- **Text that does not fit is cut off** at the panel's edge, with no wrap or
  ellipsis. The extension descriptions were shortened to fit the side panel's
  starting width.
- **No way to hide a node and keep it.** Switching the side panel removes its
  content and inserts the other, so the file tree's selection is lost each
  time and its folders open again.
- **One colour per text node.** Coloured code needs one `text` node per run and
  a `row` per line: about 240 nodes for a 47-line file.
- **No `spacer`.** `docs/Architecture.md` lists it, but hud does not know the
  type yet. An empty `box` with `grow: 1` does the same job.
- **No event when hud moves a tab selection itself.** When the selected tab is
  closed, hud picks a neighbour without telling the host, so the host sets
  `selected` itself in the same patch to know which file the status bar shows.
