# Builds the core for Windows as VaultDropCore.dll, with everything inside.
#   powershell -ExecutionPolicy Bypass -File build-core.ps1 -Arch x64|arm64 -Version 1.1.0 -Libs <folder of the libraries> -Out <work folder>
# Needs Visual Studio with C++, CMake, Ninja, Perl (Strawberry), and NASM for x64 or LLVM for ARM64.
param([ValidateSet('x64', 'arm64')][string]$Arch = 'x64', [string]$Version = '1.0.0', [string]$Libs, [string]$Out)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path; $core = (Resolve-Path "$here\..\core").Path
New-Item -ItemType Directory -Force $Libs, $Out | Out-Null; $Libs = (Resolve-Path $Libs).Path; $Out = (Resolve-Path $Out).Path
$OPENSSL = '3.5.10'; $OPENSSL_SHA = '809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03'
$RTC = 'v0.25.1'; $RTC_COMMIT = 'a4baabcb729bad013abf4770aa0863d17a014f4e'
function Run([string]$log, [scriptblock]$job) {
    $ErrorActionPreference = 'Continue'
    & $job *> $log
    if ($LASTEXITCODE -ne 0) { $e = Select-String -Path $log -Pattern 'error|fatal' | Select-Object -First 30; if ($e) { $e | ForEach-Object { Write-Host $_.Line } } else { Get-Content $log -Tail 30 | Write-Host }; throw "failed: $log" }
}

# the compiler of Visual Studio, for the processor asked for
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
$machine = if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { 'arm64' } else { 'x64' }
$kind = if ($machine -eq $Arch) { $Arch } else { "${machine}_$Arch" }
cmd /c "`"$vs\VC\Auxiliary\Build\vcvarsall.bat`" $kind > nul && set" | ForEach-Object { if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] } }

$target = if ($Arch -eq 'x64') { 'VC-WIN64A' } else { 'VC-WIN64-CLANGASM-ARM' }
if ($Arch -eq 'x64' -and -not (Get-Command nasm -ErrorAction SilentlyContinue)) {
    if (-not (Test-Path "$env:ProgramFiles\NASM\nasm.exe")) { choco install nasm -y --no-progress | Out-Null }
    $env:PATH = "$env:ProgramFiles\NASM;$env:PATH"
}
if ($Arch -eq 'arm64' -and -not (Get-Command clang-cl -ErrorAction SilentlyContinue)) { $env:PATH = "$env:PATH;$env:ProgramFiles\LLVM\bin" }

Push-Location $Libs
if (-not (Test-Path libdatachannel)) { Run "$Out\git.log" { git -c advice.detachedHead=false -c core.autocrlf=false clone -q --depth 1 --branch $RTC --recurse-submodules --shallow-submodules https://github.com/paullouisageneau/libdatachannel.git } }
if ((git -C libdatachannel rev-parse HEAD) -ne $RTC_COMMIT) { throw 'libdatachannel: unexpected commit' }
$ssl = "$Libs\openssl-$target"
if (-not (Test-Path "$ssl\lib\libssl.lib")) {
    if (-not (Test-Path openssl.tgz)) { curl.exe -sSfL --retry 3 -o openssl.tgz "https://github.com/openssl/openssl/releases/download/openssl-$OPENSSL/openssl-$OPENSSL.tar.gz" }
    if ((Get-FileHash openssl.tgz -Algorithm SHA256).Hash -ne $OPENSSL_SHA) { throw 'OpenSSL: wrong SHA-256' }
    $work = "$Out\openssl-$target"; if (Test-Path $work) { Remove-Item -Recurse -Force $work }
    New-Item -ItemType Directory $work | Out-Null; tar -xzf openssl.tgz -C $work --strip-components 1
    Push-Location $work
    $perl = 'C:\Strawberry\perl\bin\perl.exe'; if (-not (Test-Path $perl)) { $perl = (Get-Command perl).Source }
    Run "$Out\ssl-configure.log" { & $perl Configure $target no-shared no-apps no-tests no-docs no-module no-legacy no-engine no-ssl3 no-tls1 no-tls1_1 no-comp no-srp no-psk no-idea no-seed no-camellia no-aria no-cast no-bf no-rc2 no-rc4 no-md4 no-mdc2 no-whirlpool no-gost no-sm2 no-sm3 no-sm4 "--prefix=$ssl" '--openssldir=C:\nonexistent' --libdir=lib }
    $env:CL = '/MP'; Run "$Out\ssl-make.log" { nmake /nologo build_libs }; Run "$Out\ssl-install.log" { nmake /nologo install_dev }; $env:CL = ''
    Pop-Location; Remove-Item -Recurse -Force $work
}
Pop-Location

$b = "$Out\core-$Arch"; $more = @(); if ($kind -ne $Arch) { $more = '-DCMAKE_SYSTEM_NAME=Windows', "-DCMAKE_SYSTEM_PROCESSOR=$(if ($Arch -eq 'arm64') { 'ARM64' } else { 'AMD64' })" }
Run "$Out\cmake-$Arch.log" { cmake -G Ninja -S $core -B $b -DCMAKE_BUILD_TYPE=Release "-DDEPS=$($Libs -replace '\\', '/')" "-DOPENSSL_TARGET=$target" "-DVERSION_NAME=$Version" @more }
Run "$Out\core-$Arch.log" { cmake --build $b --target VaultDropCore core-test drop-peer }
Select-String -Path "$Out\core-$Arch.log" -Pattern 'warning C' | ForEach-Object { $_.Line } | Where-Object { $_ -match 'apps.core' } | Sort-Object -Unique | Select-Object -First 20
# nothing that is not already in every Windows
$needs = dumpbin /nologo /dependents "$b\VaultDropCore.dll" | Select-String '\.dll' | ForEach-Object { $_.Line.Trim() }; Write-Host "needs: $($needs -join ', ')"
if ($needs -match 'VCRUNTIME|MSVCP|libssl|libcrypto') { throw 'the library needs other files' }
Get-Item "$b\VaultDropCore.dll" | ForEach-Object { Write-Host "$($_.FullName)  $([math]::Round($_.Length / 1MB, 1)) MB" }
