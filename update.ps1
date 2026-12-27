[CmdletBinding()]
param(
    [ValidateSet('Check','Stage','Apply','Rollback','Profiles')][string]$Action='Check',
    [ValidateSet('stable','preview')][string]$Channel='stable',
    [string]$File,[string]$Sha256,[string]$Signature,[string]$SignerThumbprint
)
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$state=if($env:MCC_HOME){$env:MCC_HOME}else{Join-Path $env:LOCALAPPDATA 'MultiCodexCursor'}
$store=Join-Path $state 'updates'
New-Item -ItemType Directory -Force -Path $store | Out-Null
function Test-MccPayload([string]$Path){
    if($Sha256 -notmatch '^[0-9a-fA-F]{64}$' -or (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -ne $Sha256){throw 'Missing trusted SHA256 or digest mismatch'}
    if($Signature -or $SignerThumbprint){
        if(!$Signature -or !$SignerThumbprint){throw 'Supply a detached CMS signature and a trusted signer thumbprint together.'}
        Add-Type -AssemblyName System.Security
        $data=[Security.Cryptography.Pkcs.ContentInfo]::new([IO.File]::ReadAllBytes($Path))
        $cms=[Security.Cryptography.Pkcs.SignedCms]::new($data,$true)
        $cms.Decode([IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Signature).Path))
        $cms.CheckSignature($true)
        if($cms.SignerInfos.Count -ne 1 -or $cms.SignerInfos[0].Certificate.Thumbprint -ne $SignerThumbprint){throw 'Unexpected release signer'}
    }else{Write-Warning 'Digest-only operation. Check SHA256 against an independently trusted value.'}
}
if($Action -in 'Check','Stage'){
    $releases=Invoke-RestMethod -Uri 'https://api.github.com/repos/FurryMango/MultiCodexCursor/releases?per_page=50' -Headers @{'User-Agent'='MultiCodexCursor-Update'}
    $release=$releases | Where-Object {!$_.draft -and ($Channel -eq 'preview' -or !$_.prerelease)} | Sort-Object published_at -Descending | Select-Object -First 1
    if(!$release){throw 'No release for that channel'}
    $asset=$release.assets | Where-Object {$_.name -match '^MultiCodexCursor[-.a-zA-Z0-9]+Setup\.zip$'} | Select-Object -First 1
    [pscustomobject]@{Tag=$release.tag_name;URL=$release.html_url;Asset=$asset.name;Digest=$asset.digest;Channel=$Channel}
    if($Action -eq 'Check'){return}
    if(!$asset -or !$Sha256 -or $asset.browser_download_url -notlike 'https://github.com/FurryMango/MultiCodexCursor/releases/download/*'){throw 'Expected an official setup asset and a trusted -Sha256'}
    $File=Join-Path $store ("stage-"+[guid]::NewGuid()+'.zip')
    Invoke-WebRequest -UseBasicParsing -Uri $asset.browser_download_url -OutFile $File
    Test-MccPayload $File
    Write-Output $File
    return
}
if($Action -eq 'Profiles'){
    $path=(Resolve-Path -LiteralPath $File).Path
    Test-MccPayload $path
    $pack=Get-Content -Raw -LiteralPath $path -Encoding utf8 | ConvertFrom-Json
    $dest=Join-Path $state 'profiles.json'
    $mutex=[Threading.Mutex]::new($false,'Local\MCC.Settings.v2')
    if(!$mutex.WaitOne(4000)){throw 'Settings busy'}
    try{
        $old=[pscustomobject]@{}
        if(Test-Path -LiteralPath $dest){
            Copy-Item -LiteralPath $dest -Destination (Join-Path $store ("profiles-"+[guid]::NewGuid()+'.json'))
            $old=Get-Content -LiteralPath $dest -Raw -Encoding utf8|ConvertFrom-Json
        }
        foreach($entry in $pack.PSObject.Properties){
            if($entry.Name -notmatch '^\d{1,20}$' -or $entry.Value.preferred -notin 'auto','background','accessibility'){throw 'Invalid profile preference'}
            $p=$old.PSObject.Properties[$entry.Name]
            if($p){$p.Value|Add-Member -Force -NotePropertyName preferred -NotePropertyValue $entry.Value.preferred}
        }
        $temp=Join-Path $state ([guid]::NewGuid().ToString()+'.tmp')
        [IO.File]::WriteAllText($temp,($old|ConvertTo-Json -Depth 20),[Text.UTF8Encoding]::new($false))
        if(Test-Path -LiteralPath $dest){[IO.File]::Replace($temp,$dest,(Join-Path $store ("prior-"+[guid]::NewGuid()+'.json')))}else{[IO.File]::Move($temp,$dest)}
    }finally{$mutex.ReleaseMutex();$mutex.Dispose()}
    return
}
# Only the shipped runtime is replaced. Settings, skill, extension grants and source stay in place.
$files=@('bin\MultiCodexCursor.exe','bin\MCCPanel.exe','bin\cursor.png','bin\cursor.ini','panel\index.html','panel\app.js','panel\style.css','extension\manifest.json','extension\worker.js','extension\pair.html','extension\pair.js')
if($Action -eq 'Rollback'){
    $id=Get-Content (Join-Path $store 'last.txt') -Raw
    if($id -notmatch '^[0-9a-f-]{36}$'){throw 'Invalid backup id'}
    $src=Join-Path $store $id
}else{
    $zip=(Resolve-Path -LiteralPath $File).Path
    Test-MccPayload $zip
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $src=Join-Path $store ("verified-"+[guid]::NewGuid())
    $archive=[IO.Compression.ZipFile]::OpenRead($zip)
    try{
        foreach($rel in $files){
            $suffix=$rel.Replace('\','/')
            $found=@($archive.Entries | Where-Object {$_.FullName -eq $suffix -or $_.FullName -like "*/$suffix"})
            if($found.Count -ne 1 -or $found[0].Length -gt 64MB){throw "Missing or ambiguous runtime asset: $rel"}
            $out=Join-Path $src $rel
            New-Item -ItemType Directory -Force -Path (Split-Path $out)|Out-Null
            [IO.Compression.ZipFileExtensions]::ExtractToFile($found[0],$out)
        }
    }finally{$archive.Dispose()}
}
foreach($rel in $files){if(!(Test-Path -LiteralPath (Join-Path $src $rel) -PathType Leaf)){throw "Missing $rel"}}
$running=Get-Process MultiCodexCursor,MCCPanel -ErrorAction Ignore|Where-Object {$_.Path -and (Split-Path $_.Path) -eq (Join-Path $root 'bin')}
if($running){throw 'Close Codex clients, disconnect paired tabs and run bin\MCCPanel.exe --exit before replacing files.'}
$id=[guid]::NewGuid().ToString()
$dest=Join-Path $store $id
foreach($rel in $files){
    New-Item -ItemType Directory -Force -Path (Split-Path (Join-Path $dest $rel))|Out-Null
    Copy-Item -LiteralPath (Join-Path $root $rel) -Destination (Join-Path $dest $rel)
}
try{
    foreach($rel in $files){Copy-Item -LiteralPath (Join-Path $src $rel) -Destination (Join-Path $root $rel) -Force}
    [IO.File]::WriteAllText((Join-Path $store 'last.txt'),$id)
}catch{
    foreach($rel in $files){Copy-Item -LiteralPath (Join-Path $dest $rel) -Destination (Join-Path $root $rel) -Force}
    throw
}
Write-Host "Runtime replaced. Backup $dest"
