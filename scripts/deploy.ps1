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
       Sonra çalıştırmadan denetlenir: her içe aktarılan DLL pakette ya da Windows'ta, platforms\qwindows.dll
       pakette olmalı. Yoksa script durur (eksik DLL'de Windows, eksik eklentide Qt ekrana hata penceresi açar).
    5. samples\ (deneme görüntüleri), README.md, PLAN.md ve docs\ (rapor ve görselleri)
    6. Duman testi: PATH'te yalnızca Windows klasörleri varken (MSYS2 yok) komut satırı aracı bir örnekte
       nesne sayar, arayüz ekranda görünmeden açılıp ekran görüntüsü alır. Windows'un hata pencereleri kapalıdır,
       hata çıkış kodunda görünür; 60 saniyede bitmeyen program kapatılır.
    7. dist\ImageLab-<sürüm>-win64.zip: klasör ayırıcısı '/' (ZIP standardı); zip yeniden açılıp düzeni denetlenir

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

# Duman testinde eksik DLL ya da çökme ekrana Windows hata penceresi açmasın: kip alt süreçlere geçer.
if (-not ('ImageLabDeploy.ErrorMode' -as [type])) {
    Add-Type -Namespace ImageLabDeploy -Name ErrorMode -MemberDefinition @'
[DllImport("kernel32.dll")] public static extern uint GetErrorMode();
[DllImport("kernel32.dll")] public static extern uint SetErrorMode(uint mode);
'@
}

# Paketteki bir programı çalıştırır; $seconds içinde bitmezse kapatır. Çıkış kodunu ve çıktıyı (stdout + stderr) döndürür.
function Invoke-Packaged([string]$exe, [string[]]$arguments, [int]$seconds = 60) {
    $info = New-Object System.Diagnostics.ProcessStartInfo $exe
    $info.Arguments = ($arguments | ForEach-Object { '"' + $_ + '"' }) -join ' '
    $info.WorkingDirectory = Split-Path -Parent $exe
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $info.StandardOutputEncoding = [System.Text.Encoding]::UTF8
    $info.StandardErrorEncoding = [System.Text.Encoding]::UTF8
    $process = [System.Diagnostics.Process]::Start($info)
    $stdout = $process.StandardOutput.ReadToEndAsync()
    $stderr = $process.StandardError.ReadToEndAsync()
    if (-not $process.WaitForExit($seconds * 1000)) {
        try { $process.Kill() } catch { }
        throw "$(Split-Path -Leaf $exe) $seconds saniyede bitmedi, kapatıldı"
    }
    $process.WaitForExit() # yönlendirilen çıktının sonu da okunsun
    $code = $process.ExitCode
    $text = if ($code -ge 0 -and $code -lt 256) { "$code" } else { '0x{0:X8}' -f $code }
    if ($code -eq -1073741515) { $text += ': DLL bulunamadı' } # STATUS_DLL_NOT_FOUND
    [pscustomobject]@{ Code = $code; Text = $text; Output = $stdout.Result + $stderr.Result }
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
    $missing = New-Object System.Collections.Generic.List[string]
    $system = Join-Path $env:SystemRoot 'System32'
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
            # api-ms-win-* ve ext-ms-win-* dosya değil: Windows bu adları kendi DLL'lerine yönlendirir.
            if (-not (Test-Path $target) -and -not (Test-Path (Join-Path $system $dll)) -and $key -notmatch '^(api|ext)-ms-') {
                $missing.Add("$dll ($(Split-Path -Leaf $file) istiyor)")
            }
        }
    }
    Write-Host ("    MSYS2'den kopyalanan: {0}" -f (($copied | Sort-Object) -join ', '))
    # Paket çalıştırılmadan: eksik DLL'de Windows, pencere eklentisi yoksa Qt ekrana hata penceresi açar.
    if ($missing.Count -gt 0) { throw "Pakette de Windows'ta da olmayan DLL: $($missing -join ', ')" }
    if (-not (Test-Path (Join-Path $dist 'platforms\qwindows.dll'))) {
        throw 'windeployqt pencere eklentisini (platforms\qwindows.dll) koymadı'
    }
    Write-Host ("    {0} DLL adının hepsi pakette ya da Windows'ta" -f $seen.Count)

    # ------------------------------------------------------------------ 5. örnekler ve belgeler
    Step 'Örnek görüntüler, README, plan ve rapor'
    Copy-Item -Recurse (Join-Path $root 'samples') (Join-Path $dist 'samples')
    Copy-Item -Recurse (Join-Path $root 'docs') (Join-Path $dist 'docs') # README'deki görseller ve bağlantılar pakette de açılsın
    Copy-Item (Join-Path $root 'README.md'), (Join-Path $root 'PLAN.md') $dist

    # ------------------------------------------------------------------ 6. duman testi
    if (-not $SkipSmokeTest) {
        Step 'Duman testi: PATH yalnızca Windows klasörleri'
        $savedPath = $env:Path
        $savedMode = [ImageLabDeploy.ErrorMode]::GetErrorMode()
        $temp = Join-Path ([System.IO.Path]::GetTempPath()) ("imagelab-deploy-" + [guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Force $temp | Out-Null
        try {
            $env:Path = "$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\Wbem"
            [void][ImageLabDeploy.ErrorMode]::SetErrorMode($savedMode -bor 0x0003) # SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX
            $run = Invoke-Packaged (Join-Path $dist 'imglib-cli.exe') @(
                (Join-Path $dist 'samples\paralar.jpg'), '-f', 'count_objects', '-o', (Join-Path $temp 'sayim.png'))
            if ($run.Code -ne 0 -or $run.Output -notmatch '11 nesne bulundu') {
                throw "imglib-cli çalışmadı (çıkış kodu $($run.Text)):`n$($run.Output)"
            }
            Write-Host '    imglib-cli: 11 nesne bulundu'

            # --screenshot: pencere ekranda gösterilmeden çizilir, görüntüsü kaydedilir, program kapanır.
            $shot = Join-Path $temp 'ekran.png'
            $run = Invoke-Packaged (Join-Path $dist 'ImageLab.exe') @(
                '--sample', '--filter', 'sepia', '--settings-dir', $temp, '--screenshot', $shot)
            if ($run.Code -ne 0 -or -not (Test-Path $shot)) {
                throw "ImageLab açılmadı (çıkış kodu $($run.Text)):`n$($run.Output)"
            }
            Write-Host '    ImageLab: açıldı, ekran görüntüsü alındı'
        } finally {
            $env:Path = $savedPath
            [void][ImageLabDeploy.ErrorMode]::SetErrorMode($savedMode)
            Remove-Item -Recurse -Force $temp -ErrorAction SilentlyContinue
        }
    }

    # ------------------------------------------------------------------ 7. zip
    $zip = Join-Path $distRoot "ImageLab-$version-win64.zip"
    Step "Zip: $zip"
    if (Test-Path $zip) { Remove-Item -Force $zip }
    Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
    # Girdi adları elle yazılır: Windows PowerShell 5.1'de CreateFromDirectory klasör ayırıcısı olarak '\' yazar, ZIP standardı
    # '/' ister. '\' ile yazılmış zip bazı açıcılarda klasörsüz açılır; platforms\qwindows.dll yerinde olmaz, Qt açılmaz.
    # ASCII dışı adlar (kış_manzarası.jpg) UTF-8 yazılır.
    $base = (Get-Item -LiteralPath $dist).FullName
    $files = @(Get-ChildItem -LiteralPath $base -Recurse -File)
    $archive = [System.IO.Compression.ZipFile]::Open($zip, [System.IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($file in $files) {
            $name = 'ImageLab/' + $file.FullName.Substring($base.Length + 1).Replace('\', '/')
            [void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $file.FullName, $name,
                [System.IO.Compression.CompressionLevel]::Optimal)
        }
    } finally { $archive.Dispose() }
    $archive = [System.IO.Compression.ZipFile]::OpenRead($zip)
    try { $names = @($archive.Entries | ForEach-Object { $_.FullName }) } finally { $archive.Dispose() }
    if ($names.Count -ne $files.Count -or @($names | Where-Object { $_.Contains('\') }).Count -gt 0 -or
        $names -notcontains 'ImageLab/platforms/qwindows.dll') { throw "Zip beklenen düzende değil: $zip" }

    $size = ($files | Measure-Object -Property Length -Sum).Sum
    Write-Host ''
    Write-Host ("Hazır: {0} dosya, {1:N1} MB  →  {2} ({3:N1} MB)" -f $files.Count, ($size / 1MB), $zip, ((Get-Item $zip).Length / 1MB)) -ForegroundColor Green
    Write-Host 'Başka bilgisayarda: zip''i bir klasöre çıkarın (Tümünü ayıkla), ImageLab\ImageLab.exe''yi çalıştırın (kurulum gerekmez).'
} finally {
    Pop-Location
}
