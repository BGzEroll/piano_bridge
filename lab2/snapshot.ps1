param([string]$Directory="marathon",[switch]$Full)
$ErrorActionPreference="Stop"
$target=Join-Path $PSScriptRoot "preview"
New-Item -ItemType Directory -Force $target|Out-Null
foreach($name in @("blocks.bin","packets.bin","source_hits.bin","post_hits.bin","sink_hits.bin","emit.bin","health.csv")){
 $from=Join-Path (Join-Path $PSScriptRoot $Directory) $name
 $to=Join-Path $target $name
 $r=[IO.File]::Open($from,'Open','Read','ReadWrite')
 $w=[IO.File]::Open($to,'Create','Write','Read')
 try {
    $buffer=[byte[]]::new(1MB)
    $bytes=$r.Length
    while($bytes -gt 0){$n=$r.Read($buffer,0,[int][Math]::Min([long]$buffer.Length,$bytes)); if($n -eq 0){break}; $w.Write($buffer,0,$n); $bytes-=$n}
 } finally { $r.Dispose(); $w.Dispose() }
}
