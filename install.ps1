[CmdletBinding()]
param([switch]$CheckOnly)
$ErrorActionPreference='Stop'
$utf8=New-Object System.Text.UTF8Encoding($false)
[Console]::OutputEncoding=$utf8
$name='multi-codex-cursor'
$root=$PSScriptRoot
$exe=Join-Path $root 'bin\MultiCodexCursor.exe'
$homeDir=if($env:CODEX_HOME){$env:CODEX_HOME}else{Join-Path $HOME '.codex'}
$src=Join-Path $root "skills\$name"
$dest=Join-Path $homeDir "skills\$name"
$cli=(Get-Command codex.exe,codex.cmd -ErrorAction SilentlyContinue | Select-Object -First 1).Source
if(!$cli){throw '请先安装 Codex CLI 并加入 PATH。'}
$panel=Join-Path $root 'bin\MCCPanel.exe'
foreach($file in @($exe,$panel,"$root\panel\index.html","$root\panel\app.js","$root\panel\style.css","$root\bin\cursor.ini","$root\bin\cursor.png","$src\SKILL.md","$src\agents\openai.yaml","$root\priority.md")){
    if(!(Test-Path -LiteralPath $file -PathType Leaf)){throw "缺少文件 $file"}
}
# No window is bound during the probe.
$requests=@(
'{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"install-check","version":"1"}}}',
'{"jsonrpc":"2.0","method":"notifications/initialized"}',
'{"jsonrpc":"2.0","id":2,"method":"tools/list"}',
'{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"status","arguments":{"agent_id":"setup_check"}}}'
)
$previousPanelOpt=$env:MCC_NO_PANEL
try{
    $env:MCC_NO_PANEL='1'
    $reply=$requests | & $exe | ForEach-Object {ConvertFrom-Json -InputObject $_}
}finally{$env:MCC_NO_PANEL=$previousPanelOpt}
if($LASTEXITCODE -ne 0 -or $reply.Count -ne 3){throw 'MCP handshake failed'}
$tools=($reply | Where-Object id -eq 2).result.tools
foreach($tool in 'windows','bind','status','screenshot','get_ui_tree','pointer','scroll','drag','type_text','key','list_apps','launch_app','window_action','get_related_windows','get_window_state','find_element','get_text','invoke_element','set_value','perform_secondary_action','wait_for','pause','resume','list_agents','capture_audio','performance','execute_plan','inspect_frame','run_policy','chat_control','probe_capabilities','create_desktop','desktop_launch','close_desktop','set_mirror','mirror_status','open_panel','get_profiles','smart_action','watch_window','next_event','get_changes','stop_watch','list_operations','get_operation_status','cancel_task','start_recording','recording_preview','stop_recording','list_workflows','save_workflow','delete_workflow','run_workflow','resume_task','browser_tabs','browser_action','visual_state'){
    if(!($tools | Where-Object name -eq $tool).inputSchema.properties.agent_id){throw "Missing agent_id on $tool"}
}
$status=($reply | Where-Object id -eq 3).result.content[0].text | ConvertFrom-Json
if($status.agent_id -ne 'setup_check' -or $status.bound){throw 'MCP status failed'}
Write-Host "MCP $($status.version) | $($tools.Count) tools | agent_id OK"
$agents=Join-Path $homeDir 'AGENTS.md'
$override=Join-Path $homeDir 'AGENTS.override.md'
if((Test-Path -LiteralPath $override) -and [IO.File]::ReadAllText($override).Trim()){$agents=$override}
$old=if(Test-Path -LiteralPath $agents){[IO.File]::ReadAllText($agents)}else{''}
$block=[IO.File]::ReadAllText("$root\priority.md").Trim()
$pattern='(?s)<!-- multi-codex-cursor:begin -->.*?<!-- multi-codex-cursor:end -->'
$matchesFound=[regex]::Matches($old,$pattern)
if($matchesFound.Count -eq 1){
    $hit=$matchesFound[0]
    $new=$old.Remove($hit.Index,$hit.Length).Insert($hit.Index,$block)
}elseif($old.Contains('<!-- multi-codex-cursor:')){throw 'Check duplicate or incomplete markers in AGENTS file'}
else{$new=if($old){$old+[Environment]::NewLine+[Environment]::NewLine+$block+[Environment]::NewLine}else{$block+[Environment]::NewLine}}
$roles=@('mcc-astra.toml','mcc-terra.toml')
$files=@('SKILL.md','agents\openai.yaml')
foreach($nameOfRole in $roles){
    $rel="agents\$nameOfRole"
    $files+=$rel
    $role=Join-Path $homeDir $rel
    $roleSource=Join-Path $src $rel
    if(!(Test-Path -LiteralPath $roleSource)){throw "Missing $rel"}
    if((Test-Path -LiteralPath $role) -and [IO.File]::ReadAllText($role) -cne [IO.File]::ReadAllText($roleSource)){
        if(!(Test-Path -LiteralPath "$dest\$rel") -or
            [IO.File]::ReadAllText($role) -cne [IO.File]::ReadAllText("$dest\$rel")){
            throw "Custom $nameOfRole already exists. Preserve it before installing."
        }
    }
}
if(!$CheckOnly){
    $backup=Join-Path $homeDir ("backups\$name\" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
    New-Item -ItemType Directory -Path $backup -Force | Out-Null
    foreach($f in @($agents,"$homeDir\config.toml")){
        if(Test-Path -LiteralPath $f){Copy-Item -LiteralPath $f -Destination $backup}
    }
    if(Test-Path -LiteralPath $dest){Copy-Item -LiteralPath $dest -Destination $backup -Recurse}
    foreach($nameOfRole in $roles){
        $role=Join-Path $homeDir "agents\$nameOfRole"
        if(Test-Path -LiteralPath $role){Copy-Item -LiteralPath $role -Destination $backup}
    }
    Write-Host "Backup $backup"
    & $cli mcp add $name -- $exe
    if($LASTEXITCODE -ne 0){throw 'MCP registration failed'}
    New-Item -ItemType Directory -Path "$dest\agents" -Force | Out-Null
    foreach($f in $files){Copy-Item -LiteralPath "$src\$f" -Destination "$dest\$f" -Force}
    New-Item -ItemType Directory -Path "$homeDir\agents" -Force | Out-Null
    foreach($nameOfRole in $roles){
        Copy-Item -LiteralPath "$src\agents\$nameOfRole" -Destination "$homeDir\agents\$nameOfRole" -Force
    }
    if($new -cne $old){[IO.File]::WriteAllText($agents,$new,$utf8)}
}
$config=(& $cli mcp get $name --json | Out-String) | ConvertFrom-Json
if(!$config.enabled -or $config.transport.command -ne $exe){throw "MCP path mismatch. Expected $exe"}
foreach($f in $files){
    if([IO.File]::ReadAllText("$src\$f") -cne [IO.File]::ReadAllText("$dest\$f")){throw "Skill mismatch $f"}
}
foreach($nameOfRole in $roles){
    if([IO.File]::ReadAllText("$homeDir\agents\$nameOfRole") -cne [IO.File]::ReadAllText("$src\agents\$nameOfRole")){throw "Role mismatch $nameOfRole"}
}
$active=[IO.File]::ReadAllText($agents)
if(!$active.Contains($block) -or [regex]::Matches($active,$pattern).Count -ne 1){throw 'Global instructions mismatch'}
Write-Host "Verified $exe"
Write-Host "Skill $dest"
Write-Host "Instructions $agents"
if(!$CheckOnly -and !$env:MCC_NO_PANEL){
    Start-Process -FilePath $panel -WindowStyle Hidden
    Start-Sleep -Milliseconds 450
    & $panel --status
    Write-Host 'Ctrl+Shift+Alt+C opens the local panel. Ctrl+Shift+Alt+X pauses all agents.'
    Write-Host 'Restart Codex to load the new MCP and skill.'
}

