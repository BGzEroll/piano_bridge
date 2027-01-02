$ErrorActionPreference='Stop'
$k='HKCU:\Software\PianoBridgePowerLab\A4A\Software\ASIO4ALL v2 by Wuschel'
function Read-Power([string]$where){
 $v=(Get-ItemProperty -LiteralPath $app.PSPath).Flags
 $d=Get-ItemProperty -LiteralPath $target.PSPath
 if(($v -band 0x40000) -ne $flag -or ($d.Flags -band 0x80260000L) -ne 0x80000000L -or $d.BufferSize -ne 32){throw 'readback mismatch'}
 "when=$where app=$('{0:X8}' -f $v) device=$('{0:X8}' -f $d.Flags) frames=$($d.BufferSize)"|Tee-Object -Append params.txt
}
foreach($i in 1..8){
 $mode=@(0,2,0,2,2,0,2,0)[$i-1]
 $load=$i -in 3,4,7,8
 $seed=810+[int][math]::Floor(($i-1)/2)
 $dir=New-Item -ItemType Directory -Force "data/lp$i"
 Push-Location $dir
 try{
 & ../../power.exe 0 0 > cfg.txt
 if($LASTEXITCODE){throw 'configuration'}
 $flag=if($mode){0x40000}else{0}
 $apps=@(Get-ChildItem $k|Where-Object PSChildName -ne 'Defaults')
 if ($apps.Count -ne 1){throw 'expected single isolated test profile'}
 $app=$apps[0]
 $target=@(Get-ChildItem $app.PSPath | Where-Object {($_.GetValue('Flags') -band 0x80000000L) -and $_.GetValue('BufferSize') -eq 32})
 if($target.Count -ne 1){throw 'target'}
 $target=$target[0]
 $old=(Get-ItemProperty -LiteralPath $app.PSPath).Flags
 Set-ItemProperty -LiteralPath $app.PSPath -Name Flags -Value (($old -band (-bnot 0x40000)) -bor $flag)
 "mode=$mode seed=$seed loaded=$load"|Set-Content params.txt
 Read-Power before
 if($load){$bg=Start-Process -FilePath (Resolve-Path ../../load.exe).Path -WindowStyle Hidden -PassThru}
 $capture=Start-Process -FilePath (Resolve-Path ../../power.exe).Path -ArgumentList "0 $seed" -WorkingDirectory $dir.FullName -PassThru -WindowStyle Hidden -RedirectStandardOutput "$dir/log.txt"
 Start-Sleep -Milliseconds 1250
 Read-Power running
 if(!$capture.WaitForExit(14000)){throw 'fixture timeout'}
 Read-Power after
 Get-Content log.txt|Select-Object -Last 4
 if($load){$bg.WaitForExit()}
 if($capture.ExitCode -or !(Test-Path input.f32)){throw "capture failed $i"}
 }finally{Pop-Location}
}
