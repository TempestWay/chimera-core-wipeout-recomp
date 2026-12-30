param([string]$Core="$PSScriptRoot/build/wipeout-recomp.chimeraCore")
$ErrorActionPreference='Stop'
$runner='H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe'
$Core=(Resolve-Path -LiteralPath $Core).Path
$work=New-Item -ItemType Directory -Path "$PSScriptRoot/build/negative-$(Get-Date -Format yyyyMMdd-HHmmss-fff)"
Push-Location $work.FullName
try {
    'invalid' | Set-Content eboot.bin
    Compress-Archive eboot.bin invalid.zip
    '||.|' | Set-Content -Encoding ascii movie.txt
    & $runner --new-project invalid.chimeraProject $Core --file "game=$pwd\invalid.zip" --movie movie.txt
    if($LASTEXITCODE){throw 'Cannot create project'}
    & $runner --project invalid.chimeraProject $Core --files $pwd --cache-dir cache --frames 1 *> invalid.log
    if($LASTEXITCODE -ne 2 -or !(Select-String -Path invalid.log -SimpleMatch 'WOOC failed: sce_sys/param.sfo')){
        throw "Expected rejection for missing param.sfo. See $work/invalid.log"
    }
    Write-Output 'Incomplete ZIP rejected'
} finally {Pop-Location}
