param(
    [string]$InstallDirectory = (Join-Path $env:LOCALAPPDATA 'Programs\RedwindContractPlanner'),
    [string]$QtVersion = '6.8.0'
)

$ErrorActionPreference = 'Stop'

function Refresh-ProcessPath {
    $machinePath = [Environment]::GetEnvironmentVariable('Path', 'Machine')
    $userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
    $env:Path = "$machinePath;$userPath"
}

function Invoke-Native {
    param(
        [Parameter(Mandatory = $true)][string]$FilePath,
        [Parameter(Mandatory = $true)][string[]]$Arguments,
        [Parameter(Mandatory = $true)][string]$Description
    )
    Write-Host "`n$Description" -ForegroundColor Cyan
    & $FilePath @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$Description failed (exit code $LASTEXITCODE)."
    }
}

function Install-WingetPackage {
    param(
        [Parameter(Mandatory = $true)][string]$PackageId,
        [string]$Override
    )
    $winget = Get-Command winget.exe -ErrorAction SilentlyContinue
    if (-not $winget) {
        throw 'Windows Package Manager (winget) is required to install prerequisites. Install or update App Installer from the Microsoft Store, then run this script again.'
    }
    $arguments = @(
        'install', '--exact', '--id', $PackageId,
        '--accept-source-agreements', '--accept-package-agreements', '--silent'
    )
    if ($Override) {
        $arguments += @('--override', $Override)
    }
    Invoke-Native -FilePath $winget.Source -Arguments $arguments -Description "Installing prerequisite $PackageId"
    Refresh-ProcessPath
}

function Find-VisualStudioWithMsvc {
    $installerDirectory = ${env:ProgramFiles(x86)}
    if (-not $installerDirectory) { return $false }
    $vswhere = Join-Path $installerDirectory 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) { return $false }
    $installation = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    return ($LASTEXITCODE -eq 0 -and -not [string]::IsNullOrWhiteSpace(($installation | Select-Object -First 1)))
}

