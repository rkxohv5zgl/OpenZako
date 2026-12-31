$ErrorActionPreference = 'Continue'

$root = Split-Path -Parent $PSScriptRoot
$gameDir = Join-Path $root 'game'
$outDir = Join-Path $root 'out'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

$exe = Join-Path $gameDir 'MiniGameApp.exe'
if (-not (Test-Path $exe)) { throw "missing $exe" }

$log = Join-Path $outDir 'launch.txt'
function Say($text) {
  $line = "[$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')] $text"
  Write-Host $line
  Add-Content -Path $log -Value $line -Encoding UTF8
}

Say "working dir: $gameDir"
Say "exe: $exe"
Say "env: $([System.Environment]::OSVersion.VersionString) / user $env:USERNAME / session $env:SESSIONNAME"

$wait = 60
if ($env:WAIT_SECONDS) { $wait = [int]$env:WAIT_SECONDS }

# 无账号默认参数：account=MNWPC&openstring=&apiid=110 的 baseinfo 编码
# parenthwnd 用 0（无父窗口）
$gameArgs = 'parenthwnd=0&baseinfo=YWNjb3VudD1NTldQQyZvcGVuc3RyaW5nPSZhcGlpZD0xMTA*'
if ($env:GAME_ARGS) { $gameArgs = $env:GAME_ARGS }

$proc = Start-Process -FilePath $exe -ArgumentList $gameArgs -WorkingDirectory $gameDir -PassThru
Say "started pid=$($proc.Id), args=$gameArgs, waiting $wait s"

Start-Sleep -Seconds $wait

$proc.Refresh()
if ($proc.HasExited) {
  Say "process exited, code=$($proc.ExitCode)"
} else {
  Say "process still running, pid=$($proc.Id)"
}

Say '--- matching processes ---'
Get-Process | Where-Object { $_.ProcessName -match 'MiniGame|iworld|libiworld|ACE|AntiCheat|MicroMini' } |
  Select-Object Id, ProcessName, StartTime | Format-Table -AutoSize | Out-String | ForEach-Object { Say $_ }

Say '--- game dir log files ---'
Get-ChildItem $gameDir -Recurse -Include *.log, *.txt -ErrorAction SilentlyContinue |
  Select-Object FullName, Length, LastWriteTime | Format-Table -AutoSize | Out-String | ForEach-Object { Say $_ }

$candidates = @(
  (Join-Path $gameDir 'GameApp.log'),
  (Join-Path $env:TEMP 'GameApp.log'),
  (Join-Path $env:LOCALAPPDATA 'GameApp.log')
)
foreach ($c in $candidates) {
  if (Test-Path $c) {
    Say "copying $c"
    Copy-Item $c (Join-Path $outDir (Split-Path $c -Leaf)) -Force
  }
}

try {
  Add-Type -AssemblyName System.Windows.Forms
  Add-Type -AssemblyName System.Drawing
  $bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
  $bmp = New-Object System.Drawing.Bitmap $bounds.Width, $bounds.Height
  $gfx = [System.Drawing.Graphics]::FromImage($bmp)
  $gfx.CopyFromScreen($bounds.Location, [System.Drawing.Point]::Empty, $bounds.Size)
  $bmp.Save((Join-Path $outDir 'screen.png'))
  $gfx.Dispose(); $bmp.Dispose()
  Say 'screenshot saved'
} catch {
  Say "screenshot failed: $($_.Exception.Message)"
}

if (-not $proc.HasExited) {
  Say 'stopping process'
  & taskkill.exe /PID $proc.Id /T /F | Out-String | ForEach-Object { Say $_ }
}
# trigger: verify github-actions[bot] identity on result commit
