param(
 [Parameter(Mandatory)] [string]$Remote,
 [Parameter(Mandatory)] [string]$RunId,
 [Parameter(Mandatory)] [ValidateSet('stable','candidate','bridge','auto','split','visual','capture','ks','probe','os','load')] [string]$Target,
 [Parameter(Mandatory)] [string]$Params,
 [string]$Condition='desktop',
 [string]$Project='projects/piano_bridge',
 [string]$Directory='audio-lab'
)
$ErrorActionPreference='Stop'
if ($RunId -notmatch '^[a-zA-Z0-9_-]+$' -or $Project -notmatch '^[a-zA-Z0-9_./-]+$'){throw 'Check project and run name'}
if(Test-Path "$Directory\$RunId"){throw 'Use an unused run name'}
$cmd = if($Target -in 'candidate','stable'){'bash lab/variants.sh'}else{"bash lab/build.sh $Target && cp build-lab/commit.txt build-lab/$Target.rev"}
ssh $Remote "cd $Project && mkdir -p build-lab/raw && $cmd"
if($LASTEXITCODE){throw 'Cross-build failed'}
New-Item -ItemType Directory -Force $Directory|Out-Null
$source = $Remote + ':' + $Project
scp "$source/lab/run.ps1" "$source/build-lab/$Target.exe" "$source/build-lab/$Target.rev" "$Directory\"
if($LASTEXITCODE){throw 'Deployment failed'}
& "$Directory\run.ps1" $RunId $Target $Params $Condition
scp -r "$Directory\$RunId" "$source/build-lab/raw/"
if($LASTEXITCODE){throw 'Transfer failed, run retained on Windows'}
ssh $Remote "cd $Project && bash lab/archive.sh $RunId"
