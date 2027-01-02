param([int]$filter=20)
$ErrorActionPreference="Stop"
& .\ks.exe |Tee-Object data\ks.txt
foreach($f in 44,88,132,133,147,177,221,294,441){
 foreach($n in $(if($f -eq 133){2,4,8}else{4})){
  $d=New-Item -ItemType Directory -Force "data/k$f-$n"
  Push-Location $d
  try{ & ../../ks.exe $filter 1 3 0 $f $n |Tee-Object log.txt|Select-String 'received|error=' }finally{Pop-Location}
 }
}
