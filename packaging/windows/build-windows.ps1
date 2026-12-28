param(
    [string]$Version = "0.0.1",
    [string]$QtPrefix = $env:QT_PREFIX_PATH,
    [string]$BuildDir = "build-win-release",
    [string]$MpvDllDir = "",
    [string]$ExtraToolsDir = "",
    [switch]$SkipInstaller
)

$ErrorActionPreference = "Stop"

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot = Resolve-Path (Join-Path $ScriptDir "..\..")
$StageDir = Join-Path $ScriptDir "stage"

Write-Host "==> Configuring SckdIn v$Version (Release)..." -ForegroundColor Cyan
$cmakeArgs = @(
    "-S", $RepoRoot,
    "-B", (Join-Path $RepoRoot $BuildDir),
    "-G", "Ninja",
    "-DCMAKE_BUILD_TYPE=Release",
    "-DSCKDIN_BUILD_TESTS=OFF"
)
if ($QtPrefix) {
    $cmakeArgs += "-DCMAKE_PREFIX_PATH=$QtPrefix"
}
cmake @cmakeArgs

Write-Host "==> Building SckdIn..." -ForegroundColor Cyan
cmake --build (Join-Path $RepoRoot $BuildDir) --config Release

Write-Host "==> Staging application files..." -ForegroundColor Cyan
if (Test-Path $StageDir) {
    Remove-Item -Recurse -Force $StageDir
}
New-Item -ItemType Directory -Path $StageDir | Out-Null

$ExeSrc = Join-Path $RepoRoot "$BuildDir\SckdIn.exe"
if (-not (Test-Path $ExeSrc)) {
    throw "Built executable not found at $ExeSrc"
}
Copy-Item $ExeSrc $StageDir
Copy-Item -Recurse (Join-Path $RepoRoot "qml") (Join-Path $StageDir "qml")
Copy-Item -Recurse (Join-Path $RepoRoot "assets") (Join-Path $StageDir "assets")

Write-Host "==> Running windeployqt..." -ForegroundColor Cyan
$windeployqt = "windeployqt.exe"
if ($QtPrefix -and (Test-Path (Join-Path $QtPrefix "bin\windeployqt.exe"))) {
    $windeployqt = Join-Path $QtPrefix "bin\windeployqt.exe"
}
& $windeployqt --release --no-translations --qmldir (Join-Path $RepoRoot "qml") (Join-Path $StageDir "SckdIn.exe")

if ($MpvDllDir -and (Test-Path $MpvDllDir)) {
    Write-Host "==> Copying libmpv DLLs from $MpvDllDir..." -ForegroundColor Cyan
    Copy-Item (Join-Path $MpvDllDir "*.dll") $StageDir -Force
}

if ($ExtraToolsDir -and (Test-Path $ExtraToolsDir)) {
    Write-Host "==> Copying optional tools (yt-dlp.exe / ffmpeg.exe)..." -ForegroundColor Cyan
    foreach ($tool in @("yt-dlp.exe", "ffmpeg.exe")) {
        $p = Join-Path $ExtraToolsDir $tool
        if (Test-Path $p) {
            Copy-Item $p $StageDir -Force
        }
    }
}

if (-not $SkipInstaller) {
    Write-Host "==> Building Inno Setup installer..." -ForegroundColor Cyan
    $iscc = Get-Command iscc.exe -ErrorAction SilentlyContinue
    if (-not $iscc) {
        $defaultIscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
        if (Test-Path $defaultIscc) {
            $iscc = Get-Item $defaultIscc
        } else {
            throw "Inno Setup 6 (ISCC.exe) not found. Install it from https://jrsoftware.org/isdl.php or via: winget install JRSoftware.InnoSetup"
        }
    }
    $isccPath = if ($iscc.Path) { $iscc.Path } else { $iscc.FullName }
    & $isccPath "/DMyAppVersion=$Version" "/DStageDir=$StageDir" (Join-Path $ScriptDir "sckdin.iss")
    Write-Host "==> Installer created in $(Join-Path $ScriptDir 'Output')" -ForegroundColor Green
} else {
    Write-Host "==> Staged files ready in $StageDir (installer skipped)" -ForegroundColor Green
}
