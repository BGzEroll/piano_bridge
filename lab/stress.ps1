param([string]$Id="pressure",[int]$Seconds=20,[int]$Threads=10,[int]$Copies=12)
$dir=$PSScriptRoot
$job=Start-ThreadJob -ArgumentList $dir,$Id,$Seconds,$Threads,$Copies -ScriptBlock {
 param($root,$tag,$s,$n,$g)
 Set-Location $root
 .\run.ps1 $tag load "$s $n $g" "CPU+GPU"
}
Start-Sleep -Milliseconds 650
$samples=while($job.State -eq "Running"){
 $p=Get-Process -Name load -ErrorAction SilentlyContinue | Where-Object Path -eq "$dir\load.exe"
 if($p){
  $v=Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUEngine -Filter ("Name like 'pid_"+$p.Id+"_%'") | Where-Object {$_.Name -match ("^pid_"+$p.Id+"_")} | Measure-Object UtilizationPercentage -Maximum
  $cpu=(Get-CimInstance Win32_PerfFormattedData_PerfOS_Processor -Filter "Name='_Total'").PercentProcessorTime
  [pscustomobject]@{qpc=[Diagnostics.Stopwatch]::GetTimestamp()*1000.0/[Diagnostics.Stopwatch]::Frequency;cpu=$cpu;gpu_engine=$v.Maximum}
 }
 Start-Sleep -Milliseconds 1100
}
$job|Wait-Job|Receive-Job
$samples|Export-Csv -Path "$dir\$Id\load.csv" -NoTypeInformation
$samples|Format-Table

