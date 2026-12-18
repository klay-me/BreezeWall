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
Push-Location -LiteralPath $PSScriptRoot
try {
    $target = 'dist/BreezeWall-1.2.2-local'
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
    Push-Location -LiteralPath src
    try {
        & "$bin/x86_64-w64-mingw32-windres.exe" '-I.' -O coff app.rc ../build/app.res
        if ($LASTEXITCODE) { throw 'Resource compilation failed' }
    } finally { Pop-Location }
    $flags = '-std=c++20','-Wall','-Wextra','-Wno-missing-field-initializers','-O2','-fvisibility=hidden','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-static','-s',"-Ibuild/$ff"
    $libs = '-ld3d11','-ldxgi','-lgdi32','-lshell32','-lcomdlg32','-lole32','-lwtsapi32','-ldwmapi','-lshlwapi','-lgdiplus','-ladvapi32','-luuid','-lwinhttp','-lwindowscodecs'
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
        & $cc @flags -municode '-Isrc' src/bench_win.cpp @dlls @libs -lpdh -lpsapi -o build/bench_win.exe
        if ($LASTEXITCODE) { throw 'Benchmark compilation failed' }
        & $cc @flags -municode src/test_panel.cpp build/app.res @dlls @libs -o build/test_panel.exe
        if ($LASTEXITCODE) { throw 'Panel test compilation failed' }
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
} finally { Pop-Location }
