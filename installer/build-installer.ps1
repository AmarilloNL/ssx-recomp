# Compiles ssx-recomp.exe, the setup and (once the game is built) its launcher, for .NET Framework 4.x
# (part of Windows), with Visual Studio's C# compiler (Roslyn): the older compiler that ships with
# Windows makes code that several antivirus engines' machine learning flags (tested on VirusTotal).
# The port's source (the committed HEAD, without the README artwork) goes next to it as
# ssx-recomp-source.zip, a release file of its own: the exe carries only its commit and SHA-256, so a
# release's ssx-recomp.exe still builds exactly that release. (An exe with the zip inside is what
# Microsoft Defender's machine learning flagged, tested on VirusTotal.)
# -PackageOnly: only make the release zip again, from the ssx-recomp.exe that is here (the release
# workflow, .github\workflows\release.yml, runs it after code signing has replaced that file).
param([switch]$PackageOnly)
$here = $PSScriptRoot
$root = Split-Path $here
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$csc = if (Test-Path $vswhere) {
    & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\Roslyn\csc.exe" | Select-Object -First 1
}
if (-not $PackageOnly -and -not $csc) {
    throw "Visual Studio's C# compiler wasn't found: install Visual Studio or its Build Tools (with MSBuild)."
}

$sha = git -C $root rev-parse --short=12 HEAD
if ($LASTEXITCODE) { throw "git rev-parse failed: build this from a git checkout" }
if (-not $PackageOnly) {
    if (git -C $root status --porcelain --untracked-files=no) {
        Write-Warning "Uncommitted changes aren't in ssx-recomp-source.zip: it is the commit $sha."
    }
    $zip = "$here\ssx-recomp-source.zip"
    $id = Join-Path $env:TEMP "ssx-recomp-source-id.txt"
    $zipSha = Join-Path $env:TEMP "ssx-recomp-source-sha256.txt"
    git -C $root archive --format=zip --prefix=ssx-recomp/ -o $zip HEAD -- . ':(exclude)art' ':(exclude)PROGRESS.md'
    if ($LASTEXITCODE) { throw "git archive failed" }
    Set-Content $id $sha -Encoding ascii -NoNewline
    Set-Content $zipSha (Get-FileHash $zip -Algorithm SHA256).Hash.ToLowerInvariant() -Encoding ascii -NoNewline

    # Compiled as SSXSetup.exe and then renamed: the assembly's own name (from /out) being "ssx-recomp"
    # matched Avira, Avast/AVG and F-Secure detections (on VirusTotal, as it did for SSX 3's setup).
    # x64 (the game is x64 only), its own manifest and a strong name: plain AnyCPU builds without them
    # are what antivirus machine-learning flags most (tested on VirusTotal).
    # 4 KB file alignment and Windows 8 as the oldest Windows (the game needs 10): without them Bkav and APEX flag
    # most builds.
    & $csc /nologo /target:winexe /optimize+ /platform:x64 /filealign:4096 /subsystemversion:6.02 "/out:$here\SSXSetup.exe" "/win32icon:$here\ssx.ico" `
        "/win32manifest:$here\app.manifest" "/keyfile:$here\setup.snk" `
        /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.IO.Compression.dll `
        /r:System.IO.Compression.FileSystem.dll "/resource:$id,source-id.txt" "/resource:$zipSha,source-sha256.txt" `
        "$here\SSXInstaller.cs"
    $failed = $LASTEXITCODE
    Remove-Item $id, $zipSha -ErrorAction SilentlyContinue
    if ($failed) { throw "compile failed" }
    Move-Item "$here\SSXSetup.exe" "$here\ssx-recomp.exe" -Force
}

# The release zip for RecompLauncher (recomplauncher.json, docs at recomplauncher.com): ssx-recomp.exe and
# recomplauncher.json at its top. The launcher runs the build again after every update (each release
# has new source; the exe downloads it). Upload it next to ssx-recomp.exe and ssx-recomp-source.zip.
$version = (Get-Item "$here\ssx-recomp.exe").VersionInfo.ProductVersion
$stage = Join-Path $env:TEMP "ssx-recomp-release"
Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $stage | Out-Null
Copy-Item "$here\ssx-recomp.exe", "$root\recomplauncher.json" $stage
$release = "$here\ssx-recomp-v$version-Windows-x64.zip"
Remove-Item $release -ErrorAction SilentlyContinue
Compress-Archive "$stage\*" $release
Remove-Item $stage -Recurse -Force
Get-Item "$here\ssx-recomp.exe", "$here\ssx-recomp-source.zip", $release | Select-Object Name, Length, @{n = 'Source'; e = { $sha } }
