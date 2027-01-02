param([Parameter(Mandatory)][string]$Zip,
      [string]$Core="$PSScriptRoot/build/wipeout-recomp.chimeraCore",
      [string]$Reference,
      [switch]$LinkOnly)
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
    & $runner @common --frames 4 --dump BOOT=boot.bin --dump LINK=boot-linked.bin --screenshot 0=main.tga --screenshot 3=details.tga --save-state 2=loader.state *> run.log
    if($LASTEXITCODE){Get-Content run.log -Tail 15;throw 'Loader failed'}
    $actual=(Get-FileHash boot.bin).Hash
    Write-Output "BOOT SHA256 $actual"
    if($actual -ne $expected){throw 'Image mismatch'}
    $linked=(Get-FileHash boot-linked.bin).Hash
    if($linked -ne '96A212AE05E70C2FE6E6839217C8686E06CF9C7C14AFE9B83B9B6A90231E14A1'){throw 'G3PROBE5 mismatch'}
    Write-Output "LINK SHA256 $linked"
    $log=Get-Content run.log -Raw
    if($LinkOnly){
        if($log.Contains('WOOC entering')){throw 'Unexpected runtime entry'}
        if(!$log.Contains('WOOC PM4 self-test passed')){throw 'Missing PM4 self-test'}
    }else{
        foreach($mark in 'WOOC module 0 returned 0','WOOC module 1 returned 0','WOOC module 2 returned 0','WOOC entering +0x80','Welcome to WipEout','FIOS2: built'){
            if(!$log.Contains($mark)){throw "Startup did not reach $mark"}
        }
        Select-String -Path run.log -Pattern 'WOOC Stop|WOOC import|WOOC open|WOOC mapped|WOOC PM4|WOOC CPU|WOOC FMASK|WOOC pending draw' | ForEach-Object Line
        if(!$log.Contains('WOOC VideoOut flip 1 index 0')){throw 'Missing initial VideoOut presentation'}
        if(!$log.Contains('WOOC VideoOut registered 2 buffers 1920x1080')){throw 'VideoOut registration missing'}
        if($log -notmatch 'WOOC PM4 \d+ words \d+ packets [1-9]\d* draws [1-9]\d* dispatches'){
            throw 'No PM4 batch with draws and compute dispatches'
        }
        $fills=[regex]::Matches($log,'WOOC CPU fill (\d+) words, first ([0-9a-f]+) last ([0-9a-f]+)')
        $expectedWords=2088960,5120,5120,5120
        if($fills.Count -lt 4){throw 'Missing pre-draw compute fills'}
        for($i=0;$i -lt 4;$i++){
            $g=$fills[$i].Groups
            if([int]$g[1].Value -ne $expectedWords[$i] -or $g[2].Value -ne '00000000' -or $g[3].Value -ne '00000000'){
                throw "Unexpected fill $i"
            }
        }
        $cursor=$log.IndexOf('WOOC CPU depth 8847360 samples value 3f800000 first 3f800000 last 3f800000')
        if($cursor -lt 0){throw 'Missing multisample Z32 clear'}
        $cursor=$log.IndexOf('WOOC FMASK cleared target',$cursor)
        if($cursor -lt 0){throw 'Missing cleared CMASK check'}
        foreach($dim in 256,128,64,32,16,8,4,2){
            $cursor=$log.IndexOf("WOOC CPU luminance ${dim}x${dim} first 0.000000 last 0.000000",$cursor)
            if($cursor -lt 0){throw "Missing or incorrect startup luminance at width $dim"}
        }
    }
    if($LinkOnly -and (Get-FileHash main.tga).Hash -eq (Get-FileHash details.tga).Hash){throw 'A button failed'}
    & $runner @common --state loader.state --frames 1 --dump BOOT=restored.bin --dump LINK=restored-link.bin --screenshot 0=restored.tga *> restore.log
    if($LASTEXITCODE){Get-Content restore.log -Tail 15;throw 'Restore failed'}
    if((Get-FileHash restored-link.bin).Hash -ne $linked -or (Get-FileHash restored.bin).Hash -ne $actual -or (Get-FileHash restored.tga).Hash -ne (Get-FileHash details.tga).Hash){throw 'Restored state mismatch'}
    Write-Output "Diagnostic state verified, $((Get-Item loader.state).Length) bytes"
} finally {Pop-Location}

