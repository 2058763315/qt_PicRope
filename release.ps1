# =====================================================================
#  图绳 PicRope 一键发布脚本
#  前提：已用 installer.bat 构建出 dist 下的 zip 与安装包
#  作用：校验版本与产物 → 推送代码与标签 → 创建 Release 并上传两个文件
#  用法：release.bat                发布 .pro 中当前版本
#        release.bat -DryRun        只检查，不做任何改动
#        release.bat -Version 1.1.8 指定版本（需与 .pro 一致）
#  说明：需要 GitHub CLI（gh）；未安装时执行
#        winget install --id GitHub.cli
#        gh auth login
# =====================================================================
param(
    [string]$Version = "",
    [switch]$DryRun
)

$ErrorActionPreference = "Stop"

$root    = Split-Path -Parent $MyInvocation.MyCommand.Path
$appName = "PicRope"

function Step([string]$text) { Write-Host "`n==> $text" -ForegroundColor Cyan }
function Fail([string]$text) { throw $text }

Push-Location $root
try {
    # 1. 版本号：默认取 qt_PicRope.pro，避免多处手写不一致
    if (-not $Version) {
        $pro = Get-Content -Raw -Encoding UTF8 (Join-Path $root "qt_PicRope.pro")
        if ($pro -notmatch '(?m)^\s*VERSION\s*=\s*(\d+\.\d+\.\d+)\s*$') {
            Fail "未能从 qt_PicRope.pro 读取 VERSION"
        }
        $Version = $Matches[1]
    }
    $tag = "v$Version"

    $main = Get-Content -Raw -Encoding UTF8 (Join-Path $root "main.cpp")
    if (-not $main.Contains('setApplicationVersion(QStringLiteral("' + $Version + '"))')) {
        Fail "main.cpp 的应用版本号与 $Version 不一致，请先同步修改"
    }

    # 2. 发布说明：Release 正文直接取自该文件
    $notes = Join-Path $root "docs\release-notes\$tag.md"
    if (-not (Test-Path $notes)) { Fail "缺少发布说明：$notes" }

    # 3. 构建产物：必须已经由 installer.bat / package.ps1 -Installer 生成
    $zip   = Join-Path $root "dist\$appName-$Version-win64.zip"
    $setup = Join-Path $root "dist\$appName-$Version-Setup.exe"
    foreach ($file in @($zip, $setup)) {
        if (-not (Test-Path $file)) {
            Fail "缺少安装产物：$file`n请先运行 installer.bat 或 package.ps1 -Installer 完成构建"
        }
    }

    # 4. Git 状态：必须是仓库、已配置 origin、工作区干净
    & git rev-parse --is-inside-work-tree *> $null
    if ($LASTEXITCODE -ne 0) { Fail "当前目录不是 Git 仓库，请先完成 git init / clone" }

    & git remote get-url origin *> $null
    if ($LASTEXITCODE -ne 0) { Fail "未配置远程仓库 origin" }

    $dirty = @(& git status --porcelain)
    if ($dirty.Count -gt 0 -and -not $DryRun) {
        Fail "工作区有未提交的改动，请先提交后再发布：`n$($dirty -join "`n")"
    }

    if (@(& git tag --list $tag).Count -gt 0) { Fail "本地已存在标签 $tag" }

    $remoteTag = @(& git ls-remote --tags origin "refs/tags/$tag" 2>&1)
    if ($LASTEXITCODE -ne 0) {
        Fail "无法查询远程标签，请检查网络或远程地址：`n$($remoteTag -join "`n")"
    }
    if ($remoteTag.Count -gt 0) { Fail "远程已存在标签 $tag，无法重复发布该版本" }

    # 5. GitHub CLI：创建 Release 与上传附件
    if (-not (Get-Command gh -ErrorAction SilentlyContinue)) {
        if ($DryRun) {
            Write-Host "`n警告：未安装 GitHub CLI（gh），实际发布前需要安装并登录：" -ForegroundColor Yellow
            Write-Host "  winget install --id GitHub.cli" -ForegroundColor Yellow
            Write-Host "  gh auth login" -ForegroundColor Yellow
        } else {
            Fail "未找到 GitHub CLI（gh）。请先执行：`n  winget install --id GitHub.cli`n  gh auth login"
        }
    } else {
        & gh auth status *> $null
        if ($LASTEXITCODE -ne 0) {
            if ($DryRun) {
                Write-Host "`n警告：GitHub CLI 尚未登录，发布前需要执行 gh auth login" -ForegroundColor Yellow
            } else {
                Fail "GitHub CLI 未登录，请先执行：gh auth login"
            }
        }
    }

    $branch = (& git rev-parse --abbrev-ref HEAD).Trim()

    if ($DryRun) {
        Step "检查通过（DryRun，未做任何改动）"
        Write-Host "版本：$Version"
        Write-Host "标签：$tag"
        Write-Host "分支：$branch"
        Write-Host "说明：$notes"
        Write-Host "附件：$zip"
        Write-Host "      $setup"
        return
    }

    # 6. 推送代码与标签
    Step "推送分支 $branch"
    & git push origin $branch
    if ($LASTEXITCODE -ne 0) { Fail "推送分支失败（退出码 $LASTEXITCODE）" }

    Step "创建并推送标签 $tag"
    & git tag -a $tag -m "$appName $Version"
    if ($LASTEXITCODE -ne 0) { Fail "创建标签失败（退出码 $LASTEXITCODE）" }
    & git push origin $tag
    if ($LASTEXITCODE -ne 0) { Fail "推送标签失败（退出码 $LASTEXITCODE）" }

    # 7. 创建 Release 并上传 zip 与安装包
    Step "创建 Release 并上传产物"
    & gh release create $tag $zip $setup --title "$appName $Version" --notes-file $notes
    if ($LASTEXITCODE -ne 0) {
        Fail "创建 Release 失败（退出码 $LASTEXITCODE）。标签已推送，修复后可执行：`n" +
             "  gh release create $tag `"$zip`" `"$setup`" --title `"$appName $Version`" --notes-file `"$notes`""
    }

    Step "发布完成"
    & gh release view $tag --json url --jq .url
} finally {
    Pop-Location
}
