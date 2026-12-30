param([string]$Run='marathon',[int]$Seconds=15200)
$ErrorActionPreference='Stop'
$exe=(Resolve-Path "$PSScriptRoot\endurance.exe").Path
$dir=Join-Path $PSScriptRoot $Run
New-Item -Type Directory $dir|Out-Null
$info=[ordered]@{revision=(Get-Content "$PSScriptRoot\endurance.rev");exe='endurance';sha256=(Get-FileHash $exe).Hash;params="4 $Seconds";start=(Get-Date -Format o);condition='X41Q shared loopback; SHINE shared; 180Hz UI + tray; controlled load';windows=[Environment]::OSVersion.Version.ToString()}
$info|ConvertTo-Json|Set-Content "$dir\run.json" -Encoding utf8
$p=Start-Process $exe -WorkingDirectory $dir -ArgumentList "4 $Seconds" -RedirectStandardOutput "$dir\console.txt" -RedirectStandardError "$dir\error.txt" -WindowStyle Hidden -PassThru
$p.Id|Set-Content "$dir\pid.txt"
while(!$p.WaitForExit(60000)){
 $line=Get-Content "$dir\health.csv" -Tail 1
 $line|Add-Content "$dir\minutes.csv"
}
$info.end=Get-Date -Format o
$info.exit=$p.ExitCode
$info|ConvertTo-Json|Set-Content "$dir\run.json" -Encoding utf8
Get-Content "$dir\console.txt"
if(Test-Path "$dir\report.txt"){Get-Content "$dir\report.txt"}

