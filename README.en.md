<div align="center">

# qt_PicRope · PicRope (Qt Rebuild)
English | [简体中文](README.md)

[![GitHub release](https://img.shields.io/github/v/release/2058763315/qt_PicRope?label=release)](https://github.com/2058763315/qt_PicRope/releases)
[![License](https://img.shields.io/github/license/2058763315/qt_PicRope)](https://github.com/2058763315/qt_PicRope/blob/main/LICENSE.md)

</div>

> **Qt secondary-development version**, based on [PicRope](https://github.com/Renly1994/PicRope) by [Renly1994](https://github.com/Renly1994) — a Windows screenshot staging and desktop-pin tool. This repository rebuilds and extends the original **C# / WPF** project in **C++ / Qt Widgets**.

**PicRope (图绳)** is a Windows desktop productivity tool: it gathers screenshots and collected content onto a "rope" along the top edge of the screen and into various panels; move the mouse to the top to expand it, and it collapses when the mouse leaves. Click an image to copy it, then drag it into chat windows, documents or any other target app; double-click to open it in the built-in viewer. It also includes region capture with annotations, long screenshots, OCR and translation, built-in screen recording and the recording roll, collage, desktop color picker and color history, image basket, text notes, clipboard capture, plus edge-docked quick menu and launch menu — handy for writing docs, making tutorials, organizing reference images and everyday desktop work.

<div align="center">
<img src="docs/rope-demo.png" alt="PicRope interface preview" width="100%">
</div>

---

## 1. Origin

- **Upstream repository (original)**： <https://github.com/Renly1994/PicRope> (Windows screenshot staging and desktop-pin tool, C#/WPF)
- **This repository (Qt secondary development)**： <https://github.com/2058763315/qt_PicRope>
- **Positioning**： a Qt secondary-development version of the author's C#/WPF implementation, rewritten in C++17, with UI and interactions aligned to the original and reusing its feature design (screenshot collection, rope, basket, text notes, built-in viewer, tray, multi-monitor, UI language and themes), extended with region capture and annotations, long screenshots, OCR and translation, built-in screen recording, the recording roll, collage, color picker and color history, quick menu and launch menu.
- Comments at the top of each source file state the mapping to the original module (e.g. `app.h ↔ App.cs DesktopController`, `ui/shelf.h ↔ ShelfWindow`, `core/gallery.h ↔ Gallery`), making it easy to compare against the original design.
- The in-app update check is based on this repository's GitHub Releases (`2058763315/qt_PicRope`).
- **License**： GNU General Public License v3.0; the full text is in `LICENSE.md`.

---

## 2. Features

- **Screenshot collection**
  - Automatically scans the Windows Screenshots folder and collects new images
  - Also collects clipboard images, clipboard text and manual imports

- **Rope staging**
  - New images go onto the rope (up to 50 most recent) or into the image basket according to the "auto-hang" switch
  - When there are many cards they overlap automatically, so the row never exceeds the visible width
  - Show delay: Immediate / 0.2 / 0.3 (default) / 0.5 / 0.8 s
  - Hide delay: Immediate / 0.3 / 0.8 / 1.2 / 1.5 s / Never

- **Copy & drag**
  - Click an image to copy it; drag it into a chat box, document or other target app (drag copies only)
  - Right-click to "take off the rope" or batch take-off

- **Built-in viewer**
  - Double-click an image to open it; switch among images in the same folder with ← / →, with file name, zoom and index on the bottom bar
  - Wheel to zoom, `0` to reset zoom, drag to pan when zoomed, Esc to close
  - Round buttons on the image rotate it ±90°, minimize or close the window
  - The pencil button opens built-in annotation editing (rectangle / ellipse / arrow / line / dashed arrow / pen / text / sticker / mosaic); the result overwrites the original file and refreshes the card on the rope

- **Image basket**
  - Fixed 6 per row; search by file name, with return-to-top or keep-selection behavior when the search is cleared
  - Favorite / unfavorite (batch on selection) and a favorites-only mode, with yellow star markers
  - Double-click for the built-in preview; rubber-band or Ctrl / Shift multi-select
  - Right-click: rename, show in folder, copy to clipboard, open with the system editor, hang on / take off the rope, delete

- **Text notes**
  - Collects clipboard text (called "text envelope" in the original)
  - Supports search, full-text view, copy and multi-delete
  - Favorite / unfavorite (batch on selection) and a favorites-only mode, with yellow star markers
  - Keeps original line breaks and indentation; collecting identical text again removes the old entry and adds a new one at the top

- **Recording roll**
  - Reachable from both the quick menu and the tray menu, with a count badge on the quick-menu entry
  - Fixed 6 first-frame thumbnails per row, always reserving room for the scroll bar
  - Each video's first frame is decoded as its cover (center-cropped to a rounded square with a play badge)
  - Supports file-name search, drag box-selection, Ctrl / Shift multi-select and double-click to play
  - Right-click: favorite / unfavorite (batch on selection) / play / show in folder / delete (move to Recycle Bin)
  - Favorited items show a yellow star and can be filtered with a favorites-only mode; the bottom bar shows total count, disk usage and selection count

- **Collage**
  - Entry: tray "Tools → Collage" or the quick menu
  - The left panel lists imported images: file picker and drag-and-drop, plus drag reordering
  - Equal-width Import / Remove selected / Reorder buttons at the bottom of the list
  - Regular layouts: vertical (default) / horizontal / 3×3 / 2×2
  - Artistic layouts: large-left / large-top / dual waterfall / circular / framed / diagonal / montage / ring
  - In the preview, drag individual images to adjust their position and wheel to zoom; adjustments apply to both copy and save
  - The image gap uses a manual-input minus / plus stepper
  - Copying to the clipboard renders in the background (showing "Copying…"), and the result can be saved as PNG

- **Quick menu**
  - Slides out when the pointer reaches the left or right screen edge
  - Nine entries: Image basket, Text notes, Recording roll, Color history, Collage, Region capture, Screen recording, Color picker and Settings
  - Visible items can be toggled under Settings → Features → Quick menu, with Default / Custom / Hide all modes
  - Position: Left / Right / Both / Off, with separate show and hide delays

- **Launch menu**
  - Slides out when the pointer reaches the left or right screen edge, listing programs and shortcuts from `data/LaunchShortcuts` in a grid; click an icon to launch
  - Each shortcut takes one fixed cell with no scrollbar; when a column is full, new columns are added to the right
  - The bottom "+" button lets you pick shortcuts or drag shortcut files onto the menu; new items are placed below existing ones
  - Right-click to remove; press and hold for about 0.4 seconds, then drag to reorder, saved automatically
  - Icon size: Small / Medium (default) / Large / Extra Large
  - Its own show delay (default 0.3 s) and hide delay (default 0.8 s); position also offers Left / Right / Both / Off
  - Mutually exclusive with the quick menu: a position conflict asks for confirmation and then turns the other menu off

- **Settings**
  - Opened from the tray "Settings…", centered on screen, in a two-column layout
  - Eight independent pages in the left navigation: Features / Recording / Text tools / Shortcuts / Appearance / Data / Other / About, each scrolling separately
  - The Features page is grouped into General / Rope / Quick menu / Launch menu / Clipboard / Auto cleanup, each with its own title and card
  - The Quick menu group contains visible items, position, show delay and hide delay
  - The Launch menu group contains position, show delay, hide delay, icon size and a one-click Remove all shortcuts action
  - Recording page: fps, quality, mouse cursor, system audio, microphone device and save folder
  - Text tools page: recognition language and translation provider
  - Shortcuts page: lists all shortcuts, and the rope / region capture / recording / color picker hotkeys can be edited or cleared
  - About page: project link

- **UI language**: follow system (default) / Simplified Chinese / English; follow system picks Chinese for Chinese locales and English otherwise, applied by an automatic restart; English strings are loaded from Qt translation files (`translations/PicRope_en.qm`).

- **Custom hotkeys**: show/hide rope (`Ctrl+Alt+T`), region capture (`Ctrl+Alt+S`), recording (`Ctrl+Alt+R`) and color picker (`Ctrl+Alt+1`) can be edited or cleared; failed registration is reported and rolled back automatically.

- **Appearance tuning**
  - Theme: follow system / light / dark, applied immediately; every window and tray menu adapts to dark
  - Accent color: 6 presets, or expand "Custom" to adjust hue / saturation / brightness — applied and saved live, syncing buttons, selected items, the settings sidebar and the tray menu
  - Text rendering: smooth / sharp
  - Card size small / medium / large and rope opacity 20%–100% — segmented choices, applied immediately

- **Auto cleanup**: separate limits for images (200), text notes (500), recording roll (100) and color history (500 unique colors); over-limit cleanup removes the oldest non-favorites first; picking an existing color only updates its last-used time and moves it to the top.

- **Color history**: every confirmed pick is saved; identical HEX values merge and move to the top. A three-column card panel supports search, Copy HEX/RGB, favorites, multi-delete and on-demand scrolling; clearing is under Settings → Data; accessible from the quick menu and tray context menu.

- **Data management**
  - State is split into config, texts, image paths, recording paths and color history JSON files
  - The storage scan reports actual image files, the text-notes JSON (count and size), recording files, and Config & other metadata (config, image/recording paths, color history and logs)
  - Backup, import, open data folder, clear unrelated images/videos
  - Clear the image basket / text notes / recording roll / color history separately

- **Launch at startup**: a switch in Settings that writes the current user's registry Run key; the auto-start option ticked in the installer wizard is reflected here as well.

- **In-app update**: silently checks the latest GitHub release after startup; when a new version is found it asks, then automatically downloads the installer and launches it (auto check can be disabled in Settings).

- **Region capture**
  - Default `Ctrl + Alt + S`, customizable in Settings
  - Hovering detects and highlights a window; click confirms the whole window, press and drag for a custom region
  - Annotation tools: rectangle (R) / ellipse (E) / arrow (A) / dashed arrow (D) / line (L) / freehand pen (F) / text (T) / sticker / mosaic (M); the select & move tool is (V)
  - Annotations support moving, rotating, wheel scaling and eight resize handles (corners change both axes, edge midpoints change one axis, text has independent X/Y stretch)
  - Stickers: 12 built-in stickers plus "My stickers" for your own images, with automatic placement
  - Mosaic: rectangle / circle / smudge shapes with seven effects — small grid / large grid / blur / dots / crystal / brick / solid black
  - Toolbar: long screenshot, auto-scroll, OCR / translation, save and pin as a sticker window

- **Long screenshots**
  - The long-screenshot button opens a single-row menu: Vertical / Horizontal / Omnidirectional
  - Horizontal auto-scroll tries the native horizontal wheel, Windows UI Automation, the legacy scrollbar and Shift + wheel in turn
  - Omnidirectional mode completes the fixed bounding box of the manual path, stops at exactly 100% target coverage and crops to the target range
  - Received frames tolerate fixed bars, hover overlays and large shifts through robust registration
  - The frame ring is isolated from the selection so the accent-color border is never captured; the editor repaints with no zoom ghosting

- **OCR & translation**
  - Recognizes text in the selection and translates it, showing the original and translation side by side
  - Recognition uses the engine built into Windows and is fully offline, with Auto / Chinese / English modes and automatic English engine selection for pure-English content
  - Translation uses the built-in Baidu Translate API with bundled credentials by default
  - Under Settings → Text tools you can switch to DeepL with your own API Key; both providers support Test translation

- **Built-in recording**
  - Default `Ctrl + Alt + R`, customizable in Settings; press again while recording to stop
  - Supports a window, custom region or the full screen, with dragging and eight-direction resizing
  - Frames come from DXGI Desktop Duplication and are encoded as H.264 through Media Foundation, preferring GPU hardware encoding and only encoding changed frames, into an MP4
  - Records system audio (WASAPI speaker loopback, following the default playback device) and microphone, mixed into one AAC track
  - The floating bar offers elapsed time, pause / resume, cancel (discards and deletes the recording) and stop; neither the bar nor the frame is captured
  - Cancelling, success and failure raise no system notifications or tray balloons, while failures still show an error dialog

- **Tray control**: Show/hide, Image basket…, Text notes…, Recording roll…, Color history…, auto pop-up rope, clipboard image/text collection, auto-hang, Settings…, More (Region capture… / Start recording… / Open collection folder / Clear the rope keeping files), Tools (Collage / Color picker), Exit.

- **Multi-monitor**: monitor selection (follow mouse or fixed), panels shown on the monitor under the cursor, auto-collapse at the top, click-through.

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
│   │                     topmost/click-through window, native window dragging, cursor position,
│   │                     foreground-window detection, high-DPI coordinate conversion,
│   │                     long-screenshot WheelBridge and UI Automation
│   ├── clipboard.h/.cpp  Clipboard read/write: image, text, file references, own-format marker
│   ├── ocr.h/.cpp        OCR: calls the OCR engine built into Windows (fully offline)
│   ├── screencapture.h/.cpp Screen capture: DXGI Desktop Duplication
│   ├── audiocapture.h/.cpp  Audio capture: WASAPI system loopback and microphone enumeration / per-device capture
│   └── comptr.h          COM smart pointer wrapper
├── core/                 Core business logic
│   ├── state.h/.cpp      State persistence: settings, UI language, light/dark mode, accent color,
│   │                     text rendering, card size, opacity, show/hide delays, search-clearing behavior,
│   │                     global hotkeys (rope / capture / record / picker), recording options (fps / quality /
│   │                     cursor / system audio / microphone / save folder), quick-menu visibility and position /
│   │                     delays, launch-menu position / delays / icon size / shortcut order, auto-cleanup switch
│   │                     and image/text/recording/color-history limits, OCR/translation settings, paths,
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
│   ├── panels.h/.cpp     Image basket + text notes + recording roll + color history + collage (rounded panels, favorites modes, thumbnails, three-column color cards, regular and artistic collages)
│   ├── record.h/.cpp     Recording UI: selection toolbar (window / region / full screen, audio toggles), floating bar, recording frame
│   ├── texttools.h/.cpp  OCR and translation result window (original / translation side by side)
│   ├── settings.h/.cpp   Settings: Features / Recording / Text tools / Shortcuts / Appearance / Data / Other / About
│   │                     as eight independent pages (left navigation, separate scrolling per page; Features page grouped into cards)
│   ├── screenshot.h/.cpp Multi-monitor capture and annotations: window detection, custom selection, selection adjustment,
│   │                     eight-handle free resizing / rotation / dragging, three-axis long screenshots, editor canvas, OCR/translation, pinning
│   ├── colorpicker.h/.cpp Desktop color picker and draggable result card
│   ├── dialog.h/.cpp     Unified themed dialogs (information / warning / confirmation / text input / file selection)
│   ├── sidedock.h/.cpp   Quick menu sliding out from the left/right screen edge
│   ├── launchdock.h/.cpp Launch menu sliding out from the left/right screen edge (grid, drag-and-drop add, right-click remove, long-press reorder, icon size)
│   └── tray.h/.cpp       System tray menu and switches
├── tests/                Long-screenshot stitching and state-split tests (standalone .pro and test sources)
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

- **System layer `system/`**: interacts with Windows capabilities — hotkeys, monitors, clipboard, window effects and window detection, native window dragging, OCR, screen and audio capture. Typical types: `Win32`, `Clip`, `SystemEvents`, `Ocr`, `ScreenCapture`, `AudioCapture`.
- **Core layer `core/`**: UI-independent business logic and data — state, collections, capture, dedup, recording encoder, translation, updates. Typical types: `StateStore`, `Gallery`, `TextCollection`, `CapturePipeline`, `ImageContent`, `Recorder`, `Translator`, `UpdateChecker`.
- **UI layer `ui/`**: all visible windows and widgets, interactions and appearance. Typical types: `ShelfWindow`, `ShotCard`, `ImageViewer`, `PanelWindow`, `BasketWindow`, `TextsWindow`, `RecordingsWindow`, `ColorHistoryWindow`, `CollageWindow`, `RecordOverlay`, `RecordBar`, `ScreenshotOverlay`, `TextToolsWindow`, `SettingsDialog`, `ColorPickerOverlay`, `ColorPickerResult`, `AppDialog`, `SideDock`, `LaunchDock`, `TrayController`.
- **Dependency direction**：`ui → core → system`; `core` does not depend on the UI, which keeps it reusable and testable.
- **Assembly hub**：`AppController` (`app.cpp`) glues the three layers together — it owns the module instances, wires "UI action → business handling" through signals/slots, and listens to the system clipboard, global hotkeys and update results.

### 3.3 Key design points

- **Shared item model**：`Gallery` uses `QSharedPointer<CaptureItem>` so the "rope" and "collected" lists share the same objects; cards and the built-in viewer can safely extend an item's lifetime, avoiding dangling pointers.
- **Clipboard echo prevention**：images written back to the clipboard carry a "PicRope own format" marker, so the collector skips its own writes; a pixel fingerprint (sampled SHA-256) is used for image deduplication.
- **Atomic persistence**: settings, text notes, image paths, recording paths and color history are stored separately in `config.json`, `texts.json`, `image_paths.json`, `recording_paths.json` and `color_history.json` with atomic `QSaveFile` writes; legacy `state.json` migrates automatically on first launch.
- **Card overlap layout**：the rope lays cards out with overlap as needed within the container width (each card advances by a bounded distance), so the whole row fits the visible width without horizontal scrolling; changing card size recomputes the rope height.
- **Built-in viewer**：`ImageViewer` is a fixed-size window that browses images in the same folder in order, zooms with the wheel, resets with `0`, pans when zoomed, and shows the file name, zoom and index in its bottom bar.
- **Panel pre-creation & multi-monitor placement**: basket, text notes, recording roll and color history are pre-created; only one panel is shown at a time and is positioned on the monitor under the cursor.
- **Region capture, long screenshots & text tools**: annotations cover rectangle / ellipse / arrow / dashed arrow / line / pen / text / sticker / mosaic and support dragging, rotation, wheel scaling and eight-handle free resizing (rotated-frame aware; text stores independent X/Y stretch). Mosaic offers rectangle / circle / smudge ranges with seven effects, and stickers come from 12 built-ins or "My stickers". Long screenshots offer Vertical / Horizontal / Omnidirectional, target-box completion, UI Automation fallback and a ghost-free zooming editor. The same canvas is reused by `ImageViewer` as an image edit mode that overwrites the original file.
- **Built-in recording**：`RecordOverlay` picks a window / custom region / full screen with toolbar toggles for system audio and microphone; `Recorder` captures frames on a worker thread through DXGI Desktop Duplication and encodes H.264 / AAC into MP4 via Media Foundation, encoding only changed frames, with WASAPI loopback system audio (following the default playback device) mixed with the microphone into one track; `RecordBar` offers elapsed time, pause/resume, cancel and stop, where cancel silently deletes the recording; the bar and recording frame are excluded via `SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE)`; cancelling, success and failure raise no system notifications or tray balloons.
- **Recording roll**: `RecordingsWindow` scans the recording folder and decodes/caches first-frame thumbnails; favorite paths are stored separately in `recording_paths.json` and removed with the recording.
- **Collage**: `CollageWindow` manages imported images on the left (file picker, drag-and-drop and drag reordering) and offers Regular (vertical / horizontal / 3×3 / 2×2) and Artistic (large-left / large-top / dual waterfall / circular / framed / diagonal / montage / ring) layouts on the right, opened from a popup picker with vertical as the default; the preview supports dragging individual images and wheel zoom, applied to both copy and save; the image gap uses a manual-input minus/plus stepper; copying to the clipboard renders and encodes on a worker thread, and results can be saved as PNG.
- **Hover image preview**：pause the pointer over a rope image to show a larger preview below it; the preview is transparent to mouse input, so copying, opening and dragging still work normally. It can be toggled immediately under Settings → Features → Preview images on hover and is stored as `HoverPreview`.
- **Quick menu and Launch menu**: `SideDock` slides out from the left / right screen edge with nine entries — Image basket / Text notes / Recording roll / Color history / Collage / Region capture / Screen recording / Color picker / Settings — and visible items are configurable; `LaunchDock` arranges shortcuts from `data/LaunchShortcuts` in a grid with no scrollbar and expands columns to the right when one column is full, supporting the bottom + button for picking or dropping shortcuts, right-click removal, long-press drag reordering (persisted in `LaunchDockOrder`), four icon sizes and independent show / hide delays; both menus offer Left / Right / Both / Off positions, defaulting to Launch menu on the left and Quick menu on the right, and a position conflict asks for confirmation and turns the other menu off.
- **Color picker and history**: each confirmed pick stores a unique HEX value in `color_history.json`, merges duplicates at the top, records first/last UTC timestamps and favorites, and defaults to a 500-color auto-clean limit. The three-column panel uses gold bottom-right stars, on-demand scrolling with reserved width, and puts Clear color history under Settings → Data.
- **Desktop color picker**: open from the quick menu or tray "Tools → Color picker" to capture the desktop at full brightness with a pixel magnifier and complete HEX / RGB values; left-clicking shows a draggable result card at the bottom-right of the current screen with separate Copy HEX and Copy RGB actions, and Esc or right-click cancels. Copied values carry the app's own marker so Text notes does not collect them twice.
- **Tray Tools menu**: the tray context menu provides a Tools submenu with Collage and Color picker; the More submenu contains Region capture, Start recording, Open collection folder and Clear the rope keeping files.
- **Custom hotkeys with rollback**: show/hide, capture, recording and color picker shortcuts can be edited or cleared; failed registration rolls back.
- **UI language**: the UI language is stored as `Language` in `config.json` (default `system`, following the OS locale); switching it in Settings restarts the app.
- **Translation APIs**：the API bundled with PicRope is Baidu Translate, with a default appid and secret key (`builtinTranslateAppId` / `builtinTranslateKey` in `state.h`) used automatically when the saved config is empty. Settings → Text tools can switch between Baidu Translate and DeepL; Baidu shows appid and secret key, while DeepL shows an API Key and automatically selects the Free or Pro endpoint from the `:fx` suffix. The note below clearly states that the bundled account is only for Baidu Translate.
- **Light/dark mode, accent color & text rendering**：`UiMode` offers follow system / light / dark (follow system reads the Windows app mode); windows, self-drawn cards, menus and all information / warning / confirmation / input / file-selection dialogs use the unified themed UI and pick colors per mode. `Accent` supplies the theme color plus strong / soft-selection / selected-text variants used by buttons, list selection and hover, the settings sidebar, tray menu and dialog buttons, deriving contrast colors for light and dark modes automatically. Both refresh the whole UI immediately when changed in Settings, no restart; text rendering has two levels — "smooth" (default, no hinting + grayscale antialiasing) and "sharp" (full hinting, strokes snapped to pixels) — applied instantly.
- **Auto cleanup & limits**: image (200), text notes (500), recordings (100) and color history (500) limits; oldest non-favorites are removed first.
- **Settings layout**：a fixed-size window split into two columns — left navigation switches directly among eight independent Settings pages (Features / Recording / Text tools / Shortcuts / Appearance / Data / Other / About), while the right-side `QStackedWidget` shows one page at a time and each page has its own scroll area; the Features page is grouped into General / Rope / Quick menu / Launch menu / Clipboard / Auto cleanup, each with its own title and card; content-area buttons are self-drawn rounded buttons with unified accent hover / pressed highlights; changing light/dark mode preserves the current page, window position and scroll position.
- **Data backup & restore**: export / import use asynchronous PowerShell zip packing and extraction with inline progress; import overwrites settings and data and offers a restart; restore-default preserves images, image favorites, text notes, recording favorites and color history.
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
- Launch menu shortcuts：`data/LaunchShortcuts/` next to the program (added or removed in the app by dragging / picking)
- UI translation：`translations/PicRope_en.qm` and `translations/qtbase_zh_CN.qm` next to the program
- Error log：`data/error.log` (hotkey registration failures, update errors, etc.)

**Release, website & update**

- Windows installers (`*Setup*.exe`) are published via GitHub Releases; the in-app updater reads that release and launches the installer after download.
- `docs/` is the accompanying project website (home page + user guide, Chinese/English switch); it is fully static and can be hosted directly, e.g. on GitHub Pages.

**Shortcuts & operations**

- **Show / hide the rope**: default `Ctrl+Alt+T` (changeable in Settings → Shortcuts), or click the tray icon.
- **Region capture**: `Ctrl + Alt + S` (default, customizable in the app; also available from tray "More → Region capture…"); hovering detects a window, clicking confirms the whole window, and pressing and dragging creates a custom region; includes selection adjustment, annotations (draggable after drawing), undo/redo, long screenshots, OCR and translation, saving, and screen pinning; completed captures go to the clipboard and are collected according to settings.
- **Recording**: `Ctrl + Alt + R` (default, customizable in the app; also available from tray "More → Start recording…"); pick a window / custom region / full screen to start, and press the hotkey again while recording to stop; the floating bar supports pause/resume, cancel (discards and deletes the recording) and stop, and can be dragged anywhere; the tray item switches to Stop recording while recording.
- **Open an image**: double-click a card to use the built-in viewer (← / → in the same folder, wheel zoom, `0` to reset, Esc to close, round buttons to rotate ±90°).
- **Copy / edit**: click to copy; long-press or right-click → "Edit" opens the system default image editor; the pencil button inside the viewer uses the built-in annotation editor and overwrites the original image.
- **Image basket**: fixed 6 per row; search by name (return to top or keep selection when cleared), favorite/batch-favorite and enter favorites-only mode, right-click rename, open folder, copy to clipboard, open with the system editor, hang/take off the rope, double-click preview, rubber-band or Ctrl/Shift multi-select, delete.
- **Text notes**: search (return to top or keep selection when cleared), full-text view, copy, rubber-band multi-select, favorite/batch-favorite and enter favorites-only mode, "delete selected".
- **Recording roll**: open from the rope or tray; six first-frame thumbnails per row, search, multi-select, playback, favorites and deletion.
- **Collage**: open from tray "Tools → Collage" or the quick menu; import images, choose a layout, drag images in the preview to adjust their position, zoom with the wheel, copy to the clipboard or save as PNG.
- **Color picker and color history**: default `Ctrl + Alt + 1`, also available from the quick menu or tray "Tools → Color picker"; the result card copies HEX / RGB, and the Color history panel shows three-column cards with search, favorites and deletion.
- **Quick menu and Launch menu**: slide out when the pointer reaches the left / right screen edge; configure the Quick menu's visible items, position and delays under Settings → Features → Quick menu; configure the Launch menu's position, show / hide delays, icon size and Remove all shortcuts under Settings → Features → Launch menu; use the bottom + button to pick or drop shortcuts, right-click to remove and press-and-hold to reorder.
- **Settings / theme / language**: tray "Settings…" or the gear button on the rope opens eight independent pages (Features / Recording / Text tools / Shortcuts / Appearance / Data / Other / About):
  - Appearance: light/dark theme (follow system / light / dark), accent color, text rendering, card size / rope opacity / show and hide delays
  - Features: rope, quick menu, launch menu, search-clear behavior, auto cleanup and the image / text / recording / color-history limits
  - Recording and Text tools: recording options, recognition language and translation provider
  - Shortcuts: the rope / region capture / recording / color picker hotkeys can be edited or cleared
  - Other: UI language
- **Data management**: Storage scan, async backup/import, data-folder access, clear unrelated images/videos, clear image basket / text notes / recording roll / color history; restore defaults under Other.
- **Tray management**: Show/hide, Image basket…, Text notes…, Recording roll…, Color history…, collection switches, auto pop-up, auto-hang, Settings…, More (Region capture… / Start recording… / Open collection folder / Clear the rope keeping files), Tools (Collage / Color picker), Exit.
