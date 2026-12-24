<#
Installs the built setup, uses it, and removes it again. For GitHub's machines or a spare
computer: it needs an administrator and changes the network connection while it runs.
#>
param([string]$Python = 'python')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$setup = (Get-Item "$root\dist\GoodbyeDPI-PC-Setup-*.exe").FullName
$app = "$env:ProgramFiles\GoodbyeDPI PC"
$run = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$script:failed = 0

function Check($name, $good, $detail = '') {
    if (-not $good) { $script:failed++ }
    "$(if ($good) { 'ok    ' } else { 'FAILED' }) $name $detail"
}
function Install($arguments) {
    $p = Start-Process $setup "/SILENT /SUPPRESSMSGBOXES /NORESTART /LOG=$root\build\setup.log $arguments" -PassThru
    $null = $p.Handle  # or the exit code is lost
    if (-not $p.WaitForExit(120000)) { return 'too slow' }  # -Wait would also wait for the app it starts
    $p.ExitCode
}
function Get-App { Get-Process GoodbyeDPI-PC -ErrorAction SilentlyContinue }
function Wait-For($what, $seconds = 20) {
    foreach ($i in 1..($seconds * 5)) { if (& $what) { return $true }; Start-Sleep -Milliseconds 200 }
    $false
}
function Test-Internet { try { (Invoke-WebRequest https://www.wikipedia.org -UseBasicParsing -TimeoutSec 15).StatusCode -eq 200 } catch { $false } }

Check 'install' ((Install '') -eq 0)
$icon = Join-Path ([Environment]::GetFolderPath('CommonDesktopDirectory')) 'GoodbyeDPI PC.lnk'
Check 'desktop icon' (Test-Path $icon)
Check 'service, stopped' ((Get-Service GoodbyeDPI-PC).Status -eq 'Stopped')
Check 'service path is quoted' ((Get-CimInstance Win32_Service -Filter "Name='GoodbyeDPI-PC'").PathName -eq "`"$app\engine\goodbyedpi-engine.exe`"")
Check 'people may start it' ((sc.exe sdshow GoodbyeDPI-PC) -match 'CCLCSWRPWPLOCRRC;;;IU')
Check 'firewall rule' ([bool](Get-NetFirewallRule -DisplayName 'GoodbyeDPI PC' -ErrorAction SilentlyContinue))

& $Python "$root\tests\live_installed.py"
Check 'engine and driver' ($LASTEXITCODE -eq 0) "($LASTEXITCODE failed)"

# The app itself, as if started with Windows: hidden, and protection on
$data = "$env:LOCALAPPDATA\GoodbyeDPI-PC"
New-Item -ItemType Directory $data -Force | Out-Null
[IO.File]::WriteAllText("$data\settings.json", '{"terms": 2, "language": "en", "bypass_mode": "fast"}')
Start-Process "$app\GoodbyeDPI-PC.exe" --hidden
Check 'app --hidden turns protection on' (Wait-For { (Get-Service GoodbyeDPI-PC).Status -eq 'Running' })
Check 'internet with the app' (Test-Internet)
Start-Process "$app\GoodbyeDPI-PC.exe"
Start-Sleep 2
Check 'a second start opens no second app' (@(Get-App).Count -eq 1)
if (-not (Test-Path $run)) { New-Item $run | Out-Null }
New-ItemProperty $run 'GoodbyeDPI PC' -Value "`"$app\GoodbyeDPI-PC.exe`" --hidden" -Force | Out-Null

# Update over the running app
$old = (Get-App).Id
Check 'install over the running app' ((Install '/RELAUNCH=1') -eq 0)
Check 'the new app is started' (Wait-For { $a = Get-App; $a -and $a.Id -ne $old })
Check 'the engine was stopped' ((Get-Service GoodbyeDPI-PC).Status -eq 'Stopped')
Check 'internet after the update' (Test-Internet)

& "$app\GoodbyeDPI-PC.exe" --quit | Out-Null
Check '--quit ends the app' (Wait-For { -not (Get-App) })

Start-Process "$app\unins000.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' -Wait
Check 'uninstall: files' (Wait-For { -not (Test-Path "$app\GoodbyeDPI-PC.exe") })
Check 'uninstall: desktop icon' (-not (Test-Path $icon))
Check 'uninstall: service' (-not (Get-Service GoodbyeDPI-PC -ErrorAction SilentlyContinue))
Check 'uninstall: driver' (-not (Get-Service WinDivert -ErrorAction SilentlyContinue))
Check 'uninstall: firewall rule' (-not (Get-NetFirewallRule -DisplayName 'GoodbyeDPI PC' -ErrorAction SilentlyContinue))
Check 'uninstall: start with Windows' (-not (Get-ItemProperty $run).'GoodbyeDPI PC')
Check 'internet after uninstalling' (Test-Internet)
if ($script:failed) { if (Test-Path "$data\app.log") { Get-Content "$data\app.log" }; Get-Content "$root\build\setup.log" -Tail 80; exit 1 }
exit 0
