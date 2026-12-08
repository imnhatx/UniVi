param(
    [string]$WorkerRoot
)

$ErrorActionPreference = 'Stop'
$source = if ($WorkerRoot) { Join-Path $WorkerRoot 'candidate\source' } else { Join-Path $PSScriptRoot '..\source' }
$checks = [Collections.Generic.List[object]]::new()
$errors = [Collections.Generic.List[string]]::new()
$strictUtf8 = [Text.UTF8Encoding]::new($false, $true)

function Read-Utf8([string]$path) {
    $bytes = [IO.File]::ReadAllBytes($path)
    return $strictUtf8.GetString($bytes)
}
function Check([string]$name, [bool]$ok, [string]$detail = '') {
    $checks.Add([pscustomobject]@{ name = $name; ok = $ok; detail = $(if ($ok) { '' } else { $detail }) })
    if (-not $ok) { $errors.Add("$name $detail".Trim()) }
}

$required = @(
    'CMakeLists.txt','Config.cpp','Vni.h','main.cpp','tests.cpp','UniVNI.iss','UniVNI.rc',
    'UniVNI.ico','UniVNI-dark.ico','UniVNI.svg','UniVNI-dark.svg','Engine\Engine.cpp',
    'Engine\Driver.cpp','Engine\Driver.h','LICENSE','README.md','NOTICE.md',
    'Huong-dan-UniVNI.txt','INTEGRATION.md'
)
foreach ($relative in $required) {
    Check "required:$relative" (Test-Path -LiteralPath (Join-Path $source $relative)) 'file is missing'
}

$cmake = Read-Utf8 (Join-Path $source 'CMakeLists.txt')
$config = Read-Utf8 (Join-Path $source 'Config.cpp')
$vni = Read-Utf8 (Join-Path $source 'Vni.h')
$driverH = Read-Utf8 (Join-Path $source 'Engine\Driver.h')
$driverCpp = Read-Utf8 (Join-Path $source 'Engine\Driver.cpp')
$engine = Read-Utf8 (Join-Path $source 'Engine\Engine.cpp')
$main = Read-Utf8 (Join-Path $source 'main.cpp')
$tests = Read-Utf8 (Join-Path $source 'tests.cpp')
$iss = Read-Utf8 (Join-Path $source 'UniVNI.iss')
$rc = Read-Utf8 (Join-Path $source 'UniVNI.rc')
$readme = Read-Utf8 (Join-Path $source 'README.md')
$guide = Read-Utf8 (Join-Path $source 'Huong-dan-UniVNI.txt')
$notice = Read-Utf8 (Join-Path $source 'NOTICE.md')

Check 'version:cmake' ($cmake -match 'project\(UniVNI VERSION 0\.1\.14') ''
Check 'version:main' ($main.Contains('Univi 0.1.14')) ''
Check 'version:installer' ($iss.Contains('AppVersion=0.1.14') -and $iss.Contains('OutputBaseFilename=Univi-0.1.14-Windows-x64-Setup')) ''
Check 'version:docs' ($readme.Contains('Univi 0.1.14') -and $guide.Contains('Univi 0.1.14') -and $notice.Contains('UniVNI 0.1.14')) ''
Check 'version:no-old' (-not (($cmake+$main+$iss+$readme+$guide+$notice) -match '0\.1\.1[23]')) ''

Check 'config:auto-off' ($config -match 'vAutoSwitchByTyping\s*=\s*0' -and $config -match 'vRestoreIfWrongSpelling\s*=\s*0') ''
Check 'init:auto-off' ($vni -match 'd\.autoSwitch\s*=\s*false' -and $vni -match 'vAutoSwitchByTyping\s*=\s*0') ''
Check 'driver:clear-private' ($driverH -match 'private:[\s\S]*void clearContext\(\);') ''
Check 'driver:set-language' ($driverCpp -match 'void VikeyDriver::setLanguage\(int language\)[\s\S]*?clearContext\(\);') ''
Check 'driver:reset-vi' ($driverCpp -match 'void VikeyDriver::resetContext\(\)\s*\{\s*clearContext\(\);\s*//[^\r\n]*\r?\n\s*vLanguage = 1;') ''
Check 'driver:press-vi' ($driverCpp -match 'VKEdit VikeyDriver::press\(Uint16 key, bool shift, double now\)\s*\{[\s\S]{0,200}?vLanguage = 1;') ''
Check 'driver:manual-vi' ($driverCpp -match 'void VikeyDriver::manualSwitch\(double\)[\s\S]{0,300}?vLanguage = 1;') ''

