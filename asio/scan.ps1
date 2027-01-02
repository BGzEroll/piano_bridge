$ErrorActionPreference='Stop'
function Invoke-Reader([int]$n,[int]$ms,[int]$opt=0){
 $d=New-Item -ItemType Directory -Force "data/c$n-$opt"
 Push-Location $d
 try{
 & ../../reader.exe $n 0 $opt > profile.txt
 if($LASTEXITCODE){throw "profile error"}
 & ../../reader.exe $n $ms ($opt+16) > log.txt
 $LASTEXITCODE | Set-Content exit.txt
 "$n mode=$opt";Get-Content log.txt|Select-String 'callbacks=|error=|create=|AV module|latency_in='
 }finally{Pop-Location}
}
foreach($n in 32,44,48,64,72,80,88,96,112,128,132,144,147,160,176,192,220,224,256,294,320,384,440,441,448,480,512){Invoke-Reader $n 2350}
