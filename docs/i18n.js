/* 中英文切换：按原文查表替换文本节点，无需给每个元素加标记 */
(function () {
  var DICT = {
    /* ---------- 通用 ---------- */
    "图绳": "PicRope",
    "功能": "Features",
    "篮子": "Basket",
    "文字": "Text",
    "文档": "Docs",
    "下载": "Download",
    "常见问题": "FAQ",
    "更新记录": "Release notes",
    "回到顶部": "Back to top",
    "64 位": "64-bit",
    "图片篮子": "Image basket",
    "文字笔记": "Text notes",
    "图片篮子…": "Image basket…",
    "文字笔记…": "Text notes…",
    "设置…": "Settings…",
    "显示/收起": "Show/Hide",
    "自动弹出": "Auto pop-up",
    "退出图绳": "Exit PicRope",
    "剪贴板收集 · 图片": "Clipboard capture · Images",
    "剪贴板收集 · 文字": "Clipboard capture · Text",
    "重命名…": "Rename…",
    "挂上绳子": "Hang on rope",
    "取下绳子": "Take off rope",
    "打开文件夹": "Open folder",
    "检查更新": "Check for updates",
    "自动检查更新": "Check automatically",
    "data": "data",
    "。": ".",
    "。勾选": ". Tick",
    "、": ", ",

    /* ---------- 首页 · 英雄区 ---------- */
    "截图 · 上绳": "shot · hang",
    "v1.1.9 · 内置录屏 · 系统声音与麦克风": "v1.1.9 · Built-in recording · System audio & microphone",
    "截图，本该随手一放。": "Screenshots, right where you left them.",
    "截图自动收集到屏幕顶部的一条绳子上，鼠标移到顶部即展开，离开自行收起。 单击即可复制，双击用内置查看器打开，暂时用不上的丢进图片篮子。":
      "New screenshots collect on a rope at the top of your screen. Move the cursor up and it unfolds; move away and it hides. Click to copy, double-click to open in the viewer, or park the ones you don't need in the basket.",
    "GitHub 下载": "Download on GitHub",
    "查看文档": "Read the docs",
    "设计稿": "Design draft",
    "已复制": "Copied",
    "会议白板": "Whiteboard",
    "待整理": "To sort",
    "图标素材": "Icon set",

    /* ---------- 首页 · 功能 ---------- */
    "把「截图之后」的那一步省掉": "Skip everything after the screenshot",
    "不用先找文件夹、不用开图床。截完就在绳子上了，什么时候用，什么时候取。":
      "No hunting for folders, no image host. The shot lands on the rope, ready whenever you need it.",
    "自动上绳": "Auto-hang",
    "剪贴板里的新图片与「屏幕截图」文件夹的内容自动收集，按图片内容去重，同一张不会重复挂两次。":
      "New clipboard images and anything saved by the screenshot tool are collected automatically, de-duplicated by content so the same shot never hangs twice.",
    "顶部热区": "Top-edge hotspot",
    "绳子常驻在屏幕顶部边缘。鼠标移上去自动展开，离开后收起，不占桌面也不挡视线。":
      "The rope lives at the top edge. Hover and it slides out, move away and it hides. No clutter, no blocked view.",
    "内置查看器": "Built-in viewer",
    "双击卡片直接用内置查看器打开，自动读取同目录图片，方向键翻页，滚轮缩放，按 0 复位。":
      "Double-click a card to open it in the built-in viewer. It reads the rest of the folder, flips with the arrow keys, zooms with the wheel and resets with 0.",
    "暂时不用的图片收进篮子，按文件名搜索、拖框多选、右键复制 / 编辑 / 重命名，要用时一键挂回绳子。":
      "Park images you don't need yet: search by name, drag to select, copy / edit / rename from the context menu, then hang them back with one click.",
    "复制的文字也会被收集，和图片一起管理：搜索、多选、一键复制，临时素材不再散落各处。":
      "Copied text is captured too and managed alongside images: search, multi-select, copy in one go, so scratch material stops scattering.",
    "五套外观主题": "Five themes",
    "银灰、棉麻木夹、奶白、柔彩、石墨金属，界面与卡片风格一起切换，深浅色都不刺眼。":
      "Silver grey, linen with wooden pegs, porcelain, soft colour and graphite metal. Interface and cards switch together, in light or dark.",

    /* ---------- 首页 · 展示 ---------- */
    "图片篮子，临时素材的中转站": "The basket: a layover for scratch material",
    "绳子只放「现在要用」的，其他的先丢进篮子。需要时再挂回去，不打断手头的工作。":
      "Keep only what you need right now on the rope; everything else waits in the basket until it's needed.",
    "按文件名实时搜索，支持清空": "Search by file name as you type, clear in one click",
    "鼠标拖动框选，Ctrl / Shift 多选": "Drag to box-select, Ctrl / Shift to multi-select",
    "右键复制、编辑、重命名，同步更新卡片与记录": "Copy, edit or rename from the context menu; cards and records follow",
    "底部状态栏实时显示张数与选中数": "The status bar shows the total and the selection count",
    "搜索图片文件名…": "Search image file name…",
    "复制过的文字，也一并收好": "Copied text, kept in the same place",
    "写文档时复制过的段落、聊天里摘下来的句子，会自动进入文字笔记，随时回看、随时复制。":
      "Paragraphs copied while writing and lines lifted from a chat land in Text notes automatically, ready to review or copy again.",
    "左侧列表浏览，右侧查看全文": "List on the left, full text on the right",
    "多选后一次性复制或删除": "Multi-select, then copy or delete in one go",
    "与图片同一套搜索与选择逻辑": "Same search and selection logic as images",
    "搜索文字…": "Search text…",
    "刚刚 14:22": "Just now 14:22",
    "截图随手一放，要用时再取 —— 这是本次改版的核心。":
      "Take the shot, grab it when you need it. That is the whole idea.",
    "今天 11:08": "Today 11:08",
    "双击卡片用内置查看器打开，方向键翻页，滚轮缩放，按 0 复位。":
      "Double-click a card for the built-in viewer: arrow keys flip, the wheel zooms, 0 resets.",
    "昨天 18:40": "Yesterday 18:40",
    "篮子里的图片都已挂上绳子。": "Everything in the basket is back on the rope.",

    /* ---------- 首页 · 快捷键条 ---------- */
    "呼出 / 收起挂绳": "Show / hide the rope",
    "查看器切换图片": "Switch image in viewer",
    "缩放复位 100%": "Reset zoom to 100%",
    "关闭查看器": "Close the viewer",

    /* ---------- 首页 · 下载 ---------- */
    "下载图绳": "Download PicRope",
    "支持 Windows 10 / 11（64 位）。安装版与绿色版功能一致，任选其一。":
      "Windows 10 / 11 (64-bit). The installer and the portable build are feature-identical; pick either.",
    "推荐": "Recommended",
    "安装版": "Installer",
    "双击安装，自动创建开始菜单与桌面快捷方式，可随向导选择是否开机自启。":
      "Run the wizard; Start menu and desktop shortcuts are created, and you can opt into launch at login.",
    "适合长期使用，升级直接覆盖安装": "Best for long-term use; upgrade by installing over it",
    "卸载时保留图片与文字笔记数据": "Uninstalling keeps your images and notes",
    "开机自启可在设置中随时关闭": "Launch at login can be turned off in Settings",
    "下载安装包": "Download installer",
    "绿色版": "Portable",
    "解压即用，不写系统目录，也不需要管理员权限，适合放在 U 盘里随身携带。":
      "Unzip and run. Nothing is written outside its own folder and no admin rights are needed, so it travels happily on a USB stick.",
    "免安装，删除目录即卸载干净": "No install; deleting the folder removes it completely",
    "数据保存在程序旁的 data 文件夹": "Data lives in the data folder next to the program",
    "开机自启可在「设置 → 功能」中开启": "Launch at login is under Settings → Features",
    "下载压缩包": "Download ZIP",
    "本次更新": "What's new",
    "全部更新记录 →": "All release notes →",
    "图片篮子右键新增复制与编辑，未挂 / 已挂通用":
      "Basket context menu now offers Copy and Edit, on both un-hung and hung tabs",
    "设置 → 数据新增导入数据备份，可从备份 zip 恢复":
      "New Import data backup under Settings → Data, restoring from a backup zip",
    "快捷键栏目列出全部快捷键，可修改项点击后等待输入，不可修改项悬停说明":
      "The Shortcuts section lists every shortcut: click a customizable one and press a new combination; locked ones explain themselves on hover",
    "新增英文界面，设置中可切换简体中文 / English，重启生效":
      "New English interface; switch between Chinese and English in Settings, then restart",
    "设置新增剪贴板收集（图片 / 文字）与新图片自动上绳，和托盘菜单双向同步":
      "Settings now include clipboard capture (images / text) and auto-hang for new images, kept in sync with the tray menu",
    "新增卡片尺寸（小 / 中 / 大）、挂绳不透明度（20% ~ 100%）、收起延迟":
      "New card size (Small / Medium / Large), rope opacity (20%–100%) and auto-hide delay",
    "新增「快捷键」栏目，呼出 / 收起挂绳的热键可自定义，默认 Ctrl+Alt+T":
      "New Shortcuts section; the show / hide rope hotkey is customizable, default Ctrl+Alt+T",
    "新增数据备份（把 data 目录打包成 zip）、打开数据目录与恢复默认设置":
      "New data backup (packs the data folder into a zip), open data folder and reset to defaults",
    "设置界面支持上下滚动，窗口高度不再为内容让路":
      "The Settings window now scrolls instead of growing taller with its content",
    "设置新增剪贴板收集、新图片自动上绳、卡片尺寸、挂绳不透明度、收起延迟、自定义挂绳热键，以及数据备份 / 打开目录 / 恢复默认设置；设置界面支持上下滚动":
      "New Settings: clipboard capture, auto-hang, card size, rope opacity, auto-hide delay, customizable hotkey, data backup / open folder / reset. The Settings window now scrolls.",
    "设置新增「功能」栏目：顶部自动弹出、界面语言、开机自启":
      "New Features section in Settings: top-edge auto pop-up, interface language, launch at login",
    "托盘菜单与设置界面的自动弹出状态实时双向同步":
      "The auto pop-up switch stays in sync between the tray menu and Settings",
    "修复切换语言取消后，下拉框状态与展开高亮不一致的问题":
      "Fixed the language dropdown keeping the cancelled option highlighted after choosing No",

    /* ---------- 首页 · FAQ ---------- */
    "还有一些没提到的细节，可以直接到 GitHub 提 issue。":
      "Anything we missed? Open an issue on GitHub.",
    "它和系统截图工具有什么不同？": "How is it different from the system screenshot tool?",
    "系统截图是「截完就结束」，图绳负责的是之后那一段：自动收集、按内容去重、排在顶部随时取用，还能把暂时不用的图片收进篮子。":
      "The system tool stops when the shot is taken. PicRope handles what comes next: collecting, de-duplicating by content, keeping everything at the top edge, and parking the rest in the basket.",
    "绳子会挡住屏幕内容吗？": "Does the rope cover what's on screen?",
    "不会。绳子贴在屏幕顶部边缘，平时隐藏，鼠标移到顶部才展开，离开就收起。也可以在托盘菜单里临时关掉自动弹出。":
      "No. It hugs the top edge, stays hidden by default, unfolds when the cursor reaches the top and hides when you leave. Auto pop-up can also be switched off from the tray menu.",
    "图片保存在哪里？": "Where are images stored?",
    "保存在程序目录下的 data 文件夹中，升级与卸载都会保留。取下图片时可选择保留原文件。":
      "In the data folder next to the program. Upgrades and uninstalls keep it, and taking an image off the rope can leave the file in place.",
    "绿色版怎么设置开机自启？": "How do I enable launch at login in the portable build?",
    "打开「设置 → 功能」，勾选「开机时自动启动图绳」即可。它与安装包写入的是同一个注册表项，因此安装版在向导里勾选的自启，也能在这里关闭。":
      "Open Settings → Features and tick “Start PicRope at login”. It writes the same registry entry as the installer, so a launch-at-login choice made during setup can be turned off here too.",
    "为什么切换语言后需要重启？": "Why does changing the language need a restart?",
    "当前版本采用重启生效的方式加载翻译文件，切换时会询问是否立即重启，选「否」则保持原语言不变。":
      "This version loads its translation files at startup. You'll be asked to restart right away; choosing No keeps the current language.",
    "Copyright © 图绳 PicRope · 基于 Qt 6 重构": "Copyright © PicRope · Rebuilt with Qt 6",

    /* ---------- 文档页 ---------- */
    "首页": "Home",
    "/ 使用文档": "/ Documentation",
    "使用文档": "Documentation",
    "托盘菜单": "Open it from the tray menu's",
    "从安装到日常使用，按顺序读一遍大约十分钟。适用于 1.1.9 版本，Windows 10 / 11 64 位。":
      "From install to daily use, about ten minutes read in order. Written for 1.1.9 on Windows 10 / 11 64-bit.",
    "目录": "Contents",
    "快速开始": "Quick start",
    "截图收集": "Capturing screenshots",
    "顶部绳子": "The top rope",
    "设置项": "Settings",
    "快捷键": "Shortcuts",
    "没找到答案？可以到 GitHub 提 issue。": "Not covered here? Open an issue on GitHub.",
    "图绳由托盘图标常驻运行，界面主要是一条贴在屏幕顶部的绳子。启动后：":
      "PicRope runs from the tray; its main surface is a rope pinned to the top edge of the screen. After launch:",
    "托盘区出现图绳图标，右键可打开全部菜单": "An icon appears in the tray; right-click it for the full menu",
    "把鼠标移到屏幕上边缘，绳子自动展开": "Move the cursor to the top edge and the rope unfolds",
    "之后每次截图，图片会自动挂到绳子上": "Every screenshot after that hangs on the rope automatically",
    "安装版与绿色版": "Installer vs. portable",
    "两种包功能完全一致，任选其一：": "The two packages are identical in features; pick either:",
    "版本": "Package",
    "说明": "Notes",
    "双击": "Run",
    "按向导安装，可选开机自启；升级与卸载都会保留": "through the wizard; launch at login is optional. Upgrades and uninstalls keep the",
    "解压": "Unzip",
    "后直接运行": "and run",
    "，不写系统目录": "; nothing is written outside the folder",
    "图绳使用单实例锁。已经有一个实例在运行时，再次启动会提示「图绳已在运行」，不会有第二个图标出现。":
      "PicRope is single-instance. If it is already running, launching it again says “PicRope is already running” and no second icon appears.",
    "图绳不替换系统截图工具，它负责截图之后的部分。目前会从两个来源收集图片：":
      "PicRope doesn't replace the system screenshot tool; it takes over afterwards. Images come from two sources:",
    "剪贴板": "Clipboard",
    "：复制图片、或用": ": copy an image, or press",
    "截图后，图片自动保存并挂上绳子": "and the shot is saved and hung on the rope",
    "「屏幕截图」文件夹": "The Screenshots folder",
    "：系统截图工具存入的图片同样会被收集": ": images saved by the system tool are collected too",
    "同一张图片经多个来源出现时，图绳按": "When the same image arrives from several sources, PicRope de-duplicates by",
    "图片内容": "image content",
    "去重，只保留一张，不会重复挂两次。": "and keeps a single copy, so nothing hangs twice.",
    "收集行为可以在托盘菜单里分别关闭：": "Collection can be switched off separately from the tray menu:",
    "绳子贴在屏幕顶部边缘，平时隐藏。鼠标移到上边缘时展开，离开后自动收起，也可以通过托盘菜单的":
      "The rope hugs the top edge and stays hidden. Hover the top edge to unfold it, move away and it hides; you can also toggle it from the tray menu's",
    "或快捷键": "or with the shortcut",
    "手动切换。": "to toggle it.",
    "卡片操作": "Card actions",
    "单击卡片复制图片；双击用内置查看器打开；右键菜单包含：":
      "Click a card to copy the image, double-click to open it in the viewer. The context menu offers:",
    "菜单项": "Menu item",
    "作用": "Action",
    "复制图片": "Copy image",
    "把图片放入剪贴板": "Put the image on the clipboard",
    "打开图片": "Open image",
    "调用系统默认看图软件打开": "Open with the default image app",
    "保存副本…": "Save a copy…",
    "另存到指定位置": "Save to a location you choose",
    "在文件夹中显示": "Show in folder",
    "在资源管理器中定位文件": "Reveal the file in Explorer",
    "编辑…": "Edit…",
    "用系统图片编辑器打开": "Open with the system image editor",
    "取下 / 取下左侧 / 取下右侧 / 取下其他 / 全部取下":
      "Take off / Take off left / right / others / all",
    "从绳子移除卡片，文件仍保留": "Remove cards from the rope; files stay on disk",
    "删除（移入回收站）": "Delete (to Recycle Bin)",
    "删除磁盘文件并移入回收站": "Delete the file and send it to the Recycle Bin",
    "「取下」只影响绳子上的卡片，源文件不会被删除；需要真正删除文件时用最后一项。":
      "“Take off” only removes cards from the rope; the file stays. Use the last item to delete for real.",
    "绳子只放当前要用的图片，其余的可以先收进篮子。从托盘菜单打开":
      "Keep only what you need on the rope; park the rest in the basket. Open it from the tray menu's",
    "标题栏搜索框按文件名实时筛选，右侧叉号一键清空":
      "The search box in the title bar filters by file name as you type; the × on the right clears it",
    "一行固定显示 6 张，滚动条位置始终预留，滚动条出现与否都不影响排列":
      "Exactly 6 thumbnails per row; the scrollbar space is always reserved, so its presence never shifts the grid",
    "鼠标拖动可框选，": "Drag to box-select,",
    "点击可多选": "+ click to multi-select",
    "右键": "Right-click",
    "放进剪贴板、": "to copy it to the clipboard,",
    "用系统默认程序打开；": "to open it in the default app;",
    "直接改磁盘文件名，收藏记录与绳子卡片同步更新":
      "renames the file on disk; records and cards update with it",
    "把选中的图片送回绳子，": "returns the selected images to the rope;",
    "则相反": "does the reverse",
    "底部状态栏显示总数与选中数，左侧": "The status bar shows the total and the selection count;",
    "直接定位图片目录": "jumps to the image folder",
    "复制过的文字也会被收集，从托盘菜单的": "Copied text is captured as well; open it from the tray menu's",
    "打开。左侧是列表，选中后在右侧查看全文；支持搜索、多选后一次性复制或删除。":
      "entry. The list is on the left, the full text on the right. Search, multi-select, then copy or delete in one go.",
    "双击绳子上的卡片即可打开，查看器会自动读取同目录下的图片，方便前后翻看。":
      "Double-click a card to open it. The viewer reads the rest of the folder, so you can flip back and forth.",
    "切换上一张 / 下一张": "Previous / next image",
    "滚轮以鼠标位置为中心缩放，范围 100% ~ 800%": "The wheel zooms around the cursor, from 100% to 800%",
    "放大后按住图片拖动平移，按": "When zoomed in, drag the image to pan; press",
    "复位到 100%": "to reset to 100%",
    "未放大时按住图片或底部信息栏，可以拖动整个窗口":
      "At 100%, drag the image or the bottom bar to move the window",
    "打开。设置分为五组：": "entry. There are five sections:",
    "外观": "Appearance",
    "内置五套：经典 · 银灰、棉麻 · 木夹、奶白 · 轻盈、柔彩 · 日常、石墨 · 金属。切换后绳子与卡片风格同步变化":
      "Five built-in looks: Classic silver, Linen with wooden pegs, Porcelain, Soft colour and Graphite metal. Rope and cards change together",
    "界面配色与文字渲染在这里设置，切换后立即生效，不需要重启。":
      "Interface colours and text rendering live here; changes apply immediately without a restart.",
    "跟随系统 / 浅色 / 深色，默认跟随系统（读取 Windows 应用模式）；设置、挂绳、图片篮子、文字笔记、托盘菜单与弹窗一并切换":
      "Follow system / Light / Dark, Follow system by default (reads the Windows app mode); Settings, rope, basket, text notes, tray menu and dialogs all switch together",
    "平滑 / 清晰，默认平滑；平滑不做笔画对齐，笔画更饱满，清晰让笔画对齐像素、更锐利":
      "Smooth / Sharp, Smooth by default; Smooth skips hinting for fuller strokes, Sharp snaps strokes to the pixel grid for crisper text",
    "语言、卡片尺寸、不透明度、收起延迟等选项都是平铺的分段选择，单击即切换。":
      "Language, card size, opacity and the collapse delay are inline segmented pickers; one click switches them.",
    "设置": "Setting",
    "鼠标移到屏幕顶部自动弹出挂绳": "Pop the rope open when the cursor reaches the top edge",
    "与托盘菜单的": "Stays in sync with the tray menu's",
    "实时双向同步，状态会保存": "in both directions; the state is saved",
    "与托盘菜单同步；关闭后复制的新图片不再收集":
      "Synced with the tray menu; when off, newly copied images are not collected",
    "与托盘菜单同步；关闭后复制的新文字不再收集":
      "Synced with the tray menu; when off, newly copied text is not collected",
    "与托盘菜单同步；关闭后新图先收进图片篮子，需要时再挂上绳子":
      "Synced with the tray menu; when off, new images go to the basket first and can be hung on demand",
    "界面语言": "Interface language",
    "跟随系统 / 简体中文 / English，默认跟随系统：中文系统显示简体中文，其余显示 English；切换后提示重启":
      "Follow system / Simplified Chinese / English, Follow system by default: Chinese systems show Simplified Chinese, everything else shows English. You'll be asked to restart",
    "开机时自动启动图绳": "Start PicRope at login",
    "绿色版可直接勾选；与安装包写入同一注册表项，安装时勾选的自启也能在这里关闭":
      "Portable builds can tick it directly. It writes the same registry entry as the installer, so a launch-at-login choice made during setup can be turned off here too",
    "若注册表里的自启项指向旧版本路径，取消勾选再重新勾选一次，即可更新为当前程序的路径。":
      "If the entry still points at an older install, untick and tick it again to repoint it at the current program.",
    "「显示 / 收起挂绳」的热键可以自定义：点进输入框，按下新的组合键即可，默认 ":
      "The Show / hide rope hotkey is customizable: click the field and press a new combination; the default is",
    "热键必须包含 Ctrl、Alt、Shift 或 Win 之一；修改后立即生效并保存。若与其它程序冲突，会提示并回滚到上一个可用热键。":
      "The hotkey must include Ctrl, Alt, Shift or Win; changes apply immediately and are saved. If another program already uses it, PicRope warns you and restores the previous one.",
    "栏目中会列出全部快捷键：灰色带锁标记的是系统或查看器内置，鼠标移上去会说明来源，无法在此修改。":
      "Every shortcut is listed here. Grey entries with a lock belong to Windows or the viewer; hover to see where they come from — they can't be changed here.",
    "卡片尺寸": "Card size",
    "小 / 中 / 大，改变挂绳上缩略图的大小，切换后立即生效":
      "Small / Medium / Large; changes the thumbnail size on the rope and applies immediately",
    "挂绳不透明度": "Rope opacity",
    "20% ~ 100%，每档 20%；调低后对桌面内容的遮挡更少":
      "20% to 100% in 20% steps; lower values block less of the desktop",
    "收起延迟": "Auto-hide delay",
    "鼠标离开顶部后 0.3 / 0.8 / 1.2 / 1.5 秒自动收起，默认 1.2 秒":
      "Hides 0.3 / 0.8 / 1.2 / 1.5 s after the cursor leaves the top edge; the default is 1.2 s",
    "数据": "Data",
    "导出数据备份…": "Export data backup…",
    "把": "Pack the",
    "目录打包成 zip，方便迁移到另一台电脑":
      "folder into a zip archive for moving to another computer",
    "导入数据备份…": "Import data backup…",
    "从备份 zip 恢复设置与数据，导入后会提示重启":
      "Restore settings and data from a backup zip; you'll be asked to restart afterwards",
    "打开数据目录": "Open data folder",
    "直接打开": "Open the",
    "文件夹，查看图片与配置": "folder to browse images and settings",
    "恢复默认设置…": "Reset to defaults…",
    "恢复默认设置": "Reset to defaults",
    "重置所有设置项，保留图片与文字笔记；可选择立即重启":
      "Resets every setting but keeps images and text notes; you can restart right away",
    /* ---------- 1.1.6 新增 ---------- */
    "其他": "Other",
    "导出数据备份": "Export data backup",
    "导入数据备份": "Import data backup",
    "自动清理": "Auto cleanup",
    "勾选后可分别设置图片与文字笔记的上限，超过上限时自动清理最早收集的内容":
      "When enabled, set separate limits for images and text notes; the oldest entries are removed automatically once a limit is exceeded",
    "图片篮子上限": "Image basket limit",
    "统计所有图片总数（挂绳 + 篮子合计），不是单独的已挂或未挂；默认 200":
      "Counts every image together (rope + basket), not the hung or un-hung list alone; 200 by default",
    "文字笔记上限": "Text note limit",
    "文字笔记总数上限，默认 500": "Maximum number of text notes, 500 by default",
    "把上限改到低于当前已存数量时会先弹窗确认：选「否」取消修改并恢复原值，选「是」才保存新上限。":
      "Lowering a limit below the current count asks first: choose No to cancel and keep the previous value, or Yes to apply the new limit.",
    "打开。窗口左侧是分区导航（功能 / 快捷键 / 外观 / 数据 / 其他 / 关于），点击即可跳到对应分区，滚动时左侧会自动高亮当前所在分区。":
      " to open it. The window has a section list on the left (Features / Shortcuts / Appearance / Data / Other / About); click one to jump there, and the current section is highlighted as you scroll.",
    "目录打包成 zip，方便迁移到另一台电脑；导出过程异步进行，界面显示进度与百分比，完成后行内提示「导出完成」，不会弹出窗口打断操作":
      "folder into a zip archive for moving to another computer. The export runs asynchronously with a progress bar and percentage, and shows “Export complete” inline afterwards instead of a popup.",
    "主题与深色模式：外观新增「主题」（跟随系统 / 浅色 / 深色），切换立即生效、无需重启；设置、挂绳、图片篮子、文字笔记、托盘菜单与弹窗全部适配深色":
      "Theme and dark mode: a new Theme row under Appearance (Follow system / Light / Dark) applies instantly without a restart; Settings, rope, basket, text notes, tray menu and dialogs all support dark mode",
    "新增「文字渲染」：平滑 / 清晰两档，默认平滑、笔画更饱满；界面语言新增「跟随系统」并作为默认":
      "New Text rendering with Smooth / Sharp modes, Smooth by default for fuller strokes; the interface language gains Follow system as the default",
    "设置项交互：界面语言、卡片尺寸、挂绳不透明度、收起延迟改为平铺的分段选择；全界面字号增大 2px，按钮与搜索框高度随字号自适应":
      "Settings interaction: language, card size, rope opacity and collapse delay become inline segmented pickers; all text is 2px larger, and buttons and search fields size their height from the font",
    "图片篮子一行固定 6 张，滚动条位置始终预留；托盘菜单已开启项改为蓝色文字，不再显示勾选图标":
      "The basket keeps exactly 6 thumbnails per row with the scrollbar space always reserved; enabled tray menu items use blue text instead of check icons",
    "文字笔记上限默认调整为 500；修复清晰渲染下选中项文字被裁切、英文界面设置页右侧超出等问题":
      "The text note limit now defaults to 500; fixed clipped selected labels in Sharp rendering and Settings overflow in English",
    "设置中心重做：左右两栏布局，左侧分区导航点击跳转、滚动高亮，各分区收纳进卡片；新增自动清理（图片篮子与文字笔记上限分开设置，默认 200）；数据区新增存储空间，异步扫描图片、文字笔记、配置与其它占用；导出 / 导入数据备份改为异步，行内提示结果；恢复默认设置移至「其他」分区":
      "Settings rebuilt: two-column layout with a jump list on the left, auto-highlighted as you scroll, and each section in its own card; new auto cleanup with separate image and text limits (200 by default); new storage usage in Data, scanned asynchronously; export / import run asynchronously with inline results; Reset to defaults moved to Other",
    "内置截图与标注：不再调用 Windows 系统截图，默认快捷键改为 Ctrl+Alt+S（可在「设置 → 快捷键」自定义），支持多显示器截图、选区拖动创建、移动与八方向缩放，并提供尺寸提示与局部放大镜": "Built-in capture and annotations: no longer calls the Windows screenshot tool; the default shortcut is now Ctrl+Alt+S (customizable under Settings → Shortcuts), with multi-monitor capture, draggable region creation, moving and eight-direction resizing, plus size hints and a local magnifier",
    "标注工具：内置矩形、椭圆、箭头、自由画笔、马赛克与文字，支持多种颜色、三档线宽及撤销 / 重做；微信截图风格悬浮工具栏可另存图片或将截图贴图置顶": "Annotation tools: built-in rectangle, ellipse, arrow, freehand pen, mosaic and text, with multiple colors, three line widths and undo/redo; a WeChat-style floating toolbar lets you save the image or pin it on top",
    "完成截图后自动写入剪贴板，沿用现有去重、落盘与「新图片自动上绳」；支持 Esc 取消、Enter 完成、Ctrl+S 保存及标注工具快捷键": "Captures are written to the clipboard on completion, reusing the existing deduplication, storage and auto-hang; Esc cancels, Enter finishes, Ctrl+S saves, and annotation tools have their own shortcuts",
    "图片与文字收藏：图片篮子与文字笔记新增「收藏 / 取消收藏」（支持多选批量），新增「进入收藏 / 退出收藏」模式；收藏项显示黄色星标，状态自动保存并在重启后保留，重命名同步更新、删除同步清理": "Image and text favorites: the basket and text notes gain Favorite/Unfavorite (with multi-select batch actions) and an Enter/Exit favorites mode; favorites show a yellow star, state is saved automatically and kept across restarts, renames sync through and deletions clean up references",
    "设置新增「搜索清空后」行为：回到顶部（默认）/ 保持选中，同时应用于图片篮子与文字笔记；保持选中时恢复原多选项与当前项并滚动到选中内容": "New After-clearing-search behavior in Settings: Back to top (default) or Keep selection, applied to both the basket and text notes; Keep selection restores the previous multi-selection and current item and scrolls to it",
    "「收起延迟」新增「立即」与「从不」：立即在鼠标离开后马上收起，从不仅关闭离开后的自动收起（不影响手动收起）；英文界面「立即」简洁显示为 0s": "Auto-hide delay gains Immediate and Never: Immediate collapses as soon as the mouse leaves, while Never only turns off leave-triggered auto-collapse (manual collapse still works); in English, Immediate is shown concisely as 0s",
    "设置 →「关于」新增「项目链接」，点击右侧按钮用默认浏览器打开图绳项目主页": "Settings → About gains a Project link; click the button on the right to open the PicRope project homepage in your default browser",
    "设置中心改为独立页面：功能、快捷键、外观、数据、其他、关于通过左侧导航切换，每页独立滚动；切换主题时保留当前页、窗口位置与滚动位置；功能页行高间距统一，「文字渲染」「收起延迟」移入「功能」，快捷键与关于页行高一致": "Settings becomes independent pages: Features, Shortcuts, Appearance, Data, Other and About are switched from the left nav, each scrolling on its own; switching theme keeps the current page, window position and scroll position; the Features page has consistent row heights and spacing, Text rendering and Auto-hide delay move into Features, and the Shortcuts and About pages share the same row height",
    "外观与数据页排版优化：主题卡片改为三列等宽自适应，色相、饱和度、亮度调节条统一缩短并在中英文下对齐，数据页扫描、导出、导入、打开、清理、清空按钮统一宽度": "Appearance and Data page layout: theme cards become three equal-width responsive columns; the Hue, Saturation and Brightness sliders are uniformly shortened and aligned in both languages; the Data page Scan, Export, Import, Open, Clean and Clear buttons share one width",
    "收藏体验与英文界面：收藏星标取消额外底色只留黄色星星，文字收藏后保留多选与可视位置不再跳到底部；修正精简英文文案（外观页主题色标签统一为 Color），优化长标签显示，构建脚本自动重新生成并同步翻译": "Favorite UX and English UI: favorite stars drop the extra background and keep just the yellow star; favoriting text notes keeps the multi-selection and visible position instead of jumping to the bottom; trimmed English copy (the theme color label is unified as Color on the Appearance page), long-label display improved, and the build script regenerates and syncs translations automatically",
    "修复立即收起模式下挂绳无法稳定呼出、文字收藏后选中项跳到底部、首个热键框高度不一致、英文 Saturation / Brightness 标签被遮挡、外观页被主题卡片撑宽、数据页英文按钮不齐，以及仅更新翻译未重新链接时最新翻译未复制到运行目录等问题": "Fixes: the rope not revealing reliably in Immediate mode, the selection jumping to the bottom after favoriting a text note, the first hotkey field having an inconsistent height, English Saturation/Brightness labels being clipped, the Appearance page being widened by theme cards, misaligned English buttons on the Data page, and the latest translations not copying to the runtime directory when only translations changed without a relink",
    "截图自动识别窗口：调出截图后悬停到窗口上即高亮，点击确认整窗选区，按住拖动可自定义框选区域，两者互不干扰": "Auto window detection in capture: hover over a window to highlight it, click to confirm the whole window as the selection, or press and drag to draw a custom region — both work side by side",
    "设置新增「显示延迟」：鼠标碰到屏幕顶边后停留多久才展开挂绳，立即 / 0.2 / 0.3 / 0.5 / 0.8 秒，默认 0.3 秒，排在「收起延迟」之前": "New Show delay setting: how long the cursor must rest at the top edge before the rope expands — Immediate / 0.2 / 0.3 / 0.5 / 0.8 s, default 0.3 s, listed before Auto-hide delay",
    "修复高 DPI 缩放（如 150%）下自动识别窗口高亮框位置与尺寸偏移，以及识别窗口后无法从窗口上方拖出自定义区域的问题": "Fixed the highlight being offset and mis-sized when auto-detecting windows on high-DPI scaling (e.g. 150%), and fixed being unable to drag out a custom region from over a detected window",
    "新增长截图：确认选区后滚动窗口即可自动拼接，选区外保留取景框、右侧实时预览；以已拼接长图为锚点配合多尺度模板匹配，快速滚动也不错位": "New long screenshot: after confirming a selection, scroll the window and it stitches automatically, with a frame around the selection and a live preview on the right; anchored on the stitched image with multi-scale template matching, so fast scrolling does not misalign",
    "新增文字识别：调用 Windows 系统自带识别引擎，完全离线；支持自动 / 中文 / 英文，自动模式下纯英文内容会改用英文引擎以提高准确率": "New text recognition: uses the OCR engine built into Windows, fully offline; supports Auto / Chinese / English, and English-only content switches to the English engine in Auto mode for better accuracy",
    "新增翻译：截图工具栏一键识别并翻译，结果窗口左右对照原文与译文，自动判断译入语言；翻译服务使用百度翻译，可在「设置 → 文字工具」填写 appid 与密钥并测试": "New translation: one click in the capture toolbar recognizes and translates, showing the original and the translation side by side and choosing the target language automatically; Baidu Translate is configured under Settings → Text tools with an appid, secret key and a test button",
    "截图工具栏新增长截图、文字识别、翻译图标并统一全部图标尺寸；设置新增「文字工具」分区，上限输入框改为窄框居中": "Long screenshot, text recognition and translate icons added to the capture toolbar with every icon unified in size; a new Text tools section in Settings, and the limit inputs are now narrow and centered",
    "新增内置区域截图与标注工具：默认快捷键 Ctrl+Alt+S（可自定义），支持多屏截图、选区拖动创建 / 移动与八方向缩放、尺寸提示与局部放大镜，内置矩形、椭圆、箭头、自由画笔、马赛克与文字标注及撤销 / 重做，微信截图风格悬浮工具栏可另存图片或贴图置顶，完成后写入剪贴板并沿用以去重、落盘与「新图片自动上绳」；新增图片与文字收藏（右键收藏、多选批量、收藏模式与黄色星标，状态重启保留，重命名同步更新、删除同步清理）；设置新增「搜索清空后」行为（回到顶部 / 保持选中）与「收起延迟」的立即 / 从不选项，关于页新增项目链接；设置中心改为独立页面，功能、快捷键、外观、数据、其他、关于通过左侧导航切换、每页独立滚动并在主题切换时保留；统一设置项布局与外观、数据页排版；优化收藏交互与英文界面文案，构建脚本自动同步翻译；修复立即收起模式下挂绳呼出、文字收藏选中跳变、首个热键框高度、英文标签遮挡、外观页宽度、数据页按钮对齐及翻译未复制到运行目录等问题；截图新增自动识别窗口（悬停高亮、点击确认整窗、按住拖动自定义区域）；设置「功能」新增「显示延迟」（鼠标碰到屏幕顶边后停留多久才展开挂绳，立即 / 0.2 / 0.3 / 0.5 / 0.8 秒，默认 0.3 秒，排在「收起延迟」前）；修复高 DPI 缩放（如 150%）下自动识别窗口高亮框位置与尺寸偏移，以及识别窗口后无法从窗口上方拖出自定义区域的问题；新增长截图（选区外取景框、右侧实时预览，以已拼接长图为锚点配合多尺度模板匹配，快速滚动也不错位）；新增文字识别（调用系统自带引擎、完全离线，自动 / 中文 / 英文，纯英文内容自动切换英文引擎）与翻译（工具栏一键识别并翻译、左右对照原文与译文、自动判断译入语言，百度翻译可在「设置 → 文字工具」配置 appid 与密钥并测试）；截图工具栏图标统一尺寸，上限输入框改为窄框居中": "New built-in region capture and annotation tools: default shortcut Ctrl+Alt+S (customizable), multi-monitor capture, draggable region creation/moving and eight-direction resizing, size hints and a local magnifier, built-in rectangle, ellipse, arrow, freehand pen, mosaic and text annotations with undo/redo, a WeChat-style floating toolbar for saving or pinning captures, and clipboard writing on completion that reuses deduplication, storage and auto-hang; new image and text favorites (context-menu favoriting, batch actions, a favorites mode and yellow stars, retained across restarts, with rename sync and deletion cleanup); new After-clearing-search behavior (Back to top / Keep selection) and Immediate/Never options for auto-hide delay, plus a project link on the About page; Settings becomes independent pages switched from the left nav, each scrolling independently and preserved across theme switches, with unified settings layout and Appearance/Data page typography; improved favorite interaction and English copy, with the build script syncing translations automatically; fixes for rope reveal in Immediate mode, text-favorite selection jumps, hotkey field height, English label occlusion, Appearance page width, Data page button alignment and translations not copying to the runtime directory; adds auto window detection in capture (hover to highlight, click to confirm the whole window, drag to draw a custom region); adds Show delay under Settings → Features (how long the cursor rests at the top edge before the rope expands: Immediate / 0.2 / 0.3 / 0.5 / 0.8 s, default 0.3 s, listed before Auto-hide delay); fixes the highlight offset when detecting windows on high-DPI scaling (e.g. 150%) and the inability to drag a custom region from over a detected window; adds a long screenshot (frame outside the selection, live preview on the right, anchored matching with multi-scale templates so fast scrolling does not misalign); adds text recognition (Windows built-in engine, fully offline, Auto/Chinese/English with English-only content switching engines) and translation (one-click recognize-and-translate in the toolbar, side-by-side original and translation, automatic target language, Baidu Translate configured under Settings → Text tools); unifies capture toolbar icon sizes and narrows the limit inputs",
    "外观新增主题（跟随系统 / 浅色 / 深色）与文字渲染（平滑 / 清晰），切换立即生效，全界面支持深色；界面语言新增「跟随系统」并作为默认；四个下拉改为分段选择；全界面字号增大 2px，图片篮子固定一行 6 张，文字笔记上限默认调整为 500；修复选中项文字裁切、设置页右侧超出等问题":
      "Appearance gains Theme (Follow system / Light / Dark) and Text rendering (Smooth / Sharp), applied instantly with full dark-mode support; Follow system is the new default language; four dropdowns become segmented pickers; all text is 2px larger, the basket keeps 6 per row, and the text note limit defaults to 500; fixed clipped selected labels and Settings overflow in English",
    "图片篮子右键新增复制与编辑（未挂 / 已挂通用）；设置新增导入数据备份，可从导出的 zip 恢复；快捷键栏目列出全部快捷键，提示文字支持中文并居中；移除冗余的区域截图全局快捷键；呼出的面板跟随鼠标所在屏幕":
      "Basket context menu gains Copy and Edit on both tabs; new import data backup under Settings, restoring from an exported zip; the shortcut list shows every shortcut with a localized, centred hint; the redundant region-screenshot hotkey is gone; panels open on the monitor with the cursor",
    "新增英文界面，设置中可切换简体中文 / English，重启生效；设置新增「功能」栏目（自动弹出、界面语言、开机自启）；托盘菜单与设置状态双向同步":
      "New English UI, switched in Settings and applied after restart; a new Features section (auto pop-up, interface language, launch at login); tray and Settings stay in sync both ways",
    "图片超过 7 张后卡片改为交叠排列；图片篮子双击改为内置查看器预览，缩略图固定 6 列铺满；优化首次启动卡片排列与查看器弹出位置":
      "Cards overlap once there are more than 7 images; double-clicking in the basket previews in the built-in viewer, with thumbnails laid out in 6 columns; fixes for first-launch card layout and viewer placement",
    "新增内置图片查看器，支持方向键切换、滚轮缩放与拖动平移；图片篮子支持搜索与重命名；截图按内容去重；移除「贴到桌面」置顶浮窗":
      "New built-in image viewer with arrow-key paging, wheel zoom and drag-to-pan; basket search and rename; screenshots are de-duplicated by content; the pin-to-desktop window is removed",
    "新增独立设置界面（外观 / 关于）与在线更新；托盘「外观」子菜单迁入设置；挂绳工具区新增设置入口；「文字信封」更名为「文字笔记」":
      "New standalone Settings window (Appearance / About) and in-app updates; the tray Appearance submenu moves into Settings; a settings entry appears in the rope toolbar; “Text Envelope” is renamed “Text Notes”",
    "修复单击复制后图片被重复挂绳；托盘菜单新增临时关闭顶部自动弹出（不写入配置）":
      "Fixed an image being hung twice after click-to-copy; the tray menu gains a temporary switch for top-edge auto pop-up that is not saved to the config",
    "修复面板首次打开卡顿；图片篮子支持取下绳子与批量操作；文字信封宽度与篮子统一；卸载前询问是否终止运行中的程序":
      "Fixes sluggish first opening of panels; the basket can take images off the rope and supports batch actions; the text panel matches the basket width; uninstall now asks before closing a running instance",
    "修复软件运行中卸载失败，安装 / 卸载前自动关闭进程；修复文字信封列表滚轮一次翻整页的问题":
      "Fixed uninstall failing while the app was running by closing the process first; fixed the text list scrolling a whole page per wheel step",
    "C++/Qt 重构版首个正式版本：挂绳、剪贴板与截图文件夹自动收集、桌面贴图、图片篮子与文字收藏、多套主题与托盘常驻":
      "First stable release of the C++/Qt rewrite: the rope, automatic clipboard and screenshot-folder capture, pin-to-desktop, the basket and text collection, multiple themes and a tray-resident workflow",
    "存储空间": "Storage usage",
    "点击整行展开明细，右侧按钮扫描；异步统计图片、文字笔记、配置与其它占用，勾选自动清理时同时显示当前数量与上限":
      "Click the row to expand the breakdown and use the button on the right to scan; images, text notes and config usage are counted asynchronously, and with auto cleanup on the current counts and limits are shown as well",
    "从备份 zip 恢复设置与数据；导入异步进行，完成后行内提示「导入完成」并询问是否立即重启":
      "Restore settings and data from a backup zip; the import runs asynchronously and shows “Import complete” inline afterwards, then asks whether to restart",
    "改了自动清理上限，为什么没有立即清理？":
      "Changed the auto cleanup limit, but nothing was cleaned up?",
    "新上限低于当前已存数量时，确认后只会先保存上限；实际清理会在下一次添加或删除图片 / 文字时进行，届时超出部分会按上限从最早收集的内容开始移除。":
      "When a new limit is lower than the current count, only the limit is saved after you confirm. The actual cleanup runs the next time images or notes are added or removed, trimming the oldest entries down to the limit.",
    "关于": "About",
    "显示当前版本号，并可手动": "Shows the current version and lets you",
    "后，启动时会自动查询新版本；发现新版本时可下载并启动安装程序。":
      "makes it look for a new release at startup; when one is found you can download it and start the installer.",
    "快捷键": "Shortcuts",
    "区域截图（Windows 系统默认）": "Region screenshot (Windows default)",
    "区域截图": "Region screenshot",
    "查看器缩放复位到 100%": "Reset viewer zoom to 100%",
    "绳子没有自动弹出？": "The rope doesn't pop up?",
    "确认托盘菜单里的": "Make sure the tray menu's",
    "已勾选；也可以在设置 →「功能」中检查同一项。部分全屏应用会独占屏幕边缘，退出全屏后再试。":
      "is ticked, or check the same switch under Settings → Features. Some full-screen apps grab the screen edge; leave full screen and try again.",
    "截图没有出现在绳子上？": "A screenshot didn't appear on the rope?",
    "检查": "Check whether",
    "是否被关闭。若图片来自其他程序的文件复制（而非图片数据），系统不会写入剪贴板图片，此时需要把文件拖入或在篮子中打开所在文件夹。":
      "has been switched off. If another app copied the image as a file rather than as image data, the clipboard holds no bitmap; drag the file in, or open its folder from the basket.",
    "切换语言后界面没变？": "The interface didn't change after switching language?",
    "语言切换为重启生效。在设置中选择语言后按提示立即重启，或手动退出（托盘菜单":
      "Languages load at startup. After choosing one, restart when prompted, or quit from the tray menu's",
    "）再启动。": "entry and start again.",
    "数据存在哪里？": "Where is my data?",
    "程序目录下的": "In the",
    "文件夹，包含配置与收集的图片、文字。升级与卸载都会保留。":
      "folder next to the program, with settings and everything collected. Upgrades and uninstalls keep it.",
    "新增英文界面；设置新增「功能」栏目（自动弹出、界面语言、开机自启）；托盘与设置状态同步；修复语言下拉取消后状态错位":
      "English interface; new Features section (auto pop-up, interface language, launch at login); tray and Settings stay in sync; fixed the language dropdown keeping the cancelled option highlighted",
    "稳定性与细节优化": "Stability and polish",
    "内置图片查看器；图片篮子支持搜索与重命名；截图按内容去重":
      "Built-in viewer; search and rename in the basket; de-duplication by image content",
    "返回": "Back",
    "功能总览": "Feature overview",
    "下一步": "Next",

    /* ---------- v1.1.9 官网宣传更新 ---------- */
    "截图与标注": "Capture and annotations",
    "截图_0001": "Shot_0001",
    "报表.png": "Report.png",
    "录屏": "Recording",
    "截图 · 录屏 · 识字": "Capture · Record · OCR",
    "截图、录屏、识字，一个工具收好。": "Capture, record, recognize — all in one tool.",
    "内置区域截图与标注、长截图、文字识别与翻译，再加上软件内录屏与系统声音录制：Ctrl + Alt + S 截图、Ctrl + Alt + R 录屏，截完自动挂到屏幕顶部的一条绳子上，鼠标移到顶部即展开，离开自行收起，单击复制、双击用内置查看器打开。":
      "Built-in region capture and annotation, long screenshots, text recognition and translation, plus in-app screen recording with system audio: Ctrl+Alt+S to capture and Ctrl+Alt+R to record. Captures hang on a rope at the top of the screen, expand when the pointer reaches the edge and hide when it leaves — click to copy, double-click to open in the built-in viewer.",
    "从截图到录屏，一个工具就够": "From screenshots to screen recording, one tool is enough",
    "截取、标注、长截图、文字识别与翻译，再到带系统声音和麦克风的屏幕录制，都在同一条绳子旁边。":
      "Capture, annotate, long screenshots, text recognition and translation, plus screen recording with system audio and microphone — all next to the same rope.",
    "内置录屏": "Built-in screen recording",
    "Ctrl + Alt + R 选择窗口、自定义区域或全屏开始录制；画面取自系统合成器并优先显卡硬件编码，只编码画面变化的帧，录制时不卡。":
      "Press Ctrl+Alt+R to record a window, a custom region or the full screen; frames come from the system compositor with GPU hardware encoding and only changed frames are encoded, so recording stays smooth.",
    "系统声音与麦克风": "System audio and microphone",
    "直接录制电脑正在播放的声音（扬声器回环），也可同时混入麦克风，写进同一条音轨；不需要额外驱动或虚拟声卡。":
      "Records what the computer is playing (speaker loopback) and can mix in the microphone on the same track — no extra drivers or virtual cables needed.",
    "长截图": "Long screenshots",
    "确认选区后滚动窗口即可自动拼接，选区外有取景框、右侧实时预览；以已拼接长图为锚点，快速滚动也不会错位。":
      "After confirming a selection, scroll the window to stitch automatically, with a frame around the region and a live preview on the right; anchored on the stitched image, fast scrolling stays aligned.",
    "文字识别与翻译": "Text recognition and translation",
    "识别选区文字并可直接翻译，结果窗口左右对照原文与译文；识别使用 Windows 自带引擎，完全离线，无需安装语言包。":
      "Recognizes the selection and translates it, showing the original and the translation side by side; recognition uses the engine built into Windows, fully offline with no language packs.",
    "暂时不用的图片收进篮子，按文件名搜索、拖框多选、右键复制 / 编辑 / 重命名；双击用内置查看器打开，方向键翻页、滚轮缩放。":
      "Move images you do not need right now into the basket, search by file name, marquee-select, and copy / edit / rename from the context menu; double-click to open in the built-in viewer with arrow-key paging and wheel zoom.",
    "收藏与主题": "Favorites and themes",
    "图片与文字都能收藏，支持多选批量与收藏模式；五套挂绳主题、明暗模式与自定义主题色，界面和卡片一起切换。":
      "Favorite images and notes with batch selection and a favorites mode; five rope themes, light/dark modes and a custom accent color style the interface and cards together.",
    "录屏，也不用再装别的软件": "Recording without another app",
    "选好窗口或区域就能开录，悬浮控制条随时暂停、停止；画面和声音直接写成 MP4，录完就能发。":
      "Pick a window or region and start recording; the floating bar pauses and stops whenever you like, and video plus audio are written straight to MP4, ready to share.",
    "窗口、自定义区域、全屏三种方式，选区可拖动与八方向缩放":
      "Record a window, a custom region or the full screen, with dragging and eight-direction resizing",
    "画面来自系统合成器，显卡硬件编码，只编码变化的帧":
      "Frames come from the system compositor with GPU hardware encoding, and only changed frames are encoded",
    "系统声音与麦克风可单独开关，混合成一条音轨":
      "System audio and microphone toggle independently and are mixed into one track",
    "控制条与录制边框不会被录进画面":
      "The control bar and recording frame are never captured",
    "支持暂停 / 继续，长时间录制音画依旧同步":
      "Pause and resume freely; audio stays in sync even in long recordings",
    "开始 / 停止录屏": "Start / stop recording",
    "录屏会占用很多性能吗？": "Does recording use a lot of performance?",
    "不会像部分录屏软件那样明显变卡。画面直接取自 Windows 合成器，使用显卡硬件编码 H.264，且只编码画面真正变化的帧、帧率只作为上限；编码器跟不上时会自动丢帧，而不是把系统拖慢。":
      "It does not stutter like some recorders. Frames come straight from the Windows compositor, H.264 is encoded on the GPU when available, only frames that actually change are encoded, and the frame rate is just a cap; if the encoder falls behind, frames are dropped instead of slowing the system down.",
    "能录电脑里的声音和麦克风吗？": "Can it record computer audio and the microphone?",
    "可以。系统声音通过扬声器回环录制，麦克风可单独开关，两者会混成一条音轨写进 MP4；没有麦克风或音频设备不可用时，视频仍会正常保存。":
      "Yes. System audio is captured through speaker loopback and the microphone can be toggled separately; both are mixed into one track inside the MP4. If no microphone or audio device is available, the video is still saved normally.",
    /* ---------- v1.1.9 新增 / 变更内容 ---------- */
    "内置录屏：默认快捷键 Ctrl+Alt+R（可在「设置 → 快捷键」自定义），录制中再按一次即停止；调出后可直接选择窗口、拖拽自定义区域或全屏录制，支持选区拖动与八方向缩放": "Built-in screen recording: default shortcut Ctrl+Alt+R (customizable under Settings → Shortcuts); press it again while recording to stop. Pick a window, drag a custom region, or record the full screen, with moving and eight-direction resizing",
    "录制控制条：显示计时并提供暂停 / 继续与停止，可自由拖动；控制条与录制边框不会被录进画面": "A floating control bar with elapsed time, pause/resume and stop that can be dragged anywhere; neither the bar nor the recording frame is captured into the video",
    "录制性能：画面取自 DXGI 桌面复制，编码使用 Media Foundation H.264 并优先显卡硬件编码；只编码画面变化的帧，帧率只作为上限，录制时系统依然流畅": "Recording performance: frames come from DXGI Desktop Duplication and are encoded with Media Foundation H.264, preferring GPU hardware encoding; only changed frames are encoded and the frame rate is just a cap, so the system stays smooth",
    "音轨：支持录制系统声音（扬声器回环，自动跟随默认播放设备）与麦克风，混合成一条 AAC 音轨；静音或断流自动补齐，长时间录制音画也不会漂移": "Audio: records system audio (speaker loopback, following the default playback device) and the microphone into one AAC track; silence is filled automatically so audio stays in sync over long recordings",
    "麦克风：设置中可「检测设备」并列出声卡设备（单选），仅一个设备时默认选中、多个时选系统默认、没有则不选；选区工具栏新增扬声器与麦克风图标开关，关闭时图标变暗划线": "Microphone: Settings can detect and list capture devices (single choice) — the only device is selected by default, several devices default to the system one, and none means nothing is selected; the selection toolbar gains speaker and microphone toggles that dim with a slash when off",
    "挂绳悬挂图片开关：新增「设置 → 功能」第一条，关闭后只不挂图片、不显示空状态提示，挂绳仍可正常唤出；图片篮子的「挂上 / 取下绳子」同步禁用": "Hang images on the rope: a new first item under Settings → Features; when off, no images hang and the empty-state hint is hidden, while the rope itself still appears normally; Hang on rope / Remove from rope in the basket are disabled accordingly",
    "快捷键补全：新增可自定义的「录屏」热键，并列出截图工具的全部内置快捷键（工具切换、撤销、恢复、另存为、完成、取消、正方形选区），不可修改的同样上锁": "Complete shortcuts: a new editable Recording hotkey, plus every built-in capture shortcut (tool switch, undo, redo, save as, finish, cancel, square selection), with locks on the ones that cannot be changed",
    "设置优化：录屏页保存位置改为二级设置、麦克风设备列表与其它开关行统一；各分区内容宽度一致，短页面不再出现多余滚动条竖线，英文空状态提示不再被裁切": "Settings polish: the recording save location is now a second-level row and microphone devices use the standard switch rows; every section keeps the same content width, short pages no longer show a stray scrollbar line, and the English empty-state hint is no longer clipped",
    "新增软件内录屏：默认快捷键 Ctrl+Alt+R（可自定义），录制中再按一次停止；调出后可自动识别窗口、拖拽自定义区域或全屏录制，支持选区拖动与八方向缩放；录制时显示可拖动的悬浮控制条（计时、暂停 / 继续、停止），控制条与录制边框不会被录进画面；画面取自 DXGI 桌面复制、编码使用 Media Foundation H.264 并优先显卡硬件编码，只编码画面变化的帧、帧率作为上限，录制时系统不卡；新增系统声音（扬声器回环，自动跟随默认播放设备）与麦克风录制，混合成一条 AAC 音轨，静音自动补齐、长时间录制音画不漂移，音频设备不可用时视频照常保存；设置「录屏」新增帧率、画质、录制鼠标指针、系统声音、麦克风设备（检测设备、单选，单设备默认选中、多设备选系统默认）与保存位置（二级设置，可打开 / 更改）；选区工具栏新增扬声器与麦克风图标开关；设置「功能」新增「挂绳悬挂图片」开关（关闭后只不挂图、不显示空状态提示，挂绳仍可唤出，篮子挂上 / 取下绳子同步禁用）；快捷键页新增可自定义的「录屏」热键，并列出截图工具内置快捷键（工具切换、撤销、恢复、另存为、完成、取消、正方形选区）并上锁；优化录屏边框与选区跟随主题色、各设置页内容宽度一致、短页面不再出现多余滚动条竖线、空状态提示按文案自适应宽度；修复英文「保存位置」溢出、短页面滚动条竖线与英文空状态提示被裁切的问题": "Built-in screen recording with the default shortcut Ctrl+Alt+R (customizable); press it again while recording to stop. Pick a window, a dragged region or the full screen, with moving and eight-direction resizing; a draggable floating bar shows elapsed time with pause/resume and stop, and neither the bar nor the recording frame is captured. Frames come from DXGI Desktop Duplication and are encoded with Media Foundation H.264, preferring GPU hardware encoding; only changed frames are encoded and the frame rate is a cap, so the system stays smooth. Adds system audio (speaker loopback, following the default playback device) and microphone recording mixed into one AAC track, with automatic silence filling so long recordings stay in sync, and video is still saved when an audio device is unavailable. Settings → Recording adds frame rate, quality, mouse cursor, system audio, microphone devices (Detect devices, single choice; the only device selected by default, several devices default to the system one) and save location (second-level row with Open/Change). The selection toolbar gains speaker and microphone toggles. Settings → Features adds Hang images on the rope (when off, no images hang and the empty hint is hidden while the rope still appears, and basket hang/remove actions are disabled). The Shortcuts page adds an editable Recording hotkey and lists every built-in capture shortcut (tool switch, undo, redo, save as, finish, cancel, square selection) with locks. Polish: the recording frame and selection follow the theme color, every Settings page keeps the same content width, short pages no longer show a stray scrollbar line, and the empty-state hint sizes itself from the text. Fixes: Save to overflowing in English, the stray scrollbar line on short pages, and the English empty-state hint being clipped",
    /* ---------- 文档页 · 录屏章节 ---------- */
    "按": "Press",
    "调出录屏（默认热键，可在「设置 → 快捷键」自定义），录制中再按一次即停止。调出后先在屏幕上出现一条选区工具条：":
      "to open the recorder (default hotkey, customizable in Settings → Shortcuts); press it again while recording to stop. A selection toolbar appears first:",
    "窗口": "Window",
    "：鼠标移到目标窗口上会出现高亮框，单击即整窗录制":
      ": hover over a window to highlight it, then click to record that window",
    "自定义区域": "Custom region",
    "：按住拖动框出范围，之后可以拖动移动、拖边角八方向缩放":
      ": drag to outline the area, then move it by dragging or resize it from any edge or corner",
    "全屏": "Full screen",
    "：点工具条上的": ": click",
    "全屏录制": "Record full screen",
    "按钮，或按": "on the toolbar, or press",
    "开始": "to start",
    "工具条上还有扬声器与麦克风两个图标，用来开关本次录制的声音：关闭时图标变暗并划线，没有检测到麦克风时麦克风图标置灰。按":
      "The toolbar also has speaker and microphone icons that toggle the audio for this recording: when off they dim with a slash, and the microphone icon is greyed out when none is detected. Press",
    "取消。": "to cancel.",
    "开始后屏幕上会出现悬浮控制条，显示计时，可随时暂停 / 继续或停止，也能拖到任意位置；控制条与录制边框不会被录进画面。":
      "Once recording starts a floating bar appears with elapsed time plus pause/resume and stop, and you can drag it anywhere; neither the bar nor the recording frame is captured.",
    "画面与文件": "Video and files",
    "画面取自系统合成器（DXGI 桌面复制），编码使用 Media Foundation 的 H.264，优先显卡硬件编码":
      "Frames come from the system compositor (DXGI Desktop Duplication) and are encoded as H.264 through Media Foundation, preferring GPU hardware encoding",
    "只编码画面真正变化的帧，帧率只作为上限；编码跟不上时自动丢帧，不会把系统拖慢":
      "Only frames that actually change are encoded and the frame rate is just a cap; if the encoder falls behind, frames are dropped instead of slowing the system.",
    "输出为 MP4，默认保存在数据目录下的": "Saved as MP4 in the data folder's",
    "Recordings": "Recordings",
    "文件夹，可在「设置 → 录屏」更改": "folder by default; change it under Settings → Recording",
    "声音": "Audio",
    "系统声音与麦克风会混成同一条 AAC 音轨写进 MP4：":
      "System audio and the microphone are mixed into one AAC track inside the MP4:",
    "系统声音": "System audio",
    "：通过默认扬声器回环录制，不需要额外驱动或虚拟声卡，切换播放设备后自动跟随":
      ": captured through the default speaker loopback with no extra drivers or virtual cables, and it follows playback-device changes",
    "麦克风": "Microphone",
    "：在「设置 → 录屏」点": ": under Settings → Recording, click",
    "检测设备": "Detect devices",
    "列出可用麦克风并单选，只有一个设备时默认选中，多个时选系统默认，没有则不选":
      "to list the available microphones and pick one; the only device is selected by default, several devices default to the system one, and none means nothing is selected",
    "静音或设备断流时自动补齐静音，长时间录制音画也不会漂移；音频设备不可用时视频照常保存":
      "Silence is filled in automatically when muted or the device drops out, so long recordings stay in sync; the video is still saved when an audio device is unavailable",
    "帧率": "Frame rate",
    "15 / 24 / 30 / 60，默认 30；只编码画面变化的帧，帧率越低占用越小，卡顿时优先降低帧率":
      "15 / 24 / 30 / 60, default 30; only changed frames are encoded, so a lower rate costs less — drop the frame rate first if recording stutters",
    "画质": "Quality",
    "标准 / 高清 / 超清，决定码率与文件大小；录制代码演示选「高清」即可":
      "Standard / HD / Ultra HD; it sets the bitrate and file size — HD is plenty for coding demos",
    "录制鼠标指针": "Record mouse cursor",
    "桌面复制本身不含光标，勾选后由软件叠加到画面中":
      "Desktop Duplication has no cursor of its own; PicRope draws it into the frame when this is ticked",
    "录制电脑正在播放的声音（扬声器回环），默认开启":
      "Records what the computer is playing through speaker loopback, on by default",
    "点「检测设备」刷新可用麦克风并单选，与系统声音混合成同一条音轨":
      "Click Detect devices to refresh and pick a microphone; it is mixed with system audio into one track",
    "保存位置": "Save location",
    "默认保存在数据目录下的": "Saved by default in",
    "，路径单独一行显示，右侧「打开」「更改」按钮可直接操作":
      "; the path sits on its own line, with Open and Change buttons on the right",
    "麦克风开关在录制时用选区工具条上的图标控制，设置里只决定用哪一支麦克风。":
      "The microphone is switched on and off with the icon on the recording toolbar; this setting only chooses which microphone to use.",
    "开始 / 停止录屏（默认，可在设置 →「快捷键」中修改）":
      "Start / stop recording (default, editable in Settings → Shortcuts)",

    /* ---------- 文档页 · 快捷键全表 ---------- */
    "前三项可在「设置 → 快捷键」中修改，点进输入框按下新的组合键即可；其余是截图工具与内置查看器自带的快捷键，只作展示，不能修改。":
      "The first three can be changed under Settings → Shortcuts — click the input box and press a new combo. The rest are built into the capture tool and the viewer; they are listed for reference only.",
    "截图 · 工具切换：选择 / 矩形 / 椭圆 / 箭头 / 画笔 / 马赛克 / 文字（内置，不可修改）":
      "Capture · switch tool: Select / Rectangle / Ellipse / Arrow / Brush / Mosaic / Text (built in, not editable)",
    "截图 · 撤销（内置，不可修改）": "Capture · undo (built in, not editable)",
    "截图 · 恢复（内置，不可修改）": "Capture · redo (built in, not editable)",
    "截图 · 另存为（内置，不可修改）": "Capture · save as (built in, not editable)",
    "截图 · 完成（内置，不可修改）": "Capture · finish (built in, not editable)",
    "截图 · 取消（内置，不可修改）": "Capture · cancel (built in, not editable)",
    "截图 · 正方形选区（内置，不可修改）": "Capture · square selection (built in, not editable)",
    "图片查看器 · 切换图片（内置，不可修改）": "Image viewer · switch image (built in, not editable)",
    "图片查看器 · 缩放复位到 100%（内置，不可修改）": "Image viewer · reset zoom to 100% (built in, not editable)",
    "图片查看器 · 关闭（内置，不可修改）": "Image viewer · close (built in, not editable)",
    "双击": "Double-click",
    "右键": "Right-click",

    /* ---------- v1.1.8 新增 / 变更内容 ---------- */
    "内置区域截图与标注，Ctrl + Alt + S 即截即存；截图自动挂到屏幕顶部的一条绳子上，鼠标移到顶部即展开，离开自行收起。 单击即可复制，双击用内置查看器打开，暂时用不上的丢进图片篮子。":
      "Built-in region capture and annotation — Ctrl + Alt + S to capture and save; screenshots are hung on a rope at the top of the screen that unfolds when you move the mouse there and hides when you leave. Click to copy, double-click to open in the built-in viewer, and drop the ones you don't need into the basket.",
    "内置截图与标注": "Built-in capture & annotation",
    "Ctrl + Alt + S 调出区域截图，支持多屏、选区拖动缩放与放大镜；内置矩形、箭头、马赛克、文字等标注，截完直接上绳或贴图置顶。":
      "Press Ctrl + Alt + S for region capture with multi-monitor support, drag-to-resize selection and a magnifier; annotate with rectangles, arrows, mosaic, text and more, then hang it on the rope or pin it on top.",
    "图片与文字收藏": "Favorite images & text",
    "图片篮子与文字笔记均可收藏，多选批量操作，一键进入收藏模式只看已收藏内容；黄色星标一目了然，重启后依然保留。":
      "Favorites work in both the image basket and text notes — multi-select for batch actions, and one tap enters favorites mode to show only starred items; yellow stars make them obvious at a glance and persist across restarts.",
    "右键收藏 / 取消收藏，可多选批量；进入收藏模式只看已收藏图片":
      "Right-click to favorite / unfavorite, with multi-select batch actions; enter favorites mode to see only starred images",
    "可收藏 / 取消收藏，进入收藏模式快速回看常用内容":
      "Favorite / unfavorite items and enter favorites mode to quickly revisit frequently used content",
    "区域截图 / 标注": "Region capture / annotate",
    "图绳自带区域截图与标注（Ctrl + Alt + S），截完自动收集、按内容去重、排在顶部随时取用，不用再切到系统截图工具；同时仍兼容剪贴板与「屏幕截图」文件夹的图片收集，暂时不用的图片可以收进篮子。":
      "PicRope has its own region capture and annotation (Ctrl + Alt + S): after capturing, images are collected automatically, de-duplicated by content and lined up at the top for instant use — no need to switch to the system screenshot tool. It still also collects images from the clipboard and the Screenshots folder, and you can stash unused ones in the basket.",
    "图绳自带区域截图与标注，也负责截图之后的收集与管理，来源有三处：":
      "PicRope has built-in region capture and annotation, and also handles collection and management after capture, from three sources:",
    "内置截图": "Built-in capture",
    "：按": ": press",
    "调出区域截图（可在「设置 → 快捷键」自定义），支持多屏、选区拖动 / 移动 / 缩放与局部放大镜；工具栏内置矩形、椭圆、箭头、画笔、马赛克与文字标注，可撤销 / 重做；完成后自动写入剪贴板并挂到绳子上，也可另存或贴图置顶":
      "to invoke region capture (customizable in Settings → Shortcuts), with multi-monitor support, drag / move / resize selection and a local magnifier; the toolbar offers rectangle, ellipse, arrow, brush, mosaic and text annotation, with undo / redo; on finish it writes to the clipboard and hangs on the rope, or you can save a copy or pin it on top",
    "等系统截图后，图片同样会自动保存并挂上绳子":
      "and other system screenshots, the image is also saved and hung on the rope automatically",
    "：系统截图工具存入的图片也会被收集": ": images saved by the system screenshot tool are also collected",
    "剪贴板收集行为可以在托盘菜单里分别关闭：":
      "Clipboard collection can be turned off separately from the tray menu:",
    "打开。窗口左侧是分区导航（功能 / 录屏 / 文字工具 / 快捷键 / 外观 / 数据 / 其他 / 关于），点击切换到对应页面，每页独立滚动；切换主题时会保留当前页面、窗口位置与滚动位置。":
      "to open. The left side has section navigation (Features / Recording / Text tools / Shortcuts / Appearance / Data / Others / About); click to switch pages, each scrolling independently; switching themes keeps the current page, window position and scroll position.",
    "搜索清空后": "After clearing search",
    "回到顶部（默认）/ 保持选中，应用于图片篮子与文字笔记；保持选中时清空搜索会恢复多选项与当前项，并滚动到选中内容":
      "Back to top (default) / Keep selection, applies to the image basket and text notes; when keeping selection, clearing search restores multi-selection and the current item, and scrolls to the selected content",
    "立即 / 0.3 / 0.8 / 1.2 / 1.5 秒 / 从不，默认 1.2 秒；立即在鼠标离开后马上收起，从不仅关闭自动收起":
      "Immediate / 0.3 / 0.8 / 1.2 / 1.5 s / Never, default 1.2 s; Immediate hides as soon as the mouse leaves, Never disables auto-hide",
    "显示延迟": "Show delay",
    "鼠标碰到屏幕顶边后停留多久才展开挂绳：立即 / 0.2 / 0.3 / 0.5 / 0.8 秒，默认 0.3 秒；立即则鼠标一到顶边马上展开":
      "How long the cursor must rest at the top edge before the rope expands: Immediate / 0.2 / 0.3 / 0.5 / 0.8 s, default 0.3 s; Immediate expands as soon as the cursor reaches the top edge",
    "「显示 / 收起挂绳」「区域截图」与「录屏」的热键都可以自定义：点进输入框，按下新的组合键即可，默认分别为":
      "The Show / hide rope, Region capture and Recording hotkeys are all customizable: click the input box and press a new combo; the defaults are",
    "与": "and",
    "主题、挂绳外观、卡片尺寸、不透明度等选项都是平铺的分段选择，单击即切换。":
      "Theme, rope skin, card size, opacity and other options are flat segmented selectors — click to switch.",
    "后，启动时会自动查询新版本；发现新版本时可下载并启动安装程序；右侧「项目链接」可用默认浏览器打开图绳项目主页。":
      "is on, it checks for new versions on launch; when a new version is found you can download and run the installer; the Project link on the right opens the PicRope project home page in your default browser.",
    "显示 / 收起挂绳（默认，可在设置 →「快捷键」中修改）":
      "Show / hide rope (default; change it under Settings → Shortcuts)",
    "区域截图与标注（默认，可在设置 →「快捷键」中修改）":
      "Region capture & annotation (default, editable in Settings → Shortcuts)",
    "系统截图，图片经剪贴板自动收集":
      "System screenshot; the image is collected automatically via the clipboard",
    "外观新增主题（跟随系统 / 浅色 / 深色）与文字渲染（平滑 / 清晰），切换立即生效，全界面支持深色；界面语言新增「跟随系统」并作为默认；四个下拉改为分段选择；全界面字号增大 2px，图片篮子固定一行 6 张，文字笔记上限默认调整为 500；新增主题色预设与行内色相、饱和度、亮度自定义，颜色实时应用并保存，按钮、列表选中与悬停、设置侧边栏和托盘菜单配色联动；修复选中项文字裁切、设置页右侧超出、主题色切换后字体或样式变化、英文底部说明遮挡及「待挂 / 已挂」按钮边缘裁切等问题；颜色滑块不再占用页面滚轮，调节行高与其他设置项保持一致；禁用状态的主按钮也随主题色变化；数据区新增清除无关图片、清空图片篮子和清空文字笔记，软件目录内待清理图片移入回收站，外部原图保留，相关窗口与存储统计同步刷新；软件数据目录内的图片改用相对路径保存，备份导入新设备或不同目录后可正确读取，旧版绝对路径备份支持自动迁移；面板关闭叉号居中并保留红色悬停效果；修复中文弹窗标准按钮显示英文，以及多屏下窗口首次在新屏幕打开时落到主屏的问题":
      "Appearance adds a theme (Follow system / Light / Dark) and text rendering (Smooth / Sharp), applied instantly with full dark-mode support across the interface; interface language adds Follow system as the default; four dropdowns become segmented selectors; overall font size increased by 2px, the image basket is fixed at 6 per row, and the text notes default limit is now 500; adds theme-color presets with inline hue, saturation and lightness customization — colors apply and save in real time, with buttons, list selection and hover, the settings sidebar and tray menu all linked; fixes selected-item text clipping, the settings page overflowing on the right, font or style changes after switching the theme color, English footer text being covered, and clipped edges of the To-hang / Hung buttons; color sliders no longer consume the page scroll wheel and their row height matches other settings; disabled primary buttons also follow the theme color; the Data section adds Clear unrelated images, Clear image basket and Clear text notes — images to be cleaned inside the program folder go to the Recycle Bin while external originals are kept, and related windows and storage stats refresh in sync; images inside the program data folder are now saved with relative paths, so backups imported to a new device or a different folder read correctly, and legacy absolute-path backups migrate automatically; the panel close cross is centered and keeps its red hover effect; fixes Chinese dialog standard buttons showing in English, and windows landing on the primary screen the first time they open on a new monitor in a multi-monitor setup",

    /* ---------- v1.2.0 官网更新 ---------- */
    "v1.2.1 · 录屏胶卷 · 标注可拖动 · 内置翻译": "v1.2.1 · Recording roll · Movable annotations · Built-in translation",
    "Ctrl + Alt + R 选择窗口、自定义区域或全屏开始录制；画面取自系统合成器并优先显卡硬件编码，只编码画面变化的帧，录制时不卡。控制条支持暂停、取消与停止，录好的视频收进「录屏胶卷」，首帧缩略图一目了然。":
      "Press Ctrl+Alt+R to record a window, a custom region or the full screen; frames come from the system compositor with GPU hardware encoding and only changed frames are encoded, so recording stays smooth. The control bar supports pause, cancel and stop, and finished videos land in the Recording roll with first-frame thumbnails at a glance.",
    "Ctrl + Alt + S 调出区域截图，支持多屏、选区拖动缩放与放大镜；内置矩形、椭圆、箭头、画笔、马赛克与文字标注，截完直接上绳或贴图置顶。画好的标注还能拖动调整位置。":
      "Press Ctrl+Alt+S for region capture with multi-monitor support, drag-to-resize selection and a magnifier; annotate with rectangles, ellipses, arrows, brush, mosaic and text, then hang it on the rope or pin it on top. Finished annotations can also be dragged to reposition.",
    "识别选区文字并可直接翻译，结果窗口左右对照原文与译文；识别使用 Windows 自带引擎，完全离线，无需安装语言包；翻译已内置默认接口，开箱即用。":
      "Recognizes the selection and translates it, showing the original and the translation side by side; recognition uses the engine built into Windows, fully offline with no language packs, and translation works out of the box with a built-in default API.",
    "图片、文字与录屏都能收藏，支持多选批量与收藏模式；五套挂绳主题、明暗模式与自定义主题色，界面和卡片一起切换。":
      "Images, text and recordings can all be favorited, with batch selection and a favorites mode; five rope themes, light/dark modes and a custom accent color style the interface and cards together.",
    "控制条支持暂停 / 取消 / 停止，且不会被录进画面":
      "The bar supports pause / cancel / stop and is never captured",
    "录好的视频收进「录屏胶卷」：首帧缩略图、搜索、多选与收藏":
      "Finished videos go to the Recording roll: first-frame thumbnails, search, multi-select and favorites",
    "新增录屏胶卷：挂绳菜单在文字笔记与设置之间新增入口并带数量角标，托盘菜单同步新增；一行 6 个首帧缩略图，支持搜索、多选、双击播放、右键定位与删除，底部显示数量与占用空间":
      "New Recording roll: a new entry between Text notes and Settings on the rope menu with a count badge, plus Recording roll… in the tray menu; six first-frame thumbnails per row with search, multi-select, double-click to play, right-click to locate or delete, and total count and size at the bottom",
    "录屏胶卷支持收藏：右键收藏 / 取消收藏可多选批量，缩略图右上角显示黄色星标，标题栏一键只看已收藏；收藏记录持久化并随数据备份保留":
      "Favorites in the Recording roll: favorite / unfavorite from the context menu with multi-select batch, a yellow star on thumbnails, and a header toggle to view favorites only; favorites persist and travel with data backups",
    "录屏控制条新增「取消」按钮：立即停止并删除本次录制产物；同时不再弹出录制成功与失败的系统通知，录制失败仍保留错误提示":
      "New Cancel button on the recording bar: stops and deletes the current recording immediately; system notifications for recording success and failure are no longer shown, while failures still display an error dialog",
    "录屏控制条新增「取消」按钮：立即停止并删除本次录制产物，取消时不弹系统通知；同时不再弹出录制成功与失败的系统通知，录制失败仍保留错误提示":
      "New Cancel button on the recording bar: stops and deletes the current recording immediately without any system notification; notifications for recording success and failure are also removed, while failures still display an error dialog",
    "截图标注可拖动：矩形、椭圆、箭头（以及画笔、马赛克）画好后都能拖动移动，选择工具与当前绘制工具下均可操作，移动范围限制在选区内":
      "Movable annotations: rectangles, ellipses and arrows (plus brush and mosaic) can be dragged after drawing, both with the Select tool and while the current drawing tool is active, staying within the selection",
    "内置默认翻译接口：开箱即用，appid 与密钥默认以密文圆点显示，界面下方小字提示谨慎替换（替换后无法恢复默认，除非重装软件）":
      "Built-in default translation API: works out of the box; the appid and secret key are shown as masked dots, with a small note below warning that replacing them cannot be undone without reinstalling",
    "内置百度翻译接口并支持 DeepL API：百度账号开箱即用，DeepL 可填写自己的 API Key；百度 appid 与密钥默认以密文显示，页底明确注明内置的是百度翻译接口":
      "Built-in Baidu Translate API with DeepL API support: the Baidu account works out of the box, while DeepL uses your own API Key; Baidu appid and secret key are masked by default, and the note at the bottom clearly identifies Baidu as the built-in API",
    "挂绳菜单自定义：「设置 → 功能」新增三态一级开关与图片篮子 / 文字笔记 / 录屏胶卷 / 设置四个细项，全选、半勾选、取消状态自动同步":
      "Rope menu customization: Settings → Features adds a tri-state parent switch with four sub-items — Image basket / Text notes / Recording roll / Settings — that automatically show checked, indeterminate or unchecked",
    "自动清理新增录屏胶卷上限（默认 100）；图片、文字笔记、录屏胶卷的收藏内容作为最后删除项，超出上限时优先从最旧的未收藏内容删起":
      "Auto-clean adds a Recording roll limit (default 100); favorites in images, text notes and the Recording roll are deleted last, with the oldest non-favorites removed first when over the limit",
    "数据与设置优化：存储空间统计新增录屏文件；新增清除无关视频与清空录屏胶卷；数据页按钮统一 4 个汉字宽度，修复扫描按钮显示不全与挂绳收起按钮背景被裁切":
      "Data and settings polish: storage scan now includes recordings; adds Clear unrelated videos and Clear recording roll; data page buttons keep the width of four Chinese characters in Chinese, and fixes the clipped scan button and rope collapse button background",
    "录好的视频在哪里看？": "Where can I find my recordings?",
    "点挂绳右侧的「录屏胶卷」按钮，或从托盘菜单打开「录屏胶卷…」。面板会为每个视频自动截取首帧作为缩略图，一行 6 个；支持搜索、多选、双击播放、右键收藏或删除。文件默认保存在 data/Recordings，可在「设置 → 录屏」更改。":
      "Click the Recording roll button on the right side of the rope, or open Recording roll… from the tray menu. The panel uses the first frame of each video as its thumbnail, six per row, with search, multi-select, double-click to play, and right-click to favorite or delete. Files are saved in data/Recordings by default and can be changed under Settings → Recording.",
    "新上限低于当前已存数量时，确认后只会先保存上限；实际清理会在下一次添加或删除图片 / 文字 / 录屏时进行。超出部分会先删时间最早的未收藏内容，收藏内容作为最后删除项。":
      "When the new limit is lower than the current count, confirming only saves the limit; cleanup happens on the next add or delete of an image / text / recording. The oldest non-favorite items are removed first, and favorites are deleted last.",

    /* ---------- 文档页 · v1.2.0 ---------- */
    "从安装到日常使用，按顺序读一遍大约十分钟。适用于 1.2.1 版本，Windows 10 / 11 64 位。":
      "From install to daily use, about ten minutes read in order. Written for 1.2.1 on Windows 10 / 11 64-bit.",
    "调出区域截图（可在「设置 → 快捷键」自定义），支持多屏、选区拖动 / 移动 / 缩放与局部放大镜；工具栏内置矩形、椭圆、箭头、画笔、马赛克与文字标注，可撤销 / 重做；矩形、椭圆、箭头等标注画好后可以直接拖动调整位置（选择工具下按住内部或线条，当前绘制工具下按住同类标注的描边即可）；完成后自动写入剪贴板并挂到绳子上，也可另存或贴图置顶":
      "to invoke region capture (customizable in Settings → Shortcuts), with multi-monitor support, drag / move / resize selection and a local magnifier; the toolbar offers rectangle, ellipse, arrow, brush, mosaic and text annotation, with undo / redo; finished rectangles, ellipses, arrows and other annotations can be dragged to reposition (hold inside or on a line with Select, or on the same kind of annotation's outline in the drawing tool); on finish it writes to the clipboard and hangs on the rope, or you can save a copy or pin it on top",
    "开始后屏幕上会出现悬浮控制条，显示计时，可随时暂停 / 继续、取消（立即停止并丢弃本次录制、删除文件）或停止，也能拖到任意位置；控制条与录制边框不会被录进画面。录制成功或失败不会再弹出系统通知，录制失败时仍会给出错误提示。":
      "Once recording starts a floating bar appears with elapsed time and pause/resume, cancel (stops immediately, discards the recording and deletes the file) and stop, and you can drag it anywhere; neither the bar nor the recording frame is captured. Recording success and failure no longer raise system notifications; failures still show an error dialog.",
    "开始后屏幕上会出现悬浮控制条，显示计时，可随时暂停 / 继续、取消（立即停止并丢弃本次录制、删除文件）或停止，也能拖到任意位置；控制条与录制边框不会被录进画面。取消录制以及录制成功或失败都不会再弹出系统通知或托盘气泡，录制失败时仍会给出错误提示。":
      "Once recording starts a floating bar appears with elapsed time and pause/resume, cancel (stops immediately, discards the recording and deletes the file) and stop, and you can drag it anywhere; neither the bar nor the recording frame is captured. Cancelling, success and failure are all silent with no system notification or tray balloon; failures still show an error dialog.",
    "录屏胶卷": "Recording roll",
    "录好的视频收在「录屏胶卷」里：挂绳右侧竖排按钮中位于文字笔记和设置之间（带数量角标），托盘菜单也有":
      "Finished videos live in the Recording roll: on the rope's right-hand buttons it sits between Text notes and Settings (with a count badge), and the tray menu also has",
    "录屏胶卷…": "Recording roll…",
    "入口。": ".",
    "面板与图片篮子一致：一行 6 个缩略图，自动截取视频首帧作为封面（居中裁成圆角方形并叠加播放角标），始终预留滚动条位置":
      "The panel matches the image basket: six thumbnails per row, using each video's first frame as its cover (center-cropped to a rounded square with a play badge), always reserving room for the scrollbar",
    "按文件名实时搜索，支持清空搜索、鼠标拖动框选与":
      "Search by file name as you type, clear the search, drag to box-select and",
    "多选": "multi-select",
    "双击播放视频；右键可": "Double-click to play; right-click to",
    "收藏": "Favorite",
    "取消收藏": "Unfavorite",
    "（按当前多选批量）、": " (batch on the current selection), ",
    "播放": "Play",
    "；底部有": "; the bottom has",
    "删除所选": "Delete selected",
    "已收藏的视频缩略图右上角显示黄色星标；标题栏":
      "Favorited videos show a yellow star at the top-right of the thumbnail; the header's",
    "进入收藏": "View favorites",
    "可只看已收藏，收藏记录重启后保留":
      "shows only favorites, and favorites persist across restarts",
    "底部状态栏显示总数与占用空间，选中后显示已选择数量":
      "The status bar shows the total count and disk usage, and the number selected when items are selected",
    "超出「录屏胶卷上限」自动清理时，优先删除时间最早的未收藏录屏，收藏内容最后删除":
      "When the Recording roll limit triggers auto-clean, the oldest non-favorite recordings are removed first and favorites are deleted last",
    "取色记录按最近使用排序，相同颜色合并置顶；默认上限 500 色，自动清理时先删除最旧的非收藏颜色":
      "Color history is ordered by recent use, merges identical colors at the top, defaults to 500 colors, and removes the oldest non-favorite colors first during auto-clean",
    "勾选后可分别设置图片、文字笔记与录屏胶卷的上限；超出上限时先删除时间最早的未收藏内容，收藏内容作为最后删除项":
      "Tick to set separate limits for images, text notes and the Recording roll; when over a limit, the oldest non-favorite items are removed first and favorites are deleted last",
    "录屏胶卷上限": "Recording roll limit",
    "录像目录中的 mp4 总数上限，默认 100；调整后立即按新上限清理":
      "Maximum number of mp4 files in the recording folder, default 100; changing it cleans up to the new limit right away",
    "挂绳菜单": "Rope menu",
    "一级三态开关，含图片篮子 / 文字笔记 / 录屏胶卷 / 设置四个二级细项，决定挂绳右侧竖排按钮显示哪些；全选为勾选、任一未选为半勾选、全不选为取消，点击一级可在全选与全不选间切换":
      "A tri-state top-level switch with four second-level items: Image basket / Text notes / Recording roll / Settings, choosing which buttons appear on the rope's right side; all checked shows checked, any unchecked shows indeterminate, none checked shows unchecked, and clicking the top level toggles between all and none",
    "点击整行展开明细，右侧按钮扫描；异步统计图片篮子、文字笔记、录屏胶卷、配置与其它占用，勾选自动清理时同时显示当前数量与上限":
      "Click the row to expand details; the button on the right scans asynchronously and totals the image basket, text notes, recording roll and config/other usage, showing current counts and limits when auto-clean is ticked",
    "点击整行展开明细，右侧按钮扫描；分别统计图片文件、文字笔记 JSON、录屏文件，以及由配置文件、图片/录屏路径文件和取色记录文件等组成的「配置与其它」":
      "Click the row to expand details; scanning separately totals image files, the text-notes JSON, recording files, and Config & other metadata such as config, image/recording path files and color-history data",
    "清除无关图片": "Clear unrelated images",
    "扫描图片收集目录中未被软件记录引用的图片并移入回收站":
      "Scans the capture folder for images not referenced by PicRope and moves them to the Recycle Bin",
    "清除无关视频": "Clear unrelated videos",
    "扫描录像目录中不受软件控制的视频（只保留软件自己录制的":
      "Scans the recording folder for videos not managed by PicRope (keeping only files recorded by PicRope named",
    "录屏_yyyyMMdd_HHmmss.mp4": "录屏_yyyyMMdd_HHmmss.mp4",
    "）并移入回收站": ") and moves them to the Recycle Bin",
    "清空图片篮子": "Clear image basket",
    "清空挂绳与图片篮子中的全部图片，软件数据目录内的图片移入回收站，外部原图保留":
      "Clears all images on the rope and in the image basket; images inside the data folder go to the Recycle Bin while external originals are kept",
    "清空文字笔记": "Clear text notes",
    "永久删除全部文字笔记，无法撤销": "Permanently deletes all text notes; this cannot be undone",
    "清空录屏胶卷": "Clear recording roll",
    "清空录屏胶卷中的全部录屏，文件移入回收站":
      "Clears all recordings in the recording roll and moves the files to the Recycle Bin",
    "清除无关图片与清除无关视频只清理不受软件控制、通过移动或复制等方式放入对应文件夹的图片或视频。":
      "Clear unrelated images and Clear unrelated videos only remove images or videos not managed by PicRope that were placed in the corresponding folder by moving, copying or other means.",
    "文字工具": "Text tools",
    "识别语言": "Recognition language",
    "自动（跟随系统）/ 中文 / 英文；识别使用 Windows 自带引擎，完全离线":
      "Auto (follow system) / Chinese / English; recognition uses the engine built into Windows and works fully offline",
    "翻译服务": "Translation service",
    "内置百度翻译；appid 与密钥已提供默认值，打开即可使用":
      "Baidu Translate built in; a default appid and secret key are provided, so it works out of the box",
    "appid / 密钥": "appid / secret key",
    "默认以圆点密文显示；可填自己的百度翻译账号并点":
      "Shown as masked dots by default; you can enter your own Baidu Translate account and click",
    "验证。请谨慎替换，替换后无法恢复默认（除非重装软件）":
      "to verify. Replace with care — once replaced, the default cannot be restored without reinstalling.",
    "测试翻译": "Test translation",
    "重置所有设置项，保留图片、图片收藏、文字笔记与录屏收藏；可选择立即重启":
      "Resets all settings while keeping images, image favorites, text notes and recording favorites; you can restart right away",
    "新增「录屏胶卷」：挂绳菜单在文字笔记与设置之间新增入口并带数量角标，托盘菜单同步新增「录屏胶卷…」；面板沿用图片篮子的一行 6 个缩略图布局并为每个视频自动截取首帧作封面（居中裁成圆角方形、叠加播放角标），支持按文件名搜索、清空搜索、拖动框选与 Ctrl / Shift 多选、双击播放、右键播放 / 在文件夹中显示 / 删除（移入回收站）、打开文件夹，底部显示总数与占用空间；录屏胶卷支持收藏（右键收藏 / 取消收藏可多选批量、缩略图右上角黄色星标、标题栏进入收藏只看已收藏，收藏记录持久化并随备份保留）；录屏控制条新增「取消」按钮（停止并删除本次录制产物），同时取消录制成功与失败的系统通知；截图标注新增拖动移动（矩形、椭圆、箭头及画笔、马赛克绘制后都能拖动，选择工具下按住内部或线条、当前绘制工具下按住同类标注描边即可移动，范围限制在选区内）；内置默认翻译接口账号，旧配置为空时自动启用，设置中 appid 与密钥默认以密文圆点显示并提示谨慎替换（替换后无法恢复默认，除非重装软件）；设置「功能」新增挂绳菜单一级三态设置与图片篮子 / 文字笔记 / 录屏胶卷 / 设置四个二级细项；自动清理新增录屏胶卷上限（默认 100），图片、文字笔记与录屏胶卷的收藏内容作为最后删除项，超出上限时优先删除最旧的未收藏内容；数据页存储空间扫描新增录屏文件统计、「图片」改为「图片篮子」，新增清除无关视频与清空录屏胶卷，底部小字说明清除无关图片 / 视频的范围，右侧按钮中文下统一按 4 个汉字宽度并修复扫描按钮显示不全；修复录屏胶卷预览图比例错误只显示左上角、翻译说明小字未与一级设置对齐、挂绳收起按钮悬停背景被裁切等问题":
      "New Recording roll: a new entry between Text notes and Settings on the rope menu with a count badge, plus Recording roll… in the tray menu. The panel keeps the image basket's six-per-row thumbnail grid and uses each video's first frame as its cover (center-cropped to a rounded square with a play badge), with file-name search, clear search, drag box-select and Ctrl / Shift multi-select, double-click to play, right-click Play / Show in folder / Delete (move to Recycle Bin), an Open folder button, and total count and disk usage at the bottom. Favorites in the Recording roll: favorite / unfavorite from the context menu with multi-select batch, a yellow star at the top-right, and a header View favorites toggle; favorites persist and travel with backups. The recording bar adds a Cancel button that stops and deletes the current recording, and system notifications for recording success and failure are removed. Screenshot annotations can now be dragged: rectangles, ellipses, arrows, brush and mosaic all move after drawing — hold inside or on a line with Select, or on the same kind of annotation's outline in the drawing tool — staying within the selection. A built-in default translation account is enabled automatically when the saved config is empty; the appid and secret key are shown as masked dots with a note warning that replacing them cannot be restored without reinstalling. Settings → Features adds a tri-state Rope menu switch with four sub-items: Image basket / Text notes / Recording roll / Settings. Auto-clean adds a Recording roll limit (default 100); favorites in images, text notes and the Recording roll are deleted last, with the oldest non-favorites removed first. The Data page storage scan now counts recordings, renames the 图片 row to 图片篮子, adds Clear unrelated videos and Clear recording roll, adds a footnote explaining what Clear unrelated images / videos removes, keeps data page buttons at four Chinese characters wide in Chinese, and fixes the clipped scan button. Fixes: Recording roll thumbnails showing only the top-left corner due to wrong scale, the built-in translation note not aligning with top-level settings, and the rope collapse button's hover background being clipped.",

    /* ---------- v1.2.0 最终补充：悬停预览、滑动开关、分级联动 ---------- */
    "悬停预览": "Hover preview",
    "挂绳悬挂图片": "Hang images on the rope",
    "鼠标指向图片时预览": "Preview images on hover",
    "剪贴板与「屏幕截图」文件夹的新图片自动收集并按内容去重；自动上绳与悬停预览同为「挂绳悬挂图片」的二级开关，父开关关闭时只灰化禁用，不改写原选择。":
      "New clipboard and screenshot-folder images are collected automatically and de-duplicated by content. Auto-hang and hover preview are both second-level switches under Hang images on the rope; turning the parent off only grays and disables them without changing their saved choices.",
    "鼠标在挂绳图片上停留片刻，即在下方弹出大图预览；预览不接收鼠标输入，不打断单击复制、双击打开和拖拽，也可在设置中随时关闭。":
      "Pause the pointer over a rope image to show a larger preview below it. The preview does not receive mouse input, so click-to-copy, double-click-to-open and dragging keep working; it can be turned off at any time in Settings.",
    "录好的视频收进「录屏胶卷」：首帧缩略图、搜索、多选与收藏；没有记录时显示清晰的空状态":
      "Finished videos go to the Recording roll with first-frame thumbnails, search, multi-select and favorites; a clear empty state is shown when there are no recordings",
    "新增录屏胶卷：挂绳菜单在文字笔记与设置之间新增入口并带数量角标，托盘菜单同步新增；一行 6 个首帧缩略图，支持搜索、多选、双击播放、右键定位与删除，底部显示数量与占用空间；无记录时显示「还没有录制的视频记录哦」":
      "New Recording roll: a new entry between Text notes and Settings on the rope menu with a count badge, plus a matching tray entry; six first-frame thumbnails per row with search, multi-select, double-click to play, right-click to locate or delete, and total count and size at the bottom; with no recordings it shows “No recorded videos yet”",
    "挂绳图片与设置体验：鼠标悬停片刻显示不拦截操作的大图预览；自动上绳与悬停预览收进「挂绳悬挂图片」二级设置，父项关闭时只灰化禁用、不清空原值":
      "Rope images and settings: pause on a card for a large, input-transparent preview; Auto-hang and hover preview are nested under Hang images on the rope, and turning the parent off only grays and disables them without clearing their values",
    "所有二选一勾选框改为跟随主题色的滑动开关（260ms 平滑动画、整块开关本体可点、无误触焦点外框）；自动清理三个上限仍在关闭时隐藏":
      "Every binary check box is now a theme-colored sliding switch with a smooth 260 ms animation, a fully clickable switch body and no stray focus outline; the three auto-clean limits still hide when auto-clean is off",
    "挂绳菜单自定义：一级改为「全部显示 / 部分显示 / 全部隐藏」平铺三项，四个细项与一级双向同步；「部分显示」固定只保留「设置」，其余三项关闭":
      "Rope menu customization: the parent becomes a flat three-choice selector — Show all / Show some / Hide all — synchronized both ways with four sub-items; Show some is a fixed preset that keeps only Settings enabled",
    "鼠标在挂绳图片上停留片刻，会在图片下方显示大图预览；预览窗口不接收鼠标输入，不会影响单击复制、双击打开或拖拽。该功能可在「设置 → 功能 → 挂绳悬挂图片 → 鼠标指向图片时预览」中关闭。":
      "Pausing the pointer over a rope image briefly shows a larger preview below it. The preview does not receive mouse input, so click-to-copy, double-click-to-open and dragging are unaffected. Turn it off under Settings → Features → Hang images on the rope → Preview images on hover.",
    "挂绳图片总开关；关闭后只不挂图，挂绳本身与顶部弹出照常。下方「新图片自动上绳」和「鼠标指向图片时预览」会变灰禁用，但不会连带改写它们原先的开关值":
      "Master switch for images on the rope; when off, images are not hung while the rope itself and top-edge pop-up still work. Auto-hang new images and Preview images on hover turn gray and are disabled, but their saved switch values are not changed",
    "「挂绳悬挂图片」的二级开关，与托盘菜单同步；关闭后新图先收进图片篮子，需要时再挂上绳子。父开关关闭时仅灰化禁用，原值保留":
      "A second-level switch under Hang images on the rope, synchronized with the tray menu; when off, new images go to the Image basket until you hang them. Turning the parent off only grays and disables it while preserving its value",
    "「挂绳悬挂图片」的二级开关；鼠标在挂绳图片上停留片刻后显示不拦截操作的大图预览，关闭后不再弹出，状态会保存。父开关关闭时仅灰化禁用，原值保留":
      "A second-level switch under Hang images on the rope; pausing on a rope image shows a large preview that never intercepts input. When off, no preview appears, and the choice is saved. Turning the parent off only grays and disables it while preserving its value",
    "开启后展开图片、文字笔记与录屏胶卷三个上限设置，关闭时隐藏；超出上限时先删除时间最早的未收藏内容，收藏内容作为最后删除项":
      "When on, expands the three limits for images, text notes and the Recording roll; when off, the limits are hidden. Over a limit, the oldest non-favorite items are removed first and favorites are deleted last",
    "一级为「全部显示 / 部分显示 / 全部隐藏」三项平铺选择，含图片篮子 / 文字笔记 / 录屏胶卷 / 设置四个二级滑动开关；一级与细项双向同步，「部分显示」固定为只保留「设置」，其余三项关闭":
      "The parent is a flat three-choice selector — Show all / Show some / Hide all — with four second-level sliding switches: Image basket / Text notes / Recording roll / Settings. Parent and sub-items stay synchronized both ways; Show some is a fixed preset that keeps only Settings enabled.",
    "没有录制记录时显示「还没有录制的视频记录哦」，不显示快捷键提示":
      "When there are no recordings, shows “No recorded videos yet” instead of a shortcut hint",
    "新增「录屏胶卷」：挂绳菜单在文字笔记与设置之间新增入口并带数量角标，托盘菜单同步新增「录屏胶卷…」；面板沿用图片篮子的一行 6 个缩略图布局并为每个视频自动截取首帧作封面，支持搜索、拖动框选、Ctrl / Shift 多选、双击播放、右键播放 / 定位 / 删除、打开文件夹、总数与占用空间及收藏；没有记录时显示「还没有录制的视频记录哦」；录屏控制条新增「取消」按钮并取消录制成功 / 失败的系统通知；截图标注支持拖动移动；内置默认翻译接口账号并以密文显示；新增挂绳图片悬停预览，预览不接收鼠标输入、不打断复制 / 打开 / 拖拽；设置页所有二选一勾选框改为跟随主题色的 260ms 平滑滑动开关，只有开关本体响应点击且无焦点外框；自动上绳与悬停预览收进「挂绳悬挂图片」二级设置，关闭父项时只灰化禁用而不改写原值；挂绳菜单一级改为「全部显示 / 部分显示 / 全部隐藏」平铺三项，部分显示固定只保留设置，四个细项与一级双向同步；自动清理新增录屏胶卷上限，三个上限在关闭自动清理时隐藏；数据页新增录屏统计、清除无关视频与清空录屏胶卷；修复录屏胶卷预览比例、挂绳菜单联动、开关状态不同步与构建工具链等问题":
      "New Recording roll: an entry with a count badge between Text notes and Settings on the rope menu, plus Recording roll… in the tray menu. The panel keeps the six-per-row first-frame thumbnail grid and adds search, drag selection, Ctrl / Shift multi-select, double-click to play, right-click Play / Locate / Delete, Open folder, total count and size, and favorites; with no recordings it shows “No recorded videos yet”. The recording bar adds Cancel and removes success/failure system notifications; screenshot annotations can be dragged; a built-in default translation API is masked in Settings. Rope images gain an input-transparent hover preview that never blocks copying, opening or dragging. Every binary check box becomes a theme-colored 260 ms sliding switch whose full body is clickable, with no focus outline; Auto-hang and hover preview move under Hang images on the rope and are only grayed and disabled when the parent is off, without changing their values. The Rope menu parent becomes Show all / Show some / Hide all, with Show some fixed to keep only Settings and synchronized both ways with its four sub-items. Auto-clean adds the Recording roll limit and hides all three limits when off. The Data page gains recording stats, Clear unrelated videos and Clear recording roll. Fixes cover Recording roll thumbnail scaling, rope-menu linking, switch state synchronization and the build toolchain.",

    /* ---------- DeepL 翻译服务 ---------- */
    "识别选区文字并可直接翻译，结果窗口左右对照原文与译文；识别使用 Windows 自带引擎，完全离线，无需安装语言包；翻译默认使用内置的百度翻译接口，开箱即用，也可切换到 DeepL API 并填写自己的 API Key。":
      "Recognizes the selection and translates it, showing the original and translation side by side; recognition uses Windows' built-in engine, fully offline with no language packs. Translation uses the built-in Baidu Translate API by default and works out of the box, or you can switch to DeepL API with your own API Key.",
    "百度翻译 / DeepL；百度翻译使用程序内置账号，打开即可用，DeepL 需填写自己的 API Key":
      "Baidu Translate / DeepL; Baidu uses the account built into the app and works immediately, while DeepL requires your own API Key",
    "百度翻译 · appid / 密钥": "Baidu Translate · appid / secret key",
    "默认以圆点密文显示；可替换为自己的百度翻译账号并点":
      "Shown as masked dots by default; you can replace them with your own Baidu Translate credentials and click",
    "验证。内置账号被替换后无法恢复默认（除非重装软件）":
      "to verify. Once the built-in credentials are replaced, the defaults cannot be restored without reinstalling.",
    "DeepL · API Key": "DeepL · API Key",
    "选择 DeepL 后显示；填写 DeepL API 账户中的密钥，Free 密钥以":
      "Shown when DeepL is selected; enter the key from your DeepL API account. Free keys end with",
    "结尾并自动使用 Free 接口，Pro 密钥自动使用 Pro 接口":
      "and automatically use the Free endpoint; Pro keys automatically use the Pro endpoint",
    "程序内置的是百度翻译接口，内置账号仅用于「百度翻译」；切换到 DeepL 后需要填写自己的 API Key。":
      "The API built into PicRope is Baidu Translate, and its built-in account is only used for Baidu Translate; switching to DeepL requires your own API Key.",

    /* ---------- 取色器与主题弹窗 ---------- */
    "取色器": "Color picker",
    "从挂绳菜单一键打开全屏取色，像素放大镜实时显示光标颜色；左键复制 HEX，Esc 或右键取消，取到的颜色不会被重复收进文字笔记。":
      "Open full-screen color picking from the rope menu; a pixel magnifier shows the color under the cursor, left-click copies its HEX value, and Esc or right-click cancels. Picked colors are not captured into Text notes.",
    "从挂绳菜单一键打开全屏取色，屏幕保持原亮度，像素放大镜实时显示光标颜色；左键选中后在屏幕右下角弹出可拖动结果卡片，分别复制 HEX 与 RGB，Esc 或右键可取消取色。":
      "Open full-screen color picking from the rope menu without dimming the screen; a pixel magnifier shows the color under the cursor, and left-click opens a draggable result card at the bottom-right with separate Copy HEX and Copy RGB actions. Esc or right-click cancels picking.",
    "挂绳菜单与取色器：新增全屏桌面取色器并默认关闭；一级改为「默认显示 / 自定义 / 全部隐藏」，默认显示图片篮子、文字笔记、录屏胶卷和设置，其他组合自动归为自定义；菜单共 7 项并新增截图、录屏快捷图标，最多同时显示 4 项，打开第 5 项时会弹窗提醒":
      "Rope menu and color picker: a full-screen desktop color picker is added and off by default. The parent options become Default / Custom / Hide all; Default shows Image basket, Text notes, Recording roll and Settings, and any other combination is classified as Custom. The menu has seven items including new Screenshot and Record shortcuts, but at most four may be shown at once; enabling a fifth raises a dialog.",
    "快捷键增强：新增取色器全局快捷键（默认 Ctrl+Alt+1）；显示挂绳、区域截图、录屏、取色器四个可编辑快捷键均支持清空，清空后显示「无」并注销对应热键；开机自启移动到功能页第一项":
      "Shortcuts: a global Color picker shortcut is added with default Ctrl+Alt+1. The four editable shortcuts for the rope, region capture, recording and color picker can all be cleared; clearing shows None and unregisters the hotkey. Start at login moves to the first row of Features.",
    "交互修复：快捷键清空按钮改为自绘内缩边框，修复悬停高亮框顶部显示不全；取色放大镜面板收紧到刚好完整显示 RGB 数值":
      "Interaction fixes: shortcut clear buttons now use custom inset borders, fixing the clipped hover highlight at the top; the color magnifier panel is tightened to fit the full RGB value without extra space.",
    "打开取色器": "Open color picker",
    "统一主题化弹窗：信息、警告、确认、文本输入与文件选择全部改为自绘或主题化界面，跟随深浅模式和主题色变化；挂绳空状态只保留标题与说明，不再显示底部快捷键小字":
      "Unified themed dialogs: information, warnings, confirmations, text input and file selection all use custom or themed surfaces that follow light/dark mode and the accent color. The rope empty state keeps only its title and description, with the bottom shortcut line removed.",
    "在「设置 → 功能 → 挂绳菜单」中打开「取色器」后，挂绳右侧会出现吸管图标。点击后进入全屏桌面取色：像素放大镜实时显示光标位置和颜色值，左键单击会把大写 HEX（例如 ":
      "Enable Color picker under Settings → Features → Rope menu to show the eyedropper button on the rope. Clicking it opens full-screen desktop picking: a pixel magnifier shows the cursor position and color, and left-click copies the uppercase HEX value (for example ",
    "在「设置 → 功能 → 挂绳菜单」中打开「取色器」后，挂绳右侧会出现吸管图标。点击后进入全屏桌面取色，屏幕不会变暗；像素放大镜实时显示光标位置、HEX 与完整 RGB 数值，左键单击后会在当前屏幕右下角弹出可拖动的取色结果卡片，可分别点击":
      "Enable Color picker under Settings → Features → Rope menu to show the eyedropper button on the rope. Clicking it opens full-screen desktop picking without dimming the screen; the pixel magnifier shows the cursor position, HEX and complete RGB values, and left-click opens a draggable result card at the bottom-right of the current screen where you can click",
    "复制 HEX": "Copy HEX",
    "复制 RGB": "Copy RGB",
    "。取色阶段按 ": ". Press ",
    " 或右键取消。结果写入剪贴板时带有图绳自有标记，不会被文字笔记再次收集。":
      " or right-click to cancel while picking. Copied results carry PicRope's own clipboard marker and are not collected by Text notes again.",
    "）复制到剪贴板，":
      ") to the clipboard, ",
    "或右键取消。取色写入剪贴板时带有图绳自有标记，不会被文字笔记再次收集。":
      "or right-click to cancel. The copied color carries PicRope's own clipboard marker, so Text notes does not collect it again.",
    "一级为「默认显示 / 自定义 / 全部隐藏」；二级包含图片篮子 / 文字笔记 / 录屏胶卷 / 设置 / 截图 / 录屏 / 取色器。默认显示 = 原有四项开启，截图、录屏与取色器关闭；其他任意组合自动显示为自定义；全部隐藏 = 七项全关。菜单最多只能同时显示 4 项，打开第 5 项时会弹窗提醒并恢复关闭":
      "The parent options are Default / Custom / Hide all; sub-items are Image basket / Text notes / Recording roll / Settings / Screenshot / Record / Color picker. Default enables the original four and leaves Screenshot, Record and Color picker off; any other combination is shown as Custom, and Hide all disables all seven. At most four may be shown at once; enabling a fifth shows a dialog and switches it back off.",
    "一级为「默认显示 / 自定义 / 全部隐藏」；二级包含图片篮子 / 文字笔记 / 录屏胶卷 / 取色记录 / 设置 / 截图 / 录屏 / 取色器，取色记录位于设置上方。默认显示 = 原有四项开启，其余关闭；菜单最多同时显示 4 项":
      "The parent options are Default / Custom / Hide all; sub-items are Image basket / Text notes / Recording roll / Color history / Settings / Screenshot / Record / Color picker, with Color history above Settings. Default enables the original four and leaves the rest off; at most four may be shown at once.",
    "功能页第一项；绿色版可直接开启，与安装包写入同一注册表项，安装时勾选的自启也能在这里关闭":
      "The first item on the Features page; the portable build can enable it directly, and it uses the same registry value as the installer so that choice can also be changed here.",
    "「显示 / 收起挂绳」「区域截图」「录屏」与「取色器」的热键都可以自定义：点进输入框，按下新的组合键即可，默认分别为":
      "The shortcuts for Show/Hide rope, Region capture, Recording and Color picker are all editable: click an input and press a new combination. Their defaults are",
    "每个可编辑热键右侧都有清空按钮；点击后对应全局热键会被注销，输入框显示「无」，重启后仍保持未绑定状态。再次点进输入框并按下组合键即可重新启用。":
      "Each editable shortcut has a clear button on its right. Clicking it unregisters the hotkey, shows None in the field, and preserves the unbound state across restarts. Click the field and press a new combination to enable it again.",
    "前四项可在「设置 → 快捷键」中修改或清空：点进输入框按下新的组合键即可，右侧按钮可清空为「无」；其余是截图工具与内置查看器自带的快捷键，只作展示，不能修改。":
      "The first four can be edited or cleared under Settings → Shortcuts: click a field and press a new combination, or use the button on its right to clear it to None. The rest are built-in capture-tool and viewer shortcuts shown for reference only.",
    "打开取色器（默认，可在设置 →「快捷键」中修改或清空）":
      "Open color picker (default; editable or clearable under Settings → Shortcuts)",
    "跟随系统 / 浅色 / 深色，默认跟随系统（读取 Windows 应用模式）；设置、挂绳、图片篮子、文字笔记、托盘菜单以及信息 / 警告 / 确认 / 输入 / 文件选择弹窗全部使用主题化设计，并随主题色变化":
      "Follow system / Light / Dark, defaulting to Follow system (reads the Windows app mode). Settings, rope, image basket, text notes, tray menu and all information / warning / confirmation / input / file-selection dialogs use themed designs that follow the accent color.",
    "新增「录屏胶卷」，支持搜索、多选、收藏、首帧缩略图与空状态；录屏控制条提供暂停 / 取消 / 停止，取消录制静默删除文件且不弹系统通知；截图标注支持拖动；翻译默认使用内置百度翻译并支持切换 DeepL API；新增挂绳图片悬停预览、主题色 260ms 滑动开关和统一自绘主题弹窗；挂绳空状态移除底部快捷键小字；开机自启移动到功能页第一项；挂绳菜单调整为「默认显示 / 自定义 / 全部隐藏」，包含图片篮子、文字笔记、录屏胶卷、设置、截图、录屏和默认关闭的取色器，七项中最多同时显示四项，截图与录屏图标可直接触发对应功能；新增全屏桌面取色器、像素放大镜与可拖动取色结果卡片；新增取色器全局快捷键默认 Ctrl+Alt+1，四个可编辑快捷键均支持清空为「无」；自动清理新增录屏胶卷上限；数据页新增录屏统计与清理操作；修复快捷键清空按钮高亮框裁切、录屏胶卷预览比例、DeepL 迁移、菜单联动、开关状态和构建工具链等问题":
      "New Recording roll with search, multi-select, favorites, first-frame thumbnails and an empty state; its bar provides pause / cancel / stop, and cancel silently deletes the file with no system notification. Screenshot annotations can be dragged. Translation uses built-in Baidu Translate by default and supports DeepL API. Adds rope image hover preview, theme-colored 260 ms sliding switches and unified custom themed dialogs. Removes the bottom shortcut line from the rope empty state. Start at login moves to the first row of Features. The rope menu becomes Default / Custom / Hide all with Image basket, Text notes, Recording roll, Settings, Screenshot, Record and a default-off Color picker, allowing at most four of seven items at once; the Screenshot and Record icons trigger their actions directly. Adds a full-screen desktop color picker, pixel magnifier and draggable result card. Adds a global Color picker shortcut with default Ctrl+Alt+1, and all four editable shortcuts can be cleared to None. Auto-clean adds a Recording roll limit; the Data page adds recording stats and cleanup actions. Fixes shortcut-clear hover clipping, Recording roll thumbnail scaling, DeepL migration, menu linking, switch states and the build toolchain.",

    /* ---------- 12 月 19 日截图、贴画与布局补充 ---------- */
    "网页长图": "Long page",
    "已拼接": "Stitched",
    "或": "or",
    "Ctrl + Alt + S 调出区域截图，支持多屏、选区拖动缩放与放大镜；矩形、椭圆、箭头、画笔、文字与贴画均可移动、缩放、旋转，单击即可生成默认对象。马赛克提供矩形、圆形、连续涂抹与多种效果，截完直接上绳或贴图置顶。":
      "Press Ctrl+Alt+S for region capture with multi-monitor support, drag-to-resize selection and a magnifier. Rectangles, ellipses, arrows, brush strokes, text and stickers can all be moved, scaled and rotated, and a single click creates a default object. Mosaic offers rectangles, circles, continuous brush strokes and several effects; then hang the capture on the rope or pin it on top.",
    "确认选区后滚动窗口即可自动拼接，选区外有取景框、右侧实时预览；以已拼接长图为锚点，快速滚动也不会错位。完成后进入长截图编辑画布，可继续裁剪与标注，并按原始分辨率导出。":
      "Scroll the window after confirming the selection to stitch automatically, with a frame around the selection and a live preview on the right; anchoring on the stitched image keeps fast scrolling aligned. On completion, the long screenshot opens in an editing canvas where it can be cropped and annotated further, then exported at its original pixel resolution.",
    "从挂绳菜单一键打开全屏取色，屏幕保持原亮度，像素放大镜实时显示光标颜色；左键选中后在屏幕右下角弹出固定尺寸、可拖动的结果卡片，颜色会即时刷新，分别复制 HEX 与 RGB，Esc 或右键可取消取色。":
      "Open full-screen color picking from the rope menu without dimming the screen; a pixel magnifier shows the color under the cursor. Left-clicking opens a fixed-size draggable result card at the bottom-right that refreshes immediately and offers separate Copy HEX and Copy RGB actions. Esc or right-click cancels picking.",
    "截图编辑增强：矩形、椭圆、箭头、画笔与文字统一支持四角缩放、顶部旋转和拖动移动，单击可生成默认对象；贴画提供 12 个内置图案及「我的贴画」导入 / 删除，自动放置且可自由变换":
      "Screenshot editing upgrades: rectangles, ellipses, arrows, brush strokes and text all support corner scaling, top-handle rotation and dragging, and a single click creates a default object. Stickers include 12 built-in designs plus importing and deleting in My Stickers; they are placed automatically and can be freely transformed.",
    "马赛克与长截图：马赛克独立菜单改为矩形 / 圆形 / 连续涂抹，以及小格 / 大格 / 模糊 / 波点 / 晶体 / 砖纹 / 全黑效果；长截图完成后进入编辑画布，可裁剪、标注并保留原始分辨率导出":
      "Mosaic and long screenshots: the dedicated mosaic menu now offers Rectangle / Circle / Smudge plus Fine Grid / Coarse Grid / Blur / Dots / Crystal / Bricks / Solid Black. A completed long screenshot opens in an editing canvas for cropping and annotation while retaining its original resolution on export.",
    "取色器与交互修复：固定取色结果窗口尺寸并改善颜色即时刷新，文件选择改用系统原生对话框，修复贴画选中残留边框与缩放指针方向":
      "Color picker and interaction fixes: the result window now has a fixed size and refreshes colors immediately; file selection uses native system dialogs; leftover sticker selection borders and resize cursor directions are fixed.",
    "统一主题化弹窗：信息、警告、确认与文本输入改为自绘主题化界面，跟随深浅模式和主题色变化；文件选择调用系统原生对话框；挂绳空状态只保留标题与说明，不再显示底部快捷键小字":
      "Unified themed dialogs: information, warnings, confirmations and text input use custom themed surfaces that follow light/dark mode and the accent color; file selection uses native system dialogs; the rope empty state keeps only its title and description without the bottom shortcut line.",
    "调出区域截图（可在「设置 → 快捷键」自定义），支持多屏、选区拖动 / 移动 / 缩放与局部放大镜；矩形、椭圆、箭头、画笔与文字标注既可拖拽绘制，也可单击生成默认对象，并统一支持四角缩放、顶部旋转与拖动移动。马赛克菜单提供矩形 / 圆形 / 连续涂抹以及小格 / 大格 / 模糊 / 波点 / 晶体 / 砖纹 / 全黑效果；贴画窗口提供 12 个内置贴画与「我的贴画」导入 / 删除，选中后自动放置并可自由变换；长截图完成后会进入编辑画布，可继续裁剪、标注并按原始分辨率导出；完成后自动写入剪贴板并挂到绳子上，也可另存或贴图置顶":
      "to invoke region capture (customizable in Settings → Shortcuts), with multi-monitor support, drag / move / resize selection and a local magnifier. Rectangles, ellipses, arrows, brush strokes and text can be drawn by dragging or created with one click, and all support corner scaling, top-handle rotation and dragging. The mosaic menu offers Rectangle / Circle / Smudge and Fine Grid / Coarse Grid / Blur / Dots / Crystal / Bricks / Solid Black. The sticker window provides 12 built-in stickers and importing / deleting in My Stickers; selected stickers are placed automatically and can be freely transformed. A completed long screenshot enters an editing canvas for further cropping and annotation and exports at its original resolution. On finish, the result is copied to the clipboard and hung on the rope, or saved / pinned on top.",
    "在「设置 → 功能 → 挂绳菜单」中打开「取色器」后，挂绳右侧会出现吸管图标。点击后进入全屏桌面取色，屏幕不会变暗；像素放大镜实时显示光标位置、HEX 与完整 RGB 数值，左键单击后会在当前屏幕右下角弹出固定尺寸、可拖动的取色结果卡片，颜色即时刷新，可分别点击":
      "Enable Color picker under Settings → Features → Rope menu to show the eyedropper on the rope. It captures the desktop without dimming; the pixel magnifier shows the cursor position, HEX and complete RGB values. Left-clicking opens a fixed-size draggable result card at the bottom-right of the current screen, refreshed immediately, where you can click",
    "。取色阶段按": ". Press ",
    "或右键取消。结果写入剪贴板时带有图绳自有标记，不会被文字笔记再次收集。":
      " or right-click to cancel while picking. Copied results carry PicRope's own clipboard marker and are not collected by Text notes again.",
    "跟随系统 / 浅色 / 深色，默认跟随系统（读取 Windows 应用模式）；设置、挂绳、图片篮子、文字笔记、托盘菜单以及信息 / 警告 / 确认 / 输入弹窗全部使用主题化设计，并随主题色变化；文件选择调用系统原生对话框":
      "Follow system / Light / Dark, defaulting to Follow system (reads the Windows app mode). Settings, rope, image basket, text notes, tray menu and information / warning / confirmation / input dialogs use themed designs that follow the accent color; file selection uses native system dialogs.",
    "新增「录屏胶卷」，支持搜索、多选、收藏、首帧缩略图与空状态；录屏控制条提供暂停 / 取消 / 停止，取消录制静默删除文件且不弹系统通知；截图编辑增强：矩形、椭圆、箭头、画笔与文字支持单击创建及旋转、缩放、移动，贴画窗口提供 12 个内置贴画与「我的贴画」导入 / 删除，马赛克改为矩形 / 圆形 / 连续涂抹及多种效果，长截图完成后进入可裁剪和标注的编辑画布并保留原始分辨率；翻译默认使用内置百度翻译并支持切换 DeepL API；新增挂绳图片悬停预览、主题色 260ms 滑动开关和统一自绘主题弹窗；挂绳空状态移除底部快捷键小字；开机自启移动到功能页第一项；挂绳菜单调整为「默认显示 / 自定义 / 全部隐藏」，包含图片篮子、文字笔记、录屏胶卷、设置、截图、录屏和默认关闭的取色器，七项中最多同时显示四项，截图与录屏图标可直接触发对应功能；新增全屏桌面取色器、像素放大镜与固定尺寸可拖动结果卡片；新增取色器全局快捷键默认 Ctrl+Alt+1，四个可编辑快捷键均支持清空为「无」；自动清理新增录屏胶卷上限；数据页新增录屏统计与清理操作；文件选择改用系统原生对话框；修复快捷键清空按钮高亮框裁切、贴画选中边框残留、缩放指针方向、涂抹无法连续拖动、取色窗口尺寸与刷新、录屏胶卷预览比例、DeepL 迁移、菜单联动、开关状态和构建工具链等问题":
      "New Recording roll with search, multi-select, favorites, first-frame thumbnails and an empty state; its control bar provides pause / cancel / stop, and cancel silently deletes the file without a system notification. Screenshot editing gains click-created rectangles, ellipses, arrows, brush strokes and text that can rotate, scale and move; the sticker window provides 12 built-in stickers plus importing and deleting in My Stickers; mosaic offers Rectangle / Circle / Smudge and several effects; a completed long screenshot enters an editing canvas for cropping and annotation while preserving its original resolution. Translation uses built-in Baidu Translate by default and supports DeepL API. Adds rope image hover preview, theme-colored 260 ms sliding switches and unified custom themed dialogs. Removes the bottom shortcut line from the rope empty state. Start at login moves to the first row of Features. The rope menu becomes Default / Custom / Hide all with Image basket, Text notes, Recording roll, Settings, Screenshot, Record and a default-off Color picker, allowing at most four of seven items at once; the Screenshot and Record icons trigger their actions directly. Adds a full-screen desktop color picker, pixel magnifier and fixed-size draggable result card. Adds a global Color picker shortcut with default Ctrl+Alt+1, and all four editable shortcuts can be cleared to None. Auto-clean adds a Recording roll limit; the Data page adds recording stats and cleanup actions. File selection now uses native system dialogs. Fixes shortcut-clear hover clipping, leftover sticker selection borders, resize cursor direction, mosaic smudge dragging, color result window sizing and refresh, Recording roll thumbnail scaling, DeepL migration, menu linking, switch states and the build toolchain.",

    /* ---------- 12 月 19 日晚间补充 ---------- */
    "Ctrl + Alt + S 调出区域截图，支持多屏、选区拖动缩放与放大镜；矩形、椭圆、箭头、画笔、文字与贴画均可移动、缩放、旋转，单击即可生成默认对象。马赛克提供矩形、圆形、连续涂抹与多种效果；贴画窗口先显示占位与加载圆环，再异步载入 512px 原图，截完直接上绳或贴图置顶。":
      "Press Ctrl+Alt+S for region capture with multi-monitor support, drag-to-resize selection and a magnifier. Rectangles, ellipses, arrows, brush strokes, text and stickers can all be moved, scaled and rotated, and a single click creates a default object. Mosaic offers rectangles, circles, continuous brush strokes and several effects. The sticker window shows placeholders and loading rings first, then loads full 512 px images asynchronously; hang the capture on the rope or pin it on top.",
    "支持纵向、横向与全向自动识别拼接，可手动滚动或自动滚动；自动滚动不锁定鼠标，点击期间暂停发送滚轮。拼接使用可扩容画布、位移先验与置信度校验，减少重复内容误判和快速滚动漏帧。完成后进入查看器式编辑画布，可自由拖动、滚轮缩放、独立裁剪、标注并按原始分辨率导出。":
      "Supports vertical, horizontal and omnidirectional stitching, either by manual scrolling or Auto Scroll. Auto Scroll never locks the mouse and pauses wheel injection while clicking. An expandable canvas, previous-shift priors and confidence checks reduce false matches on repeated content and gaps during fast scrolling. The result opens in a viewer-like editing canvas where it can be dragged, wheel-zoomed, freely cropped, annotated and exported at original resolution.",
    "复制的文字也会被收集，和图片一起管理：搜索、多选、一键复制；再次复制相同文字会删除旧记录并在顶部新建，取色器复制的 HEX / RGB 颜色值也会直接加入文字笔记，重复颜色自动去重。":
      "Copied text is collected and managed alongside images with search, multi-select and one-click copy. Copying the same text again deletes the old entry and creates a new one at the top; HEX and RGB values copied from the color picker are also added directly to Text notes, with duplicate colors removed automatically.",
    "可从挂绳菜单或托盘「更多」下方的「工具栏 → 取色器」打开全屏取色，屏幕保持原亮度，像素放大镜实时显示光标颜色；左键选中后在屏幕右下角弹出固定尺寸、可拖动的结果卡片，分别复制 HEX 与 RGB，并同步加入文字笔记。Esc 或右键可取消取色。":
      "Open full-screen color picking from the rope menu or from Tools → Color picker below More in the tray menu. The screen stays bright while the pixel magnifier shows the color under the cursor. Left-clicking opens a fixed-size draggable result card at the bottom-right with separate HEX and RGB copy actions that also add the value to Text notes. Esc or right-click cancels.",
    "贴画窗口": "Sticker window",
    "贴画窗口右下角依次排列「导入贴画」与「使用贴画」，两个按钮等宽并列；「我的贴画」支持导入、选择和删除。窗口打开时先绘制卡片占位图与旋转加载圆环，再在后台载入 512×512 原图，因此首帧出现更快，加载完成后卡片与右侧预览保持原始清晰度。图片未加载完时「使用贴画」保持禁用。":
      "Import Sticker and Use Sticker sit side by side at the bottom-right with equal widths; My Stickers supports importing, selecting and deleting. The window paints placeholders and rotating loading rings first, then loads original 512×512 images in the background so the first frame appears quickly while cards and the preview retain full quality. Use Sticker remains disabled until the selected image is ready.",
    "点击长截图工具后选择纵向、横向或全向模式。可手动滚动目标窗口，也可点击控制条上的「自动滚动」：纵向使用纵向滚轮，横向依次尝试横向滚轮、":
      "Choose Vertical, Horizontal or Omnidirectional after clicking the long-screenshot tool. Scroll the target manually or click Auto Scroll on the control bar: vertical mode sends the vertical wheel, while horizontal mode tries the horizontal wheel, ",
    "系统 UI Automation、传统横向滚动条与": "Windows UI Automation, the legacy horizontal scrollbar and ",
    "Shift + 滚轮": "Shift + wheel",
    "；单步暂时无法配准时会等待画面稳定并自动回退恢复重叠，不再卡住或反复提示。自动滚动不会移动或锁定鼠标，按住鼠标按键期间暂停发送滚轮，到达末尾后自动停止。全向模式会以手动轨迹已覆盖区域的包围盒为固定目标，自动补齐矩形内的空缺；目标覆盖率达到 100% 后立即停止，并按该目标范围生成长图。":
      "; if a single step cannot be aligned yet, it waits for the frame to settle and steps back to recover overlap instead of getting stuck or repeatedly warning. Auto Scroll never moves or locks the mouse, pauses wheel input while a mouse button is held and stops at the end. Omnidirectional mode treats the bounding box of the manually captured path as a fixed target, fills the remaining gaps inside that rectangle, stops immediately at 100% target coverage and exports that target area.",
    "长截图完成后进入独立编辑画布：图片可用滚轮以光标为中心缩放、按住左键拖动、使用":
      "After completion, the result opens in a dedicated editing canvas: zoom around the cursor with the wheel, pan by dragging with the left button, or use",
    "缩放、": "zoom, ",
    "恢复适配。顶部栏跟随明暗主题，左侧显示「长截图编辑」，中间保留裁剪提示，右侧为关闭按钮。未手动裁剪时裁剪框与整张图片同步；手动裁剪可独立调整宽和高，之后仍随对应图片内容缩放和平移，不会因反复缩放累计误差。":
      "to restore fit. A light/dark-neutral top bar shows Long Screenshot Editor on the left, keeps the crop hint centered and places Close on the right. Before manual cropping the frame matches the whole image. Manual cropping allows independent width and height changes, after which the frame continues to scale and pan with its corresponding image content without cumulative drift.",
    "在「设置 → 功能 → 挂绳菜单」中打开「取色器」后，挂绳右侧会出现吸管图标；也可以从托盘右键菜单「更多」下方的「工具栏 → 取色器」直接打开。进入全屏取色后屏幕不会变暗，像素放大镜实时显示光标位置、HEX 与完整 RGB 数值，左键单击会在当前屏幕右下角弹出固定尺寸、可拖动的取色结果卡片，可分别点击":
      "Enable Color picker under Settings → Features → Rope menu to show the eyedropper on the rope; it can also be opened from Tools → Color picker below More in the tray menu. Full-screen picking does not dim the display, and the pixel magnifier shows cursor position, HEX and complete RGB values. Left-clicking opens a fixed-size draggable result card at the bottom-right, where you can click",
    "。复制结果除进入剪贴板外，也会直接加入文字笔记，重复颜色自动去重。取色阶段按":
      ". Copied values enter the clipboard and are also added directly to Text notes, with duplicate colors removed automatically. While picking, press",
    "复制过的文字也会被收集，从托盘菜单的":
      "Copied text is also collected. Open it from",
    "打开。左侧是列表，选中后在右侧查看全文；支持搜索、多选后一次性复制或删除。取色结果卡片复制的 HEX / RGB 颜色值也会直接进入文字笔记，相同颜色不会重复添加。再次复制到相同的文字时，会删除旧记录并在顶部新建一条。":
      ". The list is on the left and the selected full text is on the right, with search plus multi-select copy and delete. HEX / RGB values copied from the color result card also enter Text notes directly, without adding duplicate colors. Copying the same text again deletes the old entry and creates a new one at the top.",
    "贴画窗口重构：「导入贴画」移动到右下角，与「使用贴画」等宽并列；窗口先显示占位图和旋转加载圆环，再在后台载入 512×512 原图，打开更快且不牺牲图片质量":
      "Sticker window rebuilt: Import Sticker moves to the bottom-right beside an equal-width Use Sticker button. The window shows placeholders and rotating loading rings first, then loads original 512×512 images in the background for faster opening without sacrificing image quality.",
    "长截图升级：新增纵向 / 横向 / 全向模式和自动滚动；全向模式锁定主方向避免阶梯黑块，自动滚动不劫持鼠标、点击时暂停；拼接改用可扩容画布、位移先验和置信度校验，减少重复内容误判与漏帧":
      "Long screenshots upgraded with Vertical / Horizontal / Omnidirectional modes and Auto Scroll. Omnidirectional mode locks a primary axis to prevent staircase gaps, while Auto Scroll never hijacks the mouse and pauses during clicks. Stitching now uses an expandable canvas, shift priors and confidence checks to reduce false matches and gaps.",
    "长截图编辑画布：新增跟随明暗主题的顶部栏，左侧标题、中间说明、右侧关闭；支持滚轮缩放、拖动平移和查看器式操作，裁剪框使用原图坐标避免累计漂移，手动裁剪宽高独立，缩放平移时仍跟随对应图片内容":
      "Long-screenshot editing canvas: a light/dark-neutral top bar adds a title on the left, instructions in the center and Close on the right. Viewer-style wheel zoom and drag panning are supported; crop bounds use original image coordinates to prevent cumulative drift, manual width and height edits stay independent, and the frame continues to follow its image content while zooming or panning.",
    "取色器与文字笔记联动：复制 HEX / RGB 时自动把颜色值加入文字笔记并去重；托盘「更多」下方新增「工具栏 → 取色器」，取色结果与贴画窗口关闭按钮统一为红底白叉悬停样式":
      "Color picker and Text notes integration: copying HEX / RGB also adds the value to Text notes with deduplication. Tools → Color picker is added below More in the tray menu, and close buttons on the color result and sticker windows share the red-hover white-X style.",
    "1.2.0 · 12 月 19 日晚补充": "1.2.0 · December 19 evening additions",
    "取色器复制颜色自动进入文字笔记，托盘新增「工具栏 → 取色器」；贴画窗口改为异步加载 512×512 原图并加入占位与圆环过渡，导入按钮移至右下角；长截图新增纵向 / 横向 / 全向模式、可靠拼接与不劫持鼠标的自动滚动；长截图编辑画布新增主题顶部栏、自由缩放平移和原图坐标裁剪，修复裁剪框累计漂移、自动滚动乱序与鼠标失控等问题":
      "Values copied from the color picker now enter Text notes automatically, and the tray adds Tools → Color picker. The sticker window loads original 512×512 images asynchronously with placeholder and loading-ring transitions, and Import moves to the bottom-right. Long screenshots add Vertical / Horizontal / Omnidirectional modes, reliable stitching and Auto Scroll that does not hijack the mouse. The editing canvas adds a themed top bar, free zoom and panning, and original-coordinate cropping, fixing cumulative crop drift, disordered auto-scrolling and loss of mouse control.",

    /* ---------- 12 月 20 日补充 ---------- */
    "取色记录": "Color history",
    "取色记录…": "Color history…",
    "取色记录上限": "Color history limit",
    "清空取色记录": "Clear color history",
    "Ctrl + Alt + S 调出区域截图，支持多屏、选区拖动缩放与放大镜；矩形、椭圆、箭头、画笔、文字与贴画均可移动、旋转并有 8 个缩放手柄：四角自由改变宽高，四边中点只改一个方向，文字可独立横向 / 纵向拉伸。马赛克提供矩形、圆形、连续涂抹与多种效果，截完可直接上绳或贴图置顶。":
      "Ctrl + Alt + S opens region capture with multi-monitor selection, resizing and a magnifier. Rectangles, ellipses, arrows, freehand strokes, text and stickers can move, rotate and use eight resize handles: corners change both width and height, edge midpoints change one axis, and text supports independent horizontal and vertical stretching. Mosaic modes and pinning remain available.",
    "点击长截图后以单行菜单选择纵向、横向或全向；横向自动滚动支持原生横向滚轮、Windows UI Automation、传统滚动条与 Shift+滚轮回退。全向模式以手动轨迹包围盒为固定目标补齐空缺，达到 100% 即停止并裁剪；鲁棒配准可容忍静止栏、悬停高亮和大位移，取景框不会截入主题色边框，编辑画布连续缩放无残影。":
      "After clicking Long screenshot, choose Vertical, Horizontal or Omnidirectional from a single-row menu. Horizontal auto-scroll tries the native horizontal wheel, Windows UI Automation, the legacy scrollbar and Shift + wheel. Omnidirectional mode completes the fixed bounding box of the manual path and stops at exact 100% target coverage; robust registration tolerates fixed bars, hover overlays and large shifts. The frame is excluded from capture and editor zooming leaves no ghosting.",
    "可从挂绳菜单或托盘「工具栏 → 取色器」打开全屏取色，屏幕保持原亮度，像素放大镜实时显示光标颜色；左键选中后在右下角弹出固定尺寸结果卡片。每次取色自动进入「取色记录」：相同颜色合并置顶，一行三列色卡显示 HEX、RGB、最近时间与收藏星标，可按需滚动、搜索、复制和删除；清空操作位于设置的数据页。托盘「工具栏」同时提供「拼图」入口。":
      "Open full-screen color picking from the rope menu or tray Tools → Color picker. The screen stays bright, the magnifier shows live cursor colors, and left-clicking opens a fixed-size result card at the bottom-right. Every pick enters Color history: identical colors merge at the top, three-column cards show HEX, RGB, last-used time and a favorite star, with on-demand scrolling, search, copying and deletion. Clear color history is under Settings → Data. The tray Tools submenu also provides a Collage entry.",
    "图片、文字、录屏与取色记录都能收藏，支持多选批量与收藏模式；五套挂绳主题、明暗模式与自定义主题色，界面和卡片一起切换。设置状态按配置、文字笔记、图片路径、录屏路径和取色记录分别保存为 JSON。":
      "Images, text notes, recordings and color history all support favorites, batch selection and favorites-only modes. Five rope themes, light/dark mode and custom accent colors update the UI and cards together. Configuration, text notes, image paths, recording paths and color history are stored in separate JSON files.",
    "取色记录与存储升级：每次取色自动保存，相同 HEX 合并置顶，默认上限 500 色并遵循自动清理；新增三列色卡面板、挂绳 / 托盘入口、收藏与设置内清空。状态拆分为 config.json、texts.json、image_paths.json、recording_paths.json、color_history.json，旧 state.json 自动迁移；存储扫描单独显示文字笔记文件大小，并把配置、路径索引、取色记录和日志计入「配置与其它」":
      "Color history and storage upgrade: every pick is saved, identical HEX values merge at the top, the default 500-color limit follows auto-clean, and a three-column panel, rope/tray entries, favorites and Settings clearing are added. State is split into config.json, texts.json, image_paths.json, recording_paths.json and color_history.json, migrating legacy state.json automatically; storage scan reports the text-notes file size separately and groups config, path indexes, color history and logs under Config & other.",
    "长截图升级：点击按钮弹出单行左图标右文字三模式菜单；横向自动滚动新增 Windows UI Automation 等回退，全向模式改为补齐手动轨迹包围盒并在 100% 覆盖时停止裁剪；修复主题色取景框被拍入、连续缩放背景残影、自动滚动卡死与误判；长截图编辑画布重绘清空旧缓冲":
      "Long-screenshot upgrade: a single-row icon-and-text menu offers three modes; horizontal auto-scroll adds Windows UI Automation fallbacks, while Omnidirectional completes the manual path's bounding box and stops/crops at 100% coverage. Fixes cover the theme-colored frame being captured, zoom ghosting, auto-scroll stalls and mismatch detection; editor repaint now clears stale buffers.",
    "标注自由缩放：矩形、椭圆、箭头/线、画笔、文字和贴图新增四边中点手柄，共 8 个拖动点；四角改宽高、边中点只改对应方向，支持旋转后独立拉伸，文字保存横纵拉伸倍率":
      "Free annotation resizing: rectangles, ellipses, arrows/lines, freehand strokes, text and stickers gain edge-midpoint handles for eight total handles. Corners change both axes, edge midpoints change only their direction, rotated objects resize along their own axes, and text stores independent X/Y stretch.",
    "界面细节：长截图取景框与选区增加透明间隔并禁用投影；收藏筛选按钮改为自绘 36px 外观，修复高 DPI 顶部高亮裁切和图片篮子按钮变矮；取色记录改为三列并按需显示滚动条；清空取色记录移至设置数据页":
      "UI details: the long-screenshot frame now leaves a transparent gap and disables system shadows; favorite filter buttons use a custom-drawn 36 px body for symmetric borders and matching height; Color history uses three columns with an on-demand scrollbar, and Clear color history moves to Settings → Data.",
    "取色记录怎么保存和清空？": "How is color history stored and cleared?",
    "每次左键确认取色后写入 data/color_history.json；相同 HEX 只保留一条并移到顶部，记录首次 / 最近时间和收藏状态。默认上限 500 色，开启自动清理后优先删除最旧的非收藏颜色。清空入口在「设置 → 数据 → 清空取色记录」。":
      "Each confirmed left-click pick is written to data/color_history.json. Identical HEX values keep one record and move to the top, storing first/last-used times and favorite state. The default limit is 500 colors; auto-clean removes the oldest non-favorites first. Clear color history is under Settings → Data.",
    "新上限低于当前已存数量时，确认后保存上限；按新上限清理时优先删除最早的未收藏内容，收藏内容最后删除。取色记录上限默认 500 色。":
      "When a new limit is below the current count, confirmation saves it; cleanup removes the oldest non-favorites first and favorites last. The color-history limit defaults to 500 colors.",
    "内置截图：按": "Built-in capture: press",
    "调出区域截图（可在「设置 → 快捷键」自定义）；矩形、椭圆、箭头、画笔、文字与贴图选中后支持四角、四边中点共 8 个缩放手柄，四角自由改变宽高，边中点只调整对应方向，文字可独立横向 / 纵向拉伸，并兼容旋转、滚轮缩放与拖动移动。马赛克与贴画窗口能力保留；长截图完成后进入编辑画布，可裁剪、标注并按原始分辨率导出":
      " opens region capture (customizable under Settings → Shortcuts). Selected rectangles, ellipses, arrows, freehand strokes, text and stickers have eight resize handles: corners freely change width and height, edge midpoints change one direction, and text supports independent horizontal/vertical stretching while retaining rotation, wheel scaling and dragging. Mosaic and sticker features remain; long screenshots open in the editor for cropping, annotation and original-resolution export.",
    "点击长截图工具后弹出单行三模式菜单（纵向 / 横向 / 全向，左图标右文字）。可手动滚动目标窗口，也可点击控制条上的「自动滚动」：纵向使用纵向滚轮，横向依次尝试横向滚轮、Windows UI Automation、传统横向滚动条与":
      "Clicking the long-screenshot tool opens a single-row three-mode menu (Vertical / Horizontal / Omnidirectional, icon left and text right). Scroll manually or click Auto Scroll: vertical mode sends the vertical wheel, while horizontal mode tries the horizontal wheel, Windows UI Automation, the legacy horizontal scrollbar and",
    "；单步暂时无法配准时会等待画面稳定并自动回退恢复重叠。自动滚动不会移动或锁定鼠标，按住鼠标按键期间暂停发送滚轮。全向模式以手动轨迹已覆盖区域的包围盒为固定目标，自动补齐矩形内空缺；目标真实覆盖率达到 100% 后立即停止并按该目标范围裁剪。":
      " in order. If one step cannot align, it waits for the frame to settle and steps back to recover overlap. Auto Scroll never moves or locks the mouse and pauses while a mouse button is held. Omnidirectional mode treats the manual path's bounding box as a fixed target, fills its gaps and stops/crops immediately at exact 100% coverage.",
    "取景框与选区之间保留透明间隔且禁用系统投影，避免主题色边框被拍入；横向 / 纵向滚动帧的静止栏、悬停高亮与大位移由鲁棒配准容忍。长截图完成后进入独立编辑画布：图片可用滚轮以光标为中心缩放、按住左键拖动、使用":
      "A transparent gap and disabled system shadow keep the theme-colored frame out of captures; robust matching tolerates fixed bars, hover overlays and large shifts. The editor supports cursor-centered wheel zoom, left-drag panning and",
    "缩放、": "zoom, ",
    "恢复适配；每次重绘会以不透明底清空旧缓冲，连续缩放不会出现背景残影。裁剪范围保存为原图坐标，手动裁剪宽高独立。":
      "to restore fit. Every repaint clears the stale buffer with an opaque background, preventing zoom ghosting. Crop bounds stay in original image coordinates and manual width/height remain independent.",
    "每次确认取色都会自动写入取色记录，相同 HEX 合并并移到顶部，保留首次 / 最近使用时间与收藏状态。面板按最近使用排序，一行固定三列色卡，底部星标可收藏；支持按 HEX / RGB 搜索、复制 HEX / RGB、多选删除。滚动条按需显示但始终预留宽度，清空入口位于「设置 → 数据 → 清空取色记录」。挂绳菜单可显示取色记录入口，托盘「录屏胶卷…」下方也提供「取色记录…」。":
      "Every confirmed pick is saved; identical HEX values merge and move to the top while preserving first/last-used times and favorite state. The panel sorts by recent use in three-column cards with a bottom star for favorites, supports HEX/RGB search, Copy HEX/RGB and multi-delete. The scrollbar appears only when needed but its width stays reserved. Clear is under Settings → Data. The rope menu can show Color history, and the tray lists Color history… below Recording roll…",
    "不同颜色记录上限，默认 500；自动清理时优先删除最旧的非收藏颜色": "Maximum unique colors, default 500; auto-clean removes the oldest non-favorites first",
    "回到顶部（默认）/ 保持选中，应用于图片篮子、文字笔记、录屏胶卷与取色记录；保持选中时，搜索期间保留仍匹配的选中项，清空搜索后恢复多选与当前项并自动滚动定位到当前项":
      "Back to top (default) / Keep selection, applied to Image basket, Text notes, Recording roll and Color history; with Keep selection, matching selected items stay selected while searching, and clearing the search restores the multi-selection and current item and scrolls it into view",
    "永久删除全部取色记录，无法撤销；位于「清空录屏胶卷」下方": "Permanently deletes all color history and cannot be undone; located below Clear recording roll",
    "重置所有设置项，保留图片、图片收藏、文字笔记、录屏收藏与取色记录；可选择立即重启":
      "Resets all settings while keeping images, image favorites, text notes, recording favorites and color history; optionally restarts immediately",
    "状态按类别拆分为": "State is split by category into",
    "；旧版": "; legacy",
    "首次启动自动迁移。存储扫描中的「文字笔记」显示 JSON 数量与大小，「配置与其它」汇总其余配置、路径索引、取色记录和日志。":
      " migrates automatically on first launch. Storage scan shows text-note count and JSON size, while Config & other groups the remaining config, path indexes, color history and logs.",
    "1.2.0 · 12 月 20 日补充": "1.2.0 · December 20 additions",
    "取色记录：每次确认取色写入独立 color_history.json，相同 HEX 合并置顶，默认上限 500 色并遵循自动清理；新增三列色卡面板、右下角金色收藏星标、按需滚动、挂绳 / 托盘入口与设置内清空。存储：配置、文字笔记、图片路径、录屏路径、取色记录拆分 JSON 并自动迁移旧 state.json；存储空间单独显示文字笔记大小，配置与其它汇总配置、路径索引、取色记录和日志。长截图：单行三模式菜单、横向 UIAutomation 回退、全向目标包围盒 100% 停止裁剪、取景框防截入、连续缩放无残影；标注新增 8 个手柄并支持旋转坐标系下的自由宽高缩放与文本横纵拉伸；收藏筛选按钮改为 36px 自绘外观":
      "Color history saves each confirmed pick separately in color_history.json, merges identical HEX values at the top, defaults to 500 colors under auto-clean, and adds three-column cards, gold bottom-right stars, on-demand scrolling, rope/tray entries and Settings clearing. Storage splits config, text notes, image paths, recording paths and color history into separate JSON files and migrates legacy state.json; storage scan reports text-note size separately. Long screenshots add a single-row mode menu, horizontal UIAutomation fallback, target-box completion at 100%, capture-safe framing and ghost-free zooming. Annotations add eight handles with rotated-axis free resizing and text X/Y stretch; favorite filter buttons use a custom 36 px body.",
    "长截图升级：新增纵向 / 横向 / 全向模式和自动滚动；自动滚动不劫持鼠标、点击时暂停，接收帧支持静止栏、悬停高亮与大位移鲁棒配准；全向模式以手动轨迹包围盒为固定目标，达到 100% 覆盖即停止裁剪":
      "Long-screenshot upgrade: Vertical / Horizontal / Omnidirectional modes and Auto Scroll, which does not hijack the mouse and pauses while clicking. Matching tolerates fixed bars, hover overlays and large shifts; Omnidirectional mode fixes the manual path's bounding box as its target and stops/crops at 100% coverage.",
    "新增「录屏胶卷」、取消录制按钮与录屏收藏；截图标注支持移动、旋转、滚轮缩放与 8 手柄自由缩放，贴画窗口与马赛克菜单重做；翻译默认内置百度并支持 DeepL；挂绳菜单含图片篮子 / 文字笔记 / 录屏胶卷 / 取色记录 / 设置 / 截图 / 录屏 / 取色器八项，最多同时显示四项；取色记录支持同色合并、收藏、三列色卡与 500 色自动清理；状态拆分为多个 JSON 并自动迁移旧 state.json；数据页存储统计、备份恢复与清理操作同步扩展；修复快捷键与收藏按钮高亮裁切、取景框被截入、长截图自动滚动 / 配准 / 编辑画布残影、缩放指针、涂抹、贴画、录屏胶卷和构建工具链等问题":
      "PicRope 1.2.0 adds the Recording roll, cancel-recording action and recording favorites; movable/rotatable/scalable annotations with eight free-resize handles; redesigned sticker and mosaic pickers; built-in Baidu and optional DeepL translation; an eight-item Rope menu limited to four visible entries; Color history with deduplication, favorites, three-column cards and a 500-color auto-clean limit; split JSON storage with automatic legacy migration; expanded data tools and numerous capture, long-screenshot, DPI and UI fixes.",

    /* ---------- v1.2.1 更新 ---------- */
    "搜索清空逻辑统一：图片篮子、文字笔记、录屏胶卷与取色记录均支持「回到顶部 / 保持选中」；保持选中时，搜索期间保留仍匹配的选中项，清空搜索后恢复多选与当前项并自动滚动定位到对应条目":
      "Unified search-clearing behavior across Image basket, Text notes, Recording roll and Color history: Back to top / Keep selection. With Keep selection, matching selected items stay selected while searching; clearing the search restores the multi-selection and current item and scrolls it into view",
    "取色记录右键收藏 / 取消收藏后保持当前滚动位置与选中项，不再跳回顶部":
      "Favoriting / unfavoriting from the Color history context menu now keeps the current scroll position and selection instead of jumping back to the top",
    "文字笔记再次收集到相同文字时，删除旧记录并在顶部新建一条，刷新时间并置顶":
      "Recollecting the same text in Text notes deletes the old entry and creates a new one at the top, refreshing its time",
    "图片篮子的「进入收藏」按钮高度统一为 38px，与文字笔记、录屏胶卷、取色记录保持一致":
      "The Image basket's View favorites button now matches the 38 px height used by Text notes, Recording roll and Color history",
    "修复挂绳右侧菜单「取色记录」图标无法点击，以及切换明暗主题时图标颜色与悬停样式未同步刷新的问题":
      "Fixed the Color history icon on the rope's right-hand menu not responding to clicks, and its icon color / hover style not refreshing when switching light or dark themes",
    "搜索与列表": "Search & lists",
    "界面与修复": "UI & fixes",
    "最新": "Latest",

    /* ---------- 补齐既有 1 词标签的英文 ---------- */
    "复制": "Copy",
    "编辑": "Edit",
    "新图片自动上绳": "Auto-hang new images",
    "文字渲染": "Text rendering",
    "主题": "Theme",
    "挂绳外观": "Rope skin",

    /* ---------- v1.2.1 启动菜单与设置更新 ---------- */
    "v1.2.1 · 启动菜单 · 功能页分类": "v1.2.1 · Launch menu · Grouped settings",
    "边缘热区与启动菜单": "Edge hotspots & Launch menu",
    "绳子常驻在屏幕顶部边缘，鼠标移上去自动展开，离开后收起，不占桌面也不挡视线。屏幕左右边缘还可呼出启动菜单，按网格排列常用软件快捷方式：底部 + 点击选择或拖入添加，右键移除，长按拖动调整顺序，图标大小支持小 / 中 / 大 / 超大四档。":
      "The rope sits at the top edge of the screen, expands on hover and retracts when you leave, taking no desktop space. The left and right screen edges can also reveal the Launch menu, a grid of app shortcuts: use the bottom + button to pick or drop shortcuts, right-click to remove, press and hold to drag-reorder, and choose from Small / Medium / Large / Extra Large icon sizes.",
    "启动菜单": "Launch menu",
    "从屏幕左 / 右边缘滑出，集中图片篮子、文字笔记、录屏胶卷、取色记录、拼图、区域截图、录屏、取色器与设置等入口，可逐项开关；显示与收起延迟可调，与启动菜单占用同一侧时会弹窗确认并自动关闭另一个。":
      "Slides out from the left / right screen edge with entries for Image basket, Text notes, Recording roll, Color history, Collage, Region capture, Screen recording, Color picker and Settings, each toggleable; show and hide delays are adjustable, and sharing a side with the Launch menu asks for confirmation and turns the other one off.",
    "贴在屏幕边缘的常用软件快捷方式栏：底部 + 点击选择或拖入添加，右键移除，长按拖动调整顺序，图标支持小 / 中 / 大 / 超大四档；默认在屏幕左侧，显示与收起延迟可调，与快捷菜单占用同一侧时会弹窗确认并自动关闭另一个。":
      "A side bar of frequently used app shortcuts pinned to the screen edge: click + or drop files to add, right-click to remove, press and hold to drag-reorder, with Small / Medium / Large / Extra Large icon sizes; it sits on the left by default, has adjustable show and hide delays, and sharing a side with the Quick menu asks for confirmation and turns the other one off.",
    "启动菜单贴在屏幕边缘，鼠标移到对应边缘时滑出，集中放置常用软件与快捷方式，点击图标即可启动。":
      "The Launch menu stays at the screen edge and slides out when the pointer reaches that edge, gathering frequently used apps and shortcuts; click an icon to launch it.",
    "快捷方式保存在数据目录下的 LaunchShortcuts 文件夹；图标按网格排列，不显示滚动条，一列放不下时自动向右扩充新列":
      "Shortcuts are stored in the LaunchShortcuts folder under the data directory. Icons are arranged in a grid with no scrollbar; when one column is full, new columns are added to the right",
    "点击底部「+」从文件管理器选择快捷方式，或直接把快捷方式文件拖到启动菜单上添加；新添加的图标排在原有图标下方":
      "Click + at the bottom to pick shortcuts in File Explorer, or drag shortcut files onto the Launch menu; newly added icons are placed below the existing ones",
    "右键图标可移除；长按图标约 0.4 秒后拖动可调整顺序，顺序自动保存":
      "Right-click an icon to remove it; press and hold for about 0.4 seconds, then drag to reorder, and the order is saved automatically",
    "图标大小提供小 / 中 / 大 / 超大四档，默认「中」，可在「设置 → 功能 → 启动菜单」调整":
      "Icon size offers Small / Medium / Large / Extra Large, with Medium as the default, adjustable under Settings → Features → Launch menu",
    "显示延迟与收起延迟可单独设置，默认 0.3 秒 / 0.8 秒，可在「设置 → 功能 → 启动菜单」调整":
      "Show delay and hide delay can be set separately, defaulting to 0.3 s / 0.8 s, adjustable under Settings → Features → Launch menu",
    "启动菜单显示延迟": "Launch menu show delay",
    "立即 / 0.2s / 0.3s（默认）/ 0.5s / 0.8s；鼠标碰到屏幕边缘后停留多久才滑出启动菜单":
      "Immediate / 0.2s / 0.3s (default) / 0.5s / 0.8s; how long the pointer must stay at the screen edge before the Launch menu slides out",
    "启动菜单收起延迟": "Launch menu hide delay",
    "立即 / 0.3s / 0.8s（默认）/ 1.2s / 1.5s / 从不；鼠标离开启动菜单后多久自动收起":
      "Immediate / 0.3s / 0.8s (default) / 1.2s / 1.5s / Never; how long after the pointer leaves before the Launch menu hides",
    "启动菜单与快捷菜单互斥：两者位置均支持屏幕左侧 / 屏幕右侧 / 屏幕左右 / 关闭，默认启动菜单在左、快捷菜单在右；位置冲突时会弹窗确认，确认后自动关闭另一个菜单":
      "The Launch menu and Quick menu are mutually exclusive: both support Left / Right / Both / Off, with the Launch menu on the left and the Quick menu on the right by default; a position conflict opens a confirmation dialog and confirming turns the other menu off",
    "托盘右键菜单「工具栏」提供「拼图」与「取色器」两个工具入口，点击「拼图」可直接打开拼图窗口。":
      "The tray context menu's Tools submenu provides Collage and Color picker; clicking Collage opens the Collage window directly.",
    "功能页按「通用 / 挂绳 / 快捷菜单 / 启动菜单 / 剪贴板 / 自动清理」分为六类，每类拥有独立标题与卡片框。":
      "The Features page is grouped into six categories: General / Rope / Quick menu / Launch menu / Clipboard / Auto cleanup, each with its own title and card.",
    "快捷菜单位置": "Quick menu position",
    "屏幕左侧 / 屏幕右侧 / 屏幕左右 / 关闭，默认屏幕右侧；选择关闭后快捷菜单不再滑出，与启动菜单占用同一侧时会弹窗确认并关闭另一个菜单":
      "Left / Right / Both / Off, Right by default. When set to Off the Quick menu no longer slides out; if it would share a side with the Launch menu, a dialog asks for confirmation and turns the other menu off",
    "启动菜单位置": "Launch menu position",
    "屏幕左侧 / 屏幕右侧 / 屏幕左右 / 关闭，默认屏幕左侧；与快捷菜单互斥，冲突时弹窗确认后自动关闭快捷菜单":
      "Left / Right / Both / Off, Left by default. Mutually exclusive with the Quick menu; a position conflict asks for confirmation and turns the Quick menu off",
    "启动菜单图标大小": "Launch menu icon size",
    "小 / 中 / 大 / 超大，默认中；调整后启动菜单图标与底部添加按钮同步缩放":
      "Small / Medium / Large / Extra Large, Medium by default; the Launch menu icons and bottom add button scale together",
    "移除全部快捷方式": "Remove all shortcuts",
    "点击「一键移除」清空启动菜单中的全部快捷方式，操作前会弹窗确认":
      "Click Remove All to clear every shortcut in the Launch menu; a confirmation dialog appears first",
    "新增启动菜单：鼠标移到屏幕边缘时滑出，按网格排列 LaunchShortcuts 文件夹中的程序与快捷方式，点击直接启动；不显示滚动条，一列放不下自动向右扩列":
      "Adds the Launch menu: slides out when the pointer reaches a screen edge, showing programs and shortcuts from the LaunchShortcuts folder in a grid; click to launch. No scrollbar; when one column is full, new columns are added to the right",
    "底部「+」可点击选择或拖入快捷方式添加，新项排在原有项下方；右键可移除，长按约 0.4 秒后拖动可调整顺序并自动保存":
      "The bottom + button lets you pick or drop shortcuts, with new items placed below existing ones; right-click to remove, press and hold for about 0.4 seconds then drag to reorder with automatic saving",
    "图标大小提供小 / 中 / 大 / 超大四档，默认「中」":
      "Icon size offers Small / Medium / Large / Extra Large, with Medium as the default",
    "启动菜单支持独立的显示延迟与收起延迟设置，默认 0.3 秒 / 0.8 秒":
      "The Launch menu supports separate show and hide delay settings, defaulting to 0.3 s / 0.8 s",
    "快捷菜单与设置": "Quick menu & settings",
    "快捷菜单与启动菜单位置均提供屏幕左侧 / 屏幕右侧 / 屏幕左右 / 关闭四档，默认启动菜单在左、快捷菜单在右；位置冲突时弹窗确认并自动关闭另一个菜单":
      "Quick menu and Launch menu positions both offer Left / Right / Both / Off, with the Launch menu on the left and the Quick menu on the right by default; a position conflict prompts for confirmation and turns the other menu off",
    "设置 → 功能页按通用 / 挂绳 / 快捷菜单 / 启动菜单 / 剪贴板 / 自动清理分类，每类独立标题与卡片框":
      "The Settings → Features page is grouped into General / Rope / Quick menu / Launch menu / Clipboard / Auto cleanup, each with its own title and card",
    "启动菜单分类新增图标大小与「移除全部快捷方式」一键移除":
      "The Launch menu group adds icon size and a one-click Remove all shortcuts action",
    "托盘": "Tray",
    "托盘右键菜单「工具栏」新增「拼图」入口，与「取色器」并列":
      "The tray context menu's Tools submenu adds Collage alongside Color picker",

    /* ---------- v1.2.1 全量更新补充 ---------- */
    "v1.2.1 · 拼图 · 启动菜单 · 多屏优化": "v1.2.1 · Collage · Launch menu · Multi-monitor fixes",
    "内置区域截图与标注、长截图、文字识别与翻译、软件内录屏与系统声音录制，还有拼图、桌面取色器以及快捷菜单与启动菜单：Ctrl + Alt + S 截图、Ctrl + Alt + R 录屏，截完自动挂到屏幕顶部的一条绳子上，鼠标移到顶部即展开，离开自行收起，单击复制、双击用内置查看器打开。":
      "Built-in region capture and annotation, long screenshots, OCR and translation, in-app recording with system audio, plus Collage, desktop color picker, Quick menu and Launch menu: Ctrl + Alt + S to capture, Ctrl + Alt + R to record; captures hang on a rope at the top edge, expand on hover, hide on leave, click to copy and double-click to open in the built-in viewer.",
    "拼图": "Collage",
    "多张图片，一键拼成一张": "Turn multiple images into one collage",
    "把多张图片拖进窗口或点击导入，在「拼图方式」里选择竖拼、横拼、宫格，或左大右小、圆形、相框、蒙太奇等艺术拼图；预览区可拖动调整位置、滚轮缩放，图片缝隙精确可调，完成后一键复制或保存 PNG。":
      "Drop or import several images and pick a layout such as Vertical, Horizontal or Grid, or artistic options like Hero Left, Circle, Frame and Montage; drag and zoom images in the preview, tune the gap, then copy or save as PNG.",
    "拼图方式": "Layout",
    "四宫格拼": "2×2 Grid",
    "导入的图片": "Imported images",
    "导入图片": "Import",
    "移除所选": "Remove",
    "调整顺序": "Reorder",
    "竖拼": "Vertical",
    "图片缝隙": "Gap",
    "复制到剪贴板": "Copy to Clipboard",
    "保存为 PNG": "Save as PNG",
    "把图片拖进窗口或点击导入，左侧调整顺序，右侧点选拼图方式；预览区可拖动单张图片调整位置、滚轮缩放，完成后直接复制或保存 PNG。":
      "Drag images into the window or import them, reorder them on the left and pick a layout on the right; drag individual images in the preview and zoom with the wheel, then copy or save as PNG.",
    "拼图方式分为常规拼图与艺术拼图，点击弹出选择栏，默认竖拼":
      "Layouts are grouped into Regular and Artistic, opened from a click-to-open picker with vertical as the default",
    "常规拼图：竖拼、横拼、九宫格拼、四宫格拼":
      "Regular layouts: vertical, horizontal, 3×3, 2×2",
    "艺术拼图：左大右小、上大下小、双列瀑布、圆形、相框、斜切、蒙太奇、环形":
      "Artistic layouts: large-left, large-top, dual waterfall, circular, framed, diagonal, montage, ring",
    "预览区拖动图片调整位置、滚轮缩放，调整同步应用到复制与保存":
      "Drag images in the preview to adjust their position and zoom with the wheel; adjustments apply to both copy and save",
    "左侧列表支持调整顺序拖动排序；图片缝隙使用带加减号的步进器精确输入":
      "The left list supports drag reordering; the image gap uses a minus/plus stepper for precise input",
    "复制到剪贴板在后台完成，不阻塞界面；托盘「工具栏 → 拼图」也能直接打开":
      "Copying to the clipboard runs in the background without blocking the UI; tray Tools → Collage also opens it directly",
    "从托盘右键菜单「工具栏 → 拼图」或快捷菜单打开拼图窗口：左侧管理导入的图片，右侧选择拼图方式并预览，完成后可复制到剪贴板或保存为 PNG。":
      "Open the Collage window from tray Tools → Collage or the Quick menu: manage imported images on the left, choose a layout and preview on the right, then copy to the clipboard or save as PNG.",
    "支持点击「导入图片」选择文件，或直接把图片拖进窗口；左侧列表可拖动调整顺序，调整顺序按钮位于列表底部，导入图片 / 移除所选 / 调整顺序三个按钮等宽":
      "Click Import images to pick files or drag images straight into the window; drag the left list to reorder, with the Reorder button at the bottom and Import / Remove / Reorder sharing equal width",
    "拼图方式分为「常规拼图」与「艺术拼图」两类，点击后弹出选择栏，默认竖拼；常规拼图包含竖拼、横拼、九宫格拼、四宫格拼":
      "Layouts are grouped into Regular and Artistic, opened from a popup picker with vertical as the default; regular layouts include vertical, horizontal, 3×3 and 2×2",
    "艺术拼图包含左大右小、上大下小、双列瀑布、圆形拼图、相框拼图、斜切拼、蒙太奇拼图、环形拼图":
      "Artistic layouts include large-left, large-top, dual waterfall, circular, framed, diagonal, montage and ring",
    "预览区支持鼠标拖动单张图片调整显示位置、滚轮缩放，调整结果同步应用到复制与保存":
      "The preview supports dragging individual images to adjust their position and zooming with the wheel; adjustments apply to both copy and save",
    "图片缝隙使用带左右加减号的步进器，可直接手动输入数值，回车或点击其它位置自动失焦并提交":
      "The image gap uses a minus/plus stepper that accepts direct input; pressing Enter or clicking elsewhere commits the value and clears focus",
    "复制到剪贴板在后台完成，复制期间按钮显示「复制中…」，不会阻塞界面":
      "Copying to the clipboard runs in the background and the button shows Copying…, keeping the UI responsive",
    "即使软件内的面板窗口打开，挂绳与快捷菜单也不会保持展开，仍按各自的收起延迟自动收回。":
      "Even when in-app panels are open, the rope and Quick menu do not stay expanded and still auto-hide by their own hide delays.",
    "手动切换。即使软件内的面板窗口打开，挂绳与快捷菜单也不会保持展开，仍按各自的收起延迟自动收回。":
      "to toggle manually. Even when in-app panels are open, the rope and Quick menu do not stay expanded and still auto-hide by their own hide delays.",
    "开启后展开图片、文字笔记、录屏胶卷与取色记录四个上限设置，关闭时隐藏；超出上限时先删除时间最早的未收藏内容，收藏内容作为最后删除项":
      "When enabled, expands the four limit fields for images, text notes, recording roll and color history; when disabled they are hidden. Over-limit cleanup removes the oldest non-favorites first, with favorites deleted last",
    "截图、标注与贴画": "Capture, annotation & stickers",
    "挂绳菜单、取色器与取色记录": "Rope menu, color picker & color history",
    "数据与存储": "Data & storage",
    "在「设置 → 功能 → 快捷菜单」中打开「取色器」后，快捷菜单会出现吸管图标；也可以从托盘右键菜单「更多」下方的「工具栏 → 取色器」直接打开。进入全屏取色后屏幕不会变暗，像素放大镜实时显示光标位置、HEX 与完整 RGB 数值，左键单击会在当前屏幕右下角弹出固定尺寸、可拖动的取色结果卡片，可分别点击":
      "Enable Color picker under Settings → Features → Quick menu and an eyedropper icon appears in the Quick menu; it can also be opened from tray More → Tools → Color picker. Fullscreen picking keeps the screen bright, the pixel magnifier shows the cursor position, HEX and full RGB values, and left-clicking opens a fixed-size draggable result card at the bottom-right of the current screen with separate",
    "每次确认取色都会自动写入取色记录，相同 HEX 合并并移到顶部，保留首次 / 最近使用时间与收藏状态。面板按最近使用排序，一行固定三列色卡，底部星标可收藏；支持按 HEX / RGB 搜索、复制 HEX / RGB、多选删除。滚动条按需显示但始终预留宽度，清空入口位于「设置 → 数据 → 清空取色记录」。快捷菜单可显示取色记录入口，托盘「录屏胶卷…」下方也提供「取色记录…」。":
      "Every confirmed pick is saved to Color history; identical HEX values merge and move to the top, keeping first / last used time and favorite state. The panel sorts by recent use with three color cards per row and bottom star favorites, and supports HEX / RGB search, copying HEX / RGB and multi-delete. The scrollbar appears on demand with reserved width; clearing lives under Settings → Data → Clear color history. The Quick menu can show a Color history entry, and the tray also offers Color history… below Recording roll….",
    "录好的视频收在「录屏胶卷」里：快捷菜单中位于文字笔记和设置之间（带数量角标），托盘菜单也有":
      "Recorded videos live in the Recording roll: in the Quick menu it sits between Text notes and Settings (with a count badge), and the tray menu also offers",
    "快捷菜单": "Quick menu",
    "快捷菜单从屏幕左 / 右边缘滑出，集中提供常用功能入口，可在「设置 → 功能 → 快捷菜单」中配置显示项与行为。":
      "The Quick menu slides out from the left / right screen edge with frequently used entries; configure its visible items and behavior under Settings → Features → Quick menu.",
    "入口包含图片篮子、文字笔记、录屏胶卷、取色记录、拼图、区域截图、录屏、取色器与设置，可逐项开关或一键切换默认显示 / 自定义 / 全部隐藏":
      "Entries include Image basket, Text notes, Recording roll, Color history, Collage, Region capture, Screen recording, Color picker and Settings, each toggleable or switched between Default / Custom / Hide all",
    "位置支持屏幕左侧 / 屏幕右侧 / 屏幕左右 / 关闭，默认屏幕右侧；与启动菜单占用同一侧时会弹窗确认并自动关闭另一个菜单":
      "Position supports Left / Right / Both / Off, Right by default; sharing a side with the Launch menu opens a confirmation dialog and turns the other menu off",
    "显示延迟与收起延迟可分别设置；即使软件内面板打开，也会按收起延时自动收回":
      "Show delay and hide delay can be set separately; even when in-app panels are open it still auto-hides by the hide delay",
    "一级为「默认显示 / 自定义 / 全部隐藏」；二级包含图片篮子 / 文字笔记 / 录屏胶卷 / 取色记录 / 拼图 / 区域截图 / 录屏 / 取色器 / 设置，可逐项开关":
      "Top level offers Default / Custom / Hide all; sub-items include Image basket / Text notes / Recording roll / Color history / Collage / Region capture / Screen recording / Color picker / Settings, each toggleable",
    "快捷菜单显示延迟": "Quick menu show delay",
    "立即 / 0.2s / 0.3s（默认）/ 0.5s / 0.8s；鼠标碰到屏幕边缘后停留多久才滑出快捷菜单":
      "Immediate / 0.2s / 0.3s (default) / 0.5s / 0.8s; how long the pointer must stay at the screen edge before the Quick menu slides out",
    "快捷菜单收起延迟": "Quick menu hide delay",
    "立即 / 0.3s / 0.8s（默认）/ 1.2s / 1.5s / 从不；鼠标离开快捷菜单后多久自动收起":
      "Immediate / 0.3s / 0.8s (default) / 1.2s / 1.5s / Never; how long after the pointer leaves before the Quick menu hides",
    "把上限改到低于当前已存数量时会先弹窗确认：选「否」取消修改并恢复原值，选「是」才保存新上限。四个上限输入框均采用带左右加减号的步进器，可直接手动输入数值。":
      "Lowering a limit below the current count asks for confirmation: No cancels and restores the old value, Yes saves the new limit. All four limit fields use minus/plus steppers that accept direct manual input.",
    "拼图方式分为「常规拼图」与「艺术拼图」两类，改为点击弹出选择栏，默认竖拼":
      "Layouts are grouped into Regular and Artistic, opened from a click-to-open popup picker with vertical as the default",
    "常规拼图提供竖拼 / 横拼 / 九宫格拼 / 四宫格拼；艺术拼图新增圆形、相框、斜切、蒙太奇、环形 5 种，共 8 种艺术拼图":
      "Regular layouts: vertical / horizontal / 3×3 / 2×2; artistic layouts add circular, framed, diagonal, montage and ring for eight artistic options",
    "拼图预览区支持鼠标拖动单张图片调整显示位置、滚轮缩放，调整同步应用到复制与保存":
      "The Collage preview supports dragging individual images to adjust their position and zooming with the wheel; adjustments apply to both copy and save",
    "左侧图片列表支持「调整顺序」拖动排序；调整顺序按钮移至底部，导入图片 / 移除所选 / 调整顺序三个按钮等宽，英文界面缩短为 Import / Remove":
      "The left image list supports drag reordering; Reorder moves to the bottom and Import / Remove / Reorder share equal width, shortened to Import / Remove in English",
    "拼图图片缝隙改为带左右加减号的可手动输入步进器，回车或点击其它位置自动失焦提交":
      "The collage image-gap field becomes a manual-input minus/plus stepper; Enter or clicking elsewhere commits the value and clears focus",
    "复制到剪贴板改为后台渲染与编码，复制期间显示「复制中…」，不再阻塞界面":
      "Copying to the clipboard renders and encodes on a worker thread, showing Copying… while the UI stays responsive",
    "拼图窗口左栏宽度随内容自适应，修复英文界面右侧超出":
      "The Collage window sizes its left column from its content, fixing right-side overflow in English",
    "拖动快捷方式到启动菜单时减少重复重绘、目录监听防抖并缓存图标，操作更流畅":
      "Dragging shortcuts onto the Launch menu skips redundant repaints, debounces directory watching and caches icons for smoother dragging",
    "快捷菜单入口包含图片篮子 / 文字笔记 / 录屏胶卷 / 取色记录 / 拼图 / 区域截图 / 录屏 / 取色器 / 设置，可在设置中逐项开关":
      "Quick menu entries include Image basket / Text notes / Recording roll / Color history / Collage / Region capture / Screen recording / Color picker / Settings, each toggleable in Settings",
    "启动菜单分类新增显示延迟、收起延迟、图标大小与「移除全部快捷方式」一键移除":
      "The Launch menu group adds show delay, hide delay, icon size and a one-click Remove all shortcuts action",
    "自动清理的图片篮子 / 文字笔记 / 录屏胶卷 / 取色记录上限改为带左右加减号的可手动输入步进器":
      "Auto-clean limits for images / text notes / recording roll / color history now use minus/plus steppers that accept direct input",
    "设置页内容区按钮统一为自绘圆角按钮，悬停 / 按下使用主题色高亮，修复高 DPI（150%）缩放下顶部描边被裁剪及偶尔悬停不高亮的问题":
      "Settings content-area buttons now use self-drawn rounded buttons with accent hover / pressed highlights, fixing clipped top borders at 150% scaling and occasional missing hover highlights",
    "截图、录屏与多屏": "Capture, recording & multi-monitor",
    "截图工具栏工具顺序调整为箭头 → 虚线箭头 → 直线 → 画笔":
      "Screenshot toolbar order adjusted to Arrow → Dashed arrow → Line → Pen",
    "修复双屏不同缩放比例下截图出现黑带的问题，按显示器物理像素拼接桌面":
      "Fixed black bands in screenshots with dual monitors at different scale factors by compositing the desktop from physical monitor pixels",
    "修复多屏上下 / 左右排列时截图、录屏、取色器导致主屏幕内容偏移的问题":
      "Fixed primary-screen content shifting in screenshots, recording and the color picker when monitors are stacked vertically or placed side by side",
    "挂绳与快捷菜单不再因软件内面板打开而保持展开，始终按各自收起延时自动收回":
      "The rope and Quick menu no longer stay open because in-app panels are open and always auto-hide by their own hide delays",
    "修复设置窗口与拼图窗口跨屏移动时出现瞬移的问题，所有软件窗口统一改用原生窗口拖动":
      "Fixed teleporting when moving the Settings and Collage windows across monitors; all app windows now use native window dragging",
    "修复快捷菜单鼠标指向时有时不触发悬停背景，以及快捷菜单在左侧显示时面板与菜单重叠的问题":
      "Fixed missing Quick menu hover highlights and panel / menu overlap when the Quick menu is shown on the left",
    "修复所有弹窗提示图标顶部被切割的问题":
      "Fixed clipped tops of all dialog icons",
    "修复拼图图片缝隙输入框回车或点击其它位置后无法失焦的问题":
      "Fixed the collage image-gap field not losing focus after Enter or clicking elsewhere",
    "点快捷菜单里的「录屏胶卷」按钮，或从托盘菜单打开「录屏胶卷…」。面板会为每个视频自动截取首帧作为缩略图，一行 6 个；支持搜索、多选、双击播放、右键收藏或删除。文件默认保存在 data/Recordings，可在「设置 → 录屏」更改。":
      "Click Recording roll in the Quick menu or open Recording roll… from the tray. The panel captures each video's first frame as a thumbnail, six per row, and supports search, multi-select, double-click playback and right-click favorite or delete. Files are saved to data/Recordings by default and can be changed under Settings → Recording."
  };

  var ATTR = {
    "aria-label": {
      "切换外观": "Toggle appearance",
      "界面语言": "Interface language",
      "图绳 PicRope 图标": "PicRope icon"
    },
    "alt": {
      "图绳 PicRope 图标": "PicRope icon"
    }
  };

  var TITLES = {
    "图绳 PicRope · 截图、录屏、识字，一个工具收好": "PicRope · Capture, record and recognize in one tool",
    "图绳 PicRope · 截图随手一放，要用时再取": "PicRope · Screenshots, right where you left them",
    "使用文档 · 图绳 PicRope": "Documentation · PicRope",
    "图绳 PicRope · 使用文档": "PicRope · Documentation"
  };

  var EXTRA = {
    toc: "Contents",
    folder: "folder"
  };

  var STORE = "picrope-lang";
  var texts = [];
  var attrs = [];
  var titleText = document.title;

  function norm(s) { return String(s).replace(/\s+/g, " ").trim(); }

  function collect() {
    var walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT, {
      acceptNode: function (n) {
        if (!n.nodeValue || !norm(n.nodeValue)) return NodeFilter.FILTER_REJECT;
        var p = n.parentElement;
        if (!p || /^(SCRIPT|STYLE)$/.test(p.tagName)) return NodeFilter.FILTER_REJECT;
        return NodeFilter.FILTER_ACCEPT;
      }
    });
    var node;
    while ((node = walker.nextNode())) texts.push({ node: node, text: node.nodeValue });
    ["aria-label", "alt", "title", "placeholder"].forEach(function (name) {
      var list = document.querySelectorAll("[" + name + "]");
      for (var i = 0; i < list.length; i++) {
        attrs.push({ el: list[i], name: name, value: list[i].getAttribute(name) });
      }
    });
  }

  function apply(lang) {
    var en = lang === "en";
    texts.forEach(function (o) {
      var raw = o.text;
      var key = norm(raw);
      var tag = o.node.parentElement && o.node.parentElement.getAttribute
        ? o.node.parentElement.getAttribute("data-i18n") : null;
      var hit = en ? (tag && EXTRA[tag] ? EXTRA[tag] : DICT[key]) : null;
      if (hit == null) { o.node.nodeValue = raw; return; }
      var lead = raw.match(/^\s*/)[0];
      var trail = raw.match(/\s*$/)[0];
      o.node.nodeValue = lead + hit + trail;
    });
    attrs.forEach(function (a) {
      var map = ATTR[a.name];
      var hit = en && map ? map[norm(a.value)] : null;
      a.el.setAttribute(a.name, hit || a.value);
    });
    document.title = (en && TITLES[norm(titleText)]) || titleText;
    document.documentElement.lang = en ? "en" : "zh-CN";

    var btns = document.querySelectorAll(".lang-switch button");
    for (var i = 0; i < btns.length; i++) {
      var on = btns[i].getAttribute("data-lang") === lang;
      btns[i].classList.toggle("active", on);
      btns[i].setAttribute("aria-pressed", on ? "true" : "false");
    }
  }

  function setLang(lang) {
    try { localStorage.setItem(STORE, lang); } catch (e) {}
    apply(lang);
  }

  collect();

  var saved = null;
  try { saved = localStorage.getItem(STORE); } catch (e) {}
  var m = /[?&]lang=(en|zh)\b/.exec(location.search);
  if (m) { saved = m[1]; try { localStorage.setItem(STORE, saved); } catch (e) {} }
  apply(saved === "en" ? "en" : "zh");

  window.setPicRopeLang = setLang;

  var sw = document.querySelector(".lang-switch");
  if (sw) {
    sw.addEventListener("click", function (e) {
      var btn = e.target.closest("button[data-lang]");
      if (btn) setLang(btn.getAttribute("data-lang"));
    });
  }
})();
