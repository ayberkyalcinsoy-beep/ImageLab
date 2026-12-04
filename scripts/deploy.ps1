<#
.SYNOPSIS
    ImageLab'ı başka bir Windows bilgisayarda kurulumsuz çalışacak bir klasöre ve zip dosyasına paketler.

.DESCRIPTION
    1. Release derlemesi ve testler (cmake --preset release; -SkipBuild / -SkipTests ile atlanır)
    2. dist\ImageLab\ klasörüne ImageLab.exe ve imglib-cli.exe
    3. windeployqt6: Qt DLL'leri ve eklentiler (platforms, styles, imageformats ...); Türkçe Qt çevirisi
       (qtbase_tr.qm) doğrudan kopyalanır (windeployqt'nin çeviri birleştirmesi qt6-tools'taki lconvert'i ister)
    4. MSYS2 UCRT64'ten gelen bağımlılıklar (libstdc++, libgcc, winpthread, ICU, zlib, libpng, freetype ...):
       her exe / DLL'in içe aktardığı DLL'ler objdump ile özyinelemeli taranır, MSYS2'de bulunanlar kopyalanır.
       Windows'un kendi DLL'leri (KERNEL32, USER32, api-ms-win-crt-* ...) her bilgisayarda var: kopyalanmaz.
    5. samples\ (deneme görüntüleri), README.md, PLAN.md ve docs\ (rapor ve görselleri)
    6. Duman testi: PATH'te yalnızca Windows klasörleri varken (MSYS2 yok) komut satırı aracı bir örnekte
       nesne sayar, arayüz açılıp ekran görüntüsü alır. Eksik DLL varsa burada düşer.
    7. dist\ImageLab-<sürüm>-win64.zip

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts\deploy.ps1
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts\deploy.ps1 -SkipBuild
#>
param(
    [string]$Msys = 'C:\msys64\ucrt64', # MSYS2 UCRT64 kökü (bin\ altında g++, cmake, windeployqt6, objdump)
    [switch]$SkipBuild,                  # derlemeyi atla: build\release hazır
    [switch]$SkipTests,                  # ctest'i atla
    [switch]$SkipSmokeTest               # paketin temiz PATH ile denenmesini atla
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'build\release'
$distRoot = Join-Path $root 'dist'
$dist = Join-Path $distRoot 'ImageLab'
$bin = Join-Path $Msys 'bin'

function Step([string]$text) { Write-Host "==> $text" -ForegroundColor Cyan }

function Invoke-Checked([string]$exe, [string[]]$arguments) {
    & $exe @arguments
    if ($LASTEXITCODE -ne 0) { throw "$exe $($arguments -join ' ') başarısız (çıkış kodu $LASTEXITCODE)" }
}

foreach ($tool in 'cmake.exe', 'windeployqt6.exe', 'objdump.exe') {
    if (-not (Test-Path (Join-Path $bin $tool))) { throw "$tool bulunamadı: $bin (MSYS2 UCRT64 kurulu mu?)" }
}
$env:Path = "$bin;$env:Path"

# Sürüm CMakeLists.txt'teki project(... VERSION x.y.z) satırından
$cmakeText = Get-Content -Raw -Encoding UTF8 (Join-Path $root 'CMakeLists.txt')
if ($cmakeText -notmatch 'project\(ImageLab\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)') { throw 'Sürüm CMakeLists.txt içinde bulunamadı' }
$version = $Matches[1]

Push-Location $root
try {
    # ------------------------------------------------------------------ 1. derleme
    if (-not $SkipBuild) {
        Step "Release derlemesi ($version)"
        Invoke-Checked 'cmake' @('--preset', 'release')
        Invoke-Checked 'cmake' @('--build', '--preset', 'release')
    }
    if (-not $SkipTests) {
        Step 'Testler'
        Invoke-Checked 'ctest' @('--test-dir', $build, '-j', '8', '--output-on-failure')
    }
    $gui = Join-Path $build 'apps\gui\ImageLab.exe'
    $cli = Join-Path $build 'apps\cli\imglib-cli.exe'
    foreach ($exe in $gui, $cli) { if (-not (Test-Path $exe)) { throw "Derlenmiş dosya yok: $exe" } }

    # ------------------------------------------------------------------ 2. programlar
    Step "Paket klasörü: $dist"
    if (Test-Path $dist) { Remove-Item -Recurse -Force $dist }
    New-Item -ItemType Directory -Force $dist | Out-Null
    Copy-Item $gui, $cli $dist

    # ------------------------------------------------------------------ 3. Qt
    Step 'windeployqt6: Qt kütüphaneleri ve eklentiler'
    Invoke-Checked 'windeployqt6' @('--release', '--no-compiler-runtime', '--no-translations',
        '--no-system-d3d-compiler', '--no-system-dxc-compiler', '--no-opengl-sw', '--no-quick-import',
        '--skip-plugin-types', 'qmltooling,generic,networkinformation,tls', '--verbose', '0',
        (Join-Path $dist 'ImageLab.exe'))
    # Qt'nin hazır metinleri (dosya diyaloğu, Tamam / İptal) Türkçe: main.cpp translations\qtbase_tr.qm'i arar
    $translations = Join-Path $dist 'translations'
    New-Item -ItemType Directory -Force $translations | Out-Null
    $qtbaseTr = Join-Path $Msys 'share\qt6\translations\qtbase_tr.qm'
    if ((Test-Path $qtbaseTr) -and -not (Test-Path (Join-Path $translations 'qtbase_tr.qm'))) {
        Copy-Item $qtbaseTr $translations
    }

    # ------------------------------------------------------------------ 4. MSYS2 bağımlılıkları
    Step 'Bağımlı DLL taraması (objdump)'
    $queue = New-Object System.Collections.Generic.Queue[string]
    Get-ChildItem $dist -Recurse -File -Include '*.exe', '*.dll' | ForEach-Object { $queue.Enqueue($_.FullName) }
    $seen = @{}
    $copied = New-Object System.Collections.Generic.List[string]
    while ($queue.Count -gt 0) {
        $file = $queue.Dequeue()
        $imports = & objdump -p $file | Select-String -Pattern '^\s*DLL Name:\s*(\S+)' |
            ForEach-Object { $_.Matches[0].Groups[1].Value }
        foreach ($dll in $imports) {
            $key = $dll.ToLowerInvariant()
            if ($seen.ContainsKey($key)) { continue }
            $seen[$key] = $true
            $source = Join-Path $bin $dll
            $target = Join-Path $dist $dll
            if ((Test-Path $source) -and -not (Test-Path $target)) {
                Copy-Item $source $target
                $copied.Add($dll)
                $queue.Enqueue($target)
            }
        }
    }
    Write-Host ("    MSYS2'den kopyalanan: {0}" -f (($copied | Sort-Object) -join ', '))

    # ------------------------------------------------------------------ 5. örnekler ve belgeler
    Step 'Örnek görüntüler, README, plan ve rapor'
    Copy-Item -Recurse (Join-Path $root 'samples') (Join-Path $dist 'samples')
    Copy-Item -Recurse (Join-Path $root 'docs') (Join-Path $dist 'docs') # README'deki görseller ve bağlantılar pakette de açılsın
    Copy-Item (Join-Path $root 'README.md'), (Join-Path $root 'PLAN.md') $dist

    # ------------------------------------------------------------------ 6. duman testi
    if (-not $SkipSmokeTest) {
        Step 'Duman testi: PATH yalnızca Windows klasörleri'
        $savedPath = $env:Path
        $temp = Join-Path ([System.IO.Path]::GetTempPath()) ("imagelab-deploy-" + [guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Force $temp | Out-Null
        try {
            $env:Path = "$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\Wbem"
            $out = & (Join-Path $dist 'imglib-cli.exe') (Join-Path $dist 'samples\paralar.jpg') -f count_objects -o (Join-Path $temp 'sayim.png') 2>&1 | Out-String
            if ($LASTEXITCODE -ne 0 -or $out -notmatch '11 nesne bulundu') { throw "imglib-cli çalışmadı:`n$out" }
            Write-Host '    imglib-cli: 11 nesne bulundu'

            $shot = Join-Path $temp 'ekran.png'
            $process = Start-Process -FilePath (Join-Path $dist 'ImageLab.exe') -WorkingDirectory $dist -Wait -PassThru `
                -ArgumentList @('--sample', '--filter', 'sepia', '--settings-dir', "`"$temp`"", '--screenshot', "`"$shot`"")
            if ($process.ExitCode -ne 0 -or -not (Test-Path $shot)) { throw "ImageLab açılmadı (çıkış kodu $($process.ExitCode))" }
            Write-Host '    ImageLab: açıldı, ekran görüntüsü alındı'
        } finally {
            $env:Path = $savedPath
            Remove-Item -Recurse -Force $temp -ErrorAction SilentlyContinue
        }
    }

    # ------------------------------------------------------------------ 7. zip
    $zip = Join-Path $distRoot "ImageLab-$version-win64.zip"
    Step "Zip: $zip"
    if (Test-Path $zip) { Remove-Item -Force $zip }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    # Dosya adları UTF-8 (kış_manzarası.jpg), klasör ayırıcı '/': her zip açıcıda doğru görünür.
    [System.IO.Compression.ZipFile]::CreateFromDirectory($dist, $zip, [System.IO.Compression.CompressionLevel]::Optimal, $true)

    $files = Get-ChildItem $dist -Recurse -File
    $size = ($files | Measure-Object -Property Length -Sum).Sum
    Write-Host ''
    Write-Host ("Hazır: {0} dosya, {1:N1} MB  →  {2} ({3:N1} MB)" -f $files.Count, ($size / 1MB), $zip, ((Get-Item $zip).Length / 1MB)) -ForegroundColor Green
    Write-Host 'Başka bilgisayarda: zip''i açın, ImageLab\ImageLab.exe''yi çalıştırın (kurulum gerekmez).'
} finally {
    Pop-Location
}
