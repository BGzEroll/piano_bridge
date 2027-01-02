. .\take.ps1
foreach($i in 2..5){Test-Take "avx$i" 3200 0 -1 0 0 0 observed}
$d=New-Item -ItemType Directory -Force data/mixer
$p=Start-Process -FilePath (Resolve-Path ./render.exe).Path -ArgumentList "0 0 19000 0" -WorkingDirectory $d.FullName -WindowStyle Hidden -PassThru -RedirectStandardOutput "$d/log.txt"
Start-Sleep -Milliseconds 600
foreach($i in 1..4){Test-Take "mix$i" 4200 0 -1 0 0 0 observed}
$p.WaitForExit()
