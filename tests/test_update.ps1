$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$prior=$env:MCC_HOME
$tmp=Join-Path $root ('build\updates-'+[guid]::NewGuid())
$env:MCC_HOME=Join-Path $tmp 'home'
try{
    $app=Join-Path $tmp 'app'
    New-Item -ItemType Directory -Path "$app\bin" -Force |Out-Null
    foreach($sub in 'extension','panel','update.ps1'){Copy-Item -LiteralPath "$root\$sub" -Destination $app -Recurse}
    foreach($f in 'cursor.ini','cursor.png'){Copy-Item -LiteralPath "$root\bin\$f" -Destination "$app\bin"}
    foreach($f in 'MCCPanel.exe','MultiCodexCursor.exe'){Copy-Item -LiteralPath "$root\build\next\bin\Release\$f" -Destination "$app\bin"}
    $zip=Join-Path $tmp 'test.zip'
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::CreateFromDirectory($app,$zip)
    $orig=(Get-FileHash -LiteralPath "$app\panel\app.js").Hash
    Set-Content -LiteralPath "$app\panel\app.js" -Value 'old version'
    $before=(Get-FileHash -LiteralPath "$app\panel\app.js").Hash
    $invalid=$false
    try{& "$app\update.ps1" -Action Apply -File $zip -Sha256 ('a'*64)}catch{$invalid=$true}
    if(!$invalid){throw 'Accepted mismatched digest'}
    $digest=(Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash
    Add-Type -AssemblyName System.Security
    $rsa=[Security.Cryptography.RSA]::Create(2048)
    $req=[Security.Cryptography.X509Certificates.CertificateRequest]::new('CN=MCC test only',$rsa,[Security.Cryptography.HashAlgorithmName]::SHA256,[Security.Cryptography.RSASignaturePadding]::Pkcs1)
    $cert=$req.CreateSelfSigned([DateTimeOffset]::Now.AddMinutes(-1),[DateTimeOffset]::Now.AddHours(1))
    $cms=[Security.Cryptography.Pkcs.SignedCms]::new([Security.Cryptography.Pkcs.ContentInfo]::new([IO.File]::ReadAllBytes($zip)),$true)
    $cms.ComputeSignature([Security.Cryptography.Pkcs.CmsSigner]::new($cert))
    $sig=Join-Path $tmp 'test.p7s'
    [IO.File]::WriteAllBytes($sig,$cms.Encode())
    $invalid=$false
    try{& "$app\update.ps1" -Action Apply -File $zip -Sha256 $digest -Signature $sig -SignerThumbprint '0000'}catch{$invalid=$true}
    if(!$invalid){throw 'Accepted wrong signer'}
    & "$app\update.ps1" -Action Apply -File $zip -Sha256 $digest -Signature $sig -SignerThumbprint $cert.Thumbprint
    $cert.Dispose()
    $rsa.Dispose()
    if((Get-FileHash -LiteralPath "$app\panel\app.js").Hash -ne $orig){throw 'Failed to install'}
    & "$app\update.ps1" -Action Rollback
    if((Get-FileHash -LiteralPath "$app\panel\app.js").Hash -ne $before){throw 'Failed to restore'}
    $p=Join-Path $env:MCC_HOME 'profiles.json'
    [IO.File]::WriteAllText($p,'{"123":{"app":"fixture","routes":{}}}')
    $pack=Join-Path $tmp 'pack.json'
    [IO.File]::WriteAllText($pack,'{"123":{"preferred":"accessibility"}}')
    & "$app\update.ps1" -Action Profiles -File $pack -Sha256 (Get-FileHash -LiteralPath $pack).Hash
    if((Get-Content $p -Raw|ConvertFrom-Json).'123'.preferred -ne 'accessibility'){throw 'Profile merge failed'}
    Write-Host 'PASS package check, replacement, rollback and profile merge'
}finally{$env:MCC_HOME=$prior}
