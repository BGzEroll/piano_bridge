param(
    [Parameter(Mandatory)] [string]$Remote,
    [string]$Project = 'projects/piano_bridge-production',
    [string]$Destination = '.\PianoBridge',
    [string]$SourceName,
    [int]$Seconds = 30
)
$ErrorActionPreference = 'Stop'
if ($Project -notmatch '^[a-zA-Z0-9_./-]+$') { throw 'Expected a remote project path without spaces' }
ssh $Remote "cd $Project && mkdir -p results && cmake --build build"
if ($LASTEXITCODE) { throw 'Remote build failed' }
New-Item -ItemType Directory -Force $Destination | Out-Null
$dir = (Resolve-Path $Destination).Path
scp "${Remote}:$Project/build/PianoBridge.exe" "$dir\PianoBridge.exe"
if ($LASTEXITCODE) { throw 'Deployment failed' }
function Invoke-BridgeTest([string]$Arguments, [string]$Report) {
    $proc = Start-Process -FilePath "$dir\PianoBridge.exe" -WorkingDirectory $dir -ArgumentList "$Arguments $Report" -WindowStyle Hidden -Wait -PassThru
    Get-Content "$dir\$Report" -Encoding UTF8
    scp "$dir\$Report" "${Remote}:$Project/results/"
    if ($LASTEXITCODE -or $proc.ExitCode) { throw "Test or upload failed ($Report)" }
}
Invoke-BridgeTest '--probe' 'devices.txt'
if (!$SourceName) { return }
$found = @(Get-Content "$dir\devices.txt" -Encoding UTF8 | Where-Object {
    $_ -match '^\d+ in ' -and $_.Contains($SourceName)
})
if ($found.Count -ne 1) { throw "Expected one recording endpoint matching $SourceName" }
$source = ($found[0] -split ' ')[0]
Invoke-BridgeTest "--monitor $source $Seconds" 'monitor.txt'
