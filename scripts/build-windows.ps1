<#
.SYNOPSIS
  Builds and tests MPFever for Windows with build.bat, then checks the archive:
  release\MPFever-<version>.zip (the name MPFever's updater looks for) and release\MPFever-Windows-x64.zip, the same file.
.PARAMETER SkipBuild
  build.bat has run already: its archive in -Out is checked and given its second name.
.PARAMETER Out
  Where the archives are (release). build.bat always writes to release.
.PARAMETER NoRun
  Do not start the archive's MPFever.exe (a check of the archive on another system).
.NOTES
  Needs Visual Studio 2022 with C++ and .NET desktop, Python 3 and lupa. Windows PowerShell 5.1 or PowerShell 7. See docs/BUILDING.md.
#>
param([switch]$SkipBuild, [string]$Out = '', [switch]$NoRun)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (-not $Out) { $Out = Join-Path $root 'release' }
$tool = Join-Path $PSScriptRoot 'package-release.py'

function Fail([string]$why) { [Console]::Error.WriteLine("build-windows.ps1: FAILED: $why"); exit 1 }
function Step([string]$what) { Write-Host ''; Write-Host "=== $what" }

Step 'tools'
$python = @('python', 'python3') | Where-Object { Get-Command $_ -ErrorAction SilentlyContinue } | Select-Object -First 1
if (-not $python) { Fail 'Python 3 not found: install it, then pip install lupa' }
$version = & $python $tool version
if ($LASTEXITCODE -ne 0 -or -not $version) { Fail 'no version in build.bat' }
Write-Host "    MPFever $version"
$zip = Join-Path $Out "MPFever-$version.zip"
$named = Join-Path $Out 'MPFever-Windows-x64.zip'

if (-not $SkipBuild) {
    if ($env:OS -ne 'Windows_NT') { Fail 'build.bat needs Windows and Visual Studio' }
    if ($Out -ne (Join-Path $root 'release')) { Fail '-Out goes with -SkipBuild: build.bat writes to release' }
    & $python -c 'import lupa'
    if ($LASTEXITCODE -ne 0) { Fail 'lupa is missing (pip install lupa): the tests need it' }
    Step 'build.bat (native module, launcher, tests, archives)'
    # (its errors go to the same stream: a line there must not stop this script, its exit code says)
    $ErrorActionPreference = 'Continue'
    & cmd /c "`"$(Join-Path $root 'build.bat')`" 2>&1"
    $code = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    if ($code -ne 0) { Fail "build.bat ended with $code" }
}
if (-not (Test-Path -LiteralPath $zip)) { Fail "$zip is not there" }

Step 'check of the archive'
Copy-Item -LiteralPath $zip -Destination $named -Force
& $python $tool check $zip $named
if ($LASTEXITCODE -ne 0) { Remove-Item -LiteralPath $named; Fail 'the archive is not complete' }

if (-not $NoRun) {
    $test = Join-Path ([IO.Path]::GetTempPath()) ("mpfever package " + [Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $test | Out-Null
    Expand-Archive -LiteralPath $named -DestinationPath $test
    $exe = Join-Path (Join-Path $test 'MPFever') 'MPFever.exe'
    $log = Join-Path $test 'selftest.log'
    $p = Start-Process -FilePath $exe -ArgumentList '--selftest' -WorkingDirectory $test -PassThru -RedirectStandardOutput $log -RedirectStandardError "$log.err"
    # (read once now, or Windows PowerShell does not keep the exit code)
    $null = $p.Handle
    if (-not $p.WaitForExit(900000)) { $p.Kill(); Remove-Item -LiteralPath $named; Fail 'MPFever.exe --selftest did not end within 15 minutes' }
    $p.WaitForExit()
    if ($p.ExitCode -ne 0) {
        Get-Content -LiteralPath $log | Select-Object -Last 40
        Remove-Item -LiteralPath $named
        Fail "MPFever.exe --selftest of the unpacked archive ended with $($p.ExitCode) (log: $log)"
    }
    Write-Host '    --selftest of the unpacked archive: OK'
    Remove-Item -LiteralPath $test -Recurse -Force -ErrorAction SilentlyContinue
}

Step 'done'
Write-Host "    $zip"
Write-Host "    $named (the same file)"
exit 0
