. .\take.ps1
Test-Take baseline 20000 0 -1 0 0 6
Test-Take p133 8100 133 -1 1 5.2 6
foreach($i in 0..9){Test-Take "phase$i" 3000 441 $i 1 1.7}
Test-Take p147 4600 147 -1 1 5.2
Test-Take p221 4600 221 -1 1 6.5
