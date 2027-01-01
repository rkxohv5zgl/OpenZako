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
$micro = Join-Path $root 'launcher-test\micro'
$gameStart = Join-Path $gameDir 'start.mnw'

if (-not (Test-Path $patched)) { Say 'missing patched start.mnw'; exit 1 }
if (-not (Test-Path (Join-Path $micro 'MicroMiniNew.exe'))) { Say 'missing micro client'; exit 1 }

Say 'copying micro client files into game dir'
Copy-Item (Join-Path $micro '*') $gameDir -Recurse -Force
Copy-Item $patched $gameStart -Force

# 64-bit route uses *64 list files; provide copies of the 32-bit lists
Copy-Item (Join-Path $gameDir 'md5filesdata.dat') (Join-Path $gameDir 'md5filesdata64.dat') -Force
Copy-Item (Join-Path $gameDir 'md5filesdatacmp.dat') (Join-Path $gameDir 'md5filesdatacmp64.dat') -Force

# skip list: one filename per line
$skip = "minigameappbase.dll`r`n"
Set-Content -Path (Join-Path $gameDir 'skipcheck.txt') -Value $skip -Encoding Ascii -NoNewline
Say "skipcheck.txt: $(Get-Content (Join-Path $gameDir 'skipcheck.txt') -Raw)"
Say "start.mnw sha256: $((Get-FileHash $gameStart -Algorithm SHA256).Hash.ToLower())"

Say 'running MicroMiniNew.exe'
$p = Start-Process -FilePath (Join-Path $gameDir 'MicroMiniNew.exe') -WorkingDirectory $gameDir -PassThru
Say "MicroMiniNew pid=$($p.Id)"

$t0 = Get-Date
$found = $false
while (((Get-Date) - $t0).TotalSeconds -lt 150) {
  if (Get-Process -Name MiniGameApp -ErrorAction SilentlyContinue) { $found = $true; break }
  Start-Sleep -Milliseconds 500
}
if ($found) { Say "MiniGameApp appeared after $([int]((Get-Date) - $t0).TotalSeconds) s" }
else { Say 'MiniGameApp not seen in 150s' }

if ($found) {
  Say 'waiting 45s for the game window to finish loading'
  Start-Sleep -Seconds 45
}

Say '--- processes ---'
Get-Process | Where-Object { $_.ProcessName -match 'MiniGame|iworld|MicroMini|harness|ACE|AntiCheat' } |
  Select-Object Id, ProcessName, StartTime | Format-Table -AutoSize | Out-String | ForEach-Object { Say $_ }

Say '--- window titles ---'
Get-Process | Where-Object { $_.ProcessName -match 'MiniGame|iworld|MicroMini|ACE|AntiCheat' } |
  ForEach-Object { try { Say ("{0} {1} [{2}]" -f $_.Id, $_.ProcessName, $_.MainWindowTitle) } catch { } }

Say '--- lua hook markers ---'
foreach ($mf in @('luahook.txt', 'luahook2.txt', 'lua_inject.txt')) {
  $mp = Join-Path $gameDir $mf
  if (Test-Path $mp) {
    Copy-Item $mp (Join-Path $outDir $mf) -Force
    Say ("{0}: {1}" -f $mf, ((Get-Content $mp -Raw) -replace "`r?`n", ' '))
  } else { Say "${mf}: missing" }
}

Say '--- game dir logs ---'
Get-ChildItem $gameDir -Filter *.log -ErrorAction SilentlyContinue |
  Select-Object Name, Length, LastWriteTime | Format-Table -AutoSize | Out-String | ForEach-Object { Say $_ }

foreach ($lf in @('Launch.log', 'GameApp.log')) {
  $src = Join-Path $gameDir $lf
  if (Test-Path $src) {
    Copy-Item $src (Join-Path $outDir ("launcher_" + $lf)) -Force
    Say "--- $lf (tail) ---"
    Get-Content $src -Tail 20 | ForEach-Object { Say $_ }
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
Get-Process | Where-Object { $_.ProcessName -match 'MiniGame|iworld|MicroMini|harness' } |
  ForEach-Object { & taskkill.exe /PID $_.Id /T /F | Out-Null }

exit 0
