# Use a disposable Windows runner with no previous Omega installation.
param([Parameter(Mandatory)][string] $Installer)
$ErrorActionPreference = "Stop"
$msi = (Resolve-Path $Installer).Path
$expected = ((Get-Content "$msi.sha256" -Raw) -split '\s+')[0]
if ((Get-FileHash $msi).Hash -ne $expected) { throw 'MSI checksum failed' }
$root = Join-Path $env:LOCALAPPDATA 'Programs\OmegaInfiniteZoom'
$install = Join-Path $root '6.0.1'
$exe = Join-Path $install 'omegazoom.exe'
if (Test-Path $root) { throw 'Test requires a fresh user profile' }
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
    $pair = Join-Path $install 'examples\Canal.ozm'
    $pairFile = Join-Path $pair 'project.json'
    $original = (Get-FileHash $pairFile).Hash
    # Wait explicitly for this Windows GUI-subsystem executable before parsing stdout.
    $out = Join-Path $testDir 'align.json'
    $err = Join-Path $testDir 'align-error.txt'
    $probeProcess = Start-Process -FilePath $exe -ArgumentList "align --project `"$pair`" --step 1" `
        -WorkingDirectory $testDir -NoNewWindow -PassThru -RedirectStandardOutput $out -RedirectStandardError $err
    if (!$probeProcess.WaitForExit(60000)) { $probeProcess.Kill(); throw 'Alignment timeout' }
    $probeProcess.WaitForExit()
    $result = Get-Content -Raw $out
    Write-Host "Alignment exit $($probeProcess.ExitCode) output $result"
    if ($probeProcess.ExitCode -ne 0 -or !$result) { throw "Alignment failed $(Get-Content -Raw $err)" }
    $match = $result | ConvertFrom-Json
    if (!$match.accepted -or [math]::Abs($match.x - 0.3) -gt 0.003 -or
        [math]::Abs($match.y - 0.2) -gt 0.003 -or [math]::Abs($match.scale - 0.4) -gt 0.003) {
        throw 'Incorrect Canal placement'
    }
    Invoke-Checked $exe "`"$pair`" --alignment-test `"$PWD\alignment.png`""
    if (!(Test-Path alignment.png) -or (Get-FileHash $pairFile).Hash -ne $original) {
        throw 'Alignment review or source preservation failed'
    }
    Write-Host 'PASS: Canal crop, review, midpoint, feather, undo, redo and project preservation'
    Invoke-Checked $exe "`"$pair`" --perspective-test `"$PWD\matches.png`""
    if (!(Test-Path matches.png) -or (Get-FileHash $pairFile).Hash -ne $original) {
        throw 'Feature matching or project integrity failed'
    }
    Write-Host 'PASS: Canal feature matching, perspective fit and edge map'
    Invoke-Checked $exe "`"$pair`" --preview-test `"$PWD\preview.png`""
    if (!(Test-Path preview.png) -or (Get-FileHash $pairFile).Hash -ne $original) {
        throw 'Playback or source preservation failed'
    }
    Write-Host 'PASS: Full resolution frame reuse, quality change and playback'
    Invoke-Checked $exe "`"$pair`" --journey-test `"$PWD\journey.png`""
    Invoke-Checked $exe "journey --project `"$pair`" --out auto.ozmp"
    Invoke-Checked $exe 'unpack --project auto.ozmp --out auto.ozm'
    $autoFile = Join-Path $testDir 'auto.ozm\project.json'
    $autoProject = Get-Content $autoFile -Raw | ConvertFrom-Json
    if (!(Test-Path journey.png) -or ($autoProject.active -ne 'Automatic') -or
        ((Get-FileHash $pairFile).Hash -ne $original)) { throw 'Journey generation failed' }
    $autoProject.width = 320
    $autoProject.height = 180
    $autoProject.seconds = 1
    $autoProject.fps = 24
    $autoProject | ConvertTo-Json -Depth 40 | Set-Content $autoFile -Encoding utf8NoBOM
    Invoke-Checked $exe 'depth --map-only --project auto.ozm --out depth.png'
    Invoke-Checked $exe 'depth --depth-map depth.png --project auto.ozm --out layered-photo.ozmp'
    $codecs = & "$install\ffmpeg.exe" -hide_banner -encoders | Out-String
    foreach ($codec in 'h264_nvenc','h264_amf','h264_qsv','libopenh264','prores_ks') {
        if ($codecs -notmatch $codec) { throw "Missing $codec" }
    }
    Invoke-Checked $exe 'unpack --project layered-photo.ozmp --out layered-photo.ozm'
    Invoke-Checked $exe 'validate --project layered-photo.ozm'
    if (!(Test-Path "$install\semantic.onnx")) { throw 'Missing segmentation network' }
    if (!(Test-Path "$install\Handbook.html")) { throw 'Missing offline handbook' }
    $orbit = Join-Path $testDir 'Orbit.ozm'
    Copy-Item "$install\examples\Orbit.ozm" $orbit -Recurse
    $file6 = Join-Path $orbit 'project.json'
    $orbitSpec = Get-Content $file6 -Raw | ConvertFrom-Json
    $orbitSpec.width = 384
    $orbitSpec.height = 216
    $orbitSpec.seconds = 1
    $orbitSpec.captions[0].last = 24
    $orbitSpec | ConvertTo-Json -Depth 40 | Set-Content $file6 -Encoding utf8NoBOM
    Invoke-Checked $exe "recipe --project Orbit.ozm --recipe `"$install\sdk\Arc.ozfx`" --out Arc.ozmp"
    Invoke-Checked $exe 'depth --layers 9 --project Orbit.ozm --out relief.ozmp'
    foreach ($profile in 'alpha-4444','prores-422') {
        Invoke-Checked $exe "render --project Orbit.ozm --preset $profile --out $profile.mov"
        $movie = (& "$install\ffprobe.exe" -v error -count_frames -show_streams -of json "$testDir\$profile.mov" | ConvertFrom-Json).streams[0]
        if ($movie.nb_read_frames -ne 24 -or $movie.codec_name -ne 'prores') { throw "Export failed $profile" }
        if ($profile -eq 'alpha-4444' -and $movie.pix_fmt -notlike 'yuva444*') { throw 'Missing alpha' }
    }
    Write-Host 'PASS: Orbit, SDK recipe, nine depth planes, ProRes 422 and 4444'
    Invoke-Checked $exe 'depth --planes --project auto.ozm --out planes.ozmp'
    Invoke-Checked $exe 'depth --remove --project auto.ozm --out clean.ozmp'
    Invoke-Checked $exe 'expand --bridge --project auto.ozm --out bridge.ozmp'
    Invoke-Checked $exe 'unpack --project bridge.ozmp --out bridge.ozm'
    Invoke-Checked $exe 'validate --project bridge.ozm'
    Invoke-Checked $exe 'expand --neural --project auto.ozm --out neural.ozmp'
    Invoke-Checked $exe 'render --project auto.ozm --preset 2160p-mp4 --out four.mp4'
    $four = (& "$install\ffprobe.exe" -v error -count_frames -show_streams -of json "$testDir\four.mp4" | ConvertFrom-Json).streams[0]
    if ($four.width -ne 3840 -or $four.height -ne 2160 -or $four.nb_read_frames -ne 24 -or $four.codec_name -ne 'h264') { throw '4K export failed' }
    Write-Host 'PASS: local depth, neural expansion and 24-frame 4K MP4'
    Invoke-Checked $exe 'expand --project auto.ozm --step 1 --out expanded.ozmp'
    Invoke-Checked $exe 'unpack --project expanded.ozmp --out expanded.ozm'
    Invoke-Checked $exe 'validate --project expanded.ozm'
    Invoke-Checked $exe 'batch --project auto.ozm --all-routes --presets png-sequence --out queued'
    $entries = Get-Content (Join-Path $testDir 'queued\batch.json') -Raw | ConvertFrom-Json
    if ($entries.Count -ne 2) { throw 'Missing route in batch' }
    foreach ($entry in $entries) {
        $output = Join-Path $testDir "queued\$($entry.file)"
        if ($entry.status -ne 'complete' -or @(Get-ChildItem $output -Filter '*.png').Count -ne 24) {
            throw 'Incomplete batch sequence'
        }
    }
    Write-Host 'PASS: automatic journey, expanded package, two routes and 48 batch frames'
    $window = Join-Path $install 'examples\Window.ozm'
    $source = Join-Path $window 'project.json'
    $savedHash = (Get-FileHash $source).Hash
    Invoke-Checked $exe "`"$window`" --perspective-test `"$PWD\perspective.png`""
    if (!(Test-Path perspective.png) -or (Get-FileHash $source).Hash -ne $savedHash) {
        throw 'Perspective or project integrity failed'
    }
    Write-Host 'PASS: Window perspective, color correction, preview, undo, redo and source preservation'
    Invoke-Checked $exe "`"$window`" --motion-test `"$PWD\motion.png`""
    $templateFile = Join-Path $install 'examples\Harbor.ozt'
    Invoke-Checked $exe "apply-template --project `"$window`" --template `"$templateFile`" --out harbor.ozmp"
    Invoke-Checked $exe 'unpack --project harbor.ozmp --out harbor.ozm'
    Invoke-Checked $exe 'template --project harbor.ozm --out saved.ozt'
    $saved = Get-Content (Join-Path $testDir 'saved.ozt') -Raw | ConvertFrom-Json
    if (!(Test-Path motion.png) -or $saved.captions.Count -ne 4 -or $saved.moves.Count -ne 2 -or
        (Get-FileHash $source).Hash -ne $savedHash) { throw 'Motion or template verification failed' }
    Write-Host 'PASS: preset, key drag, caption preview, undo, redo and template round trip'
    $gates = Join-Path $install 'examples\Endless.ozm'
    Invoke-Checked $exe "`"$gates`" --search-test"
    Invoke-Checked $exe "`"$gates`" --studio-test `"$PWD\studio.png`""
    Invoke-Checked $exe "`"$gates`" --optics-test `"$PWD\optics.png`""
    Invoke-Checked $exe "`"$gates`" --flight-test `"$PWD\flight.png`""
    Invoke-Checked $exe "`"$gates`" --camera-test `"$PWD\camera.png`""
    if (!(Test-Path camera.png)) { throw "Camera comparison failed" }
    Invoke-Checked $exe "`"$gates`" --demo-test `"$PWD\demos.png`""
    if (!(Test-Path demos.png)) { throw "Demo gallery screenshot missing" }
    Invoke-Checked $exe "package --project `"$gates`" --out endless.ozmp"
    Invoke-Checked $exe 'unpack --project endless.ozmp --out endless.ozm'
    $flowFile = Join-Path $testDir 'endless.ozm\project.json'
    $flow = Get-Content $flowFile -Raw | ConvertFrom-Json
    if ($flow.endless.parallax -ne 1 -or $flow.scenes.Count -ne 3) { throw 'Missing camera settings' }
    $flow.width = 320
    $flow.height = 180
    $flow.seconds = 2
    $flow.endless.cycles = 2
    $flow.endless.outward = $true
    $flow | ConvertTo-Json -Depth 40 | Set-Content $flowFile -Encoding utf8NoBOM
    Invoke-Checked $exe 'render --project endless.ozm --preset png-sequence --out gates'
    $gateFrames = @(Get-ChildItem "$testDir\gates" -Filter '*.png' | Sort-Object Name)
    if ($gateFrames.Count -ne 48 -or (Get-FileHash $gateFrames[0].FullName).Hash -ne (Get-FileHash $gateFrames[24].FullName).Hash -or (Get-FileHash $gateFrames[0].FullName).Hash -eq (Get-FileHash $gateFrames[8].FullName).Hash) { throw 'Repeated camera cycle mismatch' }
    Write-Host 'PASS: endless zoom out, parallax, two matching cycles and portable package'
    $demo = Join-Path $install 'examples\Five.ozm'
    Invoke-Checked $exe "validate --project `"$demo`""
    Invoke-Checked $exe "`"$demo`" --smoke-test `"$PWD\editor.png`""
    if (!(Test-Path editor.png)) { throw 'Editor screenshot not created' }
    Invoke-Checked $exe "package --project `"$demo`" --out portable.ozmp"
    Invoke-Checked $exe 'unpack --project portable.ozmp --out reopened.ozm'
    # Exercise the shipped audio pipeline with one second of silent PCM.
    $wav = Join-Path $testDir 'reopened.ozm\voice.wav'
    $header = [Convert]::FromBase64String('UklGRiR3AQBXQVZFZm10IBAAAAABAAEAgLsAAAB3AQACABAAZGF0YQB3AQA=')
    [IO.File]::WriteAllBytes($wav, [byte[]]($header + [byte[]]::new(96000)))
    $manifest = Join-Path $testDir 'reopened.ozm\project.json'
    $spec = Get-Content $manifest -Raw | ConvertFrom-Json
    $spec.routes.main[0].keys = ,@(0.45,0.02,0,0.3,4)
    $spec.captions = @(@{text='Omega';first=1;last=120;height=0.05;y=0.8})
    $spec.audio = @{uri='voice.wav';sha256=(Get-FileHash $wav).Hash.ToLowerInvariant();trim=0;fade=0.1;delay=0.2;gain=0}
    $spec.schemaVersion = 6
    $spec.audio.second = @{uri='voice.wav';sha256=$spec.audio.sha256;trim=0;fade=0.1;delay=1.2;gain=-6}
    $spec | ConvertTo-Json -Depth 40 | Set-Content $manifest -Encoding utf8NoBOM
    Invoke-Checked $exe "reopened.ozm --smoke-test `"$PWD\narration.png`""
    if (!(Test-Path narration.png)) { throw 'Narration preview unavailable' }
    Write-Host 'PASS: Two-track WAV preview clock and waveform editor using a virtual output'
    Invoke-Checked $exe 'render --project reopened.ozm --preset 720p-webm --out test.webm'
    $json = & "$install\ffprobe.exe" -v error -count_frames -show_streams -of json "$testDir\test.webm"
    $sound = ($json | ConvertFrom-Json).streams[1]
    if ($sound.codec_name -ne 'opus' -or $sound.sample_rate -ne '48000') { throw 'Missing Opus audio' }
    $video = ($json | ConvertFrom-Json).streams[0]
    if ($video.nb_read_frames -ne '300' -or $video.codec_name -ne 'vp9' -or
        $video.width -ne 1280 -or $video.height -ne 720) { throw 'Output verification failed' }
    Copy-Item "$testDir\test.webm" .
    Invoke-Checked $exe 'render --project reopened.ozm --preset 1080p-mp4 --out review.mp4'
    $probe = & "$install\ffprobe.exe" -v error -count_frames -show_streams -show_format -of json "$testDir\review.mp4"
    $meta = $probe | ConvertFrom-Json
    $video, $sound = $meta.streams
    if ($video.nb_read_frames -ne '300' -or $video.codec_name -ne 'h264' -or
        $video.width -ne 1920 -or $video.height -ne 1080 -or $video.pix_fmt -ne 'yuv420p' -or
        $video.r_frame_rate -ne '30/1' -or $sound.codec_name -ne 'aac' -or $sound.channels -ne 2 -or
        $sound.sample_rate -ne '48000' -or [math]::Abs([double]$sound.duration - 10) -gt (1/30) -or
        [math]::Abs([double]$meta.format.duration - 10) -gt (1/30)) { throw 'MP4 verification failed' }
    Copy-Item "$testDir\review.mp4" .
    Write-Host 'PASS: 300-frame 1080p H.264 MP4 and 48 kHz AAC stereo mix'
    # Reuse this runner's own H.264 footage to verify offline clip decoding.
    $autoProject.schemaVersion = 7
    $autoProject | Add-Member NoteProperty shutter 180
    $autoProject | Add-Member NoteProperty video @{
        uri='../review.mp4'; sha256=(Get-FileHash "$testDir\review.mp4").Hash.ToLowerInvariant()
        first=2; last=22; trim=0.1; x=0.5; y=0.5; scale=0.45; opacity=0.9
    }
    $autoProject | ConvertTo-Json -Depth 40 | Set-Content $autoFile -Encoding utf8NoBOM
    Invoke-Checked $exe 'package --project auto.ozm --out layers.ozmp'
    Invoke-Checked $exe 'unpack --project layers.ozmp --out layers.ozm'
    Invoke-Checked $exe 'validate --project layers.ozm'
    Invoke-Checked $exe 'render --project layers.ozm --preset png-sequence --out layered'
    if (@(Get-ChildItem "$testDir\layered" -Filter '*.png').Count -ne 24) { throw 'Video layer failed' }
    Write-Host 'PASS: video layer, portable package and 180-degree motion blur'
    $autoProject.schemaVersion = 17
    $back = $autoProject.video
    $back.effect = 'Wipe'
    $back.transitionFrames = 4
    $front = @{
        uri='../test.webm'; sha256=(Get-FileHash "$testDir\test.webm").Hash.ToLowerInvariant()
        first=0; last=24; trim=0; x=0.75; y=0.25; scale=0.35; opacity=0.9; effect='Fade'; transitionFrames=5
        appearance=@{rotation=-18;maskOpacity=0.7;opacityKeys=@(@{percent=85;opacity=1});featherRamp=@{vertical=$true;end=0.02};incoming=@(@(0.1,0),@(0.16,0),@(0.14,0));handleKeys=@(@{percent=90;controls=@(@(0.13,0),@(0.15,0),@(0.13,0),@(0.1,0),@(0.13,0),@(0.12,0))});handles=@(@(0.13,0),@(0.15,0),@(0.13,0));expansion=0.02;mask='Polygon';polygon=@(@(0.1,0.1),@(0.9,0.1),@(0.5,0.9));maskKeys=@(@{percent=90;points=@(@(0.2,0.2),@(0.8,0.1),@(0.6,0.8))});extraMasks=@(@{operation='Subtract';mask='Diamond';expansion=-0.03;featherKeys=@(@{percent=60;feather=0.13})},@{operation='Add';mask='Ellipse'},@{operation='Intersect';mask='Rounded'});spill=0.6;inverted=$true;featherKeys=@(@{percent=80;feather=0.16});feather=0.08;keyColor='#00ff00';blend='Screen';left=0.1;warmth=0.3;contrast=1.2}
        motion=@(@{percent=100;spin=60;curve='Ease out';x=0.2;y=0.75;scale=0.5;opacity=0.6})
    }
    $autoProject.PSObject.Properties.Remove('video')
    $autoProject | Add-Member NoteProperty clips @($back,$front)
    $autoProject | ConvertTo-Json -Depth 40 | Set-Content $autoFile -Encoding utf8NoBOM
    Invoke-Checked $exe 'package --project auto.ozm --out multi.ozmp'
    Invoke-Checked $exe 'unpack --project multi.ozmp --out multi.ozm'
    Invoke-Checked $exe 'multi.ozm --layers-test'
    Invoke-Checked $exe 'multi.ozm --gallery-test recent.png'
    Invoke-Checked $exe 'render --project multi.ozm --preset png-sequence --out multi-frames'
    if (!(Test-Path "$testDir\recent.png") -or @(Get-ChildItem "$testDir\multi-frames" -Filter '*.png').Count -ne 24) { throw 'Layer verification failed' }
    Write-Host 'PASS: stacked clips, drag, trim, undo, transitions, keyframe drag, animated rotation, animated feather, inverted polygon, four combined masks, independent handles, mask opacity and variable feather, spill suppression, chroma key, crop, mask, blend, grading, easing, canvas move and resize, thumbnails, timeline zoom and project gallery'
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

