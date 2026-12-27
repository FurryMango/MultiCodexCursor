[CmdletBinding()]
param([Parameter(Mandatory)][ValidatePattern('^[a-p]{32}$')][string]$ExtensionId,
      [ValidateSet('Edge','Chrome')][string]$Browser='Edge',[switch]$Remove)
$ErrorActionPreference='Stop'
$base=if($Browser -eq 'Chrome'){'Google\Chrome'}else{'Microsoft\Edge'}
$key="HKCU:\Software\$base\NativeMessagingHosts\org.multicodexcursor.bridge"
$dir=Join-Path $env:LOCALAPPDATA 'MultiCodexCursor'
$manifest=Join-Path $dir "native-$Browser.json"
if($Remove){
    if((Test-Path $key) -and (Get-Item -LiteralPath $key).GetValue('') -eq $manifest){Remove-Item -LiteralPath $key}
    if(Test-Path $manifest){Remove-Item -LiteralPath $manifest}
    return
}
$path=(Resolve-Path -LiteralPath "$PSScriptRoot\bin\MCCPanel.exe").Path
New-Item -ItemType Directory -Path $dir -Force | Out-Null
$data=@{name='org.multicodexcursor.bridge';description='MultiCodexCursor user-approved tab';path=$path;type='stdio';allowed_origins=@("chrome-extension://$ExtensionId/")}
[IO.File]::WriteAllText($manifest,($data|ConvertTo-Json),[Text.UTF8Encoding]::new($false))
New-Item -Path $key -Force | Out-Null
Set-Item -LiteralPath $key -Value $manifest
