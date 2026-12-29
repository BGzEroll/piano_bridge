$test="$PSScriptRoot\run.ps1"
& $test b0 stable '--probe probe.txt'
$names=Get-Content "$PSScriptRoot\b0\probe.txt"
if(!($names -match '^4 out X41Q') -or !($names -match '^2 out\* .*SHINE')){throw 'Check endpoints'}
& $test b1 stable '--bench 4 45 report.txt'
& $test b2 stable '--bench 3 35 report.txt'

