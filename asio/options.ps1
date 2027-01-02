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
foreach($n in 64,147,441){foreach($opt in 1,2,3){Invoke-Reader $n 2500 $opt}}
