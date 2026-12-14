param([string] $ProfileDir = (Join-Path $env:APPDATA 'foobar2000-v2'))
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
if (-not [Environment]::Is64BitOperatingSystem) { throw 'The analyzer requires x64 Windows.' }
if (-not (Test-Path -LiteralPath $ProfileDir -PathType Container)) { throw 'Select an existing foobar2000 profile with -ProfileDir.' }
$base = Join-Path (Resolve-Path -LiteralPath $ProfileDir).Path 'foo_infinite_data'
$target = Join-Path $base 'analyzer'
$python = Join-Path $target 'Scripts\python.exe'
$work = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $work
function Get-InfiniteDownload([string] $Url, [string] $File, [string] $Hash) {
    Invoke-WebRequest -Uri $Url -OutFile $File -UseBasicParsing
    if ((Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash -ne $Hash) { throw "SHA-256 mismatch for $File" }
}
$previousPythonDir = $env:UV_PYTHON_INSTALL_DIR
try {
    Get-InfiniteDownload 'https://github.com/astral-sh/uv/releases/download/0.13.15/uv-x86_64-pc-windows-msvc.zip' "$work\uv.zip" 'acd56d3aa1f34368c52f7f5d3230abdf3e17f43247c396c0096821f5219b5c6c'
    Expand-Archive -LiteralPath "$work\uv.zip" -DestinationPath $work
    Get-InfiniteDownload 'https://github.com/NeptuneHub/AudioMuse-AI/releases/download/v5.0.0-model/musicnn_embedding.onnx' "$work\musicnn_embedding.onnx" 'a48ad887950a557aefbb4dcddf58ad4802213ff5fc6fb51eda3507cd797bb9b0'
    $env:UV_PYTHON_INSTALL_DIR = Join-Path $base 'python'
    if (-not (Test-Path -LiteralPath $python)) {
        & "$work\uv.exe" venv --no-config --no-project --managed-python --python 3.12 $target
        if ($LASTEXITCODE) { throw 'Could not create the analyzer environment.' }
    }
    & "$work\uv.exe" pip install --no-config --python $python --only-binary :all: --link-mode copy -r "$PSScriptRoot\requirements.txt"
    if ($LASTEXITCODE) { throw 'Could not install the analyzer dependencies.' }
    Copy-Item -LiteralPath "$work\musicnn_embedding.onnx","$PSScriptRoot\analyze.py" -Destination $target -Force
    & $python -I -X utf8 "$target\analyze.py" --help | Out-Null
    if ($LASTEXITCODE) { throw 'The analyzer could not start.' }
    Write-Output 'Installed. Choose Library > Analyze audio for Infinite in foobar2000.'
} finally {
    $env:UV_PYTHON_INSTALL_DIR = $previousPythonDir
    Remove-Item -LiteralPath $work -Recurse -Force
}
