<#
Builds the engine, the app and dist\GoodbyeDPI-PC-Setup-<version>.exe with its SHA256SUMS.txt.

  packaging\build.ps1

Needs CMake, Ninja and MinGW-w64 GCC in PATH, and Python with: pip install -e .[build]
(in the project's .venv, or given with -Python).
#>
param([string]$Python = '')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
if (-not $Python) { $Python = Join-Path $root '.venv\Scripts\python.exe' }
$Python = (Get-Command $Python).Source
$inno = @{ Version = '6.7.3'; Sha256 = 'F780898E402FF80612CC8D9FCB8C6E02932BD1CB4C900FFDAA31F9341CFB49F4' }

function Assert-Success($what) { if ($LASTEXITCODE) { throw "$what failed" } }

Push-Location $root
$path = $env:PATH
try {
    $version = & $Python -c "import re; print(re.search(r'\d+\.\d+\.\d+', open('app/goodbyedpi_pc/__init__.py').read())[0])"; Assert-Success 'Reading the version'

    cmake -S engine -B build\engine -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=gcc "-DENGINE_VERSION=$version" | Out-Null; Assert-Success 'CMake'
    cmake --build build\engine --target goodbyedpi-engine; Assert-Success 'Building the engine'

    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"  # or PyInstaller takes libraries from Git, Java and others
    & $Python packaging\prepare.py; Assert-Success 'Preparing'
    & $Python -m PyInstaller packaging\goodbyedpi-pc.spec --noconfirm --log-level ERROR --distpath dist --workpath build\work; Assert-Success 'PyInstaller'

    $app = 'dist\GoodbyeDPI-PC'
    New-Item -ItemType Directory "$app\engine", "$app\licenses" -Force | Out-Null
    Copy-Item build\engine\goodbyedpi-engine.exe, build\engine\WinDivert.dll, build\engine\WinDivert64.sys "$app\engine"
    Copy-Item LICENSE, NOTICE, docs\THIRD-PARTY.md "$app\licenses"
    Copy-Item engine\third_party\windivert\LICENSE "$app\licenses\WinDivert-LICENSE.txt"
    Copy-Item engine\third_party\wepoll\LICENSE "$app\licenses\wepoll-LICENSE.txt"

    $test = Start-Process "$app\GoodbyeDPI-PC.exe" '--self-test build\self-test.txt' -Wait -PassThru
    Get-Content build\self-test.txt
    if ($test.ExitCode) { throw 'Something is missing from the built app.' }

    # Inno Setup, from its NuGet package, only if it is exactly the file we expect
    $compiler = "build\inno-$($inno.Version)\tools\ISCC.exe"
    if (-not (Test-Path $compiler)) {
        $zip = "build\inno-$($inno.Version).zip"
        [Net.ServicePointManager]::SecurityProtocol = 'Tls12'
        Invoke-WebRequest "https://api.nuget.org/v3-flatcontainer/tools.innosetup/$($inno.Version)/tools.innosetup.$($inno.Version).nupkg" -OutFile $zip -UseBasicParsing
        if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne $inno.Sha256) { Remove-Item $zip; throw 'The Inno Setup download is not the expected file.' }
        Expand-Archive $zip "build\inno-$($inno.Version)" -Force
    }
    & $compiler /Qp "/DVersion=$version" packaging\installer.iss; Assert-Success 'Inno Setup'
    $setup = Get-Item "dist\GoodbyeDPI-PC-Setup-$version.exe"
    $hash = (Get-FileHash $setup -Algorithm SHA256).Hash.ToLower()
    [IO.File]::WriteAllText("$root\dist\SHA256SUMS.txt", "$hash  $($setup.Name)`n")
    "$($setup.Name)  $([math]::Round($setup.Length / 1MB)) MB`n$hash"
} finally { $env:PATH = $path; Pop-Location }