try {
    if (-not $env:LOCALAPPDATA) {
        throw 'LOCALAPPDATA is not available. Run this script from a normal Windows user account.'
    }
    if (-not (Get-Command winget.exe -ErrorAction SilentlyContinue)) {
        throw 'winget is not installed. Install or update App Installer from the Microsoft Store, then run this script again.'
    }

    if (-not (Find-VisualStudioWithMsvc)) {
        Install-WingetPackage -PackageId 'Microsoft.VisualStudio.2022.BuildTools' `
            -Override '--quiet --wait --norestart --add Microsoft.VisualStudio.Workload.NativeDesktop --includeRecommended'
        if (-not (Find-VisualStudioWithMsvc)) {
            throw 'Visual Studio C++ Build Tools were not detected after installation. Restart Windows if requested, then run this script again.'
        }
    }

    Refresh-ProcessPath
    if (-not (Get-Command cmake.exe -ErrorAction SilentlyContinue)) {
        Install-WingetPackage -PackageId 'Kitware.CMake'
    }
    $cmake = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if (-not $cmake) { throw 'CMake could not be found after installation.' }

    Refresh-ProcessPath
    $pythonLauncher = Get-Command py.exe -ErrorAction SilentlyContinue
    if (-not $pythonLauncher) {
        Install-WingetPackage -PackageId 'Python.Python.3.12'
        $pythonLauncher = Get-Command py.exe -ErrorAction SilentlyContinue
    }
    if (-not $pythonLauncher) { throw 'The Python launcher could not be found after installation.' }

    $supportRoot = Join-Path $env:LOCALAPPDATA 'RedwindContractPlanner\BuildTools'
    $qtSdkRoot = Join-Path $supportRoot 'Qt'
    $qtRoot = Join-Path $qtSdkRoot "$QtVersion\msvc2022_64"
    $buildDirectory = Join-Path $supportRoot "build-$QtVersion"
    $qtConfig = Join-Path $qtRoot 'lib\cmake\Qt6\Qt6Config.cmake'
    if (-not (Test-Path $qtConfig)) {
        Invoke-Native -FilePath $pythonLauncher.Source `
            -Arguments @('-m', 'pip', 'install', '--user', '--upgrade', 'aqtinstall') `
            -Description 'Installing the Qt download helper'
        New-Item -ItemType Directory -Force -Path $qtSdkRoot | Out-Null
        Invoke-Native -FilePath $pythonLauncher.Source `
            -Arguments @('-m', 'aqt', 'install-qt', '--outputdir', $qtSdkRoot,
                'windows', 'desktop', $QtVersion, 'win64_msvc2022_64', '--archives', 'qtbase') `
            -Description "Downloading Qt $QtVersion for 64-bit Windows"
    }
    if (-not (Test-Path $qtConfig)) {
        throw "Qt was not found at $qtRoot. Check that Qt $QtVersion is available for the MSVC 2022 64-bit kit."
    }

    $runningApp = Get-Process -Name 'redwind_contract_planner' -ErrorAction SilentlyContinue
    if ($runningApp) {
        throw 'Close Redwind Contract Planner before installing an update, then run this script again.'
    }
    if (Test-Path $InstallDirectory) {
        Remove-Item -LiteralPath $InstallDirectory -Recurse -Force
    }

    Invoke-Native -FilePath $cmake.Source -Arguments @(
        '-S', $PSScriptRoot,
        '-B', $buildDirectory,
        '-G', 'Visual Studio 17 2022',
        '-A', 'x64',
        '-DBUILD_TESTING=OFF',
        "-DCMAKE_PREFIX_PATH=$qtRoot"
    ) -Description 'Configuring the Windows build'

    Invoke-Native -FilePath $cmake.Source -Arguments @(
        '--build', $buildDirectory, '--config', 'Release', '--parallel'
    ) -Description 'Building Redwind Contract Planner'

    Invoke-Native -FilePath $cmake.Source -Arguments @(
        '--install', $buildDirectory, '--config', 'Release', '--prefix', $InstallDirectory
    ) -Description 'Installing the application files'

    $application = Join-Path $InstallDirectory 'bin\redwind_contract_planner.exe'
    $deployQt = Join-Path $qtRoot 'bin\windeployqt.exe'
    if (-not (Test-Path $application)) { throw "The application executable was not installed at $application." }
    if (-not (Test-Path $deployQt)) { throw "Qt's windeployqt utility was not found at $deployQt." }
    Invoke-Native -FilePath $deployQt -Arguments @(
        '--release', '--compiler-runtime', '--no-translations', $application
    ) -Description 'Bundling Qt and Microsoft runtime files'

    $startMenu = Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs'
    New-Item -ItemType Directory -Force -Path $startMenu | Out-Null
    $shortcutPath = Join-Path $startMenu 'Redwind Contract Planner.lnk'
    $shell = New-Object -ComObject WScript.Shell
    $shortcut = $shell.CreateShortcut($shortcutPath)
    $shortcut.TargetPath = $application
    $shortcut.WorkingDirectory = Split-Path -Parent $application
    $shortcut.Description = 'Redwind Contract Planner'
    $shortcut.Save()

    Write-Host "`nInstallation complete." -ForegroundColor Green
    Write-Host "Application: $application"
    Write-Host "Start Menu: Redwind Contract Planner"
    Write-Host 'The Qt and build-tool cache is kept under LocalAppData so future rebuilds can reuse it.'
    $launchNow = Read-Host 'Launch the app now? [Y/n]'
    if ($launchNow -notmatch '^(n|no)$') {
        Start-Process -FilePath $application -WorkingDirectory (Split-Path -Parent $application)
    }
}
catch {
    Write-Host "`nSetup failed: $_" -ForegroundColor Red
    Write-Host 'If a prerequisite installer requested a restart, restart Windows and run setup-windows.ps1 again.' -ForegroundColor Yellow
    exit 1
}
