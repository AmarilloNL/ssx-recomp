# Compiles ssx-recomp.exe, the setup and (once the game is built) its launcher, with the C# compiler
# that ships with Windows (.NET Framework 4.x).
# It carries this port's source (the committed HEAD, without the README artwork), so building the
# game never downloads the port: a release's ssx-recomp.exe builds exactly that release.
# -PackageOnly: only make the release zip again, from the ssx-recomp.exe that is here (the release
# workflow, .github\workflows\release.yml, runs it after code signing has replaced that file).
param([switch]$PackageOnly)
$here = $PSScriptRoot
$root = Split-Path $here
$csc = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"

$sha = git -C $root rev-parse --short=12 HEAD
if ($LASTEXITCODE) { throw "git rev-parse failed: build this from a git checkout" }
if (-not $PackageOnly) {
    if (git -C $root status --porcelain --untracked-files=no) {
        Write-Warning "Uncommitted changes aren't in the embedded source: it is the commit $sha."
    }
    $zip = Join-Path $env:TEMP "ssx-recomp-source.zip"
    $id = Join-Path $env:TEMP "ssx-recomp-source-id.txt"
    git -C $root archive --format=zip --prefix=ssx-recomp/ -o $zip HEAD -- . ':(exclude)art' ':(exclude)PROGRESS.md'
    if ($LASTEXITCODE) { throw "git archive failed" }
    Set-Content $id $sha -Encoding ascii -NoNewline

    # x64 (the game is x64 only), its own manifest and a strong name: plain AnyCPU builds without them
    # are what antivirus machine-learning flags most (tested on VirusTotal).
    & $csc /nologo /target:winexe /optimize+ /platform:x64 "/out:$here\ssx-recomp.exe" "/win32icon:$here\ssx.ico" `
        "/win32manifest:$here\app.manifest" "/keyfile:$here\setup.snk" `
        /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.IO.Compression.dll `
        /r:System.IO.Compression.FileSystem.dll "/resource:$zip,source.zip" "/resource:$id,source-id.txt" `
        "$here\SSXInstaller.cs"
    $failed = $LASTEXITCODE
    Remove-Item $zip, $id -ErrorAction SilentlyContinue
    if ($failed) { throw "compile failed" }
}

# The release zip for RecompLauncher (recomplauncher.json, docs at recomplauncher.com): ssx-recomp.exe and
# recomplauncher.json at its top. The launcher runs the build again after every update (each release
# carries new source). Upload it next to ssx-recomp.exe.
$version = (Get-Item "$here\ssx-recomp.exe").VersionInfo.ProductVersion
$stage = Join-Path $env:TEMP "ssx-recomp-release"
Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $stage | Out-Null
Copy-Item "$here\ssx-recomp.exe", "$root\recomplauncher.json" $stage
$release = "$here\ssx-recomp-v$version-Windows-x64.zip"
Remove-Item $release -ErrorAction SilentlyContinue
Compress-Archive "$stage\*" $release
Remove-Item $stage -Recurse -Force
Get-Item "$here\ssx-recomp.exe", $release | Select-Object Name, Length, @{n = 'Source'; e = { $sha } }
