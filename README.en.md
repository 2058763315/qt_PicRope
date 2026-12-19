<div align="center">

# qt_PicRope · PicRope (Qt Rebuild)
English | [简体中文](README.md)

[![GitHub release](https://img.shields.io/github/v/release/2058763315/qt_PicRope?label=release)](https://github.com/2058763315/qt_PicRope/releases)
[![License](https://img.shields.io/github/license/2058763315/qt_PicRope)](https://github.com/2058763315/qt_PicRope/blob/main/LICENSE.md)

</div>

> **Qt secondary-development version**, based on [PicRope](https://github.com/Renly1994/PicRope) by [Renly1994](https://github.com/Renly1994) — a Windows screenshot staging and desktop-pin tool. This repository rebuilds and extends the original **C# / WPF** project in **C++ / Qt Widgets**.

**PicRope (图绳)** is a Windows screenshot staging and screen recording tool. It automatically collects screenshots onto a "rope" along the top edge of the screen: move the mouse to the top to expand it, and it collapses when the mouse leaves. Click an image to copy it, then drag it into chat windows, documents or any other target app; double-click to open it in the built-in viewer. It also includes region capture with annotations, long screenshots, OCR and translation, built-in screen recording and the recording roll — handy for writing docs, making tutorials and organizing reference images.

<div align="center">
<img src="docs/rope-demo.png" alt="PicRope interface preview" width="100%">
</div>

---

## 1. Origin

- **Upstream repository (original)**： <https://github.com/Renly1994/PicRope> (Windows screenshot staging and desktop-pin tool, C#/WPF)
- **This repository (Qt secondary development)**： <https://github.com/2058763315/qt_PicRope>
- **Positioning**： a Qt secondary-development version of the author's C#/WPF implementation, rewritten in C++17, with UI and interactions aligned to the original and reusing its feature design (screenshot collection, rope, basket, text notes, built-in viewer, tray, multi-monitor, UI language and themes), extended with region capture and annotations, long screenshots, OCR and translation, built-in screen recording and the recording roll.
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
| **Recording roll** | The rope's right-hand menu provides a Recording roll entry between Text notes and Settings (with a count badge), and the tray menu adds Recording roll…; the panel matches the image basket: six thumbnails per row with room always reserved for the scroll bar, each video's first frame decoded as its cover (center-cropped to a rounded square with a play badge); supports file-name search, drag box-selection and Ctrl/Shift multi-select, double-click to play, right-click Favorite / Unfavorite (batch on selection) / Play / Show in folder / Delete (move to Recycle Bin); favorited videos show a yellow star and a View favorites / Exit favorites toggle shows favorites only; the bottom bar shows total count, disk usage and selection count |
| **Settings** | Opened from the tray "Settings…", centered on screen; two columns — left navigation switches among eight independent pages: **Features / Recording / Text tools / Shortcuts / Appearance / Data / Other / About**, each with its own scrolling; Features includes hang images on the rope (auto-hang and hover preview as second-level switches), Rope menu (Default / Custom / Hide all with Image basket / Text notes / Recording roll / Settings / Color picker, at most four enabled), top-edge pop-up, clipboard collection, UI language, launch at login, auto-clean, text rendering, search-clearing behavior and show/hide delays; all binary check boxes use theme-colored sliding switches; Recording includes frame rate, quality, mouse cursor, system audio, microphone and save location; Text tools includes recognition language and translation service (built-in Baidu Translate or your own DeepL API Key); Shortcuts lists every shortcut with rope, region capture and recording hotkeys editable; About provides the project link |
| **UI language** | Follow system (default) / Simplified Chinese / English; follow system picks Chinese for Chinese locales and English otherwise, applied by an automatic restart; English strings are loaded from Qt translation files (`translations/PicRope_en.qm`) |
| **Custom hotkeys** | Three global hotkeys can be changed: show/hide rope (default `Ctrl+Alt+T`), region capture (default `Ctrl+Alt+S`) and recording (default `Ctrl+Alt+R`); they must include Ctrl/Alt/Shift/Win, and a failed registration is reported and rolls back automatically |
| **Appearance tuning** | Theme follow system / light / dark (applied immediately, every window and tray menu adapts to dark), accent color (6 presets, or expand "Custom" to adjust hue / saturation / brightness — applied and saved live, syncing buttons, selected items, the settings sidebar and the tray menu), text rendering smooth / sharp; card size small / medium / large and rope opacity 20%–100% — segmented choices, applied immediately |
| **Auto cleanup** | A switch under Settings → Features; separate limits for images (rope + basket combined, 200 by default), text notes (500 by default) and the recording roll (100 by default); when over a limit the oldest non-favorites are removed first and favorites are deleted last; lowering a limit below the current count asks for confirmation first, and lowering the recording limit cleans up right away |
| **Data management** | Export / import a data backup (Zip with settings and data folder contents; both run asynchronously, with inline progress and result for export), storage usage report (click to expand the breakdown, scanned asynchronously for image basket / text notes / recording roll / config and other, also showing counts and limits when auto cleanup is on), open the data folder; maintenance actions clear unrelated images, clear unrelated videos, clear image basket, clear text notes and clear recording roll (Clear unrelated images / videos only removes images or videos not managed by the app that were placed in the corresponding folder by moving, copying or other means); restore default settings under Other keeps images, image favorites, text notes and recording favorites |
| **Launch at startup** | A switch in Settings that writes the current user's registry Run key; the auto-start option ticked in the installer wizard is reflected here as well |
| **In-app update** | Silently checks the latest GitHub release after startup; when a new version is found it asks, then automatically downloads the installer and launches it (auto check can be disabled in Settings) |
| **Region capture** | Built-in multi-monitor region capture and annotation tools; default shortcut `Ctrl + Alt + S`, customizable in Settings; hovering detects and highlights a window, clicking confirms the whole window, and pressing and dragging creates a custom region; supports selection moving and eight-direction resizing, rectangle / ellipse / arrow / freehand pen / mosaic / text annotations (all draggable after drawing — hold inside or on a line with Select, or on the same kind of annotation's outline in the drawing tool), undo/redo, saving and screen pinning; the toolbar also offers long screenshots (auto-stitch while scrolling a window) and OCR / translation; also available from tray "More → Region capture…" |
| **Long screenshots** | After confirming the selection, scroll the window to stitch automatically; a frame sits outside the selection with a live preview on the right; anchoring on the stitched image keeps fast scrolling aligned |
| **OCR & translation** | Recognizes text in the selection and translates it, showing the original and translation side by side; recognition uses the engine built into Windows, fully offline, with Auto / Chinese / English modes and automatic English engine selection for pure-English content; translation uses the built-in Baidu Translate API with bundled credentials by default, or can switch to DeepL with your own API Key under Settings → Text tools; both providers support Test translation |
| **Built-in recording** | Default shortcut `Ctrl + Alt + R`, customizable in Settings; press again while recording to stop. Supports a window, custom region or the full screen, with dragging and eight-direction resizing; frames come from DXGI Desktop Duplication and are encoded as H.264 through Media Foundation preferring GPU hardware encoding, only encoding changed frames in MP4; records system audio (WASAPI speaker loopback, following the default playback device) and microphone mixed into one AAC track; the floating bar offers elapsed time, pause/resume, cancel (discards and deletes the recording) and stop, and neither the bar nor the frame is captured; cancelling, success and failure raise no system notifications or tray balloons, while failures still show an error dialog |
| **Tray control** | Show/hide, Image basket…, Text notes…, Recording roll…, auto pop-up rope, clipboard image/text collection switches, auto-hang new images, Settings…, More (Region capture… / Start recording… / Open collection folder / Clear the rope keeping files), Exit |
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
│   ├── clipboard.h/.cpp  Clipboard read/write: image, text, file references, own-format marker
│   ├── ocr.h/.cpp        OCR: calls the OCR engine built into Windows (fully offline)
│   ├── screencapture.h/.cpp Screen capture: DXGI Desktop Duplication
│   ├── audiocapture.h/.cpp  Audio capture: WASAPI system loopback and microphone enumeration / per-device capture
│   └── comptr.h          COM smart pointer wrapper
├── core/                 Core business logic
│   ├── state.h/.cpp      State persistence: settings, UI language, light/dark mode, accent color,
│   │                     text rendering, card size, opacity, show/hide delays, search-clearing behavior,
│   │                     global hotkeys (rope / capture / record), recording options (fps / quality / cursor /
│   │                     system audio / microphone / save folder), rope menu visibility, auto-cleanup switch and
│   │                     image/text/recording limits, OCR language, translation service and credentials,
│   │                     rope and collection paths, image/text/recording favorite states in data/state.json
│   ├── image.h/.cpp      Image read/validation, thumbnail generation, pixel fingerprint (dedup)
│   ├── gallery.h/.cpp    Collection management: rope items + collected list and image favorites,
│   │                     shared items managed with QSharedPointer
│   ├── texts.h/.cpp      Text notes data source and favorite states
│   ├── capture.h/.cpp    Capture pipeline: folder scan, clipboard collection, dedup,
│   │                     manual import, inbox copy management
│   ├── recorder.h/.cpp   Screen recording: DXGI Desktop Duplication capture + Media Foundation H.264 / AAC MP4 output
│   ├── translate.h/.cpp  Online translation: built-in Baidu Translate and DeepL API (per-provider credentials, chunked requests)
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
│   ├── panels.h/.cpp     Image basket + text notes + recording roll (rounded borderless panels, favorites-only mode, first-frame thumbnails)
│   ├── record.h/.cpp     Recording UI: selection toolbar (window / region / full screen, audio toggles), floating bar, recording frame
│   ├── texttools.h/.cpp  OCR and translation result window (original / translation side by side)
│   ├── settings.h/.cpp   Settings: Features / Recording / Text tools / Shortcuts / Appearance / Data / Other / About
│   │                     as eight independent pages (left navigation, separate scrolling per page)
│   ├── screenshot.h/.cpp Multi-monitor region capture and annotations: window detection,
│   │                     custom selection, selection adjustment, draggable annotations, undo/redo,
│   │                     long screenshots, OCR/translation entry, saving and screen pinning
│   └── tray.h/.cpp       System tray menu and switches
├── docs/                 Project website (static, can be hosted on GitHub Pages)
│   ├── index.html        Home page: feature overview and download entry
│   ├── guide.html        User guide: installer/portable, operations
│   ├── style.css         Site styles
│   ├── site.js           Page interactions
│   └── i18n.js           Chinese/English copy and language switch
├── update-log/           Release notes per version (v1.0.0 – v1.2.0, Chinese and English)
├── build.bat             Release build script (lrelease + qmake + mingw32-make)
├── package.ps1           Packaging script (installer and portable build)
├── installer/            Installer build scripts (NSIS)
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
| System layer | `system/` | Interacts with Windows capabilities: hotkeys, monitors, clipboard, window effects and window detection, OCR, screen and audio capture | `Win32`、`Clip`、`SystemEvents`、`Ocr`、`ScreenCapture`、`AudioCapture` |
| Core layer | `core/` | UI-independent business logic and data: state, collection, capture, dedup, recording encoder, translation, update | `StateStore`、`Gallery`、`TextCollection`、`CapturePipeline`、`ImageContent`、`Recorder`、`Translator`、`UpdateChecker` |
| UI layer | `ui/` | All visible windows and widgets, interactions and appearance | `ShelfWindow`、`ShotCard`、`ImageViewer`、`PanelWindow`、`BasketWindow`、`TextsWindow`、`RecordingsWindow`、`RecordOverlay`、`RecordBar`、`ScreenshotOverlay`、`TextToolsWindow`、`SettingsDialog`、`TrayController` |

- **Dependency direction**：`ui → core → system`; `core` does not depend on the UI, which keeps it reusable and testable.
- **Assembly hub**：`AppController` (`app.cpp`) glues the three layers together — it owns the module instances, wires "UI action → business handling" through signals/slots, and listens to the system clipboard, global hotkeys and update results.

### 3.3 Key design points

- **Shared item model**：`Gallery` uses `QSharedPointer<CaptureItem>` so the "rope" and "collected" lists share the same objects; cards and the built-in viewer can safely extend an item's lifetime, avoiding dangling pointers.
- **Clipboard echo prevention**：images written back to the clipboard carry a "PicRope own format" marker, so the collector skips its own writes; a pixel fingerprint (sampled SHA-256) is used for image deduplication.
- **Atomic persistence**：`state.json` is written atomically with `QSaveFile`; every image is copied into the `data/Captures` inbox next to the program.
- **Card overlap layout**：the rope lays cards out with overlap as needed within the container width (each card advances by a bounded distance), so the whole row fits the visible width without horizontal scrolling; changing card size recomputes the rope height.
- **Built-in viewer**：`ImageViewer` is a fixed-size window that browses images in the same folder in order, zooms with the wheel, resets with `0`, pans when zoomed, and shows the file name, zoom and index in its bottom bar.
- **Panel pre-creation & multi-monitor placement**：the image basket, text notes and recording roll panels are pre-created while idle after startup (with native handles pre-created); when shown, they anchor to the rope tool dock if it is on the monitor under the cursor, otherwise to that monitor's top-right corner; only one panel is shown at a time.
- **Region capture, long screenshots & text tools**：`ScreenshotOverlay` creates, moves and resizes selections in eight directions across the multi-monitor virtual desktop, with annotations (rectangle / ellipse / arrow / pen / mosaic / text, all draggable after drawing and clamped to the selection), undo/redo, saving and screen pinning; before a selection is confirmed, `Win32::topLevelWindowAt` detects the top-level window under the cursor and converts its rectangle into Qt logical coordinates for high-DPI displays. Clicking confirms the whole window, while dragging switches to a custom region; the toolbar also enters long screenshots (auto-stitching scrolling frames) and OCR / translation (`Ocr` calls the engine built into Windows, `Translator` calls either the built-in Baidu Translate API or DeepL according to Settings, and `TextToolsWindow` shows original and translation side by side).
- **Built-in recording**：`RecordOverlay` picks a window / custom region / full screen with toolbar toggles for system audio and microphone; `Recorder` captures frames on a worker thread through DXGI Desktop Duplication and encodes H.264 / AAC into MP4 via Media Foundation, encoding only changed frames, with WASAPI loopback system audio (following the default playback device) mixed with the microphone into one track; `RecordBar` offers elapsed time, pause/resume, cancel and stop, where cancel silently deletes the recording; the bar and recording frame are excluded via `SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE)`; cancelling, success and failure raise no system notifications or tray balloons.
- **Recording roll**：`RecordingsWindow` scans the recording folder (default `data/Recordings`, changeable in Settings), decodes each video's first frame with Media Foundation Source Reader, center-crops it to a rounded square with a play badge and caches thumbnails; favorited paths are stored in `state.json` as `RecordingFavorites` and removed when recordings are deleted; auto-clean works oldest-first and deletes non-favorites before favorites.
- **Hover image preview**：pause the pointer over a rope image to show a larger preview below it; the preview is transparent to mouse input, so copying, opening and dragging still work normally. It can be toggled immediately under Settings → Features → Preview images on hover and is stored as `HoverPreview`.
- **Rope menu customization**：the configurable column includes Image basket / Text notes / Recording roll / Settings / Color picker, with the collapse button always present. The parent offers Default / Custom / Hide all: Default enables the original four and leaves Color picker off, any other combination is classified as Custom, and Hide all disables all five. At most four of the five may be shown at once; enabling a fifth raises a dialog and switches it back off.
- **Desktop color picker**：open it from the rope menu to capture the desktop without dimming it and use the pixel magnifier with full HEX / RGB values; selecting a color opens a draggable result card at the bottom-right of the current screen with separate Copy HEX and Copy RGB actions, while Esc or right-click cancels. Copied results carry PicRope's clipboard marker and are not collected into Text notes. Color picker is off by default and can be enabled under Settings → Features → Rope menu.
- **Custom hotkeys with rollback**：the Qt key combinations for show/hide rope, region capture and recording are mapped separately to Win32 modifiers and virtual key codes, accepting only combinations with modifiers; if registration fails it warns and rolls back to the last working hotkey, so Settings never shows a shortcut that cannot actually trigger its function.
- **UI language**：the UI language is stored as `Language` in `state.json` (default `system`, following the OS locale — `zh_CN` for Chinese, `en` otherwise); at startup, if it is `en`, a `QTranslator` loads `translations/PicRope_en.qm` next to the program, while a Chinese UI loads `translations/qtbase_zh_CN.qm` so QMessageBox standard buttons read "Yes / No / OK" in Chinese (Qt 6 keeps widget translations in the qtbase module); switching the language in Settings restarts the app automatically.
- **Translation APIs**：the API bundled with PicRope is Baidu Translate, with a default appid and secret key (`builtinTranslateAppId` / `builtinTranslateKey` in `state.h`) used automatically when the saved config is empty. Settings → Text tools can switch between Baidu Translate and DeepL; Baidu shows appid and secret key, while DeepL shows an API Key and automatically selects the Free or Pro endpoint from the `:fx` suffix. The note below clearly states that the bundled account is only for Baidu Translate.
- **Light/dark mode, accent color & text rendering**：`UiMode` offers follow system / light / dark (follow system reads the Windows app mode); windows, self-drawn cards, menus and all information / warning / confirmation / input / file-selection dialogs use the unified themed UI and pick colors per mode. `Accent` supplies the theme color plus strong / soft-selection / selected-text variants used by buttons, list selection and hover, the settings sidebar, tray menu and dialog buttons, deriving contrast colors for light and dark modes automatically. Both refresh the whole UI immediately when changed in Settings, no restart; text rendering has two levels — "smooth" (default, no hinting + grayscale antialiasing) and "sharp" (full hinting, strokes snapped to pixels) — applied instantly.
- **Auto cleanup & limits**：once enabled under Settings → Features, images are counted across the rope + basket, text notes by count, and recordings by the number of mp4 files in the recording folder (default limits 200 / 500 / 100); when a limit is exceeded the oldest non-favorites are removed first and favorites are deleted last (own image copies in the inbox and recording files go to the Recycle Bin and their favorite records are cleaned up). Lowering a limit below the current count asks for confirmation first; trimming for images / text notes happens on the next add or remove, while lowering the recording limit cleans up immediately.
- **Settings layout**：a fixed-size window split into two columns — left navigation switches directly among eight independent Settings pages (Features / Recording / Text tools / Shortcuts / Appearance / Data / Other / About), while the right-side `QStackedWidget` shows one page at a time and each page has its own scroll area; changing light/dark mode preserves the current page, window position and scroll position.
- **Data backup & restore**：export / import run asynchronously through the system PowerShell, packing or extracting the Zip; export shows progress from the growing zip and reports the result inline (no dialog); import overwrites current settings and data and prompts for a restart; "restore default settings" (under Other) only resets settings and keeps images, image favorites, text notes and recording favorites.
- **Storage usage & data maintenance**：Settings → Data scans on demand and asynchronously, breaking down image basket, text notes, recording roll (mp4 count and size in the recording folder), config and other, plus the total; with auto cleanup on it also shows current counts and limits. It offers Clear unrelated images (unreferenced files in the inbox), Clear unrelated videos (keeps files recorded by the app named `录屏_yyyyMMdd_HHmmss.mp4`, other videos go to the Recycle Bin), and Clear image basket / text notes / recording roll; data page buttons keep the width of four Chinese characters in Chinese.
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

- State & settings：`data/state.json` next to the program (settings, light/dark mode, accent color, text rendering, UI language, card size, opacity, show/hide delays, search-clearing behavior, rope / region-capture / recording hotkeys, recording fps / quality / cursor / system audio / microphone / save folder, rope menu visibility, auto-cleanup switch and image/text/recording limits, OCR language, translation service and credentials, rope and collection paths, image/text/recording favorite states, text notes)
- Image inbox：`data/Captures/` next to the program (copies of collected and manually imported images)
- Recording folder：default `data/Recordings/` (changeable under Settings → Recording)
- UI translation：`translations/PicRope_en.qm` and `translations/qtbase_zh_CN.qm` next to the program
- Error log：`data/error.log` (hotkey registration failures, update errors, etc.)

**Release, website & update**

- Windows installers (`*Setup*.exe`) are published via GitHub Releases; the in-app updater reads that release and launches the installer after download.
- `docs/` is the accompanying project website (home page + user guide, Chinese/English switch); it is fully static and can be hosted directly, e.g. on GitHub Pages.

**Shortcuts & operations**

| Operation | How |
| --- | --- |
| Show / hide the rope | Default `Ctrl+Alt+T` (changeable in Settings → Shortcuts), or click the tray icon |
| Region capture | `Ctrl + Alt + S` (default, customizable in the app; also available from tray "More → Region capture…"); hovering detects a window, clicking confirms the whole window, and pressing and dragging creates a custom region; includes selection adjustment, annotations (draggable after drawing), undo/redo, long screenshots, OCR and translation, saving, and screen pinning; completed captures go to the clipboard and are collected according to settings |
| Recording | `Ctrl + Alt + R` (default, customizable in the app; also available from tray "More → Start recording…"); pick a window / custom region / full screen to start, and press the hotkey again while recording to stop; the floating bar supports pause/resume, cancel (discards and deletes the recording) and stop, and can be dragged anywhere; the tray item switches to Stop recording while recording |
| Open an image | Double-click a card to use the built-in viewer (← / → in the same folder, wheel zoom, `0` to reset, Esc to close) |
| Copy / edit | Click to copy; long-press or right-click → "Edit" (system default image editor) |
| Image basket | Fixed 6 per row; search by name (return to top or keep selection when cleared), favorite/batch-favorite and enter favorites-only mode, right-click rename, open folder, copy to clipboard, open with the system editor, hang/take off the rope, double-click preview, rubber-band or Ctrl/Shift multi-select, delete |
| Text notes | Search (return to top or keep selection when cleared), full-text view, copy, rubber-band multi-select, favorite/batch-favorite and enter favorites-only mode, "delete selected" |
| Recording roll | Open from the rope's right-hand Recording roll button or tray "Recording roll…"; fixed six first-frame thumbnails per row with file-name search, drag box-selection and Ctrl/Shift multi-select, double-click to play, right-click Favorite / Unfavorite / Play / Show in folder / Delete (move to Recycle Bin), open folder and enter favorites-only mode; the bottom bar shows total count and disk usage |
| Settings / theme / language | Tray "Settings…" or the gear button on the rope tool dock; switch among the eight independent pages from the left navigation (Features / Recording / Text tools / Shortcuts / Appearance / Data / Other / About); switch light/dark mode (follow system / light / dark, applied instantly), pick an accent color (presets or custom), set text rendering (smooth / sharp), adjust card size / opacity / show and hide delays, rope menu visibility, search-clearing behavior, change the rope / region-capture / recording hotkeys, enable auto cleanup and set image / text / recording limits, configure recording options and microphone, view or replace translation credentials, and switch the UI language (follow system / Chinese / English, a language change restarts the app) |
| Data management | Settings → Data: check storage usage (press "Scan", including image basket / text notes / recording roll), export/import a backup (asynchronous, progress shown inline), clear unrelated images, clear unrelated videos, clear image basket / text notes / recording roll; Settings → Other: restore default settings |
| Tray management | Show/hide, Image basket…, Text notes…, Recording roll…, clipboard image/text collection switches, auto pop-up rope (persisted), auto-hang, Settings…, under "More": Region capture… / Start recording… / Open collection folder / Clear the rope (keeping files), Exit |
