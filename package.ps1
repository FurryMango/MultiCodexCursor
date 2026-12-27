[CmdletBinding()]
param([ValidatePattern('^[A-Za-z0-9.-]+$')][string]$Version='2.0.0-mirror.2')
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$dir=Join-Path $root 'build'
New-Item -ItemType Directory -Path $dir -Force |Out-Null
$archive=Join-Path $dir "MultiCodexCursor-$Version-Setup.zip"
$temp=Join-Path $dir ([guid]::NewGuid().ToString()+'.zip')
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip=[IO.Compression.ZipFile]::Open($temp,[IO.Compression.ZipArchiveMode]::Create)
try{
    $files=@('install.ps1','install-browser.ps1','register.cmd','update.ps1','package.ps1','priority.md','README.md','README.en.md','LICENSE','build.cmd','CMakeLists.txt','bin\MultiCodexCursor.exe','bin\MCCPanel.exe','bin\cursor.png','bin\cursor.ini')
    foreach($part in 'skills','src','panel','extension','third_party','docs','tests'){
        $files+=Get-ChildItem -LiteralPath (Join-Path $root $part) -Recurse -File | Where-Object {
            $_.FullName -notmatch '\\__pycache__\\' -and $_.Extension -notin '.log','.pyc','.tmp','.bak'
        } | ForEach-Object {$_.FullName.Substring($root.Length+1)}
    }
    foreach($item in ($files |Sort-Object -Unique)){
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,(Join-Path $root $item),$item.Replace('\','/'))
    }
}finally{$zip.Dispose()}
Move-Item -LiteralPath $temp -Destination $archive -Force
Get-FileHash -LiteralPath $archive -Algorithm SHA256
