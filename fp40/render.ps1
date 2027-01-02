$ErrorActionPreference="Stop"
foreach($mode in 0,1,2,3,4,5){
 foreach($ms in $(if($mode -eq 0){0,6,8,8.8,9.2,9.6}else{0})){
   $d=New-Item -ItemType Directory -Force "data/r$mode-$ms"
   Push-Location $d
   try { & ../../render.exe $mode 0 3200 $ms |Tee-Object log.txt }finally{Pop-Location}
 }
}
