<div align="center">

# qt_PicRope · PicRope (Qt Rebuild)
English | [简体中文](README.md)

[![GitHub release](https://img.shields.io/github/v/release/2058763315/qt_PicRope?label=release)](https://github.com/2058763315/qt_PicRope/releases)
[![License](https://img.shields.io/github/license/2058763315/qt_PicRope)](https://github.com/2058763315/qt_PicRope/blob/main/LICENSE.md)

</div>

> **Qt secondary-development version**, based on [PicRope](https://github.com/Renly1994/PicRope) by [Renly1994](https://github.com/Renly1994) — a Windows screenshot staging and desktop-pin tool. This repository rebuilds and extends the original **C# / WPF** project in **C++ / Qt Widgets**.

**PicRope (图绳)** is a Windows screenshot staging and desktop-pin tool. It automatically collects screenshots onto a "rope" along the top edge of the screen: move the mouse to the top to expand it, and it collapses when the mouse leaves. Click an image to copy it, then drag it into chat windows, documents or any other target app; double-click to open it in the built-in viewer. It is handy for writing docs, making tutorials and organizing reference images.

<div align="center">
<img src="docs/rope-demo.png" alt="PicRope interface preview" width="100%">
</div>

---

## 1. Origin

- **Upstream repository (original)**： <https://github.com/Renly1994/PicRope> (Windows screenshot staging and desktop-pin tool, C#/WPF)
- **This repository (Qt secondary development)**： <https://github.com/2058763315/qt_PicRope>
- **Positioning**： a Qt secondary-development version of the author's C#/WPF implementation, rewritten in C++17, with UI and interactions aligned to the original and reusing its feature design (screenshot collection, rope, basket, text notes, built-in viewer, tray, multi-monitor, UI language and themes).
- Comments at the top of each source file state the mapping to the original module (e.g. `app.h ↔ App.cs DesktopController`, `ui/shelf.h ↔ ShelfWindow`, `core/gallery.h ↔ Gallery`), making it easy to compare against the original design.
- The in-app update check is based on this repository's GitHub Releases (`2058763315/qt_PicRope`).
- **License**： GNU General Public License v3.0; the full text is in `LICENSE.md`.

---

## 2. Features

| Feature | Description |
| --- | --- |
| **Screenshot collection** | Automatically scans the Windows Screenshots folder for new images; also supports clipboard images and text, plus manual import |
| **Rope staging** | New images go onto the rope (up to 50 most recent) or into the image basket according to the "auto-hang" switch; cards overlap automatically to fit the visible width when there are many; configurable show delay after touching the top edge (Immediate / 0.2 / 0.3 / 0.5 / 0.8 s, default 0.3 s) and auto-hide delay after the pointer leaves (Immediate / 0.3 / 0.8 / 1.2 / 1.5 s / Never) |
| **Copy & drag** | Click an image to copy it and drag it into a target app (drag copies only); right-click to "take off the rope" or batch take-off |
| **Built-in viewer** | Double-click opens the built-in viewer: switch among images in the same folder with ← / →, zoom with the wheel, press `0` to reset zoom, close with Esc; the bottom bar shows the file name, zoom and index |
| **Image basket** | Fixed 6 per row; search by file name, with configurable return-to-top or keep-selection behavior when search is cleared; favorite/unfavorite items (including multi-select batches), filter to favorites and show yellow star markers; right-click to rename, open the containing folder, "copy to clipboard", "open with the system editor", "hang on rope / take off rope", "delete"; double-click preview, rubber-band or Ctrl/Shift multi-select |
| **Text notes** | Collects clipboard text (called "text envelope" in the original); supports search (with configurable return-to-top or keep-selection behavior when cleared), full-text view, copy, multi-delete, favorite/unfavorite (including batches) and a favorites-only mode with yellow star markers, preserving original line breaks and indentation |
| **Settings** | Opened from the tray "Settings…", centered on screen; two columns — left navigation switches among six independent pages: **Features / Shortcuts / Appearance / Data / Other / About**, each with its own scrolling; Features includes text rendering, search-clearing behavior and show/hide delays; Shortcuts lists every shortcut, with both show/hide rope and region capture editable; About provides the project link |
| **UI language** | Follow system (default) / Simplified Chinese / English; follow system picks Chinese for Chinese locales and English otherwise, applied by an automatic restart; English strings are loaded from Qt translation files (`translations/PicRope_en.qm`) |
| **Custom hotkeys** | Both global hotkeys can be changed: show/hide rope (default `Ctrl+Alt+T`) and region capture (default `Ctrl+Alt+S`); they must include Ctrl/Alt/Shift/Win, and a failed registration is reported and rolls back automatically |
| **Appearance tuning** | Theme follow system / light / dark (applied immediately, every window and tray menu adapts to dark), accent color (6 presets, or expand "Custom" to adjust hue / saturation / brightness — applied and saved live, syncing buttons, selected items, the settings sidebar and the tray menu), text rendering smooth / sharp; card size small / medium / large and rope opacity 20%–100% — segmented choices, applied immediately |
| **Auto cleanup** | A switch under Settings → Features; separate limits for images (rope + basket combined, 200 by default) and text notes (500 by default), oldest entries removed once exceeded; lowering a limit below the current count asks for confirmation first |
| **Data management** | Export / import a data backup (Zip with settings, images and text notes; both run asynchronously, with inline progress and result for export), storage usage report (click to expand the breakdown, scanned asynchronously for images / text notes / config and other / total), open the data folder |
| **Launch at startup** | A switch in Settings that writes the current user's registry Run key; the auto-start option ticked in the installer wizard is reflected here as well |
| **In-app update** | Silently checks the latest GitHub release after startup; when a new version is found it asks, then automatically downloads the installer and launches it (auto check can be disabled in Settings) |
| **Region capture** | Built-in multi-monitor region capture and annotation tools; default shortcut `Ctrl + Alt + S`, customizable in Settings; hovering detects and highlights a window, clicking confirms the whole window, and pressing and dragging creates a custom region; supports selection moving and eight-direction resizing, rectangle / ellipse / arrow / freehand pen / mosaic / text annotations, undo/redo, saving and screen pinning; also available from tray "More → Region capture…" |
| **Tray control** | Show/hide, Image basket…, Text notes…, auto pop-up rope, clipboard image/text collection switches, auto-hang new images, Settings, More (region capture / open collection folder / clear the rope keeping files), Exit |
| **Multi-monitor** | Monitor selection (follow mouse or fixed), panels shown on the monitor under the cursor, auto-collapse at the top, click-through |

---

## 3. Project Structure

### 3.1 Directory layout

```
qt_PicRope/
├── main.cpp              Entry: font (system size +2px), single-instance lock, state loading,
│                         UI translation by setting, light/dark mode init, start controller
├── app.h / app.cpp       Desktop controller (AppController): assembles modules, handles
│                         actions, listens to clipboard, binds tray/settings/hotkeys, update scheduling
├── system/               Windows platform capability wrappers
│   ├── win32.h/.cpp      Global hotkey (RegisterHotKey, custom combinations), monitor info,
│   │                     topmost/click-through window, cursor position, foreground-window detection,
│   │                     top-level window detection under the capture cursor and high-DPI coordinate conversion
│   └── clipboard.h/.cpp  Clipboard read/write: image, text, file references, own-format marker
├── core/                 Core business logic
│   ├── state.h/.cpp      State persistence: settings, UI language, light/dark mode, accent color,
│   │                     text rendering, card size, opacity, show/hide delays, search-clearing behavior,
│   │                     global hotkeys, auto-cleanup switch and image/text limits, rope and collection paths,
│   │                     image/text favorite states in data/state.json
│   ├── image.h/.cpp      Image read/validation, thumbnail generation, pixel fingerprint (dedup)
│   ├── gallery.h/.cpp    Collection management: rope items + collected list and image favorites,
│   │                     shared items managed with QSharedPointer
│   ├── texts.h/.cpp      Text notes data source and favorite states
│   ├── capture.h/.cpp    Capture pipeline: folder scan, clipboard collection, dedup,
│   │                     manual import, inbox copy management
│   └── updater.h/.cpp    Update check: request latest GitHub release, version compare,
│                         download installer (Qt Network)
├── ui/                   UI layer
│   ├── themes.h/.cpp     Five themes (Classic Silver / Linen / Porcelain / Soft Color / Graphite),
│   │                     plus UiMode light/dark (follow system / light / dark) and Accent colors
│   ├── shelf.h/.cpp      Rope main window: topmost transparent strip, auto expand/collapse at
│   │                     the edge, click-through areas, card overlap layout, size/opacity/show/hide delays
│   ├── card.h/.cpp       Single image card: click to copy, double-click to open, long-press to edit,
│   │                     context menu, drag
│   ├── viewer.h/.cpp     Built-in viewer: ←/→ browsing, wheel zoom, 0 to reset, drag pan
│   ├── panels.h/.cpp     Image basket + text notes (rounded borderless panels, favorites-only mode)
│   ├── settings.h/.cpp   Settings: Features / Shortcuts / Appearance / Data / Other / About
│   │                     as six independent pages (left navigation, separate scrolling per page)
│   ├── screenshot.h/.cpp Multi-monitor region capture and annotations: window detection,
│   │                     custom selection, selection adjustment, undo/redo, saving and screen pinning
│   └── tray.h/.cpp       System tray menu and switches
├── docs/                 Project website (static, can be hosted on GitHub Pages)
│   ├── index.html        Home page: feature overview and download entry
│   ├── guide.html        User guide: installer/portable, operations
│   ├── style.css         Site styles
│   ├── site.js           Page interactions
│   └── i18n.js           Chinese/English copy and language switch
├── LICENSE.md            License (GNU GPL v3.0)
├── resources.qrc         Resource manifest (app.ico)
├── app.ico               Application icon
├── translations/         UI translations (Qt Linguist project)
│   ├── PicRope_en.ts     English translation source
│   ├── PicRope_en.qm     Compiled translation loaded at runtime
│   └── qtbase_zh_CN.qm   Qt base-module Chinese translation (copied next to the binary for standard buttons)
└── qt_PicRope.pro        qmake project file (core/gui/widgets/network, TRANSLATIONS, .qm copy)
```

### 3.2 Three-layer architecture

| Layer | Directory | Responsibility | Typical types |
| --- | --- | --- | --- |
| System layer | `system/` | Interacts with Windows capabilities: hotkeys, monitors, clipboard, window effects and window detection | `Win32`、`Clip`、`SystemEvents` |
| Core layer | `core/` | UI-independent business logic and data: state, collection, capture, dedup, update | `StateStore`、`Gallery`、`TextCollection`、`CapturePipeline`、`ImageContent`、`UpdateChecker` |
| UI layer | `ui/` | All visible windows and widgets, interactions and appearance | `ShelfWindow`、`ShotCard`、`ImageViewer`、`PanelWindow`、`BasketWindow`、`TextsWindow`、`ScreenshotOverlay`、`SettingsDialog`、`TrayController` |

- **Dependency direction**：`ui → core → system`; `core` does not depend on the UI, which keeps it reusable and testable.
- **Assembly hub**：`AppController` (`app.cpp`) glues the three layers together — it owns the module instances, wires "UI action → business handling" through signals/slots, and listens to the system clipboard, global hotkeys and update results.

### 3.3 Key design points

- **Shared item model**：`Gallery` uses `QSharedPointer<CaptureItem>` so the "rope" and "collected" lists share the same objects; cards and the built-in viewer can safely extend an item's lifetime, avoiding dangling pointers.
- **Clipboard echo prevention**：images written back to the clipboard carry a "PicRope own format" marker, so the collector skips its own writes; a pixel fingerprint (sampled SHA-256) is used for image deduplication.
- **Atomic persistence**：`state.json` is written atomically with `QSaveFile`; every image is copied into the `data/Captures` inbox next to the program.
- **Card overlap layout**：the rope lays cards out with overlap as needed within the container width (each card advances by a bounded distance), so the whole row fits the visible width without horizontal scrolling; changing card size recomputes the rope height.
- **Built-in viewer**：`ImageViewer` is a fixed-size window that browses images in the same folder in order, zooms with the wheel, resets with `0`, pans when zoomed, and shows the file name, zoom and index in its bottom bar.
- **Panel pre-creation & multi-monitor placement**：the basket / text notes panels are pre-created while idle after startup (with native handles pre-created); when shown, they anchor to the rope tool dock if it is on the monitor under the cursor, otherwise to that monitor's top-right corner.
- **Region capture & window detection**：`ScreenshotOverlay` creates, moves and resizes selections in eight directions across the multi-monitor virtual desktop, with annotations, undo/redo, saving and screen pinning; before a selection is confirmed, `Win32::topLevelWindowAt` detects the top-level window under the cursor and converts its rectangle into Qt logical coordinates for high-DPI displays. Clicking confirms the whole window, while dragging switches to a custom region.
- **Custom hotkeys with rollback**：the Qt key combinations for show/hide rope and region capture are mapped separately to Win32 modifiers and virtual key codes, accepting only combinations with modifiers; if registration fails it warns and rolls back to the last working hotkey, so Settings never shows a shortcut that cannot actually trigger its function.
- **UI language**：the UI language is stored as `Language` in `state.json` (default `system`, following the OS locale — `zh_CN` for Chinese, `en` otherwise); at startup, if it is `en`, a `QTranslator` loads `translations/PicRope_en.qm` next to the program, while a Chinese UI loads `translations/qtbase_zh_CN.qm` so QMessageBox standard buttons read "Yes / No / OK" in Chinese (Qt 6 keeps widget translations in the qtbase module); switching the language in Settings restarts the app automatically.
- **Light/dark mode, accent color & text rendering**：`UiMode` offers follow system / light / dark (follow system reads the Windows app mode); windows, self-drawn cards, menus and dialogs pick colors per mode. `Accent` supplies the theme color plus strong / soft-selection / selected-text variants used by buttons, list selection and hover, the settings sidebar and the tray menu, deriving contrast colors for light and dark modes automatically. Both refresh the whole UI immediately when changed in Settings, no restart; text rendering has two levels — "smooth" (default, no hinting + grayscale antialiasing) and "sharp" (full hinting, strokes snapped to pixels) — applied instantly.
- **Auto cleanup & limits**：once enabled under Settings → Features, images are counted across the rope + basket and text notes by count; when a limit is exceeded the oldest entries are removed first (own copies in the inbox go to the Recycle Bin). Lowering a limit below the current count asks for confirmation first, and the actual trimming happens on the next add/remove.
- **Settings layout**：a fixed-size window split into two columns — left navigation switches directly among six independent Settings pages, while the right-side `QStackedWidget` shows one page at a time and each page has its own scroll area; changing light/dark mode preserves the current page, window position and scroll position.
- **Data backup & restore**：export / import run asynchronously through the system PowerShell, packing or extracting the Zip; export shows progress from the growing zip and reports the result inline (no dialog); import overwrites current settings and data and prompts for a restart; "restore default settings" (under Other) only resets settings and keeps images, text notes, favorite states and collected files.
- **Storage usage**：Settings → Data scans the `data/` folder on demand and asynchronously, breaking down images, text notes, config and other, plus the total; with auto cleanup on it also shows current counts and limits.
- **Launch at startup**：the Settings switch reads/writes the current user's registry key `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`; installer and portable builds share the same state.
- **In-app update**：`UpdateChecker` requests this repository's latest release JSON, compares versions segment by segment, prefers an exe whose asset name contains `Setup`, downloads it to a temp folder and then launches the installer; it checks silently about 4 seconds after startup (controlled by `autoCheckUpdate`, enabled by default).
- **Single instance & fault tolerance**：`QLockFile` guarantees a single instance and stale locks left by a crash can be cleaned up; startup failures are written to `data/error.log`.

---

## 4. Build & Run

**Requirements**

- Qt 6 (**Widgets + Network** modules), a C++17 compiler (MSVC or MinGW; MSVC is built with `/utf-8`)
- Windows 10 / 11 64-bit
- Building the English UI needs Qt Linguist tools (`lrelease`) to generate `.qm` (a ready-made `PicRope_en.qm` is already included)

**Build steps**

```bash
# Open qt_PicRope.pro in Qt Creator, pick a kit and build/run; or build from the command line:
qmake qt_PicRope.pro
make          # MinGW: mingw32-make; MSVC: nmake / jom
```

**Translations**

- The English UI is compiled from `translations/PicRope_en.ts` into `PicRope_en.qm` (`lrelease PicRope_en.ts`).
- The project configures `TRANSLATIONS` and a post-build copy step: the `.qm` is copied to `translations/` next to the build output and loaded at runtime according to the `Language` setting; without the `.qm` the UI falls back to the default Chinese UI.
- Qt's base-module `qtbase_zh_CN.qm` is also copied to `translations/` next to the build output, so standard dialog buttons (QMessageBox etc.) show Chinese text.

**Runtime directory layout**

- State & settings：`data/state.json` next to the program (settings, light/dark mode, accent color, text rendering, UI language, card size, opacity, show/hide delays, search-clearing behavior, rope and region-capture hotkeys, auto-cleanup switch and image/text limits, rope and collection paths, image/text favorite states, text notes)
- Image inbox：`data/Captures/` next to the program (copies of collected and manually imported images)
- UI translation：`translations/PicRope_en.qm` and `translations/qtbase_zh_CN.qm` next to the program
- Error log：`data/error.log` (hotkey registration failures, update errors, etc.)

**Release, website & update**

- Windows installers (`*Setup*.exe`) are published via GitHub Releases; the in-app updater reads that release and launches the installer after download.
- `docs/` is the accompanying project website (home page + user guide, Chinese/English switch); it is fully static and can be hosted directly, e.g. on GitHub Pages.

**Shortcuts & operations**

| Operation | How |
| --- | --- |
| Show / hide the rope | Default `Ctrl+Alt+T` (changeable in Settings → Shortcuts), or click the tray icon |
| Region capture | `Ctrl + Alt + S` (default, customizable in the app; also available from tray "More → Region capture…"); hovering detects a window, clicking confirms the whole window, and pressing and dragging creates a custom region; includes selection adjustment, annotations, undo/redo, saving, and screen pinning; completed captures go to the clipboard and are collected according to settings |
| Open an image | Double-click a card to use the built-in viewer (← / → in the same folder, wheel zoom, `0` to reset, Esc to close) |
| Copy / edit | Click to copy; long-press or right-click → "Edit" (system default image editor) |
| Image basket | Fixed 6 per row; search by name (return to top or keep selection when cleared), favorite/batch-favorite and enter favorites-only mode, right-click rename, open folder, copy to clipboard, open with the system editor, hang/take off the rope, double-click preview, rubber-band or Ctrl/Shift multi-select, delete |
| Text notes | Search (return to top or keep selection when cleared), full-text view, copy, rubber-band multi-select, favorite/batch-favorite and enter favorites-only mode, "delete selected" |
| Settings / theme / language | Tray "Settings…" or the gear button on the rope tool dock; switch among the six independent pages from the left navigation; switch light/dark mode (follow system / light / dark, applied instantly), pick an accent color (presets or custom), set text rendering (smooth / sharp), adjust card size / opacity / show and hide delays, configure search-clearing behavior, change the rope and region-capture hotkeys, enable auto cleanup and set limits, and switch the UI language (follow system / Chinese / English, a language change restarts the app) |
| Data management | Settings → Data: check storage usage (press "Scan"), export/import a backup (asynchronous, progress shown inline); Settings → Other: restore default settings |
| Tray management | Show/hide, Image basket…, Text notes…, auto pop-up rope (persisted), clipboard image/text collection switches, auto-hang, Settings, under "More": region capture / open collection folder / clear the rope (keeping files), Exit |
