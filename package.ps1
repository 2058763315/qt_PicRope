# =====================================================================
#  qt_PicRope 一键打包脚本
#  编译 Release → windeployqt 部署运行库 → 生成 dist\PicRope 与 zip
#  用法：双击 package.bat，或在 PowerShell 中执行：
#        powershell -ExecutionPolicy Bypass -File .\package.ps1
#  参数：-Clean 清理后重编；-SkipZip 不生成压缩包；-Version 指定版本号
# =====================================================================
param(
    [string]$QtDir    = "D:\Qt\6.11.1\mingw_64",
    [string]$MingwDir = "D:\Qt\Tools\mingw1310_64",
    [string]$Version  = "1.1.8",
    [switch]$Clean,
    [switch]$SkipZip,
    [switch]$Installer,
    [string]$Iscc = ""
)

$ErrorActionPreference = "Stop"

$root    = Split-Path -Parent $MyInvocation.MyCommand.Path
$build   = Join-Path $root "build-package"
$dist    = Join-Path $root "dist"
$appName = "PicRope"

function Step([string]$text) { Write-Host "`n==> $text" -ForegroundColor Cyan }

# 查找 Inno Setup 的 ISCC.exe（注册表 → 常见路径 → -Iscc 参数）
function Find-Iscc([string]$override) {
    if ($override -and (Test-Path $override)) { return $override }
    $regPaths = @(
        "HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*",
        "HKLM:\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*",
        "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*"
    )
    foreach ($regPath in $regPaths) {
        $entry = Get-ItemProperty $regPath -ErrorAction SilentlyContinue |
            Where-Object { $_.DisplayName -like "*Inno Setup*" -and $_.InstallLocation } |
            Select-Object -First 1
        if ($entry) {
            $exe = Join-Path $entry.InstallLocation "ISCC.exe"
            if (Test-Path $exe) { return $exe }
        }
    }
    $candidates = @(
        (Join-Path $env:ProgramFiles "Inno Setup 6\ISCC.exe"),
        "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
        (Join-Path $root "tools\ISCC.exe")
    )
    foreach ($c in $candidates) {
        if ($c -and (Test-Path $c)) { return $c }
    }
    return $null
}

# 运行中的程序会锁住 exe/dll，先提示退出
$running = Get-Process $appName -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -like "$root*" }
if ($running) {
    throw "请先关闭正在运行的 $appName（PID: $($running.Id -join ',')）后再打包"
}

$qmake  = Join-Path $QtDir "bin\qmake.exe"
$deploy = Join-Path $QtDir "bin\windeployqt.exe"
$make   = Join-Path $MingwDir "bin\mingw32-make.exe"
foreach ($tool in @($qmake, $deploy, $make)) {
    if (-not (Test-Path $tool)) { throw "缺少工具：$tool" }
}

$env:Path = "$QtDir\bin;$MingwDir\bin;" + $env:Path

# 重新生成 .qm：编译时 .pro 的 POST_LINK 会把它复制到产物目录，
# 因此必须先于编译执行，避免翻译文件过期或缺失导致打包失败
$lrelease = Join-Path $QtDir "bin\lrelease.exe"
if (Test-Path $lrelease) {
    Step "生成翻译文件"
    Get-ChildItem (Join-Path $root "translations") -Filter *.ts | ForEach-Object {
        & $lrelease $_.FullName -qm ([IO.Path]::ChangeExtension($_.FullName, ".qm"))
        if ($LASTEXITCODE -ne 0) { throw "lrelease 失败（$($_.Name)）" }
    }
}

if ($Clean -and (Test-Path $build)) { Remove-Item $build -Recurse -Force }
New-Item -ItemType Directory -Force $build | Out-Null

$pro = Join-Path $root "qt_PicRope.pro"
$exe = Join-Path $build "release\$appName.exe"

Push-Location $build
try {
    Step "qmake 生成 Makefile"
    & $qmake $pro -spec "win32-g++" "CONFIG+=release"
    if ($LASTEXITCODE -ne 0) { throw "qmake 失败（退出码 $LASTEXITCODE）" }

    Step "编译 Release"
    & $make -f Makefile.Release
    if ($LASTEXITCODE -ne 0) { throw "编译失败（退出码 $LASTEXITCODE）" }

    if (-not (Test-Path $exe)) { throw "未生成 $exe" }

    Step "windeployqt 部署 Qt 运行库"
    & $deploy --release --no-translations $exe
    if ($LASTEXITCODE -ne 0) { throw "windeployqt 失败（退出码 $LASTEXITCODE）" }
} finally {
    Pop-Location
}

Step "组装分发包"
$target = Join-Path $dist $appName
if (Test-Path $target) { Remove-Item $target -Recurse -Force }
New-Item -ItemType Directory -Force $target | Out-Null

Copy-Item $exe $target
Copy-Item (Join-Path $build "release\*.dll") $target
# 翻译文件（.qm）：界面语言切换依赖此目录，缺失会导致切换英文无效
$qmDir  = Join-Path $build "release\translations"
$qmDest = Join-Path $target "translations"
if (Test-Path $qmDir) {
    New-Item -ItemType Directory -Force $qmDest | Out-Null
    # 翻译文件（.qm）：含 PicRope_en.qm 与 Qt 自带的 qt_zh_CN.qm（弹窗按钮汉化）
    Copy-Item (Join-Path $qmDir "*.qm") $qmDest
}
# 插件目录（platforms / styles / imageformats / tls / networkinformation 等）
Get-ChildItem (Join-Path $build "release") -Directory | ForEach-Object {
    $dlls = Get-ChildItem $_.FullName -Filter *.dll -Recurse -ErrorAction SilentlyContinue
    if ($dlls) { Copy-Item $_.FullName $target -Recurse }
}

$zip = Join-Path $dist "$appName-$Version-win64.zip"
if (-not $SkipZip) {
    Step "生成压缩包"
    if (Test-Path $zip) { Remove-Item $zip -Force }
    Compress-Archive -Path $target -DestinationPath $zip
}

$setup = $null
if ($Installer) {
    Step "生成 exe 安装包（Inno Setup）"
    $iscc = Find-Iscc $Iscc
    if (-not $iscc) {
        throw "未找到 Inno Setup 的 ISCC.exe，请安装 Inno Setup 6，或用 -Iscc 指定路径"
    }
    $iss = Join-Path $root "installer\PicRope.iss"
    & $iscc "/DMyAppVersion=$Version" "/DSourceDir=$target" $iss
    if ($LASTEXITCODE -ne 0) { throw "ISCC 编译失败（退出码 $LASTEXITCODE）" }

    $setup = Join-Path $dist "$appName-$Version-Setup.exe"
    if (-not (Test-Path $setup)) { throw "未生成 $setup" }
}

Step "完成"
Write-Host "可运行目录：$target" -ForegroundColor Green
if (-not $SkipZip) { Write-Host "分发包：$zip" -ForegroundColor Green }
if ($setup) { Write-Host "安装包：$setup" -ForegroundColor Green }
Write-Host "提示：分发时请拷贝整个目录，单独拷 exe 会因缺少 Qt DLL 无法运行。"
