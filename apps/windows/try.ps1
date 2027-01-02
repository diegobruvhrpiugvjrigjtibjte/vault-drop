# Used by GitHub Actions: installs the app like a person would, tries it, opens it normally, removes it.
param([string]$Arch = 'x64', [string]$Out)
$ErrorActionPreference = 'Stop'; $script:bad = 0
function Is($v, [string]$what) { if ($v) { Write-Host "ok   $what" } else { Write-Host "NO   $what"; $script:bad++ } }
New-Item -ItemType Directory -Force work/pictures | Out-Null; $pictures = (Resolve-Path work/pictures).Path; $Out = (Resolve-Path $Out).Path
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
function Screen([string]$name) {
    $r = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds; $b = New-Object System.Drawing.Bitmap $r.Width, $r.Height; $g = [System.Drawing.Graphics]::FromImage($b)
    try { $g.CopyFromScreen($r.Location, [System.Drawing.Point]::Empty, $r.Size); $b.Save("$pictures\$name.png") } catch { Write-Host "no picture of the screen: $_" } finally { $g.Dispose(); $b.Dispose() }
}
function Wait([scriptblock]$f, [int]$seconds = 20) { for ($k = 0; $k -lt $seconds * 4; $k++) { if (& $f) { return $true }; Start-Sleep -Milliseconds 250 }; $false }
$setup = (Get-ChildItem "$Out\Vault-Drop-*-$Arch-setup.exe").FullName; $version = (Get-Item $setup).Name -replace '^Vault-Drop-([\d.]+)-.*', '$1'
$dir = "$env:LOCALAPPDATA\Programs\Vault Drop"; $exe = "$dir\Vault Drop.exe"; $un = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\VaultDrop'; $home1 = "$env:LOCALAPPDATA\Vault Drop"
$link = "$([Environment]::GetFolderPath('Programs'))\Vault Drop.lnk"; $verbs = 'Software\Classes\*\shell\VaultDrop\command', 'Software\Classes\Directory\shell\VaultDrop\command'
function Verb([string]$k) { $x = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($k); if ($x) { $x.GetValue('') } }

foreach ($p in @(@('en', ''), @('it', ''), @('en', 'done'))) {  # the windows of the installer
    $a = @("/$($p[0])"); if ($p[1]) { $a += "/preview=$($p[1])" }
    $w = Start-Process $setup $a -PassThru; Wait { $w.Refresh(); $w.MainWindowHandle -ne 0 } | Out-Null; Start-Sleep 2; Screen "setup-$($p[0])$($p[1])"; Stop-Process $w
}
$p = Start-Process $setup '/S', '/it' -Wait -PassThru
Is ($p.ExitCode -eq 0 -and (Test-Path $exe)) 'installed'
Is ((Test-Path "$dir\LICENSE.txt") -and (Test-Path "$dir\OTHER-LICENSES.txt")) 'licences next to the app'
Is (Test-Path $link) 'in the Start menu'
Is ((Get-ItemProperty $un).DisplayVersion -eq $version) 'in the list of the installed apps'
Is ((Verb $verbs[0]) -eq "`"$exe`" `"%1`"" -and (Verb $verbs[1]) -eq "`"$exe`" `"%1`"") 'in the menu of the right button'
Is ((Get-Content "$home1\data\settings.json" -Raw) -match '"language":"it"') 'the language chosen in the installer'
$said = & $exe --version | Out-String; Is ($said.Trim() -eq "Vault Drop $version") "says its version: $($said.Trim())"

# the whole work of the app, against a server on this machine
$server = Start-Process cmd '/c', 'npx -y wrangler@4 dev --var LOCAL:1 --port 8911 > work\server.log 2>&1' -PassThru -WindowStyle Hidden
$up = Wait { try { (Invoke-WebRequest http://127.0.0.1:8911/app/ -UseBasicParsing -TimeoutSec 3).StatusCode -eq 200 } catch { $false } } 120
if (-not $up) { Get-Content work\server.log -Tail 30 }
Is $up 'the local server answers'
if ($up) {
    $env:APP = $exe; $env:PEER = "$Out\core-$Arch\drop-peer.exe"; $env:OUT = $pictures; $env:BASE = 'http://127.0.0.1:8911'; $env:T = '170'; $env:NOISE = '1'
    node apps/tests/ui-test.mjs; Is ($LASTEXITCODE -eq 0) 'the test of the window'
    # the same core against the page in a real browser
    $env:CHROME = "$env:ProgramFiles\Google\Chrome\Application\chrome.exe", "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe" | Where-Object { Test-Path $_ } | Select-Object -First 1
    npm install --silent --no-audit --no-fund --prefix work/pp puppeteer-core@24 | Out-Null; $env:U = (Resolve-Path work/pp).Path; $env:T = '110'
    node apps/core/tests/web-test.mjs; Is ($LASTEXITCODE -eq 0) "the app and the page send files to each other, in $(Split-Path $env:CHROME -Leaf)"
}
taskkill /T /F /PID $server.Id 2>&1 | Out-Null

# opened as everybody does, then a second time with a file
$a = Start-Process $exe -PassThru
Is (Wait { $a.Refresh(); $a.MainWindowTitle -eq 'Vault Drop' } 40) 'the window opens'
Start-Sleep 4; Screen 'app'
Set-Content work\hello.txt 'hello'; $t = Get-Date
$b = Start-Process $exe "`"$((Resolve-Path work\hello.txt).Path)`"" -PassThru
Is ($b.WaitForExit(30000) -and -not $a.HasExited) "a second one gives its file to the first and closes, in $([int]((Get-Date) - $t).TotalMilliseconds) ms"
Start-Sleep 2; Screen 'app-with-file'; $a.Refresh()
Write-Host "memory: $([int]($a.WorkingSet64 / 1MB)) MB, processor time: $([math]::Round($a.TotalProcessorTime.TotalSeconds, 1)) s"
$p = Start-Process $setup '/S' -Wait -PassThru  # an update while it is open
Is ($p.ExitCode -eq 0 -and $a.HasExited) 'updated while it was open'
Is ((Get-Content "$home1\data\settings.json" -Raw) -match '"it"') 'the update leaves the settings'

$p = Start-Process "$dir\Uninstall Vault Drop.exe" '/uninstall', '/S' -Wait -PassThru
Is ($p.ExitCode -eq 0 -and (Wait { -not (Test-Path $dir) })) 'removed'
Is (-not (Test-Path $link) -and -not (Test-Path $un) -and -not (Verb $verbs[0]) -and -not (Verb $verbs[1])) 'nothing left in Windows'
Is (Test-Path "$home1\data\settings.json") 'the settings stay'
if ($script:bad) { Write-Host "$($script:bad) wrong"; exit 1 }; Write-Host 'all right'