foreach ($old in '0.2.0','1.0.0','1.0.1','1.1.0','1.2.0','1.3.0','1.4.0','1.5.0','1.6.0','1.7.0','1.8.0','1.8.1','1.9.0','2.0.0','2.1.0','2.2.0','2.3.0','2.4.0','2.5.0','2.6.0','2.7.0','2.8.0','2.8.1','2.9.0','2.10.0','2.11.0','2.12.0','2.13.0','2.14.0','2.14.1','2.15.0','3.0.0','4.0.0','5.0.0','6.0.0') {
    $previous = Join-Path (Split-Path $msi) "OmegaZoom-$old-Windows-x64.msi"
    if (Test-Path $previous) {
        $oldHash = ((Get-Content "$previous.sha256" -Raw) -split '\s+')[0]
        if ((Get-FileHash $previous).Hash -ne $oldHash) { throw 'Previous MSI checksum failed' }
        Invoke-Checked msiexec.exe "/i `"$previous`" /qn /norestart"
        $oldRoot = if ($old -in '1.0.1','1.1.0','1.2.0','1.3.0','1.4.0','1.5.0','1.6.0','1.7.0','1.8.0','1.8.1','1.9.0','2.0.0','2.1.0','2.2.0','2.3.0','2.4.0','2.5.0','2.6.0','2.7.0','2.8.0','2.8.1','2.9.0','2.10.0','2.11.0','2.12.0','2.13.0','2.14.0','2.14.1','2.15.0','3.0.0','4.0.0','5.0.0','6.0.0') { Join-Path $root $old } else { $root }
        $oldExe = Join-Path $oldRoot 'omegazoom.exe'
        if ($old -ne '2.8.0') { Invoke-Checked $oldExe "validate --project `"$oldRoot\examples\Five.ozm`"" }
        Invoke-Checked msiexec.exe "/i `"$msi`" /qn /norestart /L*v `"$PWD\upgrade-$old.log`""
        try {
            if (Test-Path $oldExe) { throw "Old version still present" }
            $ver = Get-ItemPropertyValue 'HKCU:\Software\Omega\InfiniteZoom' InstalledVersion
            if ($ver -ne '6.0.1') { throw "Unexpected upgraded version $ver" }
            foreach ($line in (Get-Content (Join-Path $install 'SHA256SUMS.txt'))) {
                $hash, $file = $line -split '  ',2
                if ((Get-FileHash -LiteralPath (Join-Path $install $file)).Hash -ne $hash) { throw "Upgrade failed on $file" }
            }
            Invoke-Checked $exe 'validate --project reopened.ozm'
        } finally {
            Invoke-Checked msiexec.exe "/x `"$msi`" /qn /norestart"
        }
        if ((Test-Path $exe) -or !(Test-Path $manifest)) { throw 'Upgrade cleanup failed' }
        Write-Host "PASS: $old to 6.0.1 upgrade and project preservation"
    }
}