$asStart = $engine.IndexOf('static inline bool asEnabled()')
$asBlock = if ($asStart -ge 0) { $engine.Substring($asStart, [Math]::Min(400, $engine.Length - $asStart)) } else { '' }
Check 'engine:auto-disabled' ($asBlock.Contains('return false;') -and -not $asBlock.Contains('vAutoSwitchByTyping')) ''

$zStart = $engine.IndexOf('if (IS_KEY_Z(data))')
$zEnd = if ($zStart -ge 0) { $engine.IndexOf('if (data == KEY_LEFT_BRACKET)', $zStart) } else { -1 }
$zBlock = if ($zStart -ge 0 -and $zEnd -gt $zStart) { $engine.Substring($zStart, $zEnd - $zStart) } else { '' }
Check 'engine:z-block' ($zBlock.Length -gt 0) ''
Check 'engine:z-preserves-shapes' ($zBlock -notmatch 'TONEW?_MASK') ''
Check 'engine:z-clears-marks' ($zBlock -match 'TypingWord\[index\] &= ~MARK_MASK') ''
Check 'engine:z-resync' ($zBlock.Contains('_statesLost = !asResyncStates();')) ''
Check 'engine:z-no-session-delete' (-not $zBlock.Contains('startNewSession();')) ''

$allCases = ([regex]::Matches($tests, '\{"')).Count
$stateStart = $tests.IndexOf('const StateCase stateCases[]')
$stateSection = if ($stateStart -ge 0) { $tests.Substring($stateStart) } else { '' }
$stateCount = ([regex]::Matches($stateSection, '\{"')).Count
Check 'tests:case-count' ($allCases -ge 130) "actual=$allCases"
Check 'tests:state-count' ($stateCount -ge 8) "actual=$stateCount"
$dLower = [char]0x0111
$dUpper = [char]0x0110
$tiengWithoutTone = 'ti' + [char]0x00EA + 'ng'
Check 'tests:literal:z' ($tests.Contains('{"tieengsz", "' + $tiengWithoutTone + '"}')) ''
Check 'tests:literal:d-lower' ($tests.Contains('{"dduwowngfz", "' + $dLower + [char]0x01B0 + [char]0x01A1 + 'ng"}')) ''
Check 'tests:literal:d-upper' ($tests.Contains('{"DDUWOWNGfZ", "' + $dUpper + [char]0x01AF + [char]0x01A0 + 'NG"}')) ''
Check 'tests:literal:repeat-z' ($tests.Contains('{"tieengszz", "' + $tiengWithoutTone + 'z"}')) ''
Check 'tests:literal:z-backspace' ($tests.Contains('{"tieengsz\bs", "ti' + [char]0x1EBF + 'n"}')) ''
$oHook = [char]0x1ECF
Check 'tests:literal:english-telex' ($tests.Contains('{"orchestrator ", "' + $oHook + 'chestrator "}') -and $tests.Contains('{"https://example.com", "https://example.com"}')) ''
Check 'tests:reset-vi' ($tests.Contains('{"orchestrator \x01", "' + $oHook + 'chestrator ", 1, 0, 0}')) ''
Check 'tests:reset-vi-twice' ($tests.Contains('{"orchestrator \x02\x01", "' + $oHook + 'chestrator ", 1, 0, 0}')) ''

Check 'docs:z-example' ($readme.Contains('`tieengsz` becomes `' + $tiengWithoutTone + '`') -and $guide.Contains('tieengsz') -and $guide.Contains('dduwowngfz')) ''
Check 'docs:auto-detection' ($readme.Contains('no English word detection') -and $notice.Contains('English dictionary detection') -and $notice.Contains('automatic language switching') -and $guide.Contains('Telex') -and $guide.Contains('Backspace')) ''
Check 'docs:ambiguity' ($readme.Contains('URL/code-like') -and $readme.Contains('context protection') -and $guide.Contains('https://') -and $guide.Contains('my_var')) ''
Check 'resource:icon' ($rc -match '101 ICON "UniVNI\.ico"') ''
Check 'installer:icon' ($iss.Contains('SetupIconFile=UniVNI.ico')) ''

$temporary = Get-ChildItem -LiteralPath $source -Recurse -File -Force | Where-Object { $_.Name -match '^\.edit-|\.tmp$' }
Check 'source:no-temp-files' ($temporary.Count -eq 0) ($temporary.FullName -join ';')

[ordered]@{
    ok = ($errors.Count -eq 0)
    checks = @($checks)
    errors = @($errors)
    counts = [ordered]@{ cases = $allCases; state_cases = $stateCount; required_files = $required.Count }
} | ConvertTo-Json -Depth 6
if ($errors.Count -ne 0) { exit 1 }
