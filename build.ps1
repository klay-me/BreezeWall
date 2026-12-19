# Native Windows x64 build. Reuse the unmodified FFmpeg DLLs from the 1.2 release.
param(
    [Parameter(Mandatory=$true)][string]$RuntimeDir,
    [switch]$Check
)
$ErrorActionPreference = 'Stop'
$RuntimeDir = (Resolve-Path -LiteralPath $RuntimeDir).Path
function Get-VerifiedArchive([string]$url, [string]$file, [string]$hash) {
    if (!(Test-Path -LiteralPath $file)) {
        & curl.exe -fLsS --proto '=https' --retry 3 $url -o "$file.part"
        if ($LASTEXITCODE) { throw "Download failed for $url" }
        if ((Get-FileHash -LiteralPath "$file.part").Hash -ne $hash) { throw "Checksum failed for $url" }
        Move-Item -LiteralPath "$file.part" -Destination $file
    }
    if ((Get-FileHash -LiteralPath $file).Hash -ne $hash) { throw "Checksum failed for $file" }
}
$originalPath = $env:Path
Push-Location -LiteralPath $PSScriptRoot
try {
    $target = 'dist/BreezeWall-1.2.5-local'
    New-Item -ItemType Directory -Force -Path 'build',"$target/Licenses" | Out-Null
    $runtime = @{
        'avcodec-62.dll'  = '73817f5ef0a23c8b6cfe3b0e6bcad6705519ab6ae7ad69eb1e1b0f63bdf4b7a0'
        'avformat-62.dll' = 'd813609a689a467966d635c1075b29daeec450c0268403cd3b03be5c12c6de6f'
        'avutil-60.dll'   = '3a7490af115c281223b60cda248805ac7864831b18f5300748c64f666ef9ad7b'
        'swscale-9.dll'   = 'af1eb3514f0a1597efbd45e168c721d9a5b1e3fda4725fcbfe8b29af4fb0249c'
    }
    $dlls = foreach ($name in ($runtime.Keys | Sort-Object)) {
        $dll = Join-Path $RuntimeDir $name
        if ((Get-FileHash -LiteralPath $dll).Hash -ne $runtime[$name]) { throw "Unexpected DLL: $name" }
        Copy-Item -LiteralPath $dll -Destination $target
        "$target/$name"
    }
    $tc = 'llvm-mingw-20261215-ucrt-x86_64'
    $bin = "$PSScriptRoot/build/$tc/bin"
    $cc = "$bin/x86_64-w64-mingw32-clang++.exe"
    if (!(Test-Path -LiteralPath $cc)) {
        Get-VerifiedArchive "https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/$tc.zip" 'build/compiler.zip' '3a8a99a53ba23f48e8f9c41214e3170a97aeb1b0b7d9dd2eb4e2c514669a2797'
        & tar.exe -xf build/compiler.zip -C build
        if ($LASTEXITCODE) { throw 'Compiler extraction failed' }
    }
    $ff = 'ffmpeg-8.1.4'
    if (!(Test-Path -LiteralPath "build/$ff/libavutil/avconfig.h")) {
        Get-VerifiedArchive "https://ffmpeg.org/releases/$ff.tar.xz" "build/$ff.tar.xz" '8155bdaf6640bfcec206d543a152832d1737a225eb64edf7d9e4f912f0f04bac'
        & tar.exe -xf "build/$ff.tar.xz" -C build "$ff/libavutil" "$ff/libavformat" "$ff/libavcodec" "$ff/libswscale"
        if ($LASTEXITCODE) { throw 'FFmpeg extraction failed' }
        # Public header configuration for x86_64 Windows.
        Set-Content -Encoding ASCII -LiteralPath "build/$ff/libavutil/avconfig.h" -Value '#pragma once','#define AV_HAVE_BIGENDIAN 0','#define AV_HAVE_FAST_UNALIGNED 1'
    }
    $pem = (Get-Content -LiteralPath src/apple-root.pem | Where-Object { $_ -notlike '-----*' }) -join ''
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $fingerprint = [BitConverter]::ToString($sha.ComputeHash([Convert]::FromBase64String($pem))).Replace('-','')
        if ($fingerprint -ne 'B0B1730ECBC7FF4505142C49F1295E6EDA6BCAED7E2C68C5BE91B5A11001F024') {
            throw 'Unexpected Apple root fingerprint'
        }
    } finally { $sha.Dispose() }

    $env:Path = "$bin;$originalPath"
    $net = 'build/nettools'
    New-Item -ItemType Directory -Force -Path $net | Out-Null
    $cmake = "$net/cmake-3.31.10-windows-x86_64/bin/cmake.exe"
    if (!(Test-Path -LiteralPath $cmake)) {
        Get-VerifiedArchive 'https://github.com/Kitware/CMake/releases/download/v3.31.10/cmake-3.31.10-windows-x86_64.zip' "$net/cmake.zip" '13d1a463d7130df5339baedd63d8ae990aaf385062b2f42f372796143ae94086'
        & tar.exe -xf "$net/cmake.zip" -C $net
        if ($LASTEXITCODE) { throw 'CMake extraction failed' }
    }
    $curlSource = "$net/curl-8.24.0"
    if (!(Test-Path -LiteralPath "$curlSource/CMakeLists.txt")) {
        Get-VerifiedArchive 'https://curl.se/download/curl-8.24.0.tar.xz' "$curlSource.tar.xz" 'fc2186817a3966cc99567da5d7284bcd5ed0538d654a634f666ebeeeebe4b174'
        & tar.exe -xf "$curlSource.tar.xz" -C $net
        if ($LASTEXITCODE) { throw 'curl extraction failed' }
    }
    $cb = "$net/static"
    if (!(Test-Path -LiteralPath "$cb/Makefile") -or
        (Get-Item -LiteralPath curl-options.cmake).LastWriteTimeUtc -gt (Get-Item -LiteralPath "$cb/Makefile").LastWriteTimeUtc) {
        & $cmake --fresh -S $curlSource -B $cb -G 'MinGW Makefiles' -C curl-options.cmake '-DCMAKE_C_COMPILER=x86_64-w64-mingw32-clang.exe' '-DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres.exe' '-DCMAKE_C_FLAGS_MINSIZEREL=-Oz -DNDEBUG -ffunction-sections -fdata-sections'
        if ($LASTEXITCODE) { throw 'libcurl configuration failed' }
    }
    & $cmake --build $cb --target libcurl_static --parallel 4
    if ($LASTEXITCODE) { throw 'libcurl compilation failed' }
    Push-Location -LiteralPath src
    try {
        & "$bin/x86_64-w64-mingw32-windres.exe" '-I.' -O coff app.rc ../build/app.res
        if ($LASTEXITCODE) { throw 'Resource compilation failed' }
    } finally { Pop-Location }
    $flags = '-std=c++20','-Wall','-Wextra','-Wno-missing-field-initializers','-O2','-fvisibility=hidden','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-static','-s',"-Ibuild/$ff"
    $libs = '-ld3d11','-ldxgi','-lgdi32','-lshell32','-lcomdlg32','-lole32','-lwtsapi32','-ldwmapi','-lshlwapi','-lgdiplus','-ladvapi32','-luuid','-lwinhttp','-lwindowscodecs'
    $flags += "-I$curlSource/include"
    $libs += "$cb/lib/libcurl.a",'-lbcrypt','-lcrypt32','-lsecur32','-lws2_32','-liphlpapi'
    & $cc @flags -municode -mwindows -o "$target/BreezeWall.exe" src/main.cpp build/app.res @dlls @libs
    if ($LASTEXITCODE) { throw 'App compilation failed' }
    Copy-Item -Path docs/Licenses/*.txt -Destination "$target/Licenses"
    Copy-Item -Path docs/*.txt -Destination $target
    if ($Check) {
        foreach ($test in 'test_coverage','test_login','test_catalog') {
            & $cc @flags "src/$test.cpp" -o "build/$test.exe" -lgdi32
            if ($LASTEXITCODE) { throw "Compilation failed for $test" }
            & "./build/$test.exe"
            if ($LASTEXITCODE) { throw "Test failed: $test" }
        }
        foreach ($dll in $dlls) { Copy-Item -LiteralPath $dll -Destination build }
        & $cc @flags -DUNICODE -Wno-unused-function src/test_downloads.cpp @libs -o build/test_downloads.exe
        if ($LASTEXITCODE) { throw 'Download queue test compilation failed' }
        & ./build/test_downloads.exe
        if ($LASTEXITCODE) { throw 'Download queue test failed' }
        & $cc @flags -municode '-Isrc' src/bench_win.cpp @dlls @libs -lpdh -lpsapi -o build/bench_win.exe
        if ($LASTEXITCODE) { throw 'Benchmark compilation failed' }
        & $cc @flags -municode src/test_panel.cpp build/app.res @dlls @libs -o build/test_panel.exe
        if ($LASTEXITCODE) { throw 'Panel test compilation failed' }
        & $cc @flags -municode src/test_wallpaper.cpp build/app.res @dlls @libs -o build/test_wallpaper.exe
        if ($LASTEXITCODE) { throw 'Wallpaper test compilation failed' }
        & $cc @flags -municode -Wno-unused-function src/test_network.cpp build/app.res @libs -o build/test_network.exe
        if ($LASTEXITCODE) { throw 'Network test compilation failed' }
    }
    $folder = (Resolve-Path -LiteralPath $target).Path
    $hashes = Get-ChildItem -LiteralPath $folder -Recurse -File | Sort-Object FullName | ForEach-Object {
        if ($_.Name -ne 'SHA256.txt') {
            $relative = $_.FullName.Substring($folder.Length+1).Replace('\','/')
            (Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant() + '  ' + $relative
        }
    }
    [IO.File]::WriteAllLines("$folder/SHA256.txt",[string[]]$hashes,[Text.Encoding]::UTF8)
    Write-Host "Built $folder"
} finally { $env:Path = $originalPath; Pop-Location }
