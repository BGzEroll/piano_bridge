. .\take.ps1
foreach ($a in @(@(3,-4.6),@(4,-5.6),@(4.3,-5.8),@(5,-6.5),@(4,-6.1))){
 Test-Take "adv$($a[0])_$($a[1])" 5400 441 $a[0] 1 $a[1]
}
Test-Take crit 6500 441 4 5 -5.8
Test-Take pin 6500 441 4 4 -5.8
Test-Take runA 21600 441 4 1 -5.8
