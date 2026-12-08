$ErrorActionPreference = 'Stop'
$uniDirect = Split-Path -Parent $PSScriptRoot
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class UniLiveControl {
[DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string a,string b);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
}
'@
function Stop-UniOwned {
    $uniProcess = @(Get-Process -Name UniVNI -ErrorAction SilentlyContinue)
    if (!$uniProcess.Count) { return }
    $uniWindow = [UniLiveControl]::FindWindow('UniVNITray','UniVNI')
    [uint32]$uniOwner = 0
    [void][UniLiveControl]::GetWindowThreadProcessId($uniWindow,[ref]$uniOwner)
    if ($uniProcess.Count -ne 1 -or $uniOwner -ne $uniProcess[0].Id) { throw 'Unexpected IME ownership' }
    [void][UniLiveControl]::PostMessage($uniWindow,0x111,[IntPtr]103,[IntPtr]::Zero)
    if (!$uniProcess[0].WaitForExit(5000)) { throw 'IME did not exit gracefully' }
}
$uniExit = 99
Stop-UniOwned
try {
    if (Get-Process -Name UniVNI,Vikey,UniKeyNT,UniKey,EVKey,EVKey64,OpenKey -ErrorAction SilentlyContinue) { throw 'Another IME active' }
    $uniCandidate = Start-Process -FilePath (Join-Path $uniDirect 'build\Release\UniVNI.exe') -ArgumentList '--startup' -WindowStyle Hidden -PassThru
    Start-Sleep -Milliseconds 700
    if ($uniCandidate.HasExited) { throw "Candidate exited $($uniCandidate.ExitCode)" }
    $uniDuplicate = Start-Process -FilePath (Join-Path $uniDirect 'build\Release\UniVNI.exe') -ArgumentList '--startup' -WindowStyle Hidden -PassThru
    if (!$uniDuplicate.WaitForExit(5000) -or $uniDuplicate.ExitCode -ne 0) { throw 'Startup duplicate failed' }
    $uniProcesses = @(Get-Process -Name UniVNI -ErrorAction SilentlyContinue)
    if ($uniProcesses.Count -ne 1 -or $uniProcesses[0].Id -ne $uniCandidate.Id) { throw 'Unexpected second IME process' }
    Write-Output 'STARTUP_DUPLICATE_EXIT=0; SINGLE_INSTANCE=PASS'
    & (Join-Path $uniDirect 'build\Release\vni-live-test.exe') (Join-Path $uniDirect 'source\live-cases-univi.tsv') 2>&1 | Tee-Object -FilePath (Join-Path $uniDirect 'evidence\live-result-v2.txt')
    $uniExit = $LASTEXITCODE
    [IO.File]::WriteAllText((Join-Path $uniDirect 'evidence\live-exit-v2.txt'),[string]$uniExit)
    Write-Output "LIVE_EXIT=$uniExit"
} finally {
    Stop-UniOwned
    Start-Process -FilePath (Join-Path $env:LOCALAPPDATA 'Programs\UniVNI\UniVNI.exe') -WindowStyle Hidden
}
exit $uniExit


