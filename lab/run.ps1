param([string]$Run,[string]$Exe,[string]$Params,[string]$Condition='desktop')
$ErrorActionPreference='Stop'
$bin = (Resolve-Path "$PSScriptRoot\$Exe.exe").Path
$dir = Join-Path $PSScriptRoot $Run
New-Item -Type Directory $dir | Out-Null
$info = [ordered]@{revision=$(if(Test-Path "$PSScriptRoot\$Exe.rev"){Get-Content "$PSScriptRoot\$Exe.rev"}else{Get-Content "$PSScriptRoot\commit.txt"});exe=$Exe;sha256=(Get-FileHash $bin).Hash;params=$Params;condition=$Condition;start=(Get-Date -Format o);windows=[Environment]::OSVersion.Version.ToString()}
$start=@{FilePath=$bin;WorkingDirectory=$dir;WindowStyle='Hidden';PassThru=$true;RedirectStandardOutput="$dir\console.txt";RedirectStandardError="$dir\error.txt"}
if($Params){$start.ArgumentList=$Params}
$p=Start-Process @start
$p.WaitForExit()
$info.exit=$p.ExitCode
$info.end=Get-Date -Format o
$info|ConvertTo-Json|Set-Content "$dir\run.json" -Encoding utf8
Get-Content "$dir\console.txt"|Select-Object -Last 4
"$Run exit=$($info.exit)"

