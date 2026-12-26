[CmdletBinding()]
param(
    [Parameter(Mandatory=$true,Position=0)]
    [ValidateSet('Install','Uninstall')][string]$Action,
    [string]$GameRoot
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$utf8 = New-Object System.Text.UTF8Encoding($false,$true)
$OutputEncoding = $utf8
try { [Console]::OutputEncoding = $utf8 } catch {}
if (!$env:LOCALAPPDATA) { throw 'LOCALAPPDATA is missing.' }
# Resolve paths in the script body, after Windows PowerShell has bound parameters.
$scriptFile = $MyInvocation.MyCommand.Path
if ([string]::IsNullOrWhiteSpace($scriptFile)) { throw 'Launch the saved FrameGenNG.ps1 file using Install.cmd or Uninstall.cmd.' }
$packageRoot = [IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($scriptFile))
if ([string]::IsNullOrWhiteSpace($GameRoot)) {
    $GameRoot = [IO.Path]::Combine($packageRoot, '..')
}
$game = [IO.DirectoryInfo]::new([IO.Path]::GetFullPath($GameRoot)).FullName
$user = Join-Path $env:LOCALAPPDATA 'BeamNG/BeamNG.drive/current'
$bin = Join-Path $game 'Bin64'
$payload = Join-Path $packageRoot 'payload'
$rel = 'ui/ui-vue/src/modules/options/runtime'
$settings = Join-Path $user 'settings/settings.json'
$controlDir = Join-Path $user 'settings/optifg31'
$channel = Join-Path $controlDir 'optifg31.json'
$meterFile = Join-Path $controlDir 'optifg31.meter'
$exitFile = Join-Path $controlDir 'optifg31.exit'
$state = Join-Path $user 'settings/FrameGenNG-OptiFG-install.json'
$key = 'FrameGenNGOptiFG'
$counterKey = 'FrameGenNGOptiFPS'
$previewKey = 'FrameGenNGHUDPreview'
$timingKey = 'FrameGenNGHUDTiming'
$extension = Join-Path $user 'mods/unpacked/FrameGenNG'
$files = [ordered]@{
  'Bin64/OptiScaler.ini' = (Join-Path $bin 'OptiScaler.ini')
  'Bin64/FrameGenNG/amd_fidelityfx_loader_dx12.dll' = (Join-Path $bin 'FrameGenNG/amd_fidelityfx_loader_dx12.dll')
  'Bin64/FrameGenNG/amd_fidelityfx_framegeneration_dx12.dll' = (Join-Path $bin 'FrameGenNG/amd_fidelityfx_framegeneration_dx12.dll')
  'user-mod/scripts/frameGenNG/modScript.lua' = (Join-Path $extension 'scripts/frameGenNG/modScript.lua')
  'user-mod/lua/ge/extensions/frameGenNGLifecycle.lua' = (Join-Path $extension 'lua/ge/extensions/frameGenNGLifecycle.lua')
  'layout' = (Join-Path $user "$rel/layout.json")
  'conditions' = (Join-Path $user "$rel/conditions.js")
  'Bin64/dxgi.dll' = (Join-Path $bin 'dxgi.dll')
}
function ReadText([string]$path) { return [IO.File]::ReadAllText($path,$utf8) }
function HashFile([string]$path) { return (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash }
function ParseObject([string]$s) {
    if ($PSVersionTable.PSVersion.Major -ge 7) { return ConvertFrom-Json -InputObject $s -AsHashtable -Depth 512 }
    Add-Type -AssemblyName System.Web.Extensions
    $j = New-Object System.Web.Script.Serialization.JavaScriptSerializer
    $j.MaxJsonLength = [int]::MaxValue
    $j.RecursionLimit = 512
    return $j.DeserializeObject($s)
}
function SerializeObject($obj) {
    if ($PSVersionTable.PSVersion.Major -ge 7) { return ConvertTo-Json -InputObject $obj -Depth 100 -Compress }
    $j = New-Object System.Web.Script.Serialization.JavaScriptSerializer
    $j.MaxJsonLength = [int]::MaxValue
    $j.RecursionLimit = 512
    return $j.Serialize($obj)
}
function NewText([string]$path,[string]$s) {
    $stream=[IO.File]::Open($path,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
    try { $bytes=$utf8.GetBytes($s); $stream.Write($bytes,0,$bytes.Length) }
    finally { $stream.Dispose() }
}
function SaveSettings([string]$old,[string]$new) {
    $null=ParseObject $new
    $tmp=$settings+'.'+[guid]::NewGuid().ToString('N')
    $bak=$tmp+'.bak'
    try {
        $raw=[IO.File]::ReadAllBytes($settings)
        $bom=$raw.Length -ge 3 -and $raw[0] -eq 239 -and $raw[1] -eq 187 -and $raw[2] -eq 191
        [IO.File]::WriteAllText($tmp,$new,[Text.UTF8Encoding]::new($bom))
        if ((ReadText $settings) -cne $old) { throw 'Settings changed while the game was closed. Retry.' }
        [IO.File]::Replace($tmp,$settings,$bak)
        try {
            if ((ReadText $settings) -cne $new) { throw 'Settings verification failed.' }
        } catch {
            [IO.File]::Replace($bak,$settings,$tmp)
            throw
        }
        try { [IO.File]::Delete($bak) } catch { Write-Warning "Old settings copy kept at $bak" }
    } finally { [IO.File]::Delete($tmp) }
}
function MakeLayout {
    $layout=ParseObject (ReadText (Join-Path $game "$rel/layout.json"))
    $item=ParseObject (ReadText (Join-Path $packageRoot 'ui/FrameGeneration.json'))
    $counter=ParseObject (ReadText (Join-Path $packageRoot 'ui/FrameGenFPSCounter.json'))
    $categories=@($layout['items'] | Where-Object { $_['categoryId'] -eq 'graphics' })
    if ($categories.Count -ne 1) { throw 'Expected one graphics category.' }
    $count=0
    foreach ($group in $categories[0]['items']) {
        if (!$group['items']) { continue }
        $rows=New-Object 'System.Collections.Generic.List[object]'
        foreach ($row in $group['items']) {
            if ($row['setting'] -in @($key,$counterKey,$previewKey,$timingKey,'BeamNGFrameGenerationEnabled','BeamNGFrameGenerationMultiplier')) {
                throw 'The Options layout is already modified by FrameGenNG.'
            }
            $rows.Add($row)
            if ($row['setting'] -ceq 'GraphicAntialiasType') { $rows.Add($item); $rows.Add($counter); $count++ }
        }
        $group['items']=$rows.ToArray()
    }
    if ($count -ne 1) { throw "Expected one GraphicAntialiasType selector. Found $count." }
    return SerializeObject $layout
}
function MakeConditions {
    $js=ReadText (Join-Path $game "$rel/conditions.js")
    $inc=ReadText (Join-Path $packageRoot 'ui/conditions.inc.js')
    $m=[regex]::Matches($js,'(?m)^[ \t]*GraphicAntialiasEnabled\s*\(\s*values\s*\)\s*\{')
    if ($m.Count -ne 1 -or $js -match 'FrameGenNG') { throw 'Unknown or modified conditions.js. Nothing installed.' }
    return $js.Insert($m[0].Index, $inc.TrimEnd()+"`r`n")
}
if (Get-Process -Name 'BeamNG.drive.x64','BeamNG.drive' -ErrorAction SilentlyContinue) { throw 'Close BeamNG and its launcher first.' }
if (!(Test-Path -LiteralPath $settings -PathType Leaf)) { throw "Missing $settings. Start BeamNG once using its default user folder." }
function RemoveEmptyFolders {
    foreach ($sub in @('scripts/frameGenNG','scripts','lua/ge/extensions','lua/ge','lua','')) {
        $path=$extension
        if ($sub) { $path=Join-Path $extension $sub }
        try { if ([IO.Directory]::Exists($path)) { [IO.Directory]::Delete($path,$false) } } catch [IO.IOException] {}
    }
    $path=Join-Path $bin 'FrameGenNG'
    try { if ([IO.Directory]::Exists($path)) { [IO.Directory]::Delete($path,$false) } } catch [IO.IOException] {}
}
# Archive only fixed FrameGenNG targets. Never use paths taken from old state files.
function Add-PreviousItem([string]$root,[string]$relative,[string]$archive) {
    $from=Join-Path $root $relative
    if (!(Test-Path -LiteralPath $from)) { return }
    $entry=Get-Item -LiteralPath $from -Force
    if (($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
        throw "Conflict at $from. A linked file or folder cannot be migrated safely."
    }
    $plan.Add([pscustomobject]@{source=$from; backup=(Join-Path $archive $relative); folder=$entry.PSIsContainer})
}
function Move-PreviousItem($item,[bool]$restore) {
    $from=$item.source
    $to=$item.backup
    if ($restore) { $from=$item.backup; $to=$item.source }
    $null=[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($to))
    if ($item.folder) { [IO.Directory]::Move($from,$to) }
    else { [IO.File]::Move($from,$to) }
}
function Plan-PreviousInstall {
    # Old FrameGenNG 1.07 and this fork own these renderer hashes. Protect other wrappers.
    $dxgi=$files['Bin64/dxgi.dll']
    if ([IO.File]::Exists($dxgi)) {
        $hash=HashFile $dxgi
        $known=@($manifest['Bin64/dxgi.dll'],'13362a8cc9d210e7f56484fcd53ff1184cd5c7c18fafe83651d54c63b02396b9','6e0fa83479eaf69dd66c05f25ba018bc259361afce2f4aae5c238d7521adadee','ed624dd4e4b007abf0a70aa38fb1fe6f588dd1a55a9b1f8230d563f057458b3e','ba0040b9d50ece1b4b0b0e5c3dc8b7d9cb9af3af8d2628a37d22c434ac7f6051','1e8c0f11e1dd01704b8f3f90f201fb297172242af293c826bf46692248089b64','4aeec65b278675602c6d76ed9287ff7f3022cbaaaee9da5d66b251344ceeb334','c50971c0b4a5ed00ce71de4258414b108bf2080fe677717558d44fe67b380ba2','2a4479f5dcfd1311d4f3793481d9c44923214ff4bd579dc7fc55ff0bd8ded393','0a3ac945341dbe77281db15e20de5292436ab21f6ea244485c08dac0f9f90cbf','b74e1075bd58206dd6f11b4350ecee8ec84b55bfd73b26ca61032c697552fcfa','b9755870df3af8f4cf12421f51217b208b0407b50ec59b46cb6c707cd5012336','967a0f3a74ed0978f178350fcfbfbde7f6d81cc04028b5ce65a04775919b25f7','ffe960e404546ed28f6b846c6fe1e4c1ec5cdbacb15ffd0abde4b1b309c368d1')
        if ($hash -notin $known) {
            $info=[Diagnostics.FileVersionInfo]::GetVersionInfo($dxgi)
            if ($info.ProductName -notmatch '^FrameGenNG(\s|$)' -and $info.OriginalFilename -ne 'FrameGenNG.dll') {
                throw "Conflict at $dxgi. This is not a recognized FrameGenNG renderer. No files replaced."
            }
        }
        Add-PreviousItem $game 'Bin64/dxgi.dll' $gameBackup
    }
    $d3d=Join-Path $bin 'd3d12.dll'
    if ([IO.File]::Exists($d3d)) {
        if ((HashFile $d3d) -ne 'cdc0437790b11e42df4d101fa981bc66473eb29685bbca5fcfee54b4faf01abf') {
            throw "Conflict at $d3d. Unknown D3D12 wrapper preserved."
        }
        Add-PreviousItem $game 'Bin64/d3d12.dll' $gameBackup
    }
    $standalone=Join-Path $bin 'OptiScaler.dll'
    if (Test-Path -LiteralPath $standalone) { throw "Conflict at $standalone. Separate OptiScaler installation preserved." }
    $ini=$files['Bin64/OptiScaler.ini']
    if ([IO.File]::Exists($ini)) {
        if ((ReadText $ini) -notmatch '(?im)^;\s*FrameGenNG OptiFG\b|^OptiDllPath\s*=\s*\.?[\\/]?FrameGenNG\s*$') {
            throw "Conflict at $ini. Separate OptiScaler configuration preserved."
        }
        Add-PreviousItem $game 'Bin64/OptiScaler.ini' $gameBackup
    }
    foreach ($name in @('FrameGenNG','FrameGenNG.ini','FGNGEngine','FGNGEngine.ini','FrameGenNGMFG.asi')) {
        Add-PreviousItem $game "Bin64/$name" $gameBackup
    }
    $mfg=Join-Path $bin 'RTXMFG-Universal.json'
    if ([IO.File]::Exists($mfg) -and (HashFile $mfg) -eq '169fe25737425764d406e645e3bd924d1f3bf1ac1588fc8714750a92d22eccf3') {
        Add-PreviousItem $game 'Bin64/RTXMFG-Universal.json' $gameBackup
    }
    Add-PreviousItem $user 'mods/unpacked/FrameGenNG' $userBackup
    Add-PreviousItem $user 'settings/FrameGenNG-OptiFG-install.json' $userBackup
    Add-PreviousItem $user 'settings/optifg31.json' $userBackup
    if ((Test-Path -LiteralPath $controlDir) -and ((Get-Item -LiteralPath $controlDir -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Linked OptiFG control directory preserved.'
    }
    Add-PreviousItem $user 'settings/optifg31/optifg31.json' $userBackup
    Add-PreviousItem $user 'settings/optifg31/optifg31.meter' $userBackup
    Add-PreviousItem $user 'settings/optifg31/optifg31.exit' $userBackup
    foreach ($name in @('optifg31.tmp','optifg31.fps')) {
        Add-PreviousItem $user "temp/$name" $userBackup
    }
    foreach ($name in @('layout.json','conditions.js')) {
        $path=Join-Path $user "$rel/$name"
        if (![IO.File]::Exists($path)) { continue }
        if ((ReadText $path) -notmatch 'FrameGenNG|BeamNGFrameGeneration(Enabled|Multiplier)') {
            throw "Conflict at $path. Unrelated UI override preserved."
        }
        Add-PreviousItem $user "$rel/$name" $userBackup
    }
    $shader='shaders/common/postFx/hdr/hdrEncode.h.hlsl'
    $path=Join-Path $user $shader
    if ([IO.File]::Exists($path) -and (ReadText $path) -match 'FrameGenNGIsHdr10Output') {
        Add-PreviousItem $user $shader $userBackup
    }
    $legacy=Join-Path $user 'FrameGenNG/install-state.json'
    if ([IO.File]::Exists($legacy) -and (ReadText $legacy) -match '"product"\s*:\s*"FrameGenNG"') {
        Add-PreviousItem $user 'FrameGenNG' $userBackup
    }
}

$original=ReadText $settings
$values=ParseObject $original
if ($Action -eq 'Install') {
    if (!(Test-Path -LiteralPath (Join-Path $bin 'BeamNG.drive.x64.exe') -PathType Leaf)) {
        throw 'Extract FrameGenNG-OptiFG as a folder next to Bin64, or pass -GameRoot.'
    }
    $layout=MakeLayout
    $js=MakeConditions
    $manifest=ParseObject (ReadText (Join-Path $packageRoot 'hashes.json'))
    $sources=@{}
    foreach ($id in $files.Keys) {
        $sources[$id]=$id
        if ($id -in @('layout','conditions')) { continue }
        if ((HashFile (Join-Path $payload $sources[$id])) -ne $manifest[$sources[$id]]) { throw "Invalid package file $id" }
    }
    $stamp=(Get-Date -Format 'yyyyMMdd-HHmmss')+'-'+[guid]::NewGuid().ToString('N').Substring(0,8)
    $userBackup=Join-Path $user "OptiFG-backups/$stamp"
    $gameBackup=Join-Path $game "OptiFG-backups/$stamp"
    $plan=New-Object 'System.Collections.Generic.List[object]'
    $moved=New-Object 'System.Collections.Generic.List[object]'
    Plan-PreviousInstall
    $new=$original
    foreach ($control in @($timingKey,$previewKey)) {
        if (!$values.ContainsKey($control)) { continue }
        $rx=[regex]('"'+$control+'"\s*:\s*(?:"[12]"|[12](?:\.0+)?)(?=\s*[,}])')
        if ($control -eq $timingKey) { $rx=[regex]($rx.ToString().Replace('[12]','[1-5]')) }
        $occ=$rx.Matches($new)
        if ($occ.Count -ne 1) { throw "Cannot safely remove the modified $control setting." }
        $before=$new.Substring(0,$occ[0].Index)
        $after=$new.Substring($occ[0].Index+$occ[0].Length)
        if ($after -match '^\s*,') { $after=$after -replace '^\s*,','' }
        else { $before=$before -replace ',(\s*)$','$1' }
        $new=$before+$after
    }
    foreach ($control in @($key,$counterKey)) {
        $current=ParseObject $new
        if (!$current.ContainsKey($control)) {
            $first=$new.IndexOf('{')+1
            if ($first -lt 1) { throw 'Invalid settings object.' }
            $seed='"'+$control+'":1'
            if ($current.Count -gt 0) { $seed+=',' }
            $new=$new.Insert($first,$seed)
        } elseif ($current[$control] -notin @(1,2)) {
            $current[$control]=1
            $new=SerializeObject $current
        }
    }
    $null=ParseObject $new
    $created=New-Object 'System.Collections.Generic.List[string]'
    $hashes=@{}
    $copyStarted=$false
    try {
        if ($plan.Count -gt 0 -or $values.ContainsKey($key) -or $values.ContainsKey($counterKey)) {
            $null=[IO.Directory]::CreateDirectory($userBackup)
            [IO.File]::Copy($settings,(Join-Path $userBackup 'settings.json'),$false)
            Write-Host "Previous user files backed up under $userBackup"
            foreach ($item in $plan) {
                Move-PreviousItem $item $false
                $moved.Add($item)
            }
            if ([IO.Directory]::Exists($gameBackup)) { Write-Host "Previous game files backed up under $gameBackup" }
        }
        $copyStarted=$true
        $null=[IO.Directory]::CreateDirectory($controlDir)
        foreach ($id in $files.Keys) {
            $dest=$files[$id]
            $null=[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))
            if ($id -eq 'layout') { NewText $dest $layout }
            elseif ($id -eq 'conditions') { NewText $dest $js }
            else { [IO.File]::Copy((Join-Path $payload $sources[$id]),$dest,$false) }
            $created.Add($dest)
            $hashes[$id]=HashFile $dest
            if ($manifest.ContainsKey($id) -and $hashes[$id] -ne $manifest[$sources[$id]]) { throw "Copy failed for $id" }
        }
        NewText $state (SerializeObject @{game=$game;hashes=$hashes;version=1})
        $created.Add($state)
        if ($new -cne $original) { SaveSettings $original $new }
    } catch {
        $failure=$_.Exception.Message
        $issues=New-Object 'System.Collections.Generic.List[string]'
        foreach ($file in $created) {
            try { [IO.File]::Delete($file) } catch { $issues.Add($_.Exception.Message) }
        }
        if ($copyStarted) {
            try { RemoveEmptyFolders } catch { $issues.Add($_.Exception.Message) }
        }
        for ($i=$moved.Count-1;$i -ge 0;$i--) {
            try { Move-PreviousItem $moved[$i] $true } catch { $issues.Add($_.Exception.Message) }
        }
        if ($issues.Count) {
            throw "$failure Rollback incomplete. Check $userBackup and $gameBackup. $($issues -join ' | ')"
        }
        throw "Install failed. Previous files restored. $failure"
    }
    Write-Host 'Installed. In DX12 Graphics, choose FSR 3 and Frame Generation 2x. The FPS counter is optional.'
} else {
    if (![IO.File]::Exists($state)) { throw "No OptiFG installation record at $state" }
    $record=ParseObject (ReadText $state)
    if ($record['version'] -ne 1 -or $record['game'] -ne $game) { throw 'Installation record belongs to a different game folder or version.' }
    $preserve=@()
    foreach ($id in $files.Keys) {
        $path=$files[$id]
        if ([IO.File]::Exists($path) -and (HashFile $path) -ne $record['hashes'][$id]) { $preserve+=$path }
    }
    if ($preserve.Count) { throw ("Modified files preserved. Move these files before retrying uninstall:`n"+($preserve -join "`n")) }
    $new=$original
    foreach ($control in @($timingKey,$previewKey,$counterKey,$key)) {
        if (!$values.ContainsKey($control)) { continue }
        $rx=[regex]('"'+$control+'"\s*:\s*(?:"[12]"|[12](?:\.0+)?)(?=\s*[,}])')
        if ($control -eq $timingKey) { $rx=[regex]($rx.ToString().Replace('[12]','[1-5]')) }
        $occ=$rx.Matches($new)
        if ($occ.Count -ne 1) { throw "Cannot safely remove the modified $control setting." }
        $before=$new.Substring(0,$occ[0].Index)
        $after=$new.Substring($occ[0].Index+$occ[0].Length)
        if ($after -match '^\s*,') { $after=$after -replace '^\s*,','' }
        else { $before=$before -replace ',(\s*)$','$1' }
        $new=$before+$after
    }
    if ($new -cne $original) { SaveSettings $original $new }
    foreach ($name in @('optifg31.tmp','optifg31.fps')) {
        $tempPath=Join-Path $user "temp/$name"
        if ([IO.File]::Exists($tempPath) -and (ReadText $tempPath) -match '^(FrameGenNG-FPS-1|[0-9]+\|[0-9A-F]{16})\s*$') {
            [IO.File]::Delete($tempPath)
        }
    }
    [IO.File]::Delete($files['Bin64/dxgi.dll'])
    foreach ($path in $files.Values) { [IO.File]::Delete($path) }
    if ([IO.File]::Exists($meterFile) -and (ReadText $meterFile) -match '^1\s*$') { [IO.File]::Delete($meterFile) }
    if ([IO.File]::Exists($channel)) {
        if ((ReadText $channel) -match '^\{"BeamNGFrameGenerationEnabled":(true|false),"BeamNGFrameGenerationMultiplier":2,"GraphicAntialiasType":"(off|fsr3)"\}\s*$') {
            [IO.File]::Delete($channel)
        } else { Write-Warning "Preserved unexpected content in $channel" }
    }
    if ([IO.File]::Exists($exitFile) -and (ReadText $exitFile) -match '^1\s*$') { [IO.File]::Delete($exitFile) }
    try { if ([IO.Directory]::Exists($controlDir)) { [IO.Directory]::Delete($controlDir,$false) } } catch [IO.IOException] {}
    RemoveEmptyFolders
    [IO.File]::Delete($state)
    Write-Host 'Uninstalled. Other BeamNG settings were preserved.'
}
