@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "GUSHCHIZM_SOURCE=%~dp0gushchizm.exe"
rem The PowerShell command is inline so installation needs no script policy changes.
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -Command ^
  "$ErrorActionPreference = 'Stop';" ^
  "try {" ^
  "  $src = $env:GUSHCHIZM_SOURCE;" ^
  "  if (![IO.File]::Exists($src)) { throw 'Extract the whole ZIP or run build-windows.cmd first.' };" ^
  "  if (!$env:LOCALAPPDATA -or $env:LOCALAPPDATA.Contains(';')) { throw 'Invalid LOCALAPPDATA for PATH.' };" ^
  "  $dir = Join-Path $env:LOCALAPPDATA 'Programs\gushchizm';" ^
  "  $exe = Join-Path $dir 'gushchizm.exe';" ^
  "  $stamp = Join-Path $dir '.gushchizm.sha256';" ^
  "  $key = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey('Environment');" ^
  "  $path = $key.GetValue('Path', $null, [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames);" ^
  "  $kind = if ($null -eq $path) { [Microsoft.Win32.RegistryValueKind]::String } else { $key.GetValueKind('Path') };" ^
  "  if ($kind.ToString() -notin 'ExpandString','String') { throw 'Unexpected user PATH type. No changes made.' };" ^
  "  $entries = [string]$path -split ';' | ForEach-Object {" ^
  "    $entry = $_.Trim().Trim([char]34);" ^
  "    if ($kind -eq 'ExpandString') { $entry = [Environment]::ExpandEnvironmentVariables($entry) };" ^
  "    $entry.TrimEnd('\');" ^
  "  };" ^
  "  $newPath = [string]$path;" ^
  "  if ($entries -notcontains $dir) {" ^
  "    if ($newPath -and !$newPath.EndsWith(';')) { $newPath += ';' };" ^
  "    $newPath += $dir;" ^
  "    if ($newPath.Length -ge 32767) { throw 'User PATH is too long.' };" ^
  "  };" ^
  "  function FileDigest([string]$file) {" ^
  "    $sha = [Security.Cryptography.SHA256]::Create();" ^
  "    try { [BitConverter]::ToString($sha.ComputeHash([IO.File]::ReadAllBytes($file))).Replace('-', '') }" ^
  "    finally { $sha.Dispose() }" ^
  "  };" ^
  "  $old = $null;" ^
  "  $hash = FileDigest $src;" ^
  "  if ([IO.File]::Exists($exe)) {" ^
  "    $old = FileDigest $exe;" ^
  "    if ($old -ne $hash -and (![IO.File]::Exists($stamp) -or [IO.File]::ReadAllText($stamp) -ne $old)) {" ^
  "      throw ('Existing file was not installed by gushchizm or has changed. Check ' + $exe)" ^
  "    };" ^
  "  };" ^
  "  if ($old -ne $hash) {" ^
  "    [void][IO.Directory]::CreateDirectory($dir);" ^
  "    $tmp = Join-Path $dir ([IO.Path]::GetRandomFileName());" ^
  "    try {" ^
  "      [IO.File]::Copy($src, $tmp);" ^
  "      if ($old) { [IO.File]::Replace($tmp, $exe, [System.Management.Automation.Language.NullString]::Value) }" ^
  "      else { [IO.File]::Move($tmp, $exe) };" ^
  "    } finally { [IO.File]::Delete($tmp) };" ^
  "  };" ^
  "  if ($old -ne $hash -or ![IO.File]::Exists($stamp)) { [IO.File]::WriteAllText($stamp, $hash) };" ^
  "  if ($newPath -ne $path) {" ^
  "    $key.SetValue('Path', $newPath, $kind);" ^
  "    try {" ^
  "      $api = '[DllImport({0}user32.dll{0}, CharSet=CharSet.Unicode)] public static extern IntPtr SendMessageTimeout(IntPtr w, uint m, UIntPtr p, string s, uint flags, uint ms, out UIntPtr result);' -f [char]34;" ^
  "      Add-Type -Namespace Gushchizm -Name Shell -MemberDefinition $api;" ^
  "      $result = [UIntPtr]::Zero;" ^
  "      [void][Gushchizm.Shell]::SendMessageTimeout([IntPtr]::new(65535),26,[UIntPtr]::Zero,'Environment',2,1000,[ref]$result);" ^
  "    } catch { Write-Warning 'Sign out and back in to refresh PATH.' };" ^
  "  };" ^
  "  Write-Host ('Installed ' + $exe);" ^
  "  Write-Host 'Open a new terminal and run gushchizm.'" ^
  "} catch { [Console]::Error.WriteLine($_.Exception.Message); exit 1 }"
set "result=%errorlevel%"
if /i not "%~1"=="/quiet" pause
exit /b %result%
