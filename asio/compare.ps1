. .\run.ps1
. .\take.ps1
Test-Take fresh 17000 0 -1 0 0 0 observed
Measure-Asio silent 64 3900 3 8 24 3 4 0 1
Test-Take main2 6200 0 -1 0 0 4 real_pair
Measure-Asio a64 64 6150 3 8 24 3 1
Test-Take main3 6200 0 -1 0 0 4 real_pair
Measure-Asio a147 147 6150 4 8 24 3 1
Measure-Asio a441 441 6200 5 8 24 3 1
Measure-Asio a32 32 6150 3 8 24 3 1
Measure-Asio a132 132 6150 3 8 24 3 1
Measure-Asio b441 441 7700 4 8.4 10 3 1 0 6
Measure-Asio b147 147 7700 0 8.4 10 3 1 0 6
Test-Take main4 7800 0 -1 0 0 6 real_pair
Measure-Asio b32 32 7500 6 8.4 16 3 1 0 6
Measure-Asio b44 44 6400 3 8.4 16 3 1 0 4
Measure-Asio b64 64 6300 4 8.4 18 3 1 0 4
Measure-Asio marker441 441 12400 4 8.4 10 3 2
Test-Take markW 8000 0 -1 0 0 0 probe_pair
Measure-Asio marker147 147 10300 0 8.4 10 3 2
Test-Take main5 6100 0 -1 0 0 4 real_pair
Measure-Asio d441 441 6150 4 8.4 10 3 1
$d=New-Item -ItemType Directory -Force data/other
$p=Start-Process -FilePath (Resolve-Path ./render.exe).Path -ArgumentList "0 0 26000 0" -WorkingDirectory $d.FullName -WindowStyle Hidden -PassThru -RedirectStandardOutput "$d/log.txt"
Start-Sleep -Milliseconds 450
& .\sessions.exe | Tee-Object data/mixed.txt
Measure-Asio mixed441 441 12000 4 8.4 10 3 0
Measure-Asio mixed64 64 11600 4 8.4 20 3 0
$p.WaitForExit()
Measure-Asio e441 441 6200 4 8.4 10 3 1
Test-Take main6 6200 0 -1 0 0 4 real_pair
Measure-Asio final441 441 64400 4 8.4 10 3
Test-Take steady 62500 0 -1 0 0 0 observed
.\fine.ps1
Measure-Asio h441 441 6200 3.85 8.65 10 4 1
Test-Take main8 6200 0 -1 0 0 4 real_pair
Measure-Asio i441 441 6200 3.85 8.65 10 4 1
Measure-Asio best 441 63500 3.85 8.65 10 4
