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
| **Settings** | Opened from the tray "Settings…", centered on screen; eight independent pages and left navigation; Features includes the Rope menu with Image basket / Text notes / Recording roll / Color history / Settings / Screenshot / Record / Color picker (at most four enabled), auto-clean with image/text/recording/color-history limits; Shortcuts lets rope, region capture, recording and color-picker hotkeys be edited or cleared |
| **UI language** | Follow system (default) / Simplified Chinese / English; follow system picks Chinese for Chinese locales and English otherwise, applied by an automatic restart; English strings are loaded from Qt translation files (`translations/PicRope_en.qm`) |
| **Custom hotkeys** | Show/hide rope (`Ctrl+Alt+T`), region capture (`Ctrl+Alt+S`), recording (`Ctrl+Alt+R`) and color picker (`Ctrl+Alt+1`) can be edited or cleared; failed registration is reported and rolled back automatically |
| **Appearance tuning** | Theme follow system / light / dark (applied immediately, every window and tray menu adapts to dark), accent color (6 presets, or expand "Custom" to adjust hue / saturation / brightness — applied and saved live, syncing buttons, selected items, the settings sidebar and the tray menu), text rendering smooth / sharp; card size small / medium / large and rope opacity 20%–100% — segmented choices, applied immediately |
| **Auto cleanup** | Separate limits for images (200), text notes (500), recording roll (100) and color history (500 unique colors); over-limit cleanup removes the oldest non-favorites first |
| **Color history** | Every confirmed pick is saved; identical HEX values merge and move to the top. A three-column card panel supports search, Copy HEX/RGB, favorites, multi-delete and on-demand scrolling; clearing is under Settings → Data |
| **Data management** | State is split into config, texts, image paths, recording paths and color history JSON files; storage scan reports actual image files, the text-notes JSON, recording files, and Config & other metadata; backup/import and clear actions include color history |
| **Launch at startup** | A switch in Settings that writes the current user's registry Run key; the auto-start option ticked in the installer wizard is reflected here as well |
| **In-app update** | Silently checks the latest GitHub release after startup; when a new version is found it asks, then automatically downloads the installer and launches it (auto check can be disabled in Settings) |
| **Region capture** | Multi-monitor region capture with window detection, annotations, OCR and translation; rectangles, ellipses, arrows, freehand strokes, text and stickers support moving, rotating, wheel scaling and eight resize handles (corners change both axes; edge midpoints change one axis; text has independent X/Y stretch) |
| **Long screenshots** | A single-row menu offers Vertical / Horizontal / Omnidirectional; horizontal auto-scroll tries native horizontal wheel, Windows UI Automation, legacy scrollbar and Shift+wheel. Omnidirectional mode completes the fixed bounding box of the manual path and stops at exact 100% target coverage; robust registration tolerates fixed bars, hover overlays and large shifts; the frame ring is isolated from the selection and the editor repaint has no zoom ghosting |
| **OCR & translation** | Recognizes text in the selection and translates it, showing the original and translation side by side; recognition uses the engine built into Windows, fully offline, with Auto / Chinese / English modes and automatic English engine selection for pure-English content; translation uses the built-in Baidu Translate API with bundled credentials by default, or can switch to DeepL with your own API Key under Settings → Text tools; both providers support Test translation |
| **Built-in recording** | Default shortcut `Ctrl + Alt + R`, customizable in Settings; press again while recording to stop. Supports a window, custom region or the full screen, with dragging and eight-direction resizing; frames come from DXGI Desktop Duplication and are encoded as H.264 through Media Foundation preferring GPU hardware encoding, only encoding changed frames in MP4; records system audio (WASAPI speaker loopback, following the default playback device) and microphone mixed into one AAC track; the floating bar offers elapsed time, pause/resume, cancel (discards and deletes the recording) and stop, and neither the bar nor the frame is captured; cancelling, success and failure raise no system notifications or tray balloons, while failures still show an error dialog |
| **Tray control** | Show/hide, Image basket…, Text notes…, Recording roll…, Color history…, auto pop-up rope, clipboard image/text collection, auto-hang, Settings…, More (Region capture… / Start recording… / Open collection folder / Clear the rope keeping files), Exit |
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
│   │                     high-DPI coordinate conversion, long-screenshot WheelBridge and UI Automation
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
│   │                     image/text/recording/color-history limits, OCR/translation settings, paths,
│   │                     favorites and color history in split JSON files under data/
│   ├── scrollstitcher.h/.cpp Expandable long-screenshot canvas, robust pixel registration,
│   │                     movement priors, precision refinement and content-coordinate coverage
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
│   ├── panels.h/.cpp     Image basket + text notes + recording roll + color history (rounded panels, favorites modes, thumbnails, three-column color cards)
│   ├── record.h/.cpp     Recording UI: selection toolbar (window / region / full screen, audio toggles), floating bar, recording frame
│   ├── texttools.h/.cpp  OCR and translation result window (original / translation side by side)
│   ├── settings.h/.cpp   Settings: Features / Recording / Text tools / Shortcuts / Appearance / Data / Other / About
│   │                     as eight independent pages (left navigation, separate scrolling per page)
│   ├── screenshot.h/.cpp Multi-monitor capture and annotations: eight-handle free resizing,
│   │                     rotation/dragging, three-axis long screenshots, editor canvas, OCR/translation, pinning
│   └── tray.h/.cpp       System tray menu and switches
├── docs/                 Project website (static, can be hosted on GitHub Pages)
│   ├── index.html        Home page: feature overview and download entry
│   ├── guide.html        User guide: installer/portable, operations
│   ├── style.css         Site styles
│   ├── site.js           Page interactions
│   └── i18n.js           Chinese/English copy and language switch
├── update-log/           Release notes per version (v1.0.0 – v1.2.1, Chinese and English)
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
| UI layer | `ui/` | All visible windows and widgets, interactions and appearance | `ShelfWindow`, `ShotCard`, `ImageViewer`, `PanelWindow`, `BasketWindow`, `TextsWindow`, `RecordingsWindow`, `ColorHistoryWindow`, `RecordOverlay`, `RecordBar`, `ScreenshotOverlay`, `TextToolsWindow`, `SettingsDialog`, `TrayController` |

