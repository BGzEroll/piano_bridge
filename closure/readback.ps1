$ErrorActionPreference="Stop"
$dir=$PWD.Path
if((Split-Path $dir -Leaf) -ne 'host-test'){throw 'use the dedicated host-test directory'}
$path="$dir\PianoBridge.exe"
$hash=0L
foreach($x in [Text.Encoding]::ASCII.GetBytes($path)){
  $rotation=($hash-$x) -band 31
  $hash=$hash -bxor $x
  $hash=(($hash -shr $rotation) -bor ($hash -shl (32-$rotation))) -band 4294967295L
}
$keyPath='HKCU:\Software\PianoBridge\ASIO\Software\ASIO4ALL v2 by Wuschel\'+('{0:X8}' -f $hash)
$key=Get-Item -LiteralPath $keyPath
$enabled=@(Get-ChildItem -LiteralPath $keyPath|Where-Object {($_.GetValue('Flags') -band 0x80000000L) -ne 0})
if($enabled.Count -ne 1){throw 'unexpected configuration'}
$device=$enabled[0].PSPath
function Show-PianoProfile{
 $d=Get-ItemProperty -LiteralPath $device
 $a=Get-ItemProperty -LiteralPath $keyPath
 "application=$('{0:X8}' -f $a.Flags) rate=$($a.SampleRate) device=$('{0:X8}' -f $d.Flags) buffer=$($d.BufferSize)"
 foreach($it in (Get-ChildItem -LiteralPath $device)){ "interface=$('{0:X8}' -f $it.GetValue('Flags'))";foreach($p in (Get-ChildItem -LiteralPath $it.PSPath)){"pin=$($p.PSChildName) flags=$('{0:X8}' -f $p.GetValue('Flags'))"}}
}
Show-PianoProfile|Set-Content data\readback.txt
Set-ItemProperty -LiteralPath $keyPath -Name Flags -Value 0x40000
Set-ItemProperty -LiteralPath $device -Name BufferSize -Value 256
Set-ItemProperty -LiteralPath $device -Name Flags -Value ([int]0x80220000)
Show-PianoProfile|Add-Content data\readback.txt
$p=Start-Process -FilePath $path -WorkingDirectory $dir -WindowStyle Hidden -ArgumentList "--monitor 2 5 data\corrected.txt" -PassThru
Start-Sleep -Milliseconds 1500
Show-PianoProfile|Add-Content data\readback.txt
$h=Get-CimInstance Win32_Process -Filter "Name='PianoBridge.exe' AND ParentProcessId=$($p.Id)"
if($h){& .\icon.exe $h.ProcessId|Set-Content data\public.txt; & .\icon.exe $h.ProcessId "PianoBridge.ASIO.$($p.Id)"|Set-Content data\isolated.txt}
if(!$p.WaitForExit(9000)){throw "monitor timed out"}
Show-PianoProfile|Add-Content data\readback.txt
Get-Content data\readback.txt,data\corrected.txt,data\public.txt,data\isolated.txt
