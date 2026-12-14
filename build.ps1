param(
    [Parameter(Mandatory)][string] $SdkRoot,
    [string] $Toolset = 'v145'
)
$ErrorActionPreference = 'Stop'
$SdkRoot = (Resolve-Path -LiteralPath $SdkRoot).Path
$out = Join-Path $PSScriptRoot 'build'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Install Visual Studio C++ build tools first.' }

foreach ($arch in 'x64','x86') {
    $platform = if ($arch -eq 'x86') { 'Win32' } else { 'x64' }
    $dir = Join-Path $out $arch
    $null = New-Item -ItemType Directory -Force -Path $dir
    & "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch $arch -HostArch amd64 -SkipAutomaticLocation | Out-Null
    if ($env:VSCMD_ARG_TGT_ARCH -ne $arch) { throw "Cannot select $arch toolchain." }
    Push-Location -LiteralPath $dir
    try {
        $flags = @('/nologo','/std:c++20','/O2','/MD','/EHsc','/utf-8')
        cl.exe @flags "$PSScriptRoot\tests.cpp" /Fetests.exe
        if ($LASTEXITCODE) { throw 'Test build failed.' }
        & "$dir\tests.exe"
        if ($LASTEXITCODE) { throw 'Tests failed.' }
        foreach ($lib in 'pfc\pfc','foobar2000\SDK\foobar2000_SDK','foobar2000\foobar2000_component_client\foobar2000_component_client') {
            MSBuild.exe "$SdkRoot\$lib.vcxproj" /nologo /v:q /p:Configuration=Release "/p:Platform=$platform" "/p:PlatformToolset=$Toolset" /p:MultiProcessorCompilation=true "/p:OutDir=$dir\"
            if ($LASTEXITCODE) { throw "Failed to build $lib" }
        }
        $libs = @('foobar2000_component_client.lib','foobar2000_SDK.lib','pfc.lib',"$SdkRoot\foobar2000\shared\shared-$platform.lib",
            'user32.lib','advapi32.lib','ole32.lib','shell32.lib','shlwapi.lib','comdlg32.lib','gdi32.lib','comctl32.lib','uuid.lib')
        cl.exe @flags /DNDEBUG /DUNICODE /D_UNICODE "/I$SdkRoot" "/I$SdkRoot\foobar2000" /LD "$PSScriptRoot\component.cpp" /Fefoo_infinite.dll /link /LTCG @libs
        if ($LASTEXITCODE) { throw 'Component build failed.' }
        $bytes = [IO.File]::ReadAllBytes("$dir\foo_infinite.dll")
        $machine = [BitConverter]::ToUInt16($bytes,[BitConverter]::ToInt32($bytes,60)+4)
        if (($arch -eq 'x64' -and $machine -ne 0x8664) -or ($arch -eq 'x86' -and $machine -ne 0x14c)) { throw "Wrong DLL architecture for $arch" }
    } finally { Pop-Location }
}
Add-Type -AssemblyName System.IO.Compression.FileSystem
$package = Join-Path $out 'foo_infinite.fb2k-component'
$temp = Join-Path $out ([IO.Path]::GetRandomFileName())
$zip = [IO.Compression.ZipFile]::Open($temp,'Create')
try {
    [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$out\x86\foo_infinite.dll",'foo_infinite.dll')
    [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$out\x64\foo_infinite.dll",'x64/foo_infinite.dll')
} finally { $zip.Dispose() }
Move-Item -LiteralPath $temp -Destination $package -Force
Write-Output $package
