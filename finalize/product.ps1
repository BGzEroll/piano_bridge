$ErrorActionPreference='Stop'
$dir=$PWD.Path
$exe="$dir\PianoBridge.exe"
function Start-DiagnosticRun([string]$argsList){
 Start-Process -FilePath $exe -WorkingDirectory $dir -WindowStyle Hidden -ArgumentList $argsList -PassThru
}
$p=Start-DiagnosticRun '--probe data/devices.txt'
$p.WaitForExit();Get-Content data\devices.txt
$id=((Get-Content data\devices.txt|Where-Object {$_ -match ' in .*Roland Digital Piano'}) -split ' ')[0]
if(!$id){throw 'input not present'}
$p=Start-DiagnosticRun "--monitor $id 73 data/product.txt"
$resources=[System.Collections.Generic.List[string]]::new()
$resources.Add('ms,roles,ws_bytes,private_bytes,cpu_ms,handles')
$timer=[Diagnostics.Stopwatch]::StartNew()
$other=$null
$notes=$null
while(!$p.HasExited){
 $t=$timer.ElapsedMilliseconds
 if(!$other -and $t -gt 9500){
 $other=Start-Process -FilePath "$dir\render.exe" -ArgumentList '0 0 28000 0' -WorkingDirectory "$dir\data" -RedirectStandardOutput "$dir\data\shared.txt" -WindowStyle Hidden -PassThru
 }
 if(!$notes -and $t -gt 16000){
 $notes=Start-Process -FilePath "$dir\notes.exe" -ArgumentList '2' -WorkingDirectory "$dir\data" -RedirectStandardOutput "$dir\data\product-notes.txt" -WindowStyle Hidden -PassThru
 }
 $ps=@(Get-Process PianoBridge -ErrorAction SilentlyContinue|Where-Object Path -eq $exe)
 $ws=0;$priv=0;$cpu=0;$h=0
 foreach($x in $ps){$ws+=$x.WorkingSet64;$priv+=$x.PrivateMemorySize64;$cpu+=$x.TotalProcessorTime.TotalMilliseconds;$h+=$x.HandleCount}
 $resources.Add("$t,$($ps.Count),$ws,$priv,$cpu,$h")
 Start-Sleep -Milliseconds 800
}
$resources|Set-Content data\resources.csv
"monitor=$($p.ExitCode) concurrent=$($other.ExitCode) notes=$($notes.ExitCode)"|Tee-Object data\exit.txt
Get-Content data\product.txt
if($p.ExitCode){throw 'monitor failed'}
