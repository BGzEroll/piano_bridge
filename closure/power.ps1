$ErrorActionPreference='Stop'
$k='HKCU:\Software\PianoBridgePowerLab\A4A\Software\ASIO4ALL v2 by Wuschel'
foreach($i in 1..8){
 $mode=@(0,2,0,2,0,2,0,2)[$i-1]
 $load=$i -in 3,4,7,8
 $seed=700+[int][math]::Floor(($i-1)/2)
 $d=New-Item -ItemType Directory -Force "data/p$i"
 Push-Location $d
 try{
 & ../../power.exe $mode 0 > cfg.txt
 if($LASTEXITCODE){throw 'configuration'}
 $flag=if($mode){0x80040000L}else{0x80000000L}
 $target=@(Get-ChildItem $k|Where-Object PSChildName -ne 'Defaults'|ForEach-Object {Get-ChildItem $_.PSPath}|Where-Object {($_.GetValue('Flags') -band 0x80000000L) -and $_.GetValue('BufferSize') -eq 32})
 if($target.Count -ne 1 -or (($target[0].GetValue('Flags') -band 0x80260000L) -ne $flag)){throw 'persisted flags'}
 "mode=$mode seed=$seed loaded=$load flags=$('{0:X8}' -f $target[0].GetValue('Flags'))"|Tee-Object params.txt
 if($load){$bg=Start-Process -FilePath (Resolve-Path ../../load.exe).Path -WindowStyle Hidden -PassThru}
 & ../../power.exe $mode $seed > log.txt
 $rc=$LASTEXITCODE
 Get-Content log.txt|Select-Object -Last 4
 if($load){$bg.WaitForExit()}
 if(($rc -and !(Select-String -Path log.txt -Pattern "^last_fault=3$")) -or !(Test-Path input.f32)){throw "capture $rc"}
 }finally{Pop-Location}
}
