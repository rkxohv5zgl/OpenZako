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
Copy-Item (Join-Path $gameDir 'md5filesdata.dat') (Join-Path $gameDir 'md5filesdata64.dat') -Force
Copy-Item (Join-Path $gameDir 'md5filesdatacmp.dat') (Join-Path $gameDir 'md5filesdatacmp64.dat') -Force
Set-Content -Path (Join-Path $gameDir 'skipcheck.txt') -Value "minigameappbase.dll`r`n" -Encoding Ascii -NoNewline

Say 'running MicroMiniNew.exe'
$p = Start-Process -FilePath (Join-Path $gameDir 'MicroMiniNew.exe') -WorkingDirectory $gameDir -PassThru
Say "MicroMiniNew pid=$($p.Id)"

Say 'sleeping 90s'
Start-Sleep -Seconds 90

Say '--- lua hook markers ---'
foreach ($mf in @('luahook.txt', 'luahook2.txt', 'luahook3.txt', 'lua_inject.txt', 'lua_env.txt', 'lua_chunk_name.txt', 'lua_api.txt', 'lua_ac.txt')) {
  $mp = Join-Path $gameDir $mf
  if (Test-Path $mp) {
    Copy-Item $mp (Join-Path $outDir $mf) -Force
    Say ("{0}: {1}" -f $mf, ((Get-Content $mp -Raw) -replace "`r?`n", ' '))
  } else { Say "${mf}: missing" }
}

foreach ($lf in @('Launch.log', 'GameApp.log')) {
  $src = Join-Path $gameDir $lf
  if (Test-Path $src) {
    Copy-Item $src (Join-Path $outDir ("launcher_" + $lf)) -Force
    Say ("{0}: {1} bytes" -f $lf, (Get-Item $src).Length)
  }
}

Say 'stopping processes'
& taskkill.exe /IM MiniGameApp.exe /T /F | Out-Null
& taskkill.exe /IM iworldpc.exe /T /F | Out-Null
& taskkill.exe /IM MicroMiniNew.exe /T /F | Out-Null

exit 0
