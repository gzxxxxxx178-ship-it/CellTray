param([switch]$Test, [switch]$TestOnly, [switch]$StageOnly)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    New-Item -Force -ItemType Directory -Path build,dist | Out-Null
    $zig = '.\build\zig-x86_64-windows-0.14.1\zig.exe'
    if (-not (Test-Path -LiteralPath $zig)) {
        $zip = 'build\zig-0.14.1.zip'
        $expected = '554f5378228923ffd558eac35e21af020c73789d87afeabf4bfd16f2e6feed2c'
        if (-not (Test-Path -LiteralPath $zip)) {
            Invoke-WebRequest -UseBasicParsing -Uri 'https://ziglang.org/download/0.14.1/zig-x86_64-windows-0.14.1.zip' -OutFile $zip
        }
        if ((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash -ne $expected) { throw 'Zig SHA-256 mismatch' }
        tar.exe -xf $zip -C build
        if ($LASTEXITCODE) { throw 'Zig extraction failed' }
    }
    & $zig rc src/CellTray.rc build/tray.res
    if ($LASTEXITCODE) { throw 'Resource build failed' }
    $common = @('cc','-target','x86_64-windows-gnu','-std=c++17','-fno-exceptions','-fno-rtti','-Os','-s',
        '-Wall','-Wextra','-Werror','src/Hid.cpp','src/Protocols.cpp','src/Transport.cpp','src/Bluetooth.cpp','src/Panel.cpp','src/Reminder.cpp','build/tray.res',
        'src/Startup.cpp','-lole32','-luuid','-luser32','-lshell32','-ladvapi32','-lgdi32','-lgdiplus','-lhid','-lcfgmgr32','-lbluetoothapis','-ldwmapi','-limm32')
    if ($Test -or $TestOnly) {
        & $zig @common tests/Native.cpp -lpsapi -o build/NativeTests.exe
        if ($LASTEXITCODE) { throw 'Test build failed' }
        & .\build\NativeTests.exe
        if ($LASTEXITCODE) { throw 'Tests failed' }
        Add-Type -AssemblyName System.Drawing
        foreach ($file in 'live','dark','reminders','reminders-dark','example','example-dark') {
            $b = [System.Drawing.Bitmap]::new((Resolve-Path "build\$file.bmp").Path)
            try { $b.Save((Join-Path $PWD "build\$file.png"),[System.Drawing.Imaging.ImageFormat]::Png) }
            finally { $b.Dispose() }
        }
        if ($TestOnly) { return }
    }
    & $zig @common '-Wl,--subsystem,windows' src/Tray.cpp -o build/CellTray.exe
    if ($LASTEXITCODE) { throw 'Build failed' }
    if (-not $StageOnly) {
        Copy-Item -LiteralPath build\CellTray.exe -Destination dist\CellTray.exe -Force
    }
} finally {
    Pop-Location
}
