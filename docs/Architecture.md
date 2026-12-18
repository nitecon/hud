# hud Architecture

**Status:** Key decisions agreed. Milestone 1 is in progress ([§19](#19-milestones)).

hud is a standalone program, written in C with assembly where it pays off, that draws desktop user interfaces for other programs. An application written in Rust, Go or any other language starts hud as a child process and talks to it over stdin and stdout using JSON-RPC 2.0. The application owns the business logic and data. hud owns everything the user sees and touches: windows, layout, text, input, animation and drawing.

## 1. Key decisions

These choices shape everything else and are expensive to reverse.

| # | Decision | Choice | Main trade-off |
|---|---|---|---|
| D1 | Who draws the controls? | hud draws every control itself. The OS supplies windows, input, text entry, dialogs and accessibility. ([§3](#3-what-native-means-here)) | Looks the same everywhere, but will not look exactly like a stock Windows or macOS button. |
| D2 | What does "single binary" mean? | One codebase, one self-contained file per OS, nothing to install. ([§4](#4-what-single-binary-means-here)) | Applications ship the matching file for each OS rather than one file for all. |
| D3 | Which graphics APIs? | Vulkan everywhere, plus our own software renderer. On macOS, Vulkan runs on top of Metal through the KosmicKrisp driver. ([§9.2](#92-graphics-backends)) | Machines without a Vulkan driver use the software renderer, so it must be good enough for daily use. |
| D4 | Do we use third-party code? | Yes, where a well-supported library already solves the problem. It is compiled into the binary, and C is preferred. ([§15](#15-third-party-code)) | One exception, HarfBuzz, is C++ inside. |
| D5 | How are messages framed? | One JSON-RPC message per line. ([§6.1](#61-transport)) | Images, SVGs and fonts go to hud by file path, so a host that embeds them must write them to disk first. Window snapshots come back inside the reply. |
| D6 | Which OS versions? | Windows 10 1809+ and Linux with glibc 2.28+, on x86-64 and arm64. macOS 26+ on Apple silicon. | Intel Macs, older macOS versions and musl-based Linux distributions such as Alpine are not covered. |

## 2. Goals and non-goals

### Goals

1. **Any language can use it.** If it can start a process and read and write JSON lines, it can have a UI. No bindings or FFI.
2. **Consistent and good-looking.** The same view and styles give the same result on every OS.
3. **Fast, and idle when idle.** Interaction never waits for the application. A window where nothing changes uses no CPU.
4. **Scaling and fonts are core features.** Fractional scaling, mixed-DPI monitors, imported fonts and complex scripts are designed in from the start.
5. **Reusable styles.** Styles can inherit from each other and be imported.
6. **Standalone.** No runtime, framework or package to install.

### Non-goals

- **No web technology.** No HTML, CSS, DOM, JavaScript or embedded browser.
- **No scripting or business logic inside hud.** Logic lives in the application.
- **No network access.** hud never opens a socket to a remote host.
- **Not a game engine.** No 3D scene and no video playback.
- **Not in v1:** mobile, plugins, a visual editor, or remote display.

## 3. What "native" means here

There are two ways to build a cross-platform UI:

- **Wrap each OS's own controls.** This gives a perfect platform look, but every control behaves differently on each OS, styling is limited, and Linux has no single set of controls to wrap.
- **Draw the controls ourselves.** This gives one look, one behaviour and full styling. It is what Unreal's Slate does.

Consistency is a primary goal, so hud draws its own controls. Users still notice when an application ignores their OS, so hud uses the native service for everything that is not a drawn control:

| Native service | Why it must be native |
|---|---|
| Windows, resizing, snapping, full screen | Must follow the user's window manager. |
| Keyboard layouts and input methods (IME) | Required for Chinese, Japanese, Korean and accented input. |
| File open/save dialogs | Users expect their own folders and permissions, and sandboxes require it. |
| Clipboard, cursors, light/dark mode, text size, reduced motion | These are user settings that we should respect. |
| macOS menu bar | macOS applications feel broken without it. |
| Accessibility | Screen readers only see what the OS accessibility API exposes. |

## 4. What "single binary" means here

Doom is a good model for portability: a large portable core sits on a very small platform layer, so a port only replaces that layer. hud is structured the same way.

What we cannot do is ship one *file* that runs on every OS. Windows, macOS and Linux use different executable formats, and tricks that combine them conflict with code signing and with loading GPU drivers. So there is one codebase and one output file per platform:

| Platform | Output | Notes |
|---|---|---|
| Windows | `hud.exe` for x86-64 and arm64 | C runtime linked statically. Built as a GUI program so no console window appears. |
| macOS | `hud` for arm64 | Links only to system frameworks. Includes the Vulkan driver ([§9.3](#93-vulkan-on-macos)). |
| Linux | `hud` for x86-64 and arm64 | Links only to glibc. Everything else is loaded at run time if present. |

On Linux, GPU drivers are glibc shared libraries, so a fully static build could not use the GPU. Instead, hud looks for Wayland, X11, Vulkan and D-Bus libraries at startup and uses what it finds. The same file therefore runs on Wayland and X11, with or without a GPU.

The default font, default styles and shaders are embedded in the binary.

## 5. System overview

```
 Application (Rust, Go, ...)          "the host"
   business logic, data, state
        |  stdin                 ^  stdout
        |  views, styles,        |  clicks, text changes,
        v  patches, animations   |  window events, replies
+----------------------------------------------------------------+
| hud                                                            |
|                                                                |
|  Coordination   app, session                                   |
|  ------------------------------------------------------------  |
|  Layout         dock, panel, row, column, ...          PUBLIC  |
|  ------------------------------------------------------------  |
|  Widgets        button, menu, text input, ...          PUBLIC  |
|  ------------------------------------------------------------  |
|  Primitives     box, text, image, divider, ...         PUBLIC  |
|  ------------------------------------------------------------  |
|  Systems        input, animation, paint, access                |
|  ------------------------------------------------------------  |
|  Foundation     state, store, style, text, image, protocol     |
|  ------------------------------------------------------------  |
|  Base           memory, handles, shared data types             |
|  ============================================================  |
|  HAL          platform: win32 | macos | linux (wayland, x11)   |
|               graphics: vulkan | software                      |
+----------------------------------------------------------------+
```

Three rules keep this simple:

1. **Each side owns its own state.** The host owns the application's data and the view it describes. hud owns interaction state, such as typed text and scroll position, and reports it on request ([§5.4](#54-state)). If hud crashes, the host can restart it and send the current view again.
2. **The host sends changes, never frames.** It describes what the UI is and what changed. hud works out when and how to draw.
3. **Only the HAL knows the OS.** No file above the HAL line includes an OS or graphics header.

The modules inside hud follow strict boundaries, set out in [§5.5](#55-module-boundaries).

### 5.1 What we borrow

| Source | What we take | What we leave |
|---|---|---|
| **Unreal (Slate/UMG)** | A retained widget tree. Slots and anchors for layout. Batched quads from a texture atlas. Redrawing only what is invalid. Visual transforms that do not trigger layout. Events that travel through the tree until handled. | Per-frame polling of bound values. Measuring widgets without knowing the available width, which makes wrapped text awkward. |
| **Windows** | One thread owns the UI and drains a message queue. Objects are referred to by handles, not pointers. Every message has sensible default handling. Per-monitor DPI. | Every control being an OS window. Device-pixel coordinates. |
| **macOS** | Layout in logical points, separate from pixels. A responder chain for keyboard input. Implicit animation: set a value and it animates there. | Constraint-solver layout. Dependence on one language runtime. |

### 5.2 Process lifetime

- One hud process serves one application, which may open many windows.
- When stdin closes, hud closes its windows and exits. A crashed host never leaves orphan windows behind.
- Closing a window sends `close_requested` and the host decides what to do, so it can ask about unsaved work.

### 5.3 Threads

| Thread | Job |
|---|---|
| **Main** | OS event loop, node tree, layout, painting, graphics calls. macOS requires UI work on this thread. |
| **Reader** | Reads stdin, parses JSON, queues messages, wakes the main thread. |
| **Writer** | Writes queued replies and events to stdout, so a slow host never freezes the UI. |
| **Worker** | Decodes images and draws SVGs to pixels. |

Threads exchange messages through queues and share no mutable state. The main thread never waits on the pipe. It waits for the display's frame signal rather than blocking while presenting a frame. Painting produces a self-contained draw list, so drawing can move to its own thread later if measurement shows a need.

### 5.4 State

**Retrieving state.** The host can ask for hud's interaction state at any time with `state.get`, so it never depends on having caught every event. This covers text, checked and slider values, scroll position, window size and scale, and the window's context: where the keyboard focus and the pointer are ([§8.3](#83-input)). Press is left out because it is momentary.

Each window has a **revision**, a number that goes up whenever its state changes. hud records on each value the revision at which it last changed, so `state.get` with `since` returns only what is newer. A host that falls behind catches up with one small message.

**State machines.** Anything with distinct states has an explicit table of states and allowed transitions:

| Machine | States |
|---|---|
| Connection | waiting for `hud.initialize`, ready, closing |
| Window | opening, open, close requested, closed |
| Widget | normal, hovered, pressed, disabled |

Focus is separate from the widget machine, since a focused widget can also be hovered or pressed. A message that is not valid in the current state gets an error that names the state.

These machines are internal. Hosts cannot define their own, because that would move business logic into hud.

### 5.5 Module boundaries

**This section is a requirement, not a guideline.** Code that breaks it is not merged.

hud is built from small modules. Each has one job and knows nothing about the modules beside it. Dependencies point only downward.

| Layer | Module | Its one job | May use |
|---|---|---|---|
| **Coordination** | `app` | Run the main loop, passing each node to the module that owns its type | any module, HAL |
| | `session` | Turn protocol messages into changes and queries, and UI events into messages | `layout`, `widgets`, `primitives`, `protocol`, `store`, `state`, `style` |
| **Layout** | `layout` | Arrange widgets, primitives and other layouts within an area | `widgets`, `primitives`, `store`, `style` |
| **Widgets** | `widgets` | Define the things a user operates or reads a value from | `primitives`, `input`, `animation`, `access`, `state`, `store`, `style` |
| **Primitives** | `primitives` | Define the small visual pieces everything is built from | `input`, `animation`, `paint`, `access`, `store`, `style`, `text`, `image` |
| **Systems** | `input` | Work out which node an input event affects, and how | `store`, `state` |
| | `animation` | Work out animated values at a given time | `store`, `style` |
| | `paint` | Turn boxes, text and images into draw list items | `store`, `style`, `text`, `image` |
| | `access` | Build the description that screen readers use | `store` |
| **Foundation** | `state` | Define states and the transitions between them | `base` |
| | `store` | Create, read, update and delete nodes, windows and assets | `base` |
| | `style` | Give the value of a node's property, from the node, its style or the default | `base`, `store` |
| | `text` | Turn text and fonts into positioned glyphs | `base` |
| | `image` | Convert between image formats and pixels | `base` |
| | `protocol` | Convert between bytes and JSON-RPC messages | `base` |
| **Base** | `base` | Memory, handles and plain data types shared by several modules | nothing |

Every module may use `base`. The HAL backends sit behind the interface in [§10](#10-hardware-abstraction-layer-hal) and use only `base`.

**Rules**

1. **One job.** If a module's job cannot be stated in one short sentence, split it.
2. **Downward only.** A module uses only what the table lists. Modules never use others in their own layer, except that `app` uses `session`, and `style` reads nodes from `store`.
3. **No circular dependencies**, direct or indirect.
4. **No hidden links.** A module does not call back into higher layers or share global variables. It takes data in and returns results. The one exception is how the platform delivers events ([§10](#10-hardware-abstraction-layer-hal)).
5. **Logic stays in its own module.** `store` does not decide whether a change is allowed. `state` does not save anything. `protocol` does not know what any method does.
6. **One public header per module.** Everything else in the module is private. A third-party library is used by one module only and never appears in its header.
7. **Testable alone.** Each module's unit tests link only that module and what the table allows. A test may also link a module it needs in order to see the result, as the `widgets` test does with `paint`. The module itself may not.
8. **New dependencies are design changes.** They update the table above and are reviewed as such.

**Example: pressing a button.** `state` and `store` never learn about each other. `input` uses both:

1. `input` reads the widget's current state from `store`. To `store`, it is just a value.
2. `input` asks `state` what "normal, then pressed" leads to. `state` answers from its table and remembers nothing.
3. `input` writes the new value to `store` and returns "this node was pressed". `app` passes that to `widgets`, which decides what a button does about it.

**Enforcement.** Each module is its own CMake library that declares its dependencies:

- Including the header of an undeclared module fails to compile.
- A circular dependency stops CMake from generating the build (`GLOBAL_DEPENDS_NO_CYCLES`).

The build cannot judge whether logic is in the right module. That remains a matter for review.

### 5.6 Layouts, widgets and primitives

Everything visible in a window is one of three kinds of node:

| Kind | What it is | Examples | Built from |
|---|---|---|---|
| **Layout** | Divides an area and places things in it | main window areas, panel, row, column | Widgets, primitives and other layouts |
| **Widget** | Something the user operates or reads a value from | button, menu, text input | Primitives |
| **Primitive** | The smallest visual piece, with no meaning of its own | box, text, image, divider | Systems |

Each window has one root layout, chosen by the host. A main window would typically use `dock`, and a small tool window might use a single `panel`. Layouts nest inside each other, and widgets and primitives go inside layouts.

Each layout, widget and primitive is one source file that fills in the same small table:

| Part | What it defines |
|---|---|
| Public description | The type name used in views, and the properties, events and readable state the host can use ([§5.7](#57-what-the-host-can-see)) |
| Measure | Its size for a given amount of available space |
| Behaviour | What it does when `input` reports something, such as a drag |
| Painting | What it draws |
| Accessibility | Its role and state |

Three rules keep them independent:

- **Calls go down.** `layout` asks a widget for its size, and the widget asks its primitives. A widget never asks `layout` for anything.
- **Only primitives draw.** Layouts and widgets draw through primitives and never use `paint` directly. Every border, label and highlight therefore looks the same everywhere.
- **Anything else is combined in the node tree, not in code.** A menu needs a popup, which is a layout and sits above it. The menu adds a `popup` child node by type name, and `layout` handles that node like any other. The menu's code never calls `layout`. In the same way, files within one module do not call each other.

Adding a layout, widget or primitive means adding one file, its tests, and one line in that module's list. No other layer changes.

### 5.7 What the host can see

**Only the top three layers are public: Layout, Widgets and Primitives.** The host builds its interface entirely from their types. Everything below them is internal, along with `app` and `session`.

| | Parts | What the host knows |
|---|---|---|
| **Public** | Layout, Widgets, Primitives | Their type names, properties, events and readable state |
| **Internal** | Coordination, Systems, Foundation, Base, HAL | Nothing |

What is public is **declared, not implied**. Each layout, widget and primitive lists, in its own file:

- the **properties** the host may set
- the **events** the host may ask for
- the **state** the host may read with `state.get`

`session` checks every message against these lists. Using something that is not listed is an error, and hud never sends anything that is not listed. Adding to a list changes the protocol and is reviewed as such.

The host reaches all of this through the protocol methods in [§6.2](#62-messages-from-host-to-hud). Some of them rely on internal modules: `animation.play` uses `animation`, for example. The method is public, but the module is not. Messages never contain internal module names, handles or property keys, so anything internal can change without affecting applications.

## 6. Protocol

### 6.1 Transport

- **JSON-RPC 2.0** in UTF-8, one message per line, separated by `\n`. JSON escapes newlines inside strings, so a line break always ends a message.
- **stdout carries only protocol messages.** Logs go to stderr. GPU drivers sometimes print to stdout, so at startup hud keeps a private copy of the real stdout and points the standard one at stderr.
- **Binary assets go by file path.** Images, SVGs and fonts are never sent to hud through the pipe. Style sheets are JSON and, like views, are always sent in messages.
- **Views are always sent in messages.** hud never reads them from files, so there is no views folder and the host decides how to keep its own. It can build them into its program, which avoids shipping them as readable files. That is not protection: anyone determined can still extract them, so a view must never contain a secret.
- **A view can be loaded once and used by name.** `asset.load` takes it in the same form as `view.set`, and `view.set` can then name it instead of sending it again. Each window gets its own copy, so patching one does not affect another.
- **Snapshots are the one binary exception.** `window.snapshot` returns a PNG as base64 text in its reply, so hud never writes image files.
- **JSON-RPC batches are not supported.** A single patch already carries many operations. A batch gets an `Invalid Request` error.
- **Messages are limited in size and nesting depth**, so a faulty host cannot exhaust memory.

### 6.2 Messages from host to hud

| Method | Purpose |
|---|---|
| `hud.initialize` | Must be first. Sends the protocol version, application identity and, optionally, the theme and style sheets ([§7.3](#73-styles)). Returns hud's version, platform, displays, active renderer and the theme in use. |
| `asset.load` / `asset.unload` | Add or remove a font, image (including SVG), style sheet or view. |
| `style.set` | Change the theme, or which style sheet is in use. Returns the theme in use. |
| `window.open` / `window.update` / `window.close` | Manage windows. `window.open` takes `title_bar` ([§7.6](#76-title-bars)), `transparent` ([§7.5](#75-surfaces-sections-and-depth)) and `events` ([§8.3](#83-input)), all optional. |
| `view.set` | Replace a window's whole view, with one given in the message or a loaded one by name. |
| `view.patch` | Apply a list of changes to a view. |
| `state.get` | Return interaction state for a window or chosen nodes, optionally only what changed since a revision. |
| `focus.set` | Move a window's keyboard focus to a node, or to none. |
| `context.near` | Return the nodes near the pointer in a window, nearest first. |
| `window.snapshot` | Return a picture of a window's content as a base64 PNG, at a scale from 0.5 to 4 (1 if not given). Works without a display. |
| `animation.play` / `animation.stop` | Run a keyframe animation. |
| `dialog.open` | Show a native file or message dialog. The reply arrives when the user finishes. |
| `clipboard.read` / `clipboard.write` | Use the clipboard. |

Any of these may be sent as a notification, without an `id`, if the host does not need a reply. Errors in notifications are logged to stderr.

### 6.3 Messages from hud to host

hud sends replies and one kind of notification, `event`. It never sends a request that the host must answer, which keeps host code simple.

Node events are opt-in. A node lists the events it wants, so hover and mouse movement create no traffic unless requested. An event names its node by ID, so a node that asks for events must have one. A window asks for `context_changed` in the same way, with `events` in `window.open` ([§8.3](#83-input)).

Events and replies about a window include its current revision. One event has no window: `theme_changed`, with the `theme` now in use, sent when hud changes theme because the system did.

### 6.4 Example

Messages are shown on several lines here for readability. On the wire each is one line.

```json
{"jsonrpc":"2.0","id":1,"method":"hud.initialize","params":{
  "protocol":1,"app":{"id":"com.example.notes","name":"Notes"}}}

{"jsonrpc":"2.0","id":2,"method":"window.open","params":{
  "window":"main","title":"Notes","width":480,"height":320}}

{"jsonrpc":"2.0","id":3,"method":"view.set","params":{
  "window":"main",
  "root":{"type":"column","padding":16,"gap":8,"children":[
    {"id":"status","type":"text","text":"Not saved"},
    {"id":"save","type":"button","style":"button.primary","on":["click"],
     "children":[{"type":"text","text":"Save"}]}
  ]}}}
```

The user clicks the button, and the host responds with a patch:

```json
{"jsonrpc":"2.0","method":"event","params":{
  "window":"main","revision":12,"node":"save","type":"click"}}

{"jsonrpc":"2.0","method":"view.patch","params":{
  "window":"main",
  "ops":[
    {"op":"set","node":"status","props":{"text":"Saved"}},
    {"op":"set","node":"save","props":{"disabled":true}}
  ]}}
```

If the host has missed some events, it asks for what changed and gets only that:

```json
{"jsonrpc":"2.0","id":4,"method":"state.get","params":{"window":"main","since":12}}

{"jsonrpc":"2.0","id":4,"result":{
  "revision":15,"nodes":{"name":{"text":"Ann","focused":true}}}}
```

Patch operations are `set`, `insert`, `remove` and `move`. Nodes are addressed by the IDs the host gave them, and nodes that are never addressed do not need one.

### 6.5 Guarantees

- **Order.** Messages are applied in the order they were sent.
- **All or nothing.** A patch is validated first, then applied completely or not at all. The user never sees half of one.
- **Strict validation.** Unknown properties and wrong types are errors that name the location, such as `root.children[1].padding`. Typos fail loudly.
- **Event pressure.** Continuous events such as mouse movement and scrolling are merged if the host falls behind. Clicks, keys and text changes are never dropped. If the unread backlog reaches a fixed limit, hud treats the host as hung, logs it and exits.
- **Versioning.** The protocol version is a single integer. New optional features do not change it. Breaking changes do.

## 7. Views, layout and styles

### 7.1 Nodes

The view is a tree of nodes that hud keeps between frames. Each node's type names a layout, widget or primitive ([§5.6](#56-layouts-widgets-and-primitives)). The v1 set is small:

| Kind | Types |
|---|---|
| Layouts: window structure | `dock` (sections around a centre, [§7.5](#75-surfaces-sections-and-depth)), `panel` (one surface), `popup` (floats above the window) |
| Layouts: arrangement | `row`, `column`, `overlay` (stacked), `canvas` (given positions, [§7.5](#75-surfaces-sections-and-depth)), `scroll`, `list` |
| Widgets | `button`, `checkbox`, `slider`, `text_input`, `progress`, `menu`, `menu_item`, `window_buttons`, `tabs`, `tab`, `tree`, `tree_item`, `accordion`, `accordion_item` ([§7.11](#711-tabs-trees-and-accordions)) |
| Primitives | `box`, `text`, `heading`, `image`, `divider`, `spacer` |

`list` is virtualised. The host gives it an item count, and hud sends a `range_needed` event as the user scrolls. The host then inserts only those rows, so a list of a million rows costs about as much as the rows on screen.

### 7.2 Measuring and arranging

Layout runs in two steps:

1. **Measure:** each parent tells its children the space available, and each child returns the size it wants. Wrapped text can therefore report the right height for the width it is given.
2. **Arrange:** each parent gives its children their final rectangles.

A child's size is fixed, fitted to its content, or a share of the remaining space, with optional minimum and maximum. This covers normal application layouts without a constraint solver.

Results are cached. A change only re-measures the affected nodes and stops where a parent's size does not change.

**Default spacing.** Content never touches an edge or its neighbour unless the host asks for it, but structure adds no space of its own. This is a requirement for every type:

| Type | `padding` | `gap` between children |
|---|---|---|
| Window | 10, or 0 when its root is a `dock` | |
| `panel`, `popup` | 10 | |
| `button`, `menu_item`, `text_input` and other widgets with content | 10 | 10 |
| `tabs`: around and between what the selected tab holds, below the strip | 10 | 10 |
| `tab`: around and between its title's icon, text and close mark | 10 | 10 |
| `accordion`, `tree` | 0 | 0 |
| `accordion_item`: around and between its title's arrow and text, and what it holds | 10 | 10 |
| `tree_item`: its row, 8 left and right and half that above and below, and between its arrow and what it shows | 8 | 6 |
| `heading` | 10 | |
| `row`, `column`, `list` | 0 | 10 |
| `dock`, `overlay`, `canvas`, `scroll` | 0 | 0 |
| `text`, `box`, `image`, `divider`, `spacer` | none | |

- `padding` is the space between an item's edge and its content. `margin` is the space around an item, and is 0 for every type.
- All are in logical units, so they scale with the display ([§8.1](#81-scaling-and-dpi)).
- A node or its style can override any of them, including with 0. The window's padding is set in `window.open`.
- The value 10 is defined once, in `base`, and is never repeated in individual types.

A window built from sections therefore has its header and status bar right against its edges, as part of the window, while any other content keeps clear of them. Corners are square unless a `radius` is given.

Nesting rows and columns never pushes content inwards. Only something with an edge of its own, such as a panel or a button, adds padding.

### 7.3 Styles

A style is a named set of visual properties. Styles live in style sheets, which are JSON, so there is no second language or parser.

```json
{
  "imports": {"base": "hud"},
  "tokens": {"base.accent": "#0F766E", "warning": "#B45309"},
  "themes": {
    "dark": {"base.accent": "#2DD4BF", "warning": "#FBBF24"}
  },
  "styles": {
    "button": {"extends": "base.button", "radius": 4},
    "button.warning": {
      "extends": "button",
      "background": "$warning",
      "hover": {"opacity": 0.9}
    }
  }
}
```

**Set at the start.** An application's styles are part of `hud.initialize`, so they are in place before any window exists:

```json
{"jsonrpc":"2.0","id":1,"method":"hud.initialize","params":{
  "protocol":1,"app":{"id":"com.example.notes","name":"Notes"},
  "style":{"theme":"system","sheets":[{"name":"notes","sheet":{}}],"use":"notes"}}}
```

- `style` and everything in it is optional. Without it, hud uses its own sheet, `hud`, and follows the system's theme.
- `sheets` are loaded in order, so a sheet can import those before it. `use` names the one sheet that nodes take their styles from. Others are reached through its imports.
- If any part is wrong, `hud.initialize` fails as a whole and can be sent again.
- Later, `asset.load` with the type `style` adds or replaces a sheet, and `style.set` takes `theme` and `use`. Open windows follow at once. `asset.unload` refuses a sheet that is in use or imported.

**What a sheet can say**

- **Inheritance:** `extends` names one parent style. The child overrides only what it sets.
- **Import:** `imports` gives a local name to a sheet that is already loaded. Its styles and tokens are then used with that name in front, such as `base.button`. Circular imports and circular `extends` are errors.
- **Tokens:** `$name` refers to a shared value. A sheet can override an imported token, such as `base.accent`, to re-theme everything it imports. The imported sheet itself does not change.
- **Themes:** `themes.light` and `themes.dark` replace token values. Nothing else differs between themes.
- **Properties:** `background`, `color`, `border`, `radius`, `padding`, `gap`, `margin`, `elevation`, `shadow`, `opacity`, `size` and `font` ([§8.2](#82-fonts-and-text)). Content and behaviour are never part of a style.
- **States:** `hover`, `pressed`, `disabled`, `focused` and `selected` are applied by hud without contacting the host. A state is an object inside a style, such as `"hover": {"background": "$surface-hover"}`, and may set `background`, `color`, `border`, `radius`, `elevation`, `shadow` and `opacity`. It cannot set `padding`, `gap`, `margin`, `size` or `font`, so moving the pointer never moves the layout, nor `extends` or another state. States show on widgets, which are what the pointer hovers and presses, `focused` on any node with the keyboard focus ([§8.3](#83-input)), and `selected` on the selected tab ([§7.11](#711-tabs-trees-and-accordions)). One state applies at a time: `disabled`, which follows the node's `disabled` property, then `selected`, `pressed`, `hover` and `focused`. `focused` takes nothing from the others, nor they from it.

**hud's own sheet.** `hud` is built in, light and dark, so a view with no styling looks finished. It cannot be replaced, only imported, and sheet names starting with `hud` are reserved. Its tokens are `background`, `surface`, `surface-hover`, `surface-pressed`, `text`, `muted`, `border`, `accent`, `accent-hover`, `accent-pressed`, `accent-text` and `danger`, and their names do not change. A style named after a node type, such as `button` or `window`, is the default for that type. The one in the sheet in use comes before hud's.

**Finding a value.** A property's value comes from the first place that defines it:

1. The node itself
2. The node's `style`, including what it extends
3. The style named after the node's type, in the sheet in use
4. The style named after the node's type, in `hud`, with any of its tokens that the sheet in use replaces. Importing `hud` and changing only its `accent` therefore re-themes every default
5. The type's own default, such as its spacing ([§7.2](#72-measuring-and-arranging))

Within 2 to 4, each style is read before the one it extends, and in each style the state's value comes before the plain one. So a style that sets only a plain `background` keeps it when hovered, even if the style it extends has a hover `background`. `pressed` takes the same style's `hover` value where it has none of its own. That is the whole rule. There are no selectors, specificity or cascade.

The one exception is `color`, which passes from parent to child. Text, and images that are built-in icons, take the colour of the nearest parent that has one, so a button's label and icon follow the button. Other images are tinted only when they have a `color` of their own.

**Tokens in views.** A node may use a token for any colour, as in `"background":"$surface"`. Prefer this to a fixed colour: default text turns light in the dark theme, and would be unreadable on a background fixed to white. An unknown style or token in a message is an error. One that disappears when a sheet is replaced counts as not set.

**Light and dark.** The theme is `system` by default: hud starts in the system's theme and changes with it while running. `light` or `dark` fixes it, which turns this off. The system's own title bar follows hud's theme. If the system states no preference, or with `--headless`, `system` means light. On Linux hud waits up to a quarter of a second at startup for the portal's answer, and treats a later one as a change.

| System | Where the setting comes from |
|---|---|
| Windows | The "app mode" colour setting, and the message sent when it changes |
| macOS | The application's effective appearance |
| Linux | The desktop portal's `color-scheme`, over D-Bus |

**Borders.** `border` is `{"width","color"}`. It is drawn inside the node's edge and takes no space, so adding one never moves anything.

Inheritance and tokens are worked out when a sheet is loaded or the theme changes, so deep style chains cost nothing while drawing.

**In the code.** `session` reads sheets, checking values exactly as it does for nodes, and gives them to `style`. `layout`, `widgets` and `primitives` ask `style` for every styled value and never read one from `store` themselves. `layout` puts the corner radius in what it places, so `input` needs nothing from `style`. The platform reports the system's theme, and `app` passes it on.

**Order of building:** sheets, themes, hud's own sheet, `hover`, `pressed`, `disabled`, following the system, `focused` and `selected` are built. Transitions come with animation.

### 7.4 Animation

The host starts animations but never drives them.

- **Transitions** are part of a style, such as `"transition":{"opacity":120}` in milliseconds. When the property changes, hud moves smoothly to the new value.
- **Keyframes** are sent with `animation.play` as a list of times, values and easing curves. hud sends an event on completion if asked.

v1 animates opacity, colour, offset, scale and rotation. None of these affect layout, so animation stays cheap. The one exception is a section that opens or closes ([§7.8](#78-sections-that-open)), which hud moves itself. If the OS asks for reduced motion, hud jumps straight to the final value.

### 7.5 Surfaces, sections and depth

A **surface** is a node with an outline of its own: `panel`, `dock`, `popup`, `button` and `box`. Every surface has the same four properties: `background`, `radius`, `elevation` and `shadow`.

**Elevation** is how far a surface stands above or below what it sits on, from -24 to 24 logical units:

| Elevation | Looks | Typical use |
|---|---|---|
| Below 0 | Sunken. The shadow falls inside its edges. | A well, such as a file tree or a text field |
| 0, the default | Flush. No shadow. | A header, a toolbar, a page |
| Above 0 | Raised. The shadow falls outside, on whatever is beneath. | A floating menu box, a card |

- **It sets the order too.** Among children of the same parent, a higher elevation is drawn later. Equal elevations keep the order the host gave them. Sunken surfaces count as 0, since they are part of what they sit in.
- **It is relative to the parent.** A node can never rise above something outside its parent by having a large number. Popups are the one exception: they are in a layer above the whole window.
- **Clicks follow the same order**, so the surface that looks topmost receives them. Shadows never receive clicks.
- **One light.** All shadows come from one light above the window, so depths can be compared by eye. A higher surface has a shadow that falls further and is softer.
- **A shadow of its own:** `"shadow": {"x": 0, "y": 4, "blur": 12, "color": "#00000040"}` replaces the standard shadow of one surface, whatever its elevation. It falls inside a sunken surface and outside any other. `false` removes the shadow and `null` restores the standard one.

**Clipping.** Panels, docks and popups cut their children at their own rounded outline. So a square header inside a rounded panel gets the panel's corners, and a shadow ends at the edge of the surface it falls on. What is cut off cannot be clicked. Rows, columns and buttons do not cut.

**Sections** are surfaces that meet. `dock` arranges them, at any level of a window and not only for the main areas:

- Each child has an `area`: `top`, `bottom`, `left`, `right` or `center`, the default. Children take space from the edges in the order given, and those in the centre share what is left evenly, side by side. Every area is optional and may be used more than once.
- **Where sections meet:** a section along an edge has a thin divider down its whole inner side, whatever lies beyond it, and so do neighbours in the centre. The divider adds to the section's size, so it hides nothing. A raised or sunken section has none, because its shadow already shows the edge.
- A section fills its area right up to its neighbours. With a `margin` it stands free of them, keeping its own rounded corners.

| To get | Use a dock with |
|---|---|
| A header, body and footer | `top`, `center` and `bottom` sections |
| A file tree in a well | a `left` panel with a negative elevation |
| A floating menu box at the side | a `right` panel with a `margin` and a positive elevation |

**Free placement.** The children of a `canvas` have an `x` and `y`, the distance from its top left corner, which default to 0 and may be negative. Each child has its own set or natural size, so children can overlap. A canvas is not a surface and cuts nothing.

`divider` is also a primitive, for use in rows and columns: a line that runs across them. Every line is one unit thick, rounded to a whole number of device pixels and at least one, so that all lines in a window look the same.

**Transparency** comes in three forms:

- **Colors** may have an alpha, which applies to that color only.
- **`opacity`** fades a node and everything in it as one picture, including its shadow. Overlapping parts do not show through each other.
- **Transparent windows** show the desktop behind them. `window.open` with `"transparent": true` draws nothing behind the content: where the view draws nothing, or something partly transparent, the desktop shows through, and a raised surface's shadow falls on it. The window's padding is unchanged, so a floating rounded panel with its own shadow needs only enough padding for the shadow.
  - It has no title bar, border, shadow or rounded corners from the OS. `title_bar` is then false unless given, and `true` is an error.
  - It is moved, minimised, maximised and closed through `drag_window` and `window_buttons` as in any window without a title bar ([§7.6](#76-title-bars)). hud draws the buttons on every OS, as the OS has none to show. The user cannot resize it at its edges, since it has none to see.
  - A click where it is fully transparent goes to what is behind it on Windows and macOS. On X11 it takes clicks in its whole rectangle.
  - On X11 it needs a compositor and a 32-bit visual. Without them it is opaque, drawn over black, and still works.
  - `window.snapshot` of it is an RGBA PNG with straight alpha. Other windows give an RGB PNG as before.

All drawing uses premultiplied alpha from the start, in both renderers and up to the OS, so a window's pixels have the same form whether it is transparent or not.

### 7.6 Title bars

By default a window has the title bar of its OS. `window.open` with `"title_bar": false` removes it, so the view reaches the top edge and its own header takes the title bar's place, as in many editors. Everything users expect of a window must still work, so the OS stays in charge of it:

- **Moving:** a surface or heading with `"drag_window": true` moves the window. Dragging, double-clicking and right-clicking it do whatever the OS does on a real title bar, including snapping to screen edges. Widgets inside it, such as menus, keep their own clicks.
- **Resizing:** all edges and corners still resize the window.
- **Window buttons:** the widget `window_buttons` provides minimise, maximise and close. On Windows and Linux hud draws them. On Windows, hovering over maximise offers the snap layouts. On macOS the system's own three buttons stay, at the left, and the widget keeps space free for them.
- **Closing** still sends `close_requested`.

On macOS `window_buttons` belongs on the left and elsewhere on the right. It places itself at the proper end of the row it is in, so one view suits every OS.

Transparent windows ([§7.5](#75-surfaces-sections-and-depth)) use the same parts to be moved and closed. They have no edges to resize them by.

### 7.7 Resizing sections

A `dock` section along an edge with `"resizable": true` has a **handle** on its inner side. Dragging the handle moves the edge: the section grows and whatever is on the other side makes room, or the reverse. Between two neighbours in the centre, the handle of the first one moves the line between them.

- **The handle** is the divider itself, so it takes no extra space. It can be grabbed a few units to either side, shows a resize cursor, and is highlighted while hovered or dragged. A section with a gap, margin or elevation, which has no divider, still has a handle along its edge.
- **Limits:** `min` and `max` bound a section's size in the direction it is resized, and `min` wins if they conflict. A handle stops when either side reaches its limit. Without a `min` a section stops at 0. For sections in the centre they limit only the handle, as these share whatever space the window leaves.
- **When the window is resized**, edge sections keep their size and the centre takes the difference. Neighbours in the centre keep their proportions.
- **Double-clicking** a handle restores the size the host gave.

hud moves the handle and arranges the content itself on every frame, so dragging is smooth however busy the host is. The new size belongs to the interaction state: `state.get` returns it as `size` under the section's ID (not for sections in the centre, which have a share rather than a size), patches to other properties leave it alone, and setting the section's `width` or `height` replaces it.

**The `resized` event.** Any node can ask for it with `"on": ["resized"]`. It is sent when the node's size changes for any reason: a handle, a section that opens, the window, or a patch.

```json
{"jsonrpc":"2.0","method":"event","params":{
  "window":"main","revision":31,"node":"files","type":"resized",
  "width":240,"height":560,"dragging":true}}
```

It is sent at most once per frame, with only the latest size. `dragging` is true while a handle is held, and one last event with false follows when it is released. The size a node first has is not reported. A host that only saves the size can wait for that one.

There is no separate type for a pair of resizable areas, because a `dock` inside a `dock` does the same.

### 7.8 Sections that open

A `dock` section along an edge can have two sizes: closed, its normal size, and open. A menu of icons that flies out to show its titles is one.

| Property | Meaning |
|---|---|
| `open_size` | Its width, or height at the top or bottom, when open. This is what makes it a section that opens. |
| `open` | Whether it is open. False by default. |
| `open_as` | `"displace"`, the default, moves the neighbouring content aside. `"overlay"` leaves that content where it is and covers it. |
| `open_on` | `"host"`, the default, changes only when the host sets `open`. `"hover"` also opens it after the pointer rests on it, also with something dragged, and closes it after the pointer leaves. |

- **The content is always arranged at the open size**, from the left or top of the section, and cut to what shows. With the icons at the left of each row, the titles are simply revealed, without wrapping and without a second view for the closed form, at either side of the window.
- **The closed size** is the section's `width` or `height`. Without one it is 0, so a closed section is hidden.
- **`min` and `max`** bound the open size.
- **An overlay** is drawn above its neighbours, with an elevation of 8 unless it has its own. It closes when the user clicks elsewhere or presses Escape. That click still does what it would have done.
- **Opening and closing are animated**, unless the OS asks for reduced motion.
- **Events:** a node that asks for `open_changed` is told when the user opens or closes it, with the new value.
- With `resizable` as well, the handle changes the open size.

### 7.9 Drag and drop

Dragging has a source, a target and a **kind**, a name the host makes up, such as `"file"` or `"tab"`. A target accepts only the kinds it lists.

| Property | On | Meaning |
|---|---|---|
| `"drag": "file"` | any node | The user can drag it, as this kind |
| `"drop": ["file"]` | any node | These kinds can be dropped on it |
| `"drop_between": true` | `row`, `column`, `list` | A drop lands between two children rather than on the whole |
| `"drag_files": ["/home/ann/Notes.txt"]` | a node with `drag` | Other programs it is dropped on get these files |

**hud runs the drag and the host decides the result.** hud draws a faded copy of the source beside the pointer, highlights the target under it or shows a line where the drop would land, scrolls areas near their edges, and shows whether a drop is possible. On release the target gets one event, and nothing in the view moves until the host patches it:

```json
{"jsonrpc":"2.0","method":"event","params":{
  "window":"main","revision":44,"node":"folder-docs","type":"drop",
  "kind":"file","source":"readme","before":null,"action":"move"}}
```

- `before` is sent only with `drop_between`. It is the child the drop lands before, or null for the end. The `move` and `insert` operations of `view.patch` take the same value as `before`.
- `action` is `move`, or `copy` while the platform's copy key is held. Files from other programs are always copied, as below.
- A source and the children of a `drop_between` target must have an ID, as the event names them. `drop` needs no entry in `on`.
- A drag starts once the pointer has moved 4 units with the button down, so a draggable button can still be clicked. Escape, or a release anywhere else, cancels it. Escape also cancels a resize ([§7.7](#77-resizing-sections)) and puts the sizes back.
- The source may be several items: if the host gives a node `drag_label`, such as "3 files", that text is shown instead of the copy.

**Other programs.** Files dragged in from the desktop or a file manager drop like anything else. A target takes them by listing the kind `hud.files`, and the event has `paths` in place of `source`:

```json
{"jsonrpc":"2.0","method":"event","params":{
  "window":"main","revision":45,"node":"folder-docs","type":"drop",
  "kind":"hud.files","paths":["/home/ann/Notes.txt","/home/ann/Pictures"],"action":"copy"}}
```

- The paths are absolute, in UTF-8 and the OS's own form, and may be folders. A path that cannot be written in UTF-8, or a file on another machine, is left out, and a drop with none left sends nothing. Text or pictures without a file are refused.
- While the files are over a window, hud marks the target or shows the line as for any drag, and opens sections on hover, but the OS draws what is dragged.
- `action` is always `copy`. hud tells the other program that the files were copied, never moved, because a program told that its files moved may delete them. Moving them is up to the host.
- On Linux this works under X11. A list of files too long for the other program to send in one piece is refused.

**Between windows, and out to other programs.** hud hands a drag to the OS when it leaves its window, or as soon as it starts if the source has `drag_files`, and the OS carries it on until the button is released or Escape is pressed. (GNOME on Wayland passes a drag to other programs only if it is handed over while still above its own window.) Over any window of the same hud, also its own, it drops as within one window. The event goes to the target's window, and names the source's window as `source_window` when that is another:

```json
{"jsonrpc":"2.0","method":"event","params":{
  "window":"notes","revision":46,"node":"todo","type":"drop",
  "kind":"card","source":"card-3","source_window":"main","before":"card-7","action":"move"}}
```

- IDs are only unique within a window, so `source` is the source's ID in `source_window`. A move between windows, also onto a `drop_between` target, is for the host to carry out: it removes the source from one window and inserts it in the other.
- Once it is handed over the OS draws it, from the same faded copy or `drag_label`. The source stays faded until the drag ends.
- Over another program, only a source with `drag_files` can be dropped, and the program gets the files, always as a copy. hud sends no event for it, as the files are the program's to handle. The paths must be absolute and in the OS's own form, and hud does not check that they exist.
- Another hud is another program: it takes only the files.
- On Linux this works under X11, through XDND.

Names starting with `hud.` are reserved for kinds that hud defines. A source may use none of them, and a target only `hud.files`.

### 7.10 Scrolling

A `scroll` shows content that is larger than itself. It cuts what is outside its view, and the user moves the content with the wheel, a trackpad or the bar.

```json
{"type":"scroll","id":"files","grow":1,"children":[]}
```

- **Content:** its children are arranged as in a `column`, or as in a `row` when `axis` is `"horizontal"`. `padding` and `gap` are 0 unless set.
- **Axis:** `"both"`, the default, `"vertical"` or `"horizontal"`. Along an axis it scrolls, the content gets the length it wants. Along the other, it gets the view's. With `"both"`, each child is at least as wide as the view and as the widest child, so a row's background reaches across all the content. A scroll whose content fits one way looks just like one that scrolls only the other way.
- **Size:** along an axis it scrolls, a `scroll` wants no length of its own, so it needs a `width` or `height`, or a `grow`, like a spacer. Otherwise it fits its content.
- **Position:** how far the content has moved, in logical units, from 0 to the content's length less the view's. hud keeps it within that range whenever the content or the scroll changes size.

**Who owns the position.** It is interaction state, like a section's dragged size ([§7.7](#77-resizing-sections)). `state.get` returns it as `scroll`, `{"x","y"}`, under the node's ID. The host moves it by setting `scroll` on the node, `{"x","y"}` with either left out to leave it as it is, each from 0 to 1000000 like any size, in `view.set` or a patch, and other patches leave it alone. A value past the end means the end, so a large `y` shows the newest line of a log or conversation.

**Wheel and trackpad.** The movement goes to the innermost `scroll` under the pointer that can still move that way, and otherwise to the next one out. With Shift, a wheel scrolls sideways. hud moves the content itself on the next frame, without the host. A wheel step is 3 lines of the default text size. A trackpad's movement is used as it is given. Over a bar, the wheel scrolls along that bar, so the wheel over the bottom bar scrolls sideways without Shift.

**The bar.** A `scroll` shows a bar along each axis it scrolls where its content is longer than its view. The view is the scroll less its bars: each bar has its own strip, 10 wide, along the right or bottom edge, between the scroll's padding and its edge, and content is never arranged or drawn under it. So the content narrows by the strip when a bar appears, and a strip that shortens the view may call for the other bar too. Where both show, the corner between them is left empty. The thumb's length shows how much of the content is in view. Dragging the thumb moves the content, and a press on the rest of the bar moves it by one length of the view towards the pointer. The thumb is drawn in the colour text has there, faintly, and more strongly while the pointer is on the bar, so it shows on any background that text does. `"bar": false` hides it and takes no strip, and the content still moves with the wheel and the host.

**Not yet:** scrolling with keys comes with the other keys, scrolling near the edges during a drag ([§7.9](#79-drag-and-drop)) and the `scroll` event come with lists.

### 7.11 Tabs, trees and accordions

Three controls that most applications need and that must respond without the host: a row of buttons that swaps content only after the host answers would lag whenever the host is busy. In each, hud changes what shows at once and then tells the host. The host owns what the tabs, items and sections are, and adds and removes them with ordinary patches. hud never removes a node itself.

**What they share**

- **Selection and open are interaction state,** like a scroll's position ([§7.10](#710-scrolling)): `state.get` returns them, the host may set them, and other patches leave them alone.
- **The `selected` state of styles** ([§7.3](#73-styles)) applies to the selected tab or item, and comes before `pressed` and `hover`.
- **One stop for Tab.** Each control takes the keyboard focus as a whole, and the arrow keys move within it, so Tab still crosses a long tree in one press.
- **Their look is in hud's sheet,** under the type names, so a sheet restyles them as it does a button.

**Tabs.** `tabs` shows one of its `tab` children at a time, under a strip of their titles.

```json
{"type":"tabs","id":"editors","selected":"main.c","on":["selected","close"],"children":[
  {"type":"tab","id":"main.c","title":"main.c","icon":"hud.file-code","closable":true,"children":[]},
  {"type":"tab","id":"notes","title":"Notes","children":[]}]}
```

- **Where they may be:** a `tab` is only ever a child of a `tabs`, and a `tabs` has only `tab` children. Anything else is an error at the node's `type`, or at `parent` for a move.
- **Their properties:** `tabs` takes `selected`, and `padding`, `gap`, `background` and `color`. Its padding and gap are those of the page, the selected tab's children, which are arranged as a column below the strip, and its background is the strip's. `tab` takes `title`, `icon`, `closable`, `disabled`, and `padding`, `gap`, `background`, `color`, `radius` and `border`, which are its title's.
- **Selecting:** a click on a title, pressed and released over it, shows that tab at once. A disabled tab cannot be selected this way. `selected` names it by ID, and is the first tab if not given. The host hears of it with the `selected` event, `{"type":"selected","node":"editors","selected":"notes"}`, only when the user changed it: never for the host's own `selected`, nor when hud moves the selection itself. `selected` set by the host must name one of the node's own tabs, or be null, which selects the first again.
- **Closing:** a `closable` tab keeps room for a close mark, which shows while the tab is selected, hovered or pressed. A click on it, or a middle press on the title, sends `close`, `{"type":"close","node":"editors","tab":"main.c"}`, and changes nothing. The host removes the tab if it agrees, as it may first want to ask about unsaved work. When the selected tab is removed or moved away, the one after it is selected, or else the one before, and none when there are no tabs. No event is sent for this. The tab chosen may be disabled.
- **Tabs that are not selected** are kept but not arranged or drawn, so they cost nothing and keep their own state, such as how far they are scrolled.
- **Too many to fit:** the strip scrolls sideways with the wheel, a vertical movement too, and has no bar. It moves just enough to show a tab when the selection changes, and keeps where the user moved it otherwise. Its position is not returned by `state.get`.
- **Keys:** Left and Right select the tab before or after, passing over disabled tabs and stopping at the ends, and Home and End the first and last tab that is not disabled. Each sends `selected`. The focus ring is around the selected tab's title.
- **Moving tabs:** a `tab` can take `drag` and `drop` like any node ([§7.9](#79-drag-and-drop)), so the host can let the user reorder them or move one to another `tabs`.

**Trees.** `tree` shows `tree_item` children, which may hold further items to any depth.

```json
{"type":"tree","id":"files","selected":"main.c","on":["selected","activated"],"children":[
  {"type":"tree_item","id":"src","open":true,"on":["open_changed"],"children":[
    {"type":"image","image":"hud.folder"},{"type":"text","text":"src"},
    {"type":"tree_item","id":"main.c","children":[
      {"type":"image","image":"hud.file-code"},{"type":"text","text":"main.c"}]}]}]}
```

- **Where they may be:** a `tree_item` is only ever a child of a `tree` or of another `tree_item`, and a `tree` has only `tree_item` children. Anything else is an error, as for tabs.
- **Their properties:** `tree` takes `selected`, `indent`, and `padding`, `gap`, `background` and `color`. `tree_item` takes `open`, `expandable`, `disabled`, and `padding`, `gap`, `background`, `color` and `radius`, which are its row's.
- **An item's row and its items:** the children of a `tree_item` that are themselves items are what it holds. Its other children are arranged as a row and are what it shows, so a row can hold an icon, text, a badge or a button. Rows are as wide as the tree, in the order of the tree, each after the arrow's place, centred across the row.
- **Opening:** an item that holds items shows an arrow. A click on the arrow, or a double press on the row, opens or closes it at once, with the `open_changed` event, which the item asks for, as a section does. It is not animated. Each level is set in by `indent`, 16 if not given.
- **Filling in later:** an item with `"expandable": true` shows the arrow while it holds nothing. When the user opens it, the host adds its items in answer to `open_changed`, so a deep folder tree is only sent as far as it has been opened.
- **Selecting:** a click on a row selects it, with the `selected` event, `{"type":"selected","node":"files","selected":"main.c"}`, but not one on its arrow or on a widget in it. `activated`, `{"type":"activated","node":"files","item":"main.c"}`, is sent for a double press on a row that cannot open, and for Enter on one: opening a file, for example. The first press of a double press still selects. One item is selected at a time, at any depth, or none: unlike tabs, nothing is selected until the user or the host selects it, and `selected` may be null. A selected item that is removed or moved out of the tree leaves none, and one hidden in a closed item moves to the outermost closed item, which shows. No event is sent for either. A disabled item cannot be selected, opened or activated by the user.
- **Keys:** Up and Down move the selection through the rows that show, passing over disabled rows and stopping at the ends, and from none Down goes to the first row and Up to the last. Right opens an item, or goes to its first item. Left closes it, or goes to the item that holds it. Home and End go to the first and last row. Enter opens or closes an item that can open, and activates one that cannot. Space does nothing. The focus ring is around the selected row, or around the tree when none is.
- **Scrolling:** a tree is as tall as its open rows, and as wide as its longest. Put it in a `scroll` ([§7.10](#710-scrolling)), which moves to show the selection when a key moves it, and whose bottom bar reaches a row too long to fit.
- **Size:** only the rows of open items are arranged. A tree is not virtualised, so tens of thousands of rows open at once will be slow. That is what `list` is for.

**Accordions.** `accordion` stacks `accordion_item` children, each a title that opens and closes what is under it.

```json
{"type":"accordion","id":"side","children":[
  {"type":"accordion_item","id":"outline","title":"Outline","open":true,"grow":1,"children":[]},
  {"type":"accordion_item","id":"timeline","title":"Timeline","children":[]}]}
```

- **Where they may be:** an `accordion_item` is only ever a child of an `accordion`, which has only `accordion_item` children.
- **Their properties:** `accordion` takes `single`, and `padding`, `gap`, `background` and `color`. `accordion_item` takes `title`, `open`, `disabled`, `grow`, and `padding`, `gap`, `background`, `color` and `border`, which are its title's and those of what it holds, arranged as a column below the title.
- **Opening:** a click on a title opens or closes its item at once, with `open_changed`, which the item asks for. A disabled item cannot be opened or closed by the user. It is animated as sections that open are ([§7.8](#78-sections-that-open)). While it moves, what it holds is cut to the item's place, the item does not grow, and what it holds cannot be pressed.
- **`"single": true`** on the accordion closes the others when one opens, by the user or by the host's `open`. When the user opened it, each item that closes sends its own `open_changed`, and the host's own `open` sends none. Items already open when the accordion is made, or when `single` is set, stay open. Otherwise any number may be open.
- **Height:** an open item is as tall as its content. One with `grow` instead takes a share of what is left of the accordion's height, and its content would then be a `scroll`. A closed item is its title only, and what it holds is not arranged.
- **Keys:** Up and Down move between the titles, passing over disabled items and stopping at the ends, Home and End go to the first and last, and Enter or Space opens or closes the one the keys are on. A click on a title also makes it the one the keys are on. It has no `selected` look and is not returned by `state.get`. The focus ring is around its title.

**Needed first, in this order**

1. The `selected` state of styles. Built.
2. More keys from the platform: the arrows, Home and End, built, and a middle press of the pointer, built. A double press, built.
3. `tabs`, built, then `accordion`, built, then `tree`, built, each with its look in hud's sheet.

**Not yet:** several items selected at once, renaming an item in place, typing to find an item, tabs along another edge, dragging a tab out into a window of its own, and resizing accordion items against each other.

### 7.12 How these are built

No new module is needed:

| Part | Module |
|---|---|
| The states of a drag: pressed, dragging, over a target, released or cancelled | `state` |
| What the pointer is on: a handle, a source or a target | `input` |
| Section sizes, limits, opening, and where a handle or a drop line is | `layout` |
| The handle, highlight and drop line | `primitives` |
| Which `scroll` a wheel movement moves, and presses and drags on its bar | `input` |
| How far a `scroll`'s content can move, keeping its position in range, and where its bar is | `layout` |
| The bar's thumb | `primitives` |
| Cursors, wheel and trackpad movement, and drags to and from other programs | HAL platform table |
| Keeping a control's selection on one of its items, marking that item, where a tab's title and page are and how far its strip moves, where an accordion item's content goes, and a tree's rows | `layout` |
| What a click, a double press, a middle press or a key does to a selection or to opening, and a tab's title, icon and close mark, an accordion item's title and a tree item's arrow | `widgets` |
| The arrow keys, Home and End, and the middle press | HAL platform table |
| A double press: a second press on the same widget or handle within 0.4 seconds, without a drag after the first | `app` |

## 8. Scaling, text and input

### 8.1 Scaling and DPI

- All protocol and layout values are **logical units**. One unit is one pixel at 100% scale (96 DPI). Sizes range from 0 to 1,000,000.
- Scale is a decimal number per window: 1.0, 1.25, 1.5, 2.0 and so on.
- Moving a window to a monitor with a different scale triggers a fresh layout and paint at that scale. hud never stretches a finished image.
- Edges are snapped to whole device pixels when painting, and visible borders are at least one pixel, so lines stay crisp at 125% and 150%.
- Images may later be supplied at several resolutions, and hud picks the best match.
- SVGs are drawn at the exact device size needed and redrawn when the scale changes, so icons are sharp at every scale.
- Two further multipliers apply: the user's OS text size, and an optional per-window zoom set by the host.

### 8.2 Fonts and text

Text uses the same engine on every OS, so line breaks and sizes match everywhere.

- **Sources:** two embedded fonts, Inter, named `hud.sans`, the default, and JetBrains Mono, named `hud.mono`, fixed-width for code; fonts imported by the host (TrueType, OpenType and collections); and fonts installed on the system. The names of the embedded fonts are permanent. A `text` or `heading` node chooses one with its `font` property, or its style does, as in `"styles": {"code": {"font": "hud.mono", "size": 13}}`. An unknown name is an error. `font` is not passed from parent to child, and cannot be set in a state, since a font changes the width of text. Code ligatures are off in `hud.mono`, so `!=` and `->` read as typed and every character keeps its own cell.
- **Fallback:** if a font lacks a character, hud tries the host's fallback list and then system fonts. Chinese, Japanese and Korean rely on system fonts because embedding them would add tens of megabytes. Those glyphs can therefore differ between machines unless the host supplies a font.
- **Complex scripts:** ligatures, right-to-left text, combining marks and correct line breaking are supported from the first text milestone. They are very hard to add later.
- **Drawing:** glyphs are drawn at their exact device size, stored in an atlas texture and reused. Edges use greyscale smoothing, which works on transparent and rotated surfaces, unlike ClearType.
- **Scaling:** glyph widths are not rounded to pixels, so text does not reflow when the scale changes.

### 8.3 Input

- **Pointer events** go to the topmost node under the pointer, then up through its parents until one handles them, only while the pointer is within the parent's own rectangle: a press on a tab's page is not on the tab, whose rectangle is its title. A parent of the node's own type that the pointer is not in, as a tree item is to the items it holds, whose rows are below its own, is passed over to its parent. A pressed widget captures the pointer until release.
- **Keyboard events** go to the focused node, then up through its parents. Tab order follows the tree unless overridden.
- **Built-in behaviour** covers hover, press, focus, scrolling and text editing. It responds on the next frame regardless of how busy the host is.

**Context.** A host often needs to know what the user is attending to, and there are two answers: where the keys go, and where the pointer is. Each window has a context with both:

```json
{"active":true,
 "focus":{"node":"name","path":["name","details","sidebar"]},
 "pointer":{"node":"row-12","path":["row-12","files","sidebar"],"x":212,"y":340}}
```

- `node` is the nearest node with an ID, at or above the one focused or under the pointer. `path` is that ID and those of the nodes around it, outwards, so the host learns the row, the list and the section at once, without geometry. Where no such node has an ID, `node` is null and `path` empty.
- `focus` is null when nothing has the focus, and `pointer` when the pointer is not over the window. `active` tells whether the window is the one the system gives keys to.
- `state.get` returns the context under `context`, with the pointer's position. With `since`, it is left out unless the focus or `active` changed since then: the pointer does not raise the revision, as it moves all the time.
- A window opened with `"events":["context_changed"]` gets a `context_changed` event with the same content, without the position, when `active` or either `node` changes. Moving within one node sends nothing, nor moving between no node with an ID and off the window. hud compares with what it last sent, so a change undone before it next looks sends nothing.

**Near the pointer.** `context.near` takes a `window` and a `radius`, from 0 to 1000 and 50 if not given, and returns the nodes with an ID whose rectangle is within that distance of the pointer and not cut off there, nearest first, and in the order of the tree when as near, each with its `distance` in logical units to two decimals, 0 for those under it. It returns at most 32, and none when the pointer is not over the window. It is a question, never an event, so it costs nothing unless asked.

**Keyboard focus.** One node per window has the focus, or none.

- **What can have it:** a widget that is not disabled, and any node with `"focusable": true`. `"focusable": false` takes it from a widget. Only a button, `tabs`, `accordion` and `tree` are such widgets so far.
- **Moving it:** Tab goes to the next such node in the order of the tree, and Shift+Tab to the one before, around the window. A press on such a node gives it the focus, and a press elsewhere changes nothing. `focus.set` takes a `window` and a `node`, or null for none. Focus on a node that is removed, disabled or no longer arranged goes to none when hud next arranges the window. A node inside a closed section or scrolled out of sight is still arranged, so it keeps the focus, and Tab moves the scrolls it is in just enough to show it.
- **Showing it:** the `focused` state of styles ([§7.3](#73-styles)) applies to the node. When the focus was last moved with the keyboard and the window is active, hud also draws a ring around it, or around the selected tab's title for `tabs`, the title of the item the keys are on for an `accordion`, and the selected row for a `tree`, cut as that title or row is, in the colour of hud's other marks, 2 units wide and 1 unit outside its edge, so a keyboard user always sees it and a mouse user is not distracted by it.
- **Using it:** Enter or Space on a focused button is a click, except while a press is held. Left, Right, Home and End move the selection of a focused `tabs`, and the keys of [§7.11](#711-tabs-trees-and-accordions) work a focused `accordion` or `tree`. A held key repeats as the system repeats it, so a held Enter or Space clicks again.

**Text fields** need care because the user and the host can change the same text at once. hud owns the text while it is being edited, including cursor, selection, undo and IME composition. When the host sets the text, it includes the last window revision it saw ([§5.4](#54-state)), and hud rejects the update if the user has changed that field since. Keystrokes are never lost to a late reply.

### 8.4 Accessibility

A screen reader sees nothing in a window that draws its own controls unless the program describes them. Every node therefore has a role, name and state from the first version. Each type provides sensible defaults and the host can override them. The HAL exposes this tree through UI Automation on Windows, NSAccessibility on macOS and AT-SPI on Linux.

The OS bridges arrive in a later milestone, but the data is in the design from day one.

### 8.5 Images and icons

The host loads an image once, under a name, and any number of nodes in any window show it by that name:

```json
{"jsonrpc":"2.0","id":7,"method":"asset.load","params":{"type":"image","name":"folder","path":"/opt/app/icons/folder.svg"}}
{"jsonrpc":"2.0","id":7,"result":{"width":24,"height":24}}
```

```json
{"type":"image","image":"folder","width":16,"color":"#374151"}
```

- **SVG is the main format**, for icons, logos and illustrations. hud draws it at the exact device size and draws it again when the size or scale changes, so it is never stretched. PNG and JPEG are for what cannot be drawn as shapes, such as photos and screenshots, and are built after SVG. Formats are told apart by their content and not by the file's name.
- **Files:** the path must be absolute. hud reads the file once and does not watch it.
- **Errors:** a file that cannot be read or shown gives an error in the reply, and nothing changes. Loading a name again replaces the image everywhere it is shown. `asset.unload` takes `type` and `name`, and a name that is not loaded is an error.
- **A name that is not loaded** shows nothing and takes no room, other than a `width` or `height` set on the node. The image appears once it is loaded, so the order of messages does not matter.
- **Size:** without `width` and `height` the node has the image's own size, one unit per pixel, or the size the SVG states. With one of them, the other keeps the proportions. A side that a row or column stretches, or that grows, does not change the other. The image is shown as large as fits its node, in the middle, never stretched out of shape.
- **`color`** draws the whole image in that color, keeping only its transparency. One file then serves as an icon in any color. Without it, the image keeps its own colors.
- **Sharpness:** an icon is sharpest at the size it was designed for, or a multiple of it, where its edges fall on whole pixels. PNG and JPEG are scaled to the device size with smoothing. Prepared pixels are kept and reused within a size limit.
- **Limits:** a side is at most 8192 pixels, an SVG file at most 4 MB, and a PNG or JPEG at most 64 MB. SVG is a static picture: text, scripts, animation and anything outside the file are left out.

A button shows an icon by having an `image` node in it, as it does any other content.

**Built-in icons.** hud includes about 200 common icons, which need no loading:

```json
{"type":"image","image":"hud.folder","color":"#374151"}
```

- Names starting with `hud.` are reserved for them, so `asset.load` and `asset.unload` refuse those. A name that hud does not have shows nothing, as any other.
- They come from Tabler Icons (MIT), a chosen part of it, drawn on a 24 by 24 grid. The names are hud's own and part of the protocol: once released, a name keeps its meaning even if its picture is redrawn.
- One list, `src/image/icons.txt`, gives each name its file and group. The build embeds the files from it, and `docs/Icons.md`, the reference for hosts with every picture and name, is generated from it. A test fails if that page is out of date.
- Only common icons belong in the set. A host loads anything else itself.

`image` decodes, draws, scales and keeps the pixels, and holds the built-in icons. `session` checks the message, and `app` reads the file. Decoding runs on the main thread until measurement shows that it needs the worker ([§5.3](#53-threads)).

## 9. Rendering

### 9.1 From tree to pixels

1. **Update:** apply queued messages and advance animations.
2. **Layout:** only for nodes marked as changed.
3. **Paint:** walk the visible nodes, adding their primitives to a flat **draw list**.
4. **Draw:** the backend groups the list into as few GPU calls as possible.

If nothing changed, none of this happens and hud sleeps until the OS or the host wakes it.

The draw list has very few item types: a rounded rectangle (with fill, gradient, border and shadow), a glyph, an image, and a nine-slice image that stretches without distorting its corners. Each item names the rounded area it is cut to. Two more entries mark the start and end of a group that is faded as one picture. Rounded shapes are computed mathematically in the shader, so they are smooth at any scale. One small shader handles everything. It is compiled when hud is built and embedded in the binary.

The CPU prepares every image at the exact size it is shown: an SVG is drawn to pixels and any other image is scaled ([§8.5](#85-images-and-icons)). An image item names its prepared pixels in a list that goes with the draw list, so neither renderer scales images or needs vector path support.

### 9.2 Graphics backends

| Backend | Used when | Notes |
|---|---|---|
| Vulkan | A working Vulkan driver is present | One backend and one shader for all platforms. Requires only Vulkan 1.1 and no optional features, to cover as many machines as possible. |
| Software | No usable Vulkan driver | Also the reference for tests. |

Using one graphics API means one GPU code path to write, test and debug. The cost is that Vulkan is not guaranteed to be present:

- **Windows** does not include Vulkan. It comes with the GPU maker's driver, so it is often missing in virtual machines, in remote sessions and on older GPUs.
- **Linux** usually has it through Mesa or the GPU maker's driver, but not on older GPUs.
- **macOS** never has it, so hud includes a driver that runs on Metal.

Some real users will therefore always run on the software renderer. It is a supported way to run hud, not an emergency mode. It redraws only the parts of the window that changed, and it is the main place assembly is used ([§12](#12-use-of-assembly)).

### 9.3 Vulkan on macOS

hud ships with **KosmicKrisp**, a Vulkan driver built on Apple's Metal 4. It is developed by LunarG as part of Mesa, conforms fully to Vulkan 1.4, and is the option Khronos recommends for macOS. Because it is fully conformant, the Vulkan backend needs no special cases for macOS.

KosmicKrisp requires macOS 26 and Apple silicon, which sets hud's minimum on macOS. hud is for new applications, so there are no existing users on older Macs to support. The older alternative, MoltenVK, covers those Macs but was deprecated by Khronos in November 2026.

**To prove early:** Mesa packages KosmicKrisp as a separate `.dylib`. Its build already produces a static library as an intermediate step, so compiling it into hud looks feasible, but this is not a packaged option. Milestone 1 includes a prototype. If it does not work well, the `.dylib` ships next to `hud` inside the application bundle, and macOS becomes the one platform with two files.

### 9.4 Choosing and switching at run time

At startup hud tries Vulkan and uses the software renderer if that fails. If the GPU is lost while running, through a driver update or laptop GPU switch, hud recreates the backend from its own data and falls back to software if it cannot. The host sees no interruption. A command-line option forces a specific backend for testing.

The choice is made per window, because many Windows drivers cannot present transparent windows through Vulkan. Where that is the case, a transparent window uses the software renderer while the application's other windows stay on the GPU.

## 10. Hardware abstraction layer (HAL)

The HAL is two small tables of C functions, one for the platform and one for graphics. Each backend fills in a table, and the rest of hud calls only through them.

**Platform:** event loop and wake-up, windows, displays and scale, pointer and keyboard, IME, clipboard, cursors, dialogs, system font lookup, user settings, accessibility bridge, time.

The platform also reads stdin, on a separate thread where the OS needs one, and delivers the bytes on the main thread as an event like any other.

**Events arrive through one function**, which `app` supplies when it starts the platform. This is the only exception to rule 4 in [§5.5](#55-module-boundaries), and exists because Windows takes over the event loop while a window is dragged or resized. The platform does not know what the function does.

With `--headless`, hud uses no platform and opens no windows. Everything else works, including `window.snapshot`. Automated tests run this way.

**Graphics:** create and destroy, resize, upload texture, draw a list, present, read back pixels.

Each platform has a known difficulty to plan for:

| Platform | Issue | Approach |
|---|---|---|
| Windows | Dragging or resizing a window takes over the event loop. | Keep processing and painting from inside the window's message handler. |
| macOS | AppKit is an Objective-C API. | Allow Objective-C files in the macOS folder only. |
| macOS | The Dock, menu and notifications take their name from an application bundle. | Document how to place hud inside the host's `.app`. Prototype early ([§16](#16-risks)). |
| Linux | Some Wayland desktops, including GNOME, do not draw title bars for applications. | hud draws its own title bar when needed. |
| Linux | Wayland does not let applications position their own windows or, in general, keep them on top. | Treat position and always-on-top as requests, and report what was granted. |
| Linux | There is no single native file dialog. | Use the desktop portal over D-Bus. |

Game-style overlays, with transparent, click-through, always-on-top windows, are window options on Windows, macOS and X11. They are not generally available on Wayland.

## 11. Memory and data

- **Arenas, not scattered allocations.** Temporary data for a frame comes from one block that is reset each frame. Drawing a steady frame performs no heap allocation.
- **Handles, not pointers.** Nodes, windows and assets are referred to by an index and a generation number. Using a removed item is detected instead of corrupting memory.
- **Compact storage.** Nodes live in contiguous arrays, with the data used by layout and painting kept together.
- **Bounded caches.** The glyph and image atlases have a size limit and evict what has not been used recently.

## 12. Use of assembly

Modern compilers do well on ordinary code, so assembly is used only where profiling shows a clear gain. The likely places are in the software renderer: filling, blending, and drawing glyph coverage.

- Every assembly routine has a plain C version that is always built and tested. Tests check that both give identical results.
- hud checks the CPU at startup and picks the best version: SSE2 or AVX2 on x86-64, NEON on arm64.
- Assembly is written in `.S` files built by Clang, so no separate assembler is needed.

## 13. Security

The host started hud and runs as the same user, so it is trusted to control the UI. The content it passes along, such as a downloaded image or font, may not be.

- All input is validated, with limits on size, depth and count.
- PNG and JPEG decoding uses Wuffs, which is designed to be memory-safe.
- SVG is accepted only as a static picture. Scripts, animation and references to other files or URLs are not supported.
- The JSON, font, image and SVG paths are fuzz-tested in CI.
- Release builds enable the compiler and OS hardening options on each platform. Tests run with memory and undefined-behaviour checkers.
- hud runs no scripts, loads no plugins and opens no network connections.
- Password fields never include their text in logs or accessibility data.

## 14. Performance targets

These are goals to test against, not measurements. The first milestones will confirm or revise them on a chosen reference machine.

| Measure | Target |
|---|---|
| Start to first visible frame | under 150 ms |
| Input to visible response | next display frame |
| CPU time per frame, 5,000 visible nodes, all repainted | under 2 ms |
| CPU use when nothing changes | 0%, with no timers running |
| Software renderer, typical update in a 1920×1080 window | under 16 ms |
| Binary size, Windows and Linux | under 5 MB |
| Binary size, macOS | set after the KosmicKrisp prototype, since the driver is included |

## 15. Third-party code

We do not rebuild what already works well and is well supported. The following are compiled in at pinned versions, so users have nothing extra to install.

| Library | Used for | Licence | Language |
|---|---|---|---|
| FreeType | Reading fonts and drawing glyphs | FreeType Licence | C |
| HarfBuzz | Turning text into positioned glyphs | Old MIT | C++, with a C API |
| SheenBidi and libunibreak | Right-to-left text and line breaking | Apache 2.0, zlib | C |
| Wuffs | PNG and JPEG decoding | Apache 2.0 | C |
| stb_image_write | PNG encoding | MIT or public domain | C |
| PlutoSVG, with PlutoVG | Drawing SVGs to pixels; both patched to bound hostile files | MIT | C |
| Tabler Icons, a selection | Built-in icons | MIT | SVG files |
| yyjson | JSON | MIT | C |
| volk | Finding and loading the Vulkan driver | MIT | C |
| KosmicKrisp, from Mesa (macOS only) | Running Vulkan on Metal | MIT | Mainly C |

The Inter and JetBrains Mono fonts are embedded under the SIL Open Font Licence 1.1. These licences are compatible with hud's Apache 2.0 licence.

Points to note:

- **HarfBuzz is C++.** `kb_text_shape.h` is a promising pure C alternative that would also replace SheenBidi and libunibreak. However, it has no support for Apple's AAT font tables, which many macOS system fonts depend on for complex scripts, and it is much younger. HarfBuzz can be built without needing the C++ runtime library. All text code sits behind one internal interface, so this can be revisited.
- **Wuffs JPEG support is only in the 0.4 pre-release series.** The latest stable version, 0.3, has PNG but not JPEG. We would pin a specific 0.4 release.
- **PlutoSVG is young (0.0.x) but active.** The better-known NanoSVG states that it is no longer actively maintained. PlutoSVG also connects to FreeType to draw SVG-based emoji fonts.

## 16. Risks

| Risk | Why it matters | Response |
|---|---|---|
| macOS application identity | Two processes make one application. The Dock icon, menu name and permissions may appear under hud rather than the host. | Prototype in milestone 1, before building on it. |
| Focus and taskbar grouping | Windows restricts which process may take focus, and each OS groups windows differently. | `hud.initialize` carries the application identity from the start. Test in milestone 1. |
| IME and text editing | Easy to underestimate, and differs on every OS. | Give it its own milestone, tested by people who use it daily. |
| Accessibility on three OSs | Large APIs with little shared design. | Build the tree early and deliver one OS at a time. |
| Vulkan availability and startup time | Some machines have no driver, and loading a driver counts towards the startup target. | Keep the software renderer at full quality. Measure both on real machines in milestone 3. |
| Embedding KosmicKrisp | Compiling it into hud is not a packaged option, and its build depends on Mesa's tools. | Prototype in milestone 1. Fall back to shipping its `.dylib` alongside hud. Pin the Mesa version. |
| Scope growth | UI toolkits expand without limit. | Add a node type or property only when a real application needs it. |

## 17. Source layout and build

```
docs/            design and protocol documentation
src/
  main.c         startup and shutdown
  app/  session/
  layout/  widgets/  primitives/     one file per type (public)
  input/  animation/  paint/  access/
  state/  store/  style/  text/  image/  protocol/
  base/
  hal/
    hal.h        the two function tables
    win32/  macos/  linux/
    vulkan/  software/
assets/          default styles, shaders
third_party/     pinned library sources, and the default font
tests/           unit, protocol, image and fuzz tests
examples/        small host programs
```

Each folder under `src/`, other than `hal/`, is one module from [§5.5](#55-module-boundaries).

- **Language:** C11, with assembly and macOS Objective-C as described above.
- **Build:** CMake with Clang on all platforms, so there is one compiler to support. Shaders are compiled to SPIR-V during the build.
- **Releases:** tagged `vMAJOR.MINOR.PATCH`, with signed Windows and macOS binaries.

## 18. Testing

hud reads text and draws pixels, which makes it easy to test automatically.

- **Unit tests:** each module is tested on its own, linked only with the modules it may use.
- **Image tests:** a recorded session ends with `window.snapshot`, which always draws with the software renderer, and the PNG in the reply is compared with a saved one. It needs no display or GPU, so it runs on any CI machine.
- **GPU tests:** the Vulkan backend is compared with the software renderer, allowing a small tolerance.
- **Protocol tests:** recorded input is replayed and the replies and events are checked. A user's recorded session can become a regression test.
- **Scaling tests:** image tests run at 100%, 125%, 150% and 200%.
- **Spacing tests:** each layout and widget is checked with no spacing set, to confirm the defaults in [§7.2](#72-measuring-and-arranging), and with both set to 0.
- **CI** builds and tests Windows, macOS and Linux on every change.

## 19. Milestones

Each milestone ends with something that runs on all three platforms. Starting with the software renderer proves the HAL on every OS before any GPU work.

1. **Skeleton.** Windows open on all three platforms and show coloured boxes described over stdin. Includes the `row`, `column` and `panel` layouts with default spacing, clicks, headless image tests, CI, and prototypes for application identity and for embedding KosmicKrisp.
2. **Surfaces, text, images and styles.** First, so that nothing is rebuilt later: spacing by type, clipping, sections, elevation and shadows, title bars drawn by the view, resizable sections, opacity, sections that open, drag and drop, and transparent windows. Then image and SVG loading, font import and fallback, complex scripts, style inheritance and import, themes, views loaded by name, and full scaling support.
3. **GPU rendering.** The Vulkan backend on all three platforms, with run-time switching. First check against the performance targets.
4. **Interaction.** Focus, scrolling, lists, popups, menus, text fields with IME, clipboard, and animation.
5. **Desktop integration.** Accessibility, dialogs and the macOS menu bar.
6. **Version 1.0.** Fuzzing, profiling, assembly where it helps, protocol documentation, and example hosts in Rust and Go.