- **Dependency direction**：`ui → core → system`; `core` does not depend on the UI, which keeps it reusable and testable.
- **Assembly hub**：`AppController` (`app.cpp`) glues the three layers together — it owns the module instances, wires "UI action → business handling" through signals/slots, and listens to the system clipboard, global hotkeys and update results.

### 3.3 Key design points

- **Shared item model**：`Gallery` uses `QSharedPointer<CaptureItem>` so the "rope" and "collected" lists share the same objects; cards and the built-in viewer can safely extend an item's lifetime, avoiding dangling pointers.
- **Clipboard echo prevention**：images written back to the clipboard carry a "PicRope own format" marker, so the collector skips its own writes; a pixel fingerprint (sampled SHA-256) is used for image deduplication.
- **Atomic persistence**: settings, text notes, image paths, recording paths and color history are stored separately in `config.json`, `texts.json`, `image_paths.json`, `recording_paths.json` and `color_history.json` with atomic `QSaveFile` writes; legacy `state.json` migrates automatically on first launch.
- **Card overlap layout**：the rope lays cards out with overlap as needed within the container width (each card advances by a bounded distance), so the whole row fits the visible width without horizontal scrolling; changing card size recomputes the rope height.
- **Built-in viewer**：`ImageViewer` is a fixed-size window that browses images in the same folder in order, zooms with the wheel, resets with `0`, pans when zoomed, and shows the file name, zoom and index in its bottom bar.
- **Panel pre-creation & multi-monitor placement**: basket, text notes, recording roll and color history are pre-created; only one panel is shown at a time and is positioned on the monitor under the cursor.
- **Region capture, long screenshots & text tools**: annotations support dragging, rotation, wheel scaling and eight-handle free resizing (rotated-frame aware; text stores independent X/Y stretch). Long screenshots offer Vertical / Horizontal / Omnidirectional, target-box completion, UI Automation fallback and a ghost-free zooming editor.
- **Built-in recording**：`RecordOverlay` picks a window / custom region / full screen with toolbar toggles for system audio and microphone; `Recorder` captures frames on a worker thread through DXGI Desktop Duplication and encodes H.264 / AAC into MP4 via Media Foundation, encoding only changed frames, with WASAPI loopback system audio (following the default playback device) mixed with the microphone into one track; `RecordBar` offers elapsed time, pause/resume, cancel and stop, where cancel silently deletes the recording; the bar and recording frame are excluded via `SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE)`; cancelling, success and failure raise no system notifications or tray balloons.
- **Recording roll**: `RecordingsWindow` scans the recording folder and decodes/caches first-frame thumbnails; favorite paths are stored separately in `recording_paths.json` and removed with the recording.
- **Hover image preview**：pause the pointer over a rope image to show a larger preview below it; the preview is transparent to mouse input, so copying, opening and dragging still work normally. It can be toggled immediately under Settings → Features → Preview images on hover and is stored as `HoverPreview`.
- **Rope menu customization**: Image basket / Text notes / Recording roll / Color history / Settings / Screenshot / Record / Color picker; Color history sits above Settings, defaults off, and at most four may be shown.
- **Color picker and history**: each confirmed pick stores a unique HEX value in `color_history.json`, merges duplicates at the top, records first/last UTC timestamps and favorites, and defaults to a 500-color auto-clean limit. The three-column panel uses gold bottom-right stars, on-demand scrolling with reserved width, and puts Clear color history under Settings → Data.
- **Custom hotkeys with rollback**: show/hide, capture, recording and color picker shortcuts can be edited or cleared; failed registration rolls back.
- **UI language**: the UI language is stored as `Language` in `config.json` (default `system`, following the OS locale); switching it in Settings restarts the app.
- **Translation APIs**：the API bundled with PicRope is Baidu Translate, with a default appid and secret key (`builtinTranslateAppId` / `builtinTranslateKey` in `state.h`) used automatically when the saved config is empty. Settings → Text tools can switch between Baidu Translate and DeepL; Baidu shows appid and secret key, while DeepL shows an API Key and automatically selects the Free or Pro endpoint from the `:fx` suffix. The note below clearly states that the bundled account is only for Baidu Translate.
- **Light/dark mode, accent color & text rendering**：`UiMode` offers follow system / light / dark (follow system reads the Windows app mode); windows, self-drawn cards, menus and all information / warning / confirmation / input / file-selection dialogs use the unified themed UI and pick colors per mode. `Accent` supplies the theme color plus strong / soft-selection / selected-text variants used by buttons, list selection and hover, the settings sidebar, tray menu and dialog buttons, deriving contrast colors for light and dark modes automatically. Both refresh the whole UI immediately when changed in Settings, no restart; text rendering has two levels — "smooth" (default, no hinting + grayscale antialiasing) and "sharp" (full hinting, strokes snapped to pixels) — applied instantly.
- **Auto cleanup & limits**: image (200), text notes (500), recordings (100) and color history (500) limits; oldest non-favorites are removed first.
- **Settings layout**：a fixed-size window split into two columns — left navigation switches directly among eight independent Settings pages (Features / Recording / Text tools / Shortcuts / Appearance / Data / Other / About), while the right-side `QStackedWidget` shows one page at a time and each page has its own scroll area; changing light/dark mode preserves the current page, window position and scroll position.
- **Data backup & restore**: restore-default preserves images, image favorites, text notes, recording favorites and color history.
- **Storage usage & data maintenance**: scan separates actual images, `texts.json` size, recording files, and Config & other (`config.json`, path indexes, `color_history.json`, logs); Settings → Data includes Clear color history.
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

- State and data: `data/config.json` (settings), `data/texts.json` (text notes), `data/image_paths.json`, `data/recording_paths.json`, and `data/color_history.json`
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
| Recording roll | Open from the rope or tray; six first-frame thumbnails per row, search, multi-select, playback, favorites and deletion |
| Color history | Open from the rope menu, tray "Color history…" or Settings switch; three-column cards, search, Copy HEX/RGB, favorites, multi-delete; duplicate picks merge and move to top |
| Settings / theme / language | Eight independent pages; appearance, text rendering, delays, rope menu, search clearing, four editable/clearable hotkeys, four auto-clean limits, recording options, translation settings and UI language |
| Data management | Storage scan, async backup/import, data-folder access, clear unrelated images/videos, clear image basket / text notes / recording roll / color history; restore defaults under Other |
| Tray management | Show/hide, Image basket…, Text notes…, Recording roll…, Color history…, collection switches, auto pop-up, auto-hang, Settings…, More tools, Exit |
