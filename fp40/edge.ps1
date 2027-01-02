. .\take.ps1
foreach($dt in 3.5,6.5,8.5,9.2,9.7,0.2){
Test-Take "edge$dt" 2450 0 $dt 0 0 0 observed
}
$d=New-Item -ItemType Directory -Force data/other
$p=Start-Process -FilePath (Resolve-Path ./render.exe).Path -ArgumentList "0 0 17400 0" -WorkingDirectory $d.FullName -WindowStyle Hidden -PassThru -RedirectStandardOutput "$d/log.txt"
Start-Sleep -Milliseconds 500
foreach($dt in 3.5,6.5,8.5,9.2,9.7,0.2){Test-Take "edgeMix$dt" 2450 0 $dt 0 0 0 observed}
$p.WaitForExit()
