. .\run.ps1
foreach($n in 32,64,147,441){
 foreach($shift in 0,2,4,6,8){
   Measure-Asio "p$n-$shift" $n 2280 $shift 8.4 18 3
 }
}
Measure-Asio wake64 64 3000 4 8.4 32 1
Measure-Asio power64 64 3200 4 8.4 20 3 0 2
Measure-Asio safe132 132 3800 3 8.4 102 3
Measure-Asio fixed64 64 3100 4 8.4 20 2
