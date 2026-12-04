[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('HorseProbe', 'Server', 'Client', 'Stop')][string]$Mode,
    [string]$Mod = "$PSScriptRoot\..\..\outputs\MT_WesternWagon\prototype\@MT_WesternWagon",
    [string]$Game = 'D:\games\steamapps\common\DayZ',
    [ValidateRange(1024, 65529)][int]$Port = 39765,
    [ValidatePattern('^\d{17}$')][string]$AdminSteamId,
    [switch]$WithCOT,
    [switch]$DriveSmoke,
    [switch]$SeatSmoke,
    [switch]$HeadlessDriveSmoke,
    [switch]$GallopSmoke,
    [switch]$HorseLedSmoke,
    [switch]$MirrorHorseLedSmoke,
    [switch]$SlopeSmoke,
    [switch]$TraceMotion,
    [switch]$TraceTowBlock,
    [switch]$ReinPoseProbe,
    [switch]$ExerciseReinPose,
    [switch]$MovingReinPose,
    [switch]$ReinFilm,
    [switch]$NoWagonFixture,
    [switch]$UseServerModCache,
    [switch]$RetailServer,
    [switch]$AllowRetailBuildMismatch,
    [string]$LabRoot = "$env:LOCALAPPDATA\MTWesternWagon-Diag"
)

$ErrorActionPreference = 'Stop'
if ($GallopSmoke) {
    if ($Mode -ne 'Server' -or $DriveSmoke -or $SeatSmoke -or $HorseLedSmoke -or $SlopeSmoke -or $MovingReinPose -or $ExerciseReinPose -or $NoWagonFixture) {
        throw 'GallopSmoke requires an isolated flat dedicated wagon fixture without another control replay.'
    }
    $HeadlessDriveSmoke = $true
}
if ($ReinFilm -and !$MovingReinPose) { throw 'ReinFilm requires MovingReinPose.' }
if ($MovingReinPose) {
    if ($ExerciseReinPose -or $DriveSmoke -or $HeadlessDriveSmoke -or $HorseLedSmoke -or $SlopeSmoke -or $NoWagonFixture) {
        throw 'MovingReinPose requires an isolated flat wagon with one connected driver and no competing smoke replay.'
    }
    $SeatSmoke = $true
}
if ($ExerciseReinPose -or $MovingReinPose) { $ReinPoseProbe = $true }
if ($HorseLedSmoke -and ($Mode -ne 'Server' -or $DriveSmoke -or $SeatSmoke -or $SlopeSmoke -or $NoWagonFixture)) {
    throw 'HorseLedSmoke requires an isolated flat wagon server without client or slope smoke.'
}
if ($MirrorHorseLedSmoke -and !$HorseLedSmoke) { throw 'MirrorHorseLedSmoke requires HorseLedSmoke.' }
if ($ReinPoseProbe -and $Mode -ne 'Server') { throw 'Stage ReinPoseProbe on a new isolated wagon server.' }
$diagnostic = 'DayZDiag_x64.exe'
$queryPort = $Port + 3
$statePath = Join-Path $LabRoot "session-$Port.json"
$common = @('-noSplash', '-noPause', '-silentMode', '-noCrashDialog', '-dologs')

function Initialize-Engine([string]$Destination, [string]$Source, [string]$Executable) {
    New-Item -ItemType Directory -Path $Destination -Force | Out-Null
    foreach ($name in @($Executable, 'dayz.gproj', 'DayZSetting.xml', 'steam_appid.txt', 'steam_api64.dll', 'amd_ags_x64.dll')) {
        $file = Join-Path $Source $name
        if (Test-Path -LiteralPath $file -PathType Leaf) {
            Copy-Item -LiteralPath $file -Destination $Destination
        }
    }
    $steamRuntime = Join-Path (Split-Path $Game -Parent) 'DayZServer'
    foreach ($name in @('steamclient64.dll', 'tier0_s64.dll', 'vstdlib_s64.dll')) {
        $file = Join-Path $steamRuntime $name
        if (Test-Path -LiteralPath $file -PathType Leaf) {
            Copy-Item -LiteralPath $file -Destination $Destination
        }
    }
    foreach ($name in @('addons', 'bliss', 'dta', 'MainMenu.Enoch', 'nasdara', 'sakhal', 'SCClient', 'video')) {
        $file = Join-Path $Source $name
        $target = Join-Path $Destination $name
        if ((Test-Path -LiteralPath $file -PathType Container) -and !(Test-Path -LiteralPath $target)) {
            New-Item -ItemType Junction -Path $target -Target $file | Out-Null
        }
    }
}

