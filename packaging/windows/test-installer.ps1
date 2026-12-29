# Use a disposable Windows runner with no previous Omega installation.
param([Parameter(Mandatory)][string] $Installer)
$ErrorActionPreference = "Stop"
$msi = (Resolve-Path $Installer).Path
$expected = ((Get-Content "$msi.sha256" -Raw) -split '\s+')[0]
if ((Get-FileHash $msi).Hash -ne $expected) { throw 'MSI checksum failed' }
$install = Join-Path $env:LOCALAPPDATA 'Programs\OmegaInfiniteZoom'
$exe = Join-Path $install 'omegazoom.exe'
if (Test-Path $install) { throw 'Test requires a fresh user profile' }
$testDir = Join-Path $env:TEMP ('Omega-' + [Guid]::NewGuid())
New-Item -ItemType Directory -Path $testDir | Out-Null
function Invoke-Checked([string]$File, [string]$Arguments) {
    $proc = Start-Process -FilePath $File -ArgumentList $Arguments -WorkingDirectory $testDir -NoNewWindow -PassThru
    if (!$proc.WaitForExit(240000)) { $proc.Kill(); throw "Timeout: $Arguments" }
    if ($proc.ExitCode -ne 0) { throw "Failed with $($proc.ExitCode): $Arguments" }
}
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
Remove-Item Env:QT_PLUGIN_PATH,Env:QT_QPA_PLATFORM,Env:QTDIR -ErrorAction SilentlyContinue
Invoke-Checked msiexec.exe "/i `"$msi`" /qn /norestart /L*v `"$PWD\install.log`""
try {
    foreach ($line in (Get-Content (Join-Path $install 'SHA256SUMS.txt'))) {
        $hash, $file = $line -split '  ',2
        if ((Get-FileHash -LiteralPath (Join-Path $install $file)).Hash -ne $hash) { throw "Invalid $file" }
    }
    $shortcut = Join-Path ([Environment]::GetFolderPath('Programs')) 'Omega Infinite Zoom Studio.lnk'
    if (!(Test-Path $shortcut)) { throw 'Missing Start menu shortcut' }
    $demo = Join-Path $install 'examples\Five.ozm'
    Invoke-Checked $exe "validate --project `"$demo`""
    Invoke-Checked $exe "`"$demo`" --smoke-test `"$PWD\editor.png`""
    if (!(Test-Path editor.png)) { throw 'Editor screenshot not created' }
    Invoke-Checked $exe "package --project `"$demo`" --out portable.ozmp"
    Invoke-Checked $exe 'unpack --project portable.ozmp --out reopened.ozm'
    Invoke-Checked $exe 'render --project reopened.ozm --preset 720p-webm --out test.webm'
    $json = & "$install\ffprobe.exe" -v error -count_frames -show_streams -of json "$testDir\test.webm"
    $video = ($json | ConvertFrom-Json).streams[0]
    if ($video.nb_read_frames -ne '300' -or $video.codec_name -ne 'vp9' -or
        $video.width -ne 1280 -or $video.height -ne 720) { throw 'Output verification failed' }
    Copy-Item "$testDir\test.webm" .
    $backup = Join-Path $testDir 'omegazoom.saved'
    Move-Item $exe $backup
    Invoke-Checked msiexec.exe "/fa `"$msi`" /qn /norestart"
    Invoke-Checked $exe 'validate --project reopened.ozm'
} finally {
    Invoke-Checked msiexec.exe "/x `"$msi`" /qn /norestart"
}
if ((Test-Path $exe) -or (Test-Path $shortcut) -or !(Test-Path "$testDir\reopened.ozm\project.json")) {
    throw 'Uninstall verification failed'
}
Write-Host 'PASS: install, file hashes, shortcut, GUI, package, export, repair, uninstall and user data'
