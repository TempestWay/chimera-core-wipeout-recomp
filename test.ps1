param([Parameter(Mandatory)][string]$Zip,
      [string]$Core="$PSScriptRoot/build/wipeout-recomp.chimeraCore",
      [string]$Reference)
$ErrorActionPreference='Stop'
$runner='H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe'
$Zip=(Resolve-Path -LiteralPath $Zip).Path
$Core=(Resolve-Path -LiteralPath $Core).Path
$expected='04107DEA11AC7533E23FDF3E1721B130B0BB812DEB6A05D9AD8DAFEF08540F86'
if($Reference){$expected=(Get-FileHash -LiteralPath $Reference).Hash}
$work=New-Item -ItemType Directory -Path "$PSScriptRoot/build/test-$(Get-Date -Format yyyyMMdd-HHmmss-fff)"
Write-Output $work.FullName
Push-Location $work.FullName
try {
    '||.|','||A|','||.|','||.|' | Set-Content -Encoding ascii movie.txt
    & $runner --new-project game.chimeraProject $Core --file "game=$Zip" --movie movie.txt
    if($LASTEXITCODE){throw 'Project creation failed'}
    $common=@('--project','game.chimeraProject',$Core,'--files',(Split-Path -LiteralPath $Zip),'--cache-dir','cache')
    & $runner @common --frames 4 --dump BOOT=boot.bin --screenshot 0=main.tga --screenshot 3=details.tga --save-state 2=loader.state *> run.log
    if($LASTEXITCODE){Get-Content run.log -Tail 15;throw 'Loader failed'}
    $actual=(Get-FileHash boot.bin).Hash
    Write-Output "BOOT SHA256 $actual"
    if($actual -ne $expected){throw 'Image mismatch'}
    if((Get-FileHash main.tga).Hash -eq (Get-FileHash details.tga).Hash){throw 'A button failed'}
    & $runner @common --state loader.state --frames 1 --dump BOOT=restored.bin --screenshot 0=restored.tga *> restore.log
    if($LASTEXITCODE){Get-Content restore.log -Tail 15;throw 'Restore failed'}
    if((Get-FileHash restored.bin).Hash -ne $actual -or (Get-FileHash restored.tga).Hash -ne (Get-FileHash details.tga).Hash){throw 'Restored state mismatch'}
    Write-Output "Loader state verified, $((Get-Item loader.state).Length) bytes"
} finally {Pop-Location}
