$ErrorActionPreference="Stop"
function Measure-Packet([int]$Frames,[int]$Mode,[int]$Duration){
 $d=New-Item -ItemType Directory -Force "data/c$Frames-$Mode"
 Push-Location $d
 try { & ../../capture.exe $Frames $Duration $Mode | Tee-Object log.txt }finally{Pop-Location}
}
foreach($n in 0,132,133,134,137,147,176,177,196,220,221,265,294,352,353,397,441){Measure-Packet $n 0 3100}
foreach($n in 133,147,221,441){foreach($m in 1,2,3,4){Measure-Packet $n $m 3000}}
