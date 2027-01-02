# Builds the app and its installer for one processor. First build-core.ps1.
#   powershell -ExecutionPolicy Bypass -File build-installer.ps1 -Arch x64|arm64 -Core <folder with VaultDropCore.dll> -Out <folder>
# The app is one self-contained file. Layout of the installer: [Setup.exe][zip of the app][zip length, 8 bytes LE]["VSPAYLD1"]
param([ValidateSet('x64', 'arm64')][string]$Arch = 'x64', [string]$Core, [string]$Out)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path; $root = (Resolve-Path "$here\..\..").Path
New-Item -ItemType Directory -Force $Out | Out-Null; $Out = (Resolve-Path $Out).Path; $dll = (Resolve-Path "$Core\VaultDropCore.dll").Path
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
[xml]$props = Get-Content "$here\Directory.Build.props"; $version = "$($props.Project.PropertyGroup.Version)".Trim()
dotnet build "$here\Setup\Setup.csproj" -c Release -nologo -v q -o "$Out\setup"
if ($LASTEXITCODE -ne 0) { throw 'setup build failed' }
$app = "$Out\app-$Arch"; if (Test-Path $app) { Remove-Item -Recurse -Force $app }
dotnet publish "$here\VaultDrop.App\VaultDrop.App.csproj" -c Release -r "win-$Arch" --self-contained true "-p:CoreDll=$dll" -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -p:EnableCompressionInSingleFile=true -p:DebugType=none -p:DebugSymbols=false -o $app -nologo -v q
if ($LASTEXITCODE -ne 0) { throw 'app build failed' }
$files = @(Get-ChildItem $app -Recurse -File); if ($files.Count -ne 1 -or $files[0].Name -ne 'VaultDrop.exe') { throw "one program expected: $($files.Name -join ', ')" }
Rename-Item $files[0].FullName 'Vault Drop.exe'
Copy-Item "$root\LICENSE" "$app\LICENSE.txt"; Copy-Item "$root\apps\LICENSES.txt" "$app\OTHER-LICENSES.txt"
Copy-Item (Join-Path (Split-Path (Get-Command dotnet).Source) 'ThirdPartyNotices.txt') "$app\NET-NOTICES.txt"
$zip = "$Out\app-$Arch.zip"; if (Test-Path $zip) { Remove-Item -Force $zip }
[System.IO.Compression.ZipFile]::CreateFromDirectory($app, $zip, [System.IO.Compression.CompressionLevel]::Optimal, $false)
$file = "$Out\Vault-Drop-$version-windows-$Arch-setup.exe"; $fs = [System.IO.File]::Create($file)
try {
    foreach ($part in "$Out\setup\VaultTools.Setup.exe", $zip) { $b = [System.IO.File]::ReadAllBytes($part); $fs.Write($b, 0, $b.Length); $length = $b.Length }
    $fs.Write([BitConverter]::GetBytes([long]$length), 0, 8); $fs.Write([System.Text.Encoding]::ASCII.GetBytes('VSPAYLD1'), 0, 8)
} finally { $fs.Close() }
Write-Host "$file  $([math]::Round((Get-Item $file).Length / 1MB, 1)) MB  sha256 $((Get-FileHash $file -Algorithm SHA256).Hash.ToLower())"
