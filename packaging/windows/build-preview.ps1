param(
    [Parameter(Mandatory)] [string] $BuildRoot,
    [Parameter(Mandatory)] [string] $OutputDirectory,
    [ValidateSet('All', 'Dependencies', 'Compile', 'Package')]
    [string] $Stage = 'All'
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:PYTHONUTF8 = '1'
$env:CRAFT_PACKAGE = 'kde/applications/okular'
$source = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$sourceOption = "okular.srcDir=" + $source.Replace('\', '/')
$master = Join-Path $BuildRoot 'craftmaster'
$craftRoot = Join-Path $BuildRoot 'work'
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Force $BuildRoot, $OutputDirectory | Out-Null

if (!(Test-Path $master)) {
    git clone https://invent.kde.org/packaging/craftmaster.git $master
}
git -C $master checkout --detach 8a19d8fcab223b8b27126d98a46ed824b5948665

function Invoke-CraftMaster {
    python (Join-Path $master 'CraftMaster.py') --config (Join-Path $PSScriptRoot 'CraftMaster.ini') --targets windows-x64 --variables "Root=$craftRoot" @args
}

if ($Stage -in 'All', 'Dependencies') {
    Invoke-CraftMaster --setup
    Invoke-CraftMaster -c -i --options virtual.ignored=True --update craft
    Invoke-CraftMaster -c --install-deps okular
    Invoke-CraftMaster -c 7zip
}
if ($Stage -in 'All', 'Compile') {
    $env:K_OKULAR_PACKAGE_TEST = '1'
    Invoke-CraftMaster -c --no-cache --options $sourceOption okular
}
if ($Stage -notin 'All', 'Package') {
    return
}
$packageDir = Join-Path $BuildRoot ([guid]::NewGuid().ToString())
Invoke-CraftMaster -c --package --options $sourceOption --options "[Packager]Destination=$packageDir" okular

$archives = @(Get-ChildItem -LiteralPath $packageDir -Filter '*.zip' -File)
if ($archives.Count -ne 1) {
    throw "Expected one portable ZIP, found $($archives.Count)."
}

$expanded = Join-Path $packageDir 'K-Okular Test'
$slim = Join-Path $packageDir 'pdf.zip'
python -m pip install pefile==2024.8.26
$launcher = Join-Path $craftRoot 'windows-x64/bin/K-Okular.exe'
python (Join-Path $PSScriptRoot 'slim.py') $archives[0].FullName $slim $launcher
Expand-Archive -LiteralPath $slim -DestinationPath $expanded
$exe = Join-Path $expanded 'bin/okular.exe'
$pdf = Join-Path $source 'autotests/data/simple-multipage.pdf'
# Only expose the packaged runtime to the probe and the desktop app.
$probe = Join-Path $expanded 'bin/pdf-smoke.exe'
Copy-Item (Join-Path $craftRoot 'windows-x64/bin/pdf-smoke.exe') $probe
$check = Start-Process -FilePath $probe -ArgumentList ('"{0}"' -f $pdf) -PassThru
if (!$check.WaitForExit(60000)) {
    Stop-Process -InputObject $check
    throw 'PDF ink smoke test timed out.'
}
if ($check.ExitCode -ne 0) {
    throw "PDF ink smoke test failed at step $($check.ExitCode)."
}
Remove-Item -LiteralPath $probe
$entry = Join-Path $expanded 'K-Okular.exe'
$launch = Start-Process -FilePath $entry -ArgumentList ('"{0}"' -f $pdf) -PassThru
if (!$launch.WaitForExit(10000) -or $launch.ExitCode -ne 0) {
    throw 'Root launcher failed.'
}
$process = Get-Process -Name okular -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe }
if (!$process) {
    throw 'Root launcher did not start the packaged application.'
}
try {
    $deadline = [DateTime]::UtcNow.AddSeconds(60)
    do {
        Start-Sleep -Milliseconds 500
        $process.Refresh()
    } until ($process.HasExited -or $process.MainWindowTitle -like '*simple-multipage.pdf*' -or [DateTime]::UtcNow -ge $deadline)
    if ($process.HasExited -or $process.MainWindowTitle -notlike '*simple-multipage.pdf*') {
        throw 'The packaged app did not show the PDF window.'
    }
} finally {
    if (!$process.HasExited) {
        Stop-Process -InputObject $process
    }
}

$revision = git -C $source rev-parse --short HEAD
$name = "K-Okular-windows-x64-pdf-$revision.zip"
$destination = Join-Path $OutputDirectory $name
Copy-Item -LiteralPath $slim -Destination $destination
$hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $destination).Hash.ToLowerInvariant()
"$hash  $name" | Set-Content -Encoding ascii "$destination.sha256"
