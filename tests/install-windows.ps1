param([Parameter(Mandatory)][string]$PackageDir)
$ErrorActionPreference = 'Stop'
$package = (Resolve-Path -LiteralPath $PackageDir).Path
$id = [guid]::NewGuid().ToString('N')
$temp = Join-Path ([IO.Path]::GetTempPath()) "gushchizm test $id"
$testKey = "Software\gushchizm-install-test-$id"
$registry = [Microsoft.Win32.Registry]::CurrentUser
$options = [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames
$oldLocal = $env:LOCALAPPDATA
$oldPath = $env:Path
$source = Join-Path $temp ('Music & ' + [char]0x0416 + '!')
$installer = Join-Path $source 'install-windows.cmd'

function Run-Installer([bool]$ExpectSuccess) {
    & $installer /quiet
    if (($LASTEXITCODE -eq 0) -ne $ExpectSuccess) { throw "Unexpected installer exit code $LASTEXITCODE" }
}

try {
    # Redirect the installer's only registry write to a disposable key. Never edit the user's PATH.
    $scriptText = [IO.File]::ReadAllText((Join-Path $package 'install-windows.cmd'))
    $target = "CreateSubKey('Environment')"
    if (!$scriptText.Contains($target)) { throw 'Cannot isolate the registry for this test.' }
    [void][IO.Directory]::CreateDirectory($source)
    [IO.File]::WriteAllText($installer, $scriptText.Replace($target, "CreateSubKey('$testKey')"))
    $key = $registry.CreateSubKey($testKey)
    $env:LOCALAPPDATA = Join-Path $temp 'Local data'
    $bin = Join-Path $env:LOCALAPPDATA 'Programs\gushchizm'
    $exe = Join-Path $bin 'gushchizm.exe'
    Run-Installer $false
    if ([IO.File]::Exists($exe) -or $null -ne $key.GetValue('Path')) { throw 'Missing player changed state' }

    $player = Join-Path $source 'gushchizm.exe'
    [IO.File]::Copy((Join-Path $package 'gushchizm.exe'), $player)
    [void][IO.Directory]::CreateDirectory($bin)
    [IO.File]::WriteAllText($exe, 'unrelated')
    Run-Installer $false
    if ([IO.File]::ReadAllText($exe) -ne 'unrelated' -or $null -ne $key.GetValue('Path')) { throw 'Conflict corrupted state' }
    [IO.File]::Delete($exe)

    Run-Installer $true
    if ($key.GetValue('Path') -cne $bin) { throw 'Fresh PATH incorrect' }
    $prefix = '%USERPROFILE%\bin;C:\Keep & Keep;C:\Keep & Keep;'
    $key.SetValue('Path', $prefix, [Microsoft.Win32.RegistryValueKind]::ExpandString)
    Run-Installer $true
    Run-Installer $true
    if ($key.GetValue('Path', $null, $options) -cne ($prefix + $bin) -or $key.GetValueKind('Path') -ne 'ExpandString') {
        throw 'Installer expanded, truncated or duplicated PATH'
    }
    $expanded = $prefix + '"%LOCALAPPDATA%\Programs\GUSHCHIZM\"'
    $key.SetValue('Path', $expanded, [Microsoft.Win32.RegistryValueKind]::ExpandString)
    Run-Installer $true
    if ($key.GetValue('Path', $null, $options) -cne $expanded) { throw 'Duplicate equivalent path' }
    $env:Path = $bin + ';' + $oldPath
    if ((Get-Command gushchizm.exe).Source -ine $exe) { throw 'Player not found via PATH' }
    if ((& gushchizm --version) -notmatch '^gushchizm [0-9]+' -or $LASTEXITCODE) { throw 'Installed version failed' }
    $env:Path = $oldPath

    # Exercise replacement of an owned binary, then reinstall the real package.
    [IO.File]::WriteAllText($player, 'new build')
    Run-Installer $true
    if ([IO.File]::ReadAllText($exe) -ne 'new build') { throw 'Upgrade failed' }
    [IO.File]::Copy((Join-Path $package 'gushchizm.exe'), $player, $true)
    Run-Installer $true
    if ((Get-FileHash -LiteralPath $exe).Hash -ne (Get-FileHash -LiteralPath $player).Hash) { throw 'Reinstallation failed' }
} finally {
    $env:LOCALAPPDATA = $oldLocal
    $env:Path = $oldPath
    if ($key) { $key.Dispose() }
    $registry.DeleteSubKeyTree($testKey, $false)
    if ([IO.Directory]::Exists($temp)) { [IO.Directory]::Delete($temp, $true) }
}