if ($Mode -in @('Client', 'Stop')) {
    if (!(Test-Path -LiteralPath $statePath -PathType Leaf)) { throw "No wagon session on port $Port." }
    $session = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
    $serverBinary = $diagnostic
    $clientBinary = $diagnostic
    if ($session.RetailServer) {
        $serverBinary = 'DayZServer_x64.exe'
        $clientBinary = 'DayZ_x64.exe'
    }
    $serverExe = Join-Path $session.Root "server\$serverBinary"
    $clientExe = Join-Path $session.Root "client\$clientBinary"
    if ($Mode -eq 'Stop') {
        $labPath = [IO.Path]::GetFullPath($LabRoot).TrimEnd('\') + '\'
        if (!([IO.Path]::GetFullPath($session.Root).StartsWith($labPath, [StringComparison]::OrdinalIgnoreCase))) {
            throw 'The recorded run is outside this wagon lab.'
        }
        Get-Process -Name 'DayZDiag_x64', 'DayZServer_x64' -ErrorAction SilentlyContinue |
            Where-Object Path -In @($serverExe, $clientExe) | Stop-Process
        return
    }

    if (!(Get-Process -Id $session.Pid -ErrorAction SilentlyContinue | Where-Object Path -EQ $serverExe)) {
        throw 'The recorded wagon server has stopped.'
    }
    $socket = Get-NetUDPEndpoint -LocalAddress 127.0.0.1 -LocalPort $Port -ErrorAction SilentlyContinue |
        Where-Object OwningProcess -EQ $session.Pid
    if (!$socket) { throw 'The wagon server has not opened its loopback port yet.' }
    $visible = Get-Process -Name 'DayZDiag_x64', 'DayZ_x64' -ErrorAction SilentlyContinue | Where-Object MainWindowHandle -NE 0
    if ($visible) { throw 'Close or finish the other DayZ client before opening the wagon playtest.' }
    if ($session.ModHash) {
        $stagedPbo = Join-Path $session.Root '@MT_WesternWagon\Addons\MT_WesternWagon.pbo'
        if ((Get-FileHash -LiteralPath $stagedPbo -Algorithm SHA256).Hash -ne $session.ModHash) {
            throw 'The staged wagon PBO changed since the server was launched.'
        }
    }
    if ($session.GraphHash) {
        $stagedGraph = Join-Path $session.Root '@MT_WesternWagon\Addons\MT_WesternWagon_AnimGraph.pbo'
        if ((Get-FileHash -LiteralPath $stagedGraph -Algorithm SHA256).Hash -ne $session.GraphHash) {
            throw 'The staged wagon animation graph changed since the server was launched.'
        }
    }

    $Game = $session.Game
    $client = Join-Path $session.Root 'client'
    $clientProfile = Join-Path $session.Root 'client-profile'
    New-Item -ItemType Directory -Path $clientProfile -Force | Out-Null
    $windowSize = @('-x=960', '-y=640')
    if ($session.ReinFilm) { $windowSize = @('-x=1280', '-y=800') }
    $arguments = @("`"-mod=$($session.Modules -join ';')`"", "`"-profiles=$clientProfile`"", '-name=Mark', "-connect=127.0.0.1:${Port}:${queryPort}", '-window', '-noPauseGame', '-limitFPS=60') + $windowSize + $common
    $launchExe = $clientExe
    if ($session.RetailServer) {
        $client = $Game
        $launchExe = Join-Path $Game 'DayZ_BE.exe'
    }
    else { Initialize-Engine $client $Game $clientBinary }
    $process = Start-Process -FilePath $launchExe -WorkingDirectory $client -ArgumentList $arguments -WindowStyle Normal -PassThru
    [pscustomobject]@{ Pid = $process.Id; Profile = $clientProfile; Port = $Port } | ConvertTo-Json
    return
}

$Game = (Resolve-Path -LiteralPath $Game).Path
if (!(Test-Path -LiteralPath "$Game\$diagnostic" -PathType Leaf)) { throw "Missing DayZ Diagnostic in $Game." }
if (Get-NetUDPEndpoint -LocalPort $Port, ($Port + 2), $queryPort, ($Port + 6) -ErrorAction SilentlyContinue) {
    throw "A DayZ port at or near $Port is already in use."
}
if (Test-Path -LiteralPath $statePath -PathType Leaf) {
    $previous = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
    $previousExe = $previous.ServerExe
    if (!$previousExe) { $previousExe = Join-Path $previous.Root "server\$diagnostic" }
    if (Get-Process -Id $previous.Pid -ErrorAction SilentlyContinue | Where-Object Path -EQ $previousExe) {
        throw "A wagon session on port $Port is still running."
    }
}

$workshop = Join-Path (Split-Path (Split-Path $Game -Parent) -Parent) 'workshop\content\221100'
$serverCache = Join-Path (Split-Path $Game -Parent) 'DayZServer'
$cf = Join-Path $workshop '1559212036'
$animations = Join-Path $workshop '2918418331'
$horse = Join-Path $workshop '3295021220'
if ($UseServerModCache) {
    $animations = Join-Path $serverCache '@Survivor_Animations'
    $horse = Join-Path $serverCache '@DayZ_Horse'
}
$modules = @($cf, $animations, $horse)
if ($WithCOT) {
    if (!$AdminSteamId) { throw 'Supply -AdminSteamId to give your account admin access in the isolated COT profile.' }
    $modules = @($cf, (Join-Path $workshop '1564026768'), $animations, $horse)
}
foreach ($dependency in $modules) {
    if (!(Get-ChildItem -LiteralPath "$dependency\Addons" -Filter '*.pbo' -File -ErrorAction SilentlyContinue)) {
        throw "A required Workshop mod is missing its packed Addons at $dependency."
    }
}
if ($Mode -eq 'Server') {
    $Mod = (Resolve-Path -LiteralPath $Mod).Path
    if (!(Test-Path -LiteralPath "$Mod\Addons\MT_WesternWagon.pbo" -PathType Leaf)) {
        throw "Missing the built wagon PBO in $Mod."
    }
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$run = Join-Path ([IO.Path]::GetFullPath($LabRoot)) "$Mode-$Port-$stamp"
$server = Join-Path $run 'server'
$profile = Join-Path $run 'server-profile'
$serverSource = $Game
$serverBinary = $diagnostic
if ($RetailServer) {
    $serverSource = $serverCache
    $serverBinary = 'DayZServer_x64.exe'
}
Initialize-Engine $server $serverSource $serverBinary
New-Item -ItemType Directory -Path $profile -Force | Out-Null
if ($RetailServer) {
    $battleye = Join-Path $server 'battleye'
    New-Item -ItemType Directory -Path $battleye -Force | Out-Null
    Copy-Item -LiteralPath "$serverSource\battleye\BEServer_x64.dll" -Destination $battleye
}
$frozenHash = $null
$frozenGraphHash = $null
if ($Mode -eq 'Server') {
    $staged = Join-Path $run '@MT_WesternWagon'
    $wantedHash = (Get-FileHash -LiteralPath "$Mod\Addons\MT_WesternWagon.pbo" -Algorithm SHA256).Hash
    $sourceGraph = Join-Path $Mod 'Addons\MT_WesternWagon_AnimGraph.pbo'
    $wantedGraphHash = $null
    if (Test-Path -LiteralPath $sourceGraph -PathType Leaf) {
        $wantedGraphHash = (Get-FileHash -LiteralPath $sourceGraph -Algorithm SHA256).Hash
    }
    Copy-Item -LiteralPath $Mod -Destination $staged -Recurse
    $frozenHash = (Get-FileHash -LiteralPath "$staged\Addons\MT_WesternWagon.pbo" -Algorithm SHA256).Hash
    if ($frozenHash -ne $wantedHash) { throw 'The wagon PBO changed during staging.' }
    if ($wantedGraphHash) {
        $frozenGraphHash = (Get-FileHash -LiteralPath "$staged\Addons\MT_WesternWagon_AnimGraph.pbo" -Algorithm SHA256).Hash
        if ($frozenGraphHash -ne $wantedGraphHash) { throw 'The wagon animation graph changed during staging.' }
    }
    $modules += $staged
}
if ($ReinPoseProbe) {
    $probe = Join-Path $run '@MT_WesternWagonReinPoseProbe'
    $probeAddons = Join-Path $probe 'Addons'
    $probeCache = Join-Path $run 'rein-pose-pack-cache'
    New-Item -ItemType Directory -Path $probeAddons,$probeCache | Out-Null
    $probeSource = Join-Path $PSScriptRoot 'ReinPoseProbe'
    $probeProject = $PSScriptRoot
    if ($ExerciseReinPose -or $MovingReinPose) {
        $probeProject = Join-Path $run 'rein-pose-source'
        New-Item -ItemType Directory -Path $probeProject | Out-Null
        Copy-Item -LiteralPath $probeSource -Destination $probeProject -Recurse
        $probeSource = Join-Path $probeProject 'ReinPoseProbe'
        $probeScript = Join-Path $probeSource 'scripts\4_World\ReinPoseProbe.c'
        $exerciseSource = 'ReinPoseExercise.c'
        if ($MovingReinPose) { $exerciseSource = 'ReinPoseMovingExercise.c' }
        Add-Content -LiteralPath $probeScript -Value (Get-Content -LiteralPath "$PSScriptRoot\$exerciseSource" -Raw) -Encoding ascii
        if ($ReinFilm) {
            Add-Content -LiteralPath $probeScript -Value (Get-Content -LiteralPath "$PSScriptRoot\ReinFilmCamera.c" -Raw) -Encoding ascii
        }
    }
    $dayzTools = Join-Path (Split-Path $Game -Parent) 'DayZ Tools'
    $builder = Join-Path $dayzTools 'Bin\AddonBuilder\AddonBuilder.exe'
    $probeArguments = @("`"$probeSource`"", "`"$probeAddons`"", '-prefix=AMTTests\WesternWagonReinPoseProbe',
        "`"-project=$probeProject`"", "`"-temp=$probeCache`"", "`"-toolsDirectory=$dayzTools`"", '-packonly')
    $pack = Start-Process -FilePath $builder -ArgumentList $probeArguments -WindowStyle Hidden -PassThru -Wait
    if ($pack.ExitCode -ne 0 -or !(Test-Path -LiteralPath "$probeAddons\ReinPoseProbe.pbo" -PathType Leaf)) {
        throw 'The isolated rein pose probe did not pack.'
    }
    $modules += $probe
}
if ($WithCOT) {
    $players = Join-Path $profile 'PermissionsFramework\Players'
    New-Item -ItemType Directory -Path $players -Force | Out-Null
    @{ Roles = @('everyone', 'admin'); NameRestrictions = @{} } | ConvertTo-Json |
        Set-Content -LiteralPath (Join-Path $players "$AdminSteamId.json") -Encoding ascii
}

$missionName = 'WesternWagonLab.ChernarusPlus'
$mission = Join-Path $server "mpmissions\$missionName"
$vanilla = Join-Path $Game 'mpmissions\dayzOffline.chernarusplus'
New-Item -ItemType Directory -Path $mission -Force | Out-Null
Get-ChildItem -LiteralPath $vanilla | Where-Object Name -NotLike 'storage*' | Copy-Item -Destination $mission -Recurse
$missionSource = 'init.c'
if ($Mode -eq 'HorseProbe') { $missionSource = 'horse-probe.c' }
Copy-Item -LiteralPath "$PSScriptRoot\$missionSource" -Destination "$mission\init.c"
if (($DriveSmoke -or $SeatSmoke) -and $Mode -eq 'Server') {
    $init = Get-Content -LiteralPath "$mission\init.c" -Raw
    $init.Replace('const bool MTWW_RunDriveSmoke = false;', 'const bool MTWW_RunDriveSmoke = true;') |
        Set-Content -LiteralPath "$mission\init.c" -Encoding ascii
}
if ($SeatSmoke -and $Mode -eq 'Server') {
    $init = Get-Content -LiteralPath "$mission\init.c" -Raw
    $startReplay = 'GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(SmokeDrive, 100, true);'
    $manualReady = 'Print("[WesternWagonLab] manual controls READY");'
    $init.Replace($startReplay, $manualReady) |
        Set-Content -LiteralPath "$mission\init.c" -Encoding ascii
}
if ($DriveSmoke -and $Mode -eq 'HorseProbe') {
    $init = Get-Content -LiteralPath "$mission\init.c" -Raw
    $init.Replace('const bool MTWW_RunHorseProbeClient = false;', 'const bool MTWW_RunHorseProbeClient = true;') |
        Set-Content -LiteralPath "$mission\init.c" -Encoding ascii
}
if (($HeadlessDriveSmoke -or $HorseLedSmoke -or $SlopeSmoke) -and $Mode -eq 'Server') {
    $init = Get-Content -LiteralPath "$mission\init.c" -Raw
    $init = $init.Replace('const bool MTWW_RunHeadlessSmoke = false;', 'const bool MTWW_RunHeadlessSmoke = true;')
    if ($HorseLedSmoke) { $init = $init.Replace('const bool MTWW_RunHorseLedSmoke = false;', 'const bool MTWW_RunHorseLedSmoke = true;') }
    if ($MirrorHorseLedSmoke) { $init = $init.Replace('const bool MTWW_RunHorseLedMirror = false;', 'const bool MTWW_RunHorseLedMirror = true;') }
    if ($SlopeSmoke) { $init = $init.Replace('const bool MTWW_RunSlopeSmoke = false;', 'const bool MTWW_RunSlopeSmoke = true;') }
    $init | Set-Content -LiteralPath "$mission\init.c" -Encoding ascii
}
if ($GallopSmoke) {
    $missionInit = Join-Path $mission 'init.c'
    $init = Get-Content -LiteralPath $missionInit -Raw
    $state = 'protected ref MTWWGallopSmoke m_GallopSmoke;'
    $start = @'
if (GetGame().IsDedicatedServer())
        {
            m_GallopSmoke = new MTWWGallopSmoke(m_Wagon, m_Horse, m_Driver, m_TestCargo);
            m_GallopSmoke.Start();
            return;
        }
'@
    $smoke = Get-Content -LiteralPath "$PSScriptRoot\GallopSmokeMission.c" -Raw
    $init = $init.Replace('// Optional gallop smoke state.', $state).Replace('// Optional gallop smoke start.', $start)
    ($init + "`r`n" + $smoke) | Set-Content -LiteralPath $missionInit -Encoding ascii
}
if ($TraceTowBlock -and $Mode -eq 'Server') {
    $init = Get-Content -LiteralPath "$mission\init.c" -Raw
    $details = 'Print("[WesternWagonLab] tow block reason=" + m_Wagon.MTWW_GetTowBlockReason());'
    $init.Replace('// Optional tow block trace.', $details) | Set-Content -LiteralPath "$mission\init.c" -Encoding ascii
}
if ($TraceMotion -and $Mode -eq 'Server') {
    $init = Get-Content -LiteralPath "$mission\init.c" -Raw
    $init.Replace('const bool MTWW_RunMotionTrace = false;', 'const bool MTWW_RunMotionTrace = true;') |
        Set-Content -LiteralPath "$mission\init.c" -Encoding ascii
}
if ($ReinPoseProbe) {
    $init = Get-Content -LiteralPath "$mission\init.c" -Raw
    $init.Replace('const bool MTWW_RunReinPoseTrace = false;', 'const bool MTWW_RunReinPoseTrace = true;') |
        Set-Content -LiteralPath "$mission\init.c" -Encoding ascii
}
if ($NoWagonFixture -and $Mode -eq 'Server') {
    $init = Get-Content -LiteralPath "$mission\init.c" -Raw
    $init.Replace('const bool MTWW_RunWithoutWagon = false;', 'const bool MTWW_RunWithoutWagon = true;') |
        Set-Content -LiteralPath "$mission\init.c" -Encoding ascii
}

$config = 'wagon-lab.cfg'
$sameBuild = 1
if ($RetailServer -and $AllowRetailBuildMismatch) { $sameBuild = 0 }
@"
hostname = "Western Wagon isolated playtest";
maxPlayers = 2;
verifySignatures = 0;
BattlEye = 0;
forceSameBuild = $sameBuild;
steamPort = $($Port + 6);
steamQueryPort = $queryPort;
instanceId = $($Port + 1);
disableRespawnDialog = 1;
serverTime = "2026/06/21/12/30";
serverTimeAcceleration = 1;
class Missions { class DayZ { template = "$missionName"; }; };
"@ | Set-Content -LiteralPath "$server\$config" -Encoding ascii

$arguments = @("`"-mod=$($modules -join ';')`"", '-server', "-config=$config", '-ip=127.0.0.1', "-port=$Port", "`"-profiles=$profile`"", '-adminlog', '-limitFPS=60') + $common
if ($RetailServer) { $arguments += "`"-BEpath=$battleye`"" }
$serverExe = Join-Path $server $serverBinary
$process = Start-Process -FilePath $serverExe -WorkingDirectory $server -ArgumentList $arguments -WindowStyle Hidden -PassThru
$session = [pscustomobject]@{
    Pid = $process.Id
    Root = $run
    Profile = $profile
    Game = $Game
    Port = $Port
    Modules = $modules
    ServerExe = $serverExe
    RetailServer = $RetailServer.IsPresent
    ReinFilm = $ReinFilm.IsPresent
    ModHash = $frozenHash
    GraphHash = $frozenGraphHash
}
$session | ConvertTo-Json | Set-Content -LiteralPath $statePath
$session | ConvertTo-Json
