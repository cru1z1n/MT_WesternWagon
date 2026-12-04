[CmdletBinding()]
param(
    [string]$DayZTools = 'D:\games\steamapps\common\DayZ Tools',
    [string]$Output
)

$ErrorActionPreference = 'Stop'
$workspace = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
$source = Join-Path $workspace 'MT_WesternWagon'
if (!$Output) { $Output = Join-Path $workspace 'outputs\MT_WesternWagon\rein-animation\@MT_WesternWagon' }
$toolsBin = Join-Path (Resolve-Path -LiteralPath $DayZTools).Path 'Bin'
$binarize = Join-Path $toolsBin 'Binarize'
$scratch = Join-Path ([IO.Path]::GetTempPath()) ('MTWesternWagon-' + [guid]::NewGuid().ToString('N'))
$project = Join-Path $scratch 'project'
$prefix = 'AMTMods\MT_WesternWagon'
$stage = Join-Path $project $prefix
$compiled = Join-Path $scratch 'compiled'
$compiledData = Join-Path $compiled "$prefix\data"
$built = Join-Path $scratch 'addons'
$cache = Join-Path $scratch 'pack-cache'
New-Item -ItemType Directory -Path $stage,$compiledData,$built,$cache | Out-Null
Copy-Item -LiteralPath "$source\data", "$source\scripts" -Destination $stage -Recurse
Copy-Item -LiteralPath "$source\config.cpp" -Destination $stage

$graph = Join-Path $source 'anims\player_main'
$profile = Join-Path $graph 'player_main.asi'
$profileContent = Get-Content -LiteralPath $profile -Raw
$clipBindings = [regex]::Matches($profileContent, 'AMTMods/MT_WesternWagon/anims/clips/(?<name>[A-Za-z0-9_]+\.anm)')
if (!$profileContent.Contains('Vehicle.MTWW_Wagon.') -or !$clipBindings.Count) { throw 'The player graph is missing its wagon animation sources.' }
$animationStage = Join-Path $stage 'anims\clips'
New-Item -ItemType Directory -Path $animationStage -Force | Out-Null
foreach ($name in ($clipBindings | ForEach-Object { $_.Groups['name'].Value } | Sort-Object -Unique)) {
    $clip = Join-Path $source "anims\clips\$name"
    $bytes = [IO.File]::ReadAllBytes($clip)
    if ($bytes.Length -le 16 -or [Text.Encoding]::ASCII.GetString($bytes, 0, 4) -ne 'FORM' -or
        [Text.Encoding]::ASCII.GetString($bytes, 8, 8) -ne 'ANIMSET6') {
        throw "The rider profile requires a Workbench-compiled animation for $name."
    }
    Copy-Item -LiteralPath $clip -Destination $animationStage
}

$models = @('western_wagon.p3d', 'western_front_truck.p3d', 'western_wheel_fl.p3d', 'western_wheel_fr.p3d',
    'western_wheel_rl.p3d', 'western_wheel_rr.p3d', 'western_harness.p3d', 'western_line.p3d', 'western_trace.p3d')
