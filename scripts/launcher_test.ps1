$ErrorActionPreference = 'Continue'

$root = Split-Path -Parent $PSScriptRoot
$gameDir = Join-Path $root 'game'
$outDir = Join-Path $root 'out'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

$log = Join-Path $outDir 'launcher.txt'
function Say($text) {
  $line = "[$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')] $text"
  Write-Host $line
  Add-Content -Path $log -Value $line -Encoding UTF8
}

$patched = Join-Path $root 'launcher-test\start.mnw'
$harness = Join-Path $root 'launcher-test\harness.exe'
$gameStart = Join-Path $gameDir 'start.mnw'
$gameHarness = Join-Path $gameDir 'harness.exe'

if (-not (Test-Path $patched)) { Say 'missing patched start.mnw'; exit 1 }
if (-not (Test-Path $harness)) { Say 'missing harness.exe'; exit 1 }

Copy-Item $patched $gameStart -Force
Copy-Item $harness $gameHarness -Force

# 64-bit route uses *64 list files; provide copies of the 32-bit lists
Copy-Item (Join-Path $gameDir 'md5filesdata.dat') (Join-Path $gameDir 'md5filesdata64.dat') -Force
Copy-Item (Join-Path $gameDir 'md5filesdatacmp.dat') (Join-Path $gameDir 'md5filesdatacmp64.dat') -Force

# skip list: one filename per line
$skip = "minigameappbase.dll`r`n"
Set-Content -Path (Join-Path $gameDir 'skipcheck.txt') -Value $skip -Encoding Ascii -NoNewline
Say "skipcheck.txt: $(Get-Content (Join-Path $gameDir 'skipcheck.txt') -Raw)"
Say "start.mnw sha256: $((Get-FileHash $gameStart -Algorithm SHA256).Hash.ToLower())"

$hout = Join-Path $outDir 'harness_stdout.txt'
$herr = Join-Path $outDir 'harness_stderr.txt'

Say 'running harness (start.mnw GameStart -> ReGameStart -> MsgHandle loop)'
$p = Start-Process -FilePath $gameHarness -ArgumentList '180' -WorkingDirectory $gameDir -PassThru -NoNewWindow -RedirectStandardOutput $hout -RedirectStandardError $herr
if (-not $p.WaitForExit(300000)) { Say 'harness timeout'; & taskkill.exe /PID $p.Id /T /F | Out-Null }
else { Say "harness exit=$($p.ExitCode)" }

if (Test-Path $hout) { Say '--- harness stdout ---'; Get-Content $hout | ForEach-Object { Say $_ } }
if (Test-Path $herr) { Say '--- harness stderr ---'; Get-Content $herr | ForEach-Object { Say $_ } }

Say '--- processes ---'
Get-Process | Where-Object { $_.ProcessName -match 'MiniGame|iworld|libiworld|ACE|harness' } |
  Select-Object Id, ProcessName, StartTime | Format-Table -AutoSize | Out-String | ForEach-Object { Say $_ }

Say '--- game dir logs ---'
Get-ChildItem $gameDir -Filter *.log -ErrorAction SilentlyContinue |
  Select-Object Name, Length, LastWriteTime | Format-Table -AutoSize | Out-String | ForEach-Object { Say $_ }

foreach ($lf in @('Launch.log', 'GameApp.log')) {
  $src = Join-Path $gameDir $lf
  if (Test-Path $src) {
    Copy-Item $src (Join-Path $outDir ("launcher_" + $lf)) -Force
    Say "--- $lf (tail) ---"
    Get-Content $src -Tail 25 | ForEach-Object { Say $_ }
  }
}

try {
  Add-Type -AssemblyName System.Windows.Forms
  Add-Type -AssemblyName System.Drawing
  $bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
  $bmp = New-Object System.Drawing.Bitmap $bounds.Width, $bounds.Height
  $gfx = [System.Drawing.Graphics]::FromImage($bmp)
  $gfx.CopyFromScreen($bounds.Location, [System.Drawing.Point]::Empty, $bounds.Size)
  $bmp.Save((Join-Path $outDir 'screen_launcher.png'))
  $gfx.Dispose(); $bmp.Dispose()
  Say 'launcher screenshot saved'
} catch {
  Say "launcher screenshot failed: $($_.Exception.Message)"
}

Say 'stopping processes'
Get-Process | Where-Object { $_.ProcessName -match 'MiniGame|iworld|harness' } |
  ForEach-Object { & taskkill.exe /PID $_.Id /T /F | Out-Null }

exit 0
