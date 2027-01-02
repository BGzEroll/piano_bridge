$ErrorActionPreference='Stop'
$seed=510
foreach($size in 32,44,64,0,64,0,44,32) {
 $seed++
 $p=New-Item -ItemType Directory -Force "data/t$seed-$size"
 Push-Location $p
 try {
  if($size){& ../../input.exe $size 0 > cfg.txt}
  & ../../input.exe $size $seed > log.txt
  Get-Content log.txt|Select-Object -Last 4
  if($LASTEXITCODE -and $size -eq 32 -and $seed -eq 511 -and (Select-String -Path log.txt -Pattern '^last_fault=3$')){
    New-Item -Type Directory ../cold32 |Out-Null
    Copy-Item -Path ./*.txt,./*.bin,./*.f32 -Destination ../cold32
    & ../../input.exe $size 0 > cfg.txt
    & ../../input.exe $size $seed > log.txt
  }
  if($LASTEXITCODE){throw "interrupted $seed"}
 } finally {Pop-Location}
}
