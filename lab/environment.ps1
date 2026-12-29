$ErrorActionPreference='Stop'
$cpu=Get-CimInstance Win32_Processor|Select-Object Name,NumberOfLogicalProcessors
$display=Get-CimInstance Win32_VideoController | Where-Object CurrentRefreshRate | Select-Object Name,DriverVersion,CurrentRefreshRate,CurrentHorizontalResolution,CurrentVerticalResolution
$drivers=Get-CimInstance Win32_PnPSignedDriver | Where-Object { $_.DeviceClass -eq 'MEDIA' -and $_.DeviceName -match 'Realtek|NVIDIA|Steam Streaming|SHINE' } | Select-Object DeviceName,DriverVersion
[ordered]@{cpu=$cpu;display=$display;audio=$drivers;build=[Environment]::OSVersion.Version.ToString();utc=[datetime]::UtcNow.ToString("o");timer=[Diagnostics.Stopwatch]::Frequency}|ConvertTo-Json -Depth 3|Set-Content platform.json -Encoding utf8