foreach ($name in $models) {
    if (!(Test-Path -LiteralPath "$stage\data\$name" -PathType Leaf)) { throw "Missing wagon model $name" }
}
$arguments = @('-noLogs', '-targetBonesInterval=56', '-maxProcesses=1', '-always', '-silent',
    "`"-addon=$project`"", "`"-textures=$compiled`"", "`"-binpath=$binarize`"",
    "`"$stage\data`"", "`"$compiledData`"")
$native = Start-Process -FilePath "$binarize\binarize.exe" -ArgumentList $arguments -WorkingDirectory $project `
    -WindowStyle Hidden -PassThru -Wait -RedirectStandardOutput "$scratch\binarize.log" -RedirectStandardError "$scratch\binarize.err"
if ($native.ExitCode -ne 0) { throw "Binarize failed with exit $($native.ExitCode). Logs are in $scratch" }
foreach ($name in $models) {
    $model = Join-Path $compiledData $name
    if (!(Test-Path -LiteralPath $model -PathType Leaf)) { throw "Binarize did not emit $name. Logs are in $scratch" }
    $bytes = [IO.File]::ReadAllBytes($model)
    if ($bytes.Length -lt 4 -or [Text.Encoding]::ASCII.GetString($bytes, 0, 4) -ne 'ODOL') {
        throw "Binarize did not produce a native model for $name. Logs are in $scratch"
    }
    Copy-Item -LiteralPath $model -Destination "$stage\data\$name" -Force
}

function Pack-WagonAddon([string]$sourceDir, [string]$addonPrefix, [string]$packCache, [string]$name) {
    $arguments = @("`"$sourceDir`"", "`"$built`"", "-prefix=$addonPrefix", "`"-project=$project`"", "`"-temp=$packCache`"",
        "`"-toolsDirectory=$DayZTools`"", '-packonly')
    $pack = Start-Process -FilePath "$toolsBin\AddonBuilder\AddonBuilder.exe" -ArgumentList $arguments `
        -WorkingDirectory $project -WindowStyle Hidden -PassThru -Wait
    $addon = Join-Path $built "$name.pbo"
    if ($pack.ExitCode -ne 0 -or !(Test-Path -LiteralPath $addon -PathType Leaf)) {
        throw "Packing $name failed. Logs are in $scratch and $toolsBin\Logs."
    }
    return $addon
}

$addonsToSign = @(Pack-WagonAddon $stage $prefix $cache 'MT_WesternWagon')
$graphStage = Join-Path $project 'MT_WesternWagon_AnimGraph'
Copy-Item -LiteralPath $graph -Destination $graphStage -Recurse
$addonsToSign += Pack-WagonAddon $graphStage 'DZ\anims\workspaces\player\player_main' (Join-Path $scratch 'graph-cache') 'MT_WesternWagon_AnimGraph'

$keyDir = Join-Path $env:LOCALAPPDATA 'MTWesternWagonSigning'
$keyName = 'MT_WesternWagon_v1'
New-Item -ItemType Directory -Path $keyDir -Force | Out-Null
$publicKey = Join-Path $keyDir "$keyName.bikey"
$privateKey = Join-Path $keyDir "$keyName.biprivatekey"
if (!(Test-Path -LiteralPath $privateKey)) {
    if (Test-Path -LiteralPath $publicKey) { throw 'Found a public key without the matching private key.' }
    $key = Start-Process -FilePath "$toolsBin\DsUtils\DSCreateKey.exe" -ArgumentList $keyName `
        -WorkingDirectory $keyDir -WindowStyle Hidden -PassThru -Wait
    if ($key.ExitCode -ne 0) { throw 'Could not create the wagon signing key.' }
}
$addons = Join-Path $Output 'Addons'
$keys = Join-Path $Output 'keys'
New-Item -ItemType Directory -Path $addons,$keys -Force | Out-Null
foreach ($addon in $addonsToSign) {
    $signature = "$addon.$keyName.bisign"
    $sign = Start-Process -FilePath "$toolsBin\DsUtils\DSSignFile.exe" -ArgumentList @("`"$privateKey`"", "`"$addon`"") `
        -WorkingDirectory $scratch -WindowStyle Hidden -PassThru -Wait
    if ($sign.ExitCode -ne 0 -or !(Test-Path -LiteralPath $signature -PathType Leaf)) { throw "Could not sign $addon." }
    Copy-Item -LiteralPath $addon,$signature -Destination $addons -Force
    Get-FileHash -LiteralPath (Join-Path $addons (Split-Path $addon -Leaf))
}
Copy-Item -LiteralPath $publicKey -Destination $keys -Force
Copy-Item -LiteralPath "$source\README.md" -Destination $Output -Force
Write-Output "Build logs: $scratch"
