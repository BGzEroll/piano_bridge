$job=Start-ThreadJob -ArgumentList $PWD.Path -ScriptBlock {param($root) Set-Location $root; .\stress.ps1 combined 32 9 26 }
Start-Sleep -Seconds 2
.\run.ps1 display2 visual 'test' 'mixed UI/tray stress'
$job|Wait-Job|Receive-Job

