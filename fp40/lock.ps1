. .\take.ps1
foreach($i in 1..6){Test-Take "lock$i" 3100 0 -1 0 0 0 observed}
Test-Take lock20 20600 0 -1 0 0 0 observed
