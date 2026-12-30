param([string]$Run='marathon')
Set-Location $PSScriptRoot
$work=Get-Content ".\$Run\run.json"|ConvertFrom-Json -DateKind String
$test=Get-Process -Id ([int](Get-Content ".\$Run\pid.txt"))
$plan=@(
 @("cpu",120,26,10,0),
 @("gpu",365,28,0,24),
 @("ui_mix",929,45,9,24),
 @("mid_mix",5020,32,10,28),
 @("late_mix",10992,38,9,26)
)
foreach($row in $plan){
 $tag,$at,$seconds,$workers,$copies=$row
 $start=[DateTimeOffset]::Parse($work.start)
 $wait=$at-([DateTimeOffset]::Now-$start).TotalSeconds
 if($wait -lt -10){continue}
 if($wait -gt 0 -and $test.WaitForExit([int]($wait*1000))){break}
 if($test.HasExited){break}
 .\stress.ps1 -Id "$Run-$tag" -Seconds $seconds -Threads $workers -Copies $copies
}
