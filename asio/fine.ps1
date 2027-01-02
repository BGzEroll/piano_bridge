. .\run.ps1
foreach($i in 1..6){
 Measure-Asio "fine$i" 441 2300 3.85 8.65 10 4
}
Measure-Asio f441 441 7700 3.85 8.65 10 4 1 0 6
. .\take.ps1
Test-Take main7 7700 0 -1 0 0 6 real_pair
Measure-Asio g441 441 7600 3.85 8.65 10 4 1 0 6
Measure-Asio fMark 441 8900 3.85 8.65 10 4 2
