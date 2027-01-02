$ErrorActionPreference="Stop"
function Test-Take($name,$ms,$packet,$delay,$variant,$target,$notes=0,$program="bench"){
 $d=New-Item -ItemType Directory -Force "data/$name"
 "$ms $packet $delay $variant $target $notes $program" | Set-Content "$d/args.txt"
 $p=Start-Process -FilePath (Resolve-Path "./$program.exe").Path -ArgumentList "$ms $packet $delay $variant $target $notes" -WorkingDirectory $d.FullName -WindowStyle Hidden -RedirectStandardOutput "$d/log.txt" -PassThru
 if($notes){
 Start-Sleep -Milliseconds 1400
 if(!$p.HasExited){& .\notes.exe $notes |Tee-Object "$d/notes.txt"}
 }
 $p.WaitForExit()
 "$name=$($p.ExitCode)";Get-Content "$d/log.txt" |Select-String 'under=|stream_clock_delta|input_peak'
}
