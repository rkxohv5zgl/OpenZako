$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$gameDir = Join-Path $root 'game'
$patch = Join-Path $root 'firstpatch.7z'
$outDir = Join-Path $root 'out'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

$expected = '237f15a52a4d01cc9416fbde60e610a5cd8ddbaa97ee44407df9ecfe85bd60c9'
$urls = @(
  'https://mdownload.mini1.cn/zhengshibeta1620-12-21/firstpatch-3.2.6.2.7z',
  'https://ww-mdownload.mini1.cn/zhengshibeta1620-12-21/firstpatch-3.2.6.2.7z'
)

if (-not (Test-Path $patch)) {
  foreach ($u in $urls) {
    Write-Host "downloading $u"
    & curl.exe -L --fail --retry 3 --connect-timeout 30 -o $patch $u
    if ($LASTEXITCODE -eq 0 -and (Test-Path $patch)) { break }
    Write-Host "failed, trying next mirror"
  }
}

if (-not (Test-Path $patch)) { throw 'download failed: no patch file' }
$hash = (Get-FileHash $patch -Algorithm SHA256).Hash.ToLower()
Write-Host "patch sha256: $hash"
if ($hash -ne $expected) { throw "patch hash mismatch: $hash" }

$sevenZip = 'C:\Program Files\7-Zip\7z.exe'
if (-not (Test-Path $sevenZip)) { $sevenZip = '7z' }

if (Test-Path $gameDir) { Remove-Item -Recurse -Force $gameDir }
New-Item -ItemType Directory -Force -Path $gameDir | Out-Null

Write-Host "extracting patch"
& $sevenZip x $patch "-o$gameDir" -y
if ($LASTEXITCODE -ne 0) { throw "7z failed: $LASTEXITCODE" }

$cleanDll = Join-Path $root 'dll\MiniGameAppBase.dll'
Copy-Item $cleanDll (Join-Path $gameDir 'MiniGameAppBase.dll') -Force
Write-Host 'replaced MiniGameAppBase.dll with clean loader'

Write-Host '--- game files ---'
Get-ChildItem $gameDir | Select-Object Name, Length | Format-Table -AutoSize | Out-String | Write-Host
Write-Host '--- key hashes ---'
foreach ($f in @('MiniGameApp.exe', 'MiniGameAppBase.dll', 'libiworld.dll', 'libEngine.dll', 'start.mnw')) {
  $p = Join-Path $gameDir $f
  if (Test-Path $p) {
    $h = (Get-FileHash $p -Algorithm SHA256).Hash.ToLower()
    Write-Host "$f  $h"
  } else {
    Write-Host "$f  MISSING"
  }
}
