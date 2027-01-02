$ErrorActionPreference='Stop'
function Measure-Asio($name,$n,$ms,$offset,$limit,$spare,$algo=1,$signal=0,$flags=0,$notes=4){
 $d=New-Item -ItemType Directory -Force "data/$name"
 & .\hybrid.exe $n $flags > "$d/profile.txt"
 if($LASTEXITCODE){throw "configure failed"}
 $argsList="$n $flags $ms $offset $limit $spare $algo $signal"
 $argsList|Set-Content "$d/args.txt"
 $p=Start-Process -FilePath (Resolve-Path .\hybrid.exe).Path -WorkingDirectory $d.FullName -ArgumentList $argsList -RedirectStandardOutput "$d/log.txt" -WindowStyle Hidden -PassThru
 if($signal -in 1,4){
  Start-Sleep -Milliseconds 1400
  if(!$p.HasExited){& .\notes.exe $notes > "$d/notes.txt"}
 }
 $p.WaitForExit()
 $p.ExitCode|Set-Content "$d/exit.txt"
 "$name=$($p.ExitCode)";Get-Content "$d/log.txt"|Select-String 'miss=|callbacks=|error='
}
