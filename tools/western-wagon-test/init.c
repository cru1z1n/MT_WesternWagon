const bool MTWW_RunDriveSmoke = false;
const bool MTWW_RunMotionTrace = false;
const bool MTWW_RunReinPoseTrace = false;
const bool MTWW_RunHeadlessSmoke = false;
const bool MTWW_RunHorseLedSmoke = false;
const bool MTWW_RunHorseLedMirror = false;
const bool MTWW_RunSlopeSmoke = false;
const bool MTWW_RunWithoutWagon = false;

enum MTWWHorseLedPhase
{
    SETTLE = 20,
    START_STRAIGHT,
    MOVING_TURN,
    BRAKE,
    REVERSE,
    LEASE_DRIVE,
    LEASE_BRAKE,
    LEASE_STOPPED,
    STATIONARY_TURN,
    EXIT_SETTLE
};

void main()
{
    if (!MTWW_RunHeadlessSmoke)
    {
        Hive hive = CreateHive();
        if (hive)
            hive.InitOffline();
    }
    GetGame().GetWorld().SetDate(2026, 6, 21, 12, 30);
    Weather weather = GetGame().GetWeather();
    weather.MissionWeather(true);
    weather.GetOvercast().Set(0.12, 0, 1800);
    weather.GetFog().Set(0, 0, 1800);
    weather.GetRain().Set(0, 0, 1800);
}

class MTWWPlaytest : MissionServer
{
    // Optional gallop smoke state.
    protected vector m_WagonStart = "4338 0 10167";
    protected vector m_StartDirection = "0 0 1";
    protected MT_WesternWagon m_Wagon;
    protected Horse_Base m_Horse;
    protected PlayerBase m_Driver;
    protected EntityAI m_TestCargo;
    protected int m_Phase;
    protected int m_PhaseAt;
    protected vector m_WagonBefore;
    protected vector m_WagonDirection;
    protected vector m_HorseBefore;
    protected vector m_HorseDirection;
    protected float m_WalkDistance;
    protected float m_TrotDistance;
    protected float m_TurnDegrees;
    protected float m_HorseWalkDistance;
    protected float m_HorseTrotDistance;
    protected float m_ReverseDistance;
    protected float m_HorseReverseDistance;
    protected float m_Descent;
    protected float m_PeakYawLead;
    protected int m_FirstHorseYaw;
    protected int m_FirstWagonYaw;
    protected int m_HorseLedSteer;
    protected bool m_TowHeld;
    protected bool m_MovingTurnPassed;
    protected bool m_StationaryTurnPassed;
    protected bool m_ReversePassed;
    protected bool m_LeaseDriveMoved;
    protected bool m_LeaseStopped;
    protected float m_MaxTowSeparation;
    protected int m_NextReinPoseTrace;

    protected vector TestGround(vector point)
    {
        point[1] = GetGame().SurfaceY(point[0], point[2]);
        return point;
    }

    override void OnMissionStart()
    {
        super.OnMissionStart();
        if (MTWW_RunSlopeSmoke)
        {
            m_WagonStart = "4070 0 10540";
        }
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(SpawnFixtures, 3500, false);
    }

    protected void SpawnFixtures()
    {
        if (MTWW_RunSlopeSmoke && !FindModerateDescent())
        {
            Print("[WesternWagonLab] FAIL no moderate open downhill lane found");
            return;
        }
        if (!MTWW_RunWithoutWagon)
            m_Wagon = MT_WesternWagon.Cast(GetGame().CreateObjectEx("MT_WesternWagon", TestGround(m_WagonStart), ECE_SETUP | ECE_CREATEPHYSICS));
        m_Horse = Horse_Base.Cast(GetGame().CreateObjectEx("Animal_Horse_Brown", TestGround(m_WagonStart + m_StartDirection * 3.05), ECE_SETUP | ECE_CREATEPHYSICS | ECE_INITAI));
        if ((!m_Wagon && !MTWW_RunWithoutWagon) || !m_Horse)
        {
            Print("[WesternWagonLab] FAIL unable to spawn the wagon or Workshop horse");
            return;
        }

        m_Horse.SetWild(false);
        m_Horse.SetAnimalCmd(AnimalCmd.STAYHERE);
        m_Horse.GetInventory().CreateAttachment("Bridle");
        if (MTWW_RunWithoutWagon)
        {
            Print("[WesternWagonLab] READY dependency isolation, wagon PBO loaded, no wagon spawned. Horse=" + m_Horse.GetPosition() + " bridle=" + m_Horse.HaveBridle());
            return;
        }
        vector horseAngles = m_StartDirection.VectorToAngles();
        if (m_Horse.MTWW_GetFacingSign() < 0)
            horseAngles[0] = horseAngles[0] + 180;
        m_Horse.SetOrientation(horseAngles);
        m_Wagon.SetDirection(m_StartDirection);
        Print("[WesternWagonLab] READY wagon=" + m_Wagon.GetPosition() + " horse=" + m_Horse.GetPosition() + " bridle=" + m_Horse.HaveBridle());
        if (MTWW_RunHeadlessSmoke)
        {
            vector point = DriverGround(m_WagonStart);
            m_Driver = PlayerBase.Cast(GetGame().CreatePlayer(null, "SurvivorM_Mirek", point, 0, "NONE"));
            if (m_Driver)
            {
                m_Driver.SetAllowDamage(false);
                StartingEquipSetup(m_Driver, false);
            }
            Print("[WesternWagonLab] Headless scripted driver=" + (m_Driver != null));
            GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(StartSmoke, 1800, false);
        }
    }

    protected bool FindModerateDescent()
    {
        vector selected;
        vector selectedDirection;
        float bestScore = 100;
        array<Object> empty = new array<Object>;
        for (int row = -15; row <= 15; row++)
        {
            for (int col = -15; col <= 15; col++)
            {
                vector start = TestGround(m_WagonStart + Vector(row * 11, 0, col * 11));
                for (int compass = 0; compass < 8; compass++)
                {
                    vector bearing = Vector(compass * 45, 0, 0);
                    vector forward = bearing.AnglesToVector();
                    vector across = vector.Up * forward;
                    vector horseStart = TestGround(start + forward * 3.05);
                    float hitchDrop = start[1] - horseStart[1];
                    if (hitchDrop < 0.32 || hitchDrop > 0.71)
                        continue;

                    float previous = start[1];
                    bool isOpen = true;
                    for (int step = 1; step <= 4; step++)
                    {
                        vector point = TestGround(start + forward * (step * 3));
                        float drop = previous - point[1];
                        vector left = TestGround(point - across);
                        vector right = TestGround(point + across);
                        if (drop < 0.16 || drop > 0.70 || Math.AbsFloat(left[1] - right[1]) > 0.42)
                        {
                            isOpen = false;
                            break;
                        }
                        if (GetGame().IsBoxCollidingGeometry(point + "0 1.25 0", bearing, "1.8 0.65 2.5", ObjIntersectGeom, ObjIntersectView, empty))
                        {
                            isOpen = false;
                            break;
                        }
                        previous = point[1];
                    }
                    if (!isOpen)
                        continue;

                    float score = Math.AbsFloat(start[1] - previous - 2.06) + (Math.AbsInt(row) + Math.AbsInt(col)) * 0.01;
                    if (score < bestScore)
                    {
                        bestScore = score;
                        selected = start;
                        selectedDirection = forward;
                    }
                }
            }
        }
        if (bestScore >= 100)
            return false;
        m_WagonStart = selected;
        m_StartDirection = selectedDirection;
        vector slopeHorse = TestGround(selected + m_StartDirection * 3.05);
        vector slopeEnd = TestGround(selected + m_StartDirection * 12);
        Print("[WesternWagonLab] surveyed downhill center=" + selected + " direction=" + m_StartDirection + " hitch drop=" + (selected[1] - slopeHorse[1]) + " lane descent=" + (selected[1] - slopeEnd[1]));
        return true;
    }

    protected vector DriverGround(vector beside)
    {
        vector across = vector.Up * m_StartDirection;
        return TestGround(beside + across * 1.10 + m_StartDirection * 0.55);
    }

    override PlayerBase CreateCharacter(PlayerIdentity identity, vector pos, ParamsReadContext ctx, string characterName)
    {
        return super.CreateCharacter(identity, DriverGround(m_WagonStart), ctx, characterName);
    }

    override void StartingEquipSetup(PlayerBase player, bool clothesChosen)
    {
        player.RemoveAllItems();
        player.GetInventory().CreateInInventory("CowboyHat_Brown");
        player.GetInventory().CreateInInventory("Shirt_BlueCheck");
        player.GetInventory().CreateInInventory("Jeans_BlueDark");
        player.GetInventory().CreateInInventory("WorkingBoots_Brown");
    }

    override void InvokeOnConnect(PlayerBase player, PlayerIdentity identity)
    {
        super.InvokeOnConnect(player, identity);
        if (!player)
            return;

        player.SetAllowDamage(false);
        player.SetDirection("-1 0 0");
        Print("[WesternWagonLab] survivor connected alive=" + player.IsAlive() + " at " + player.GetPosition());
        if (MTWW_RunDriveSmoke && !m_Driver)
        {
            m_Driver = player;
            GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(StartSmoke, 8000, false);
        }
    }

    protected void StartSmoke()
    {
        if (!m_Wagon || !m_Horse || !m_Driver)
        {
            Print("[WesternWagonLab] FAIL missing drive fixture. Wagon=" + (m_Wagon != null) + " horse=" + (m_Horse != null) + " rider=" + (m_Driver != null));
            return;
        }
        if (!m_Driver.IsAlive())
        {
            Print("[WesternWagonLab] FAIL drive fixture rider is not alive");
            return;
        }

        m_Driver.SetPosition(DriverGround(m_Wagon.GetPosition()));
        if (!m_Wagon.MTWW_CanAlignHorse(m_Horse))
        {
            // Reposition the fixture to account for gravity settling both bodies before hitching.
            m_Horse.SetPosition(TestGround(m_Wagon.ModelToWorld("0 0 3.05")));
            vector horseAngles = m_Wagon.GetDirection().VectorToAngles();
            if (m_Horse.MTWW_GetFacingSign() < 0)
                horseAngles[0] = horseAngles[0] + 180;
            m_Horse.SetOrientation(horseAngles);
        }
        bool aligned = m_Wagon.MTWW_CanAlignHorse(m_Horse);
        bool bridled = m_Horse.MTWW_CanHitchFor(m_Driver);
        Print("[WesternWagonLab] hitch approach=" + m_Wagon.MTWW_CanHitch(m_Driver) + " aligned=" + aligned + " horse eligible=" + bridled + " relative horse=" + m_Wagon.WorldToModel(m_Horse.GetPosition()) + " wagon direction=" + m_Wagon.GetDirection() + " horse forward=" + m_Horse.MTWW_Forward() + " horse raw axis=" + m_Horse.GetDirection() + " facing sign=" + m_Horse.MTWW_GetFacingSign());
        m_TestCargo = m_Wagon.GetInventory().CreateEntityInCargo("WoodenCrate");
        bool hitched = m_Wagon.MTWW_Hitch(m_Driver);
        bool seated = hitched && m_Wagon.MTWW_TakeSeat(m_Driver);
        Print("[WesternWagonLab] hitch=" + hitched + " seated=" + seated + " cargo added=" + (m_TestCargo != null));
        if (!seated)
        {
            Print("[WesternWagonLab] FAIL unable to hitch or seat the survivor");
            return;
        }

        // Optional gallop smoke start.
        if (MTWW_RunHorseLedSmoke)
        {
            m_TowHeld = true;
            m_HorseLedSteer = 1;
            if (MTWW_RunHorseLedMirror)
                m_HorseLedSteer = -1;
            BeginPhase(MTWWHorseLedPhase.SETTLE);
            GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(TraceMotion, 50, true);
            GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(SmokeHorseLed, 100, true);
            return;
        }

        BeginPhase(1);
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(ReportSeatedPose, 2100, false, "moving");
        if (MTWW_RunMotionTrace)
            GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(TraceMotion, 50, true);
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(SmokeDrive, 100, true);
    }

    protected void TraceMotion()
    {
        if (!m_Wagon || !m_Horse || !m_Driver || m_Driver.GetParent() != m_Wagon)
        {
            m_TowHeld = false;
            GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).Remove(TraceMotion);
            return;
        }

        if (MTWW_RunHorseLedSmoke)
        {
            TraceHorseLedState();
            if (!MTWW_RunMotionTrace)
                return;
        }

        vector wagon = m_Wagon.GetPosition();
        vector horse = m_Horse.GetPosition();
        vector rider = m_Driver.GetPosition();
        vector facing = m_Wagon.GetDirection();
        Print("[WesternWagonMotion] at=" + GetGame().GetTime() + " phase=" + m_Phase + " wagon=" + wagon + " horse=" + horse + " rider=" + rider + " facing=" + facing);
    }

    protected void ReportSeatedPose(string stage)
    {
        bool commandActive = MTWW_BenchCommand.Cast(m_Driver.GetCommand_Script()) != null;
        vector pelvis = m_Driver.GetBonePositionWS(m_Driver.GetBoneIndexByName("Pelvis"));
        vector handL = m_Driver.GetBonePositionWS(m_Driver.GetBoneIndexByName("LeftHand"));
        vector handR = m_Driver.GetBonePositionWS(m_Driver.GetBoneIndexByName("RightHand"));
        vector footL = m_Driver.GetBonePositionWS(m_Driver.GetBoneIndexByName("LeftFoot"));
        vector footR = m_Driver.GetBonePositionWS(m_Driver.GetBoneIndexByName("RightFoot"));
        Print("[WesternWagonLab] " + stage + " bench command=" + commandActive + " local seat=" + m_Wagon.WorldToModel(m_Wagon.MTWW_GetSeatWorld()) + " local driver=" + m_Wagon.WorldToModel(m_Driver.GetPosition()) + " local pelvis=" + m_Wagon.WorldToModel(pelvis) + " local left hand=" + m_Wagon.WorldToModel(handL) + " local right hand=" + m_Wagon.WorldToModel(handR) + " local left foot=" + m_Wagon.WorldToModel(footL) + " local right foot=" + m_Wagon.WorldToModel(footR));
    }

    protected void BeginPhase(int phase)
    {
        m_Phase = phase;
        m_PhaseAt = GetGame().GetTime();
        m_WagonBefore = m_Wagon.GetPosition();
        m_WagonDirection = m_Wagon.GetDirection();
        m_HorseBefore = m_Horse.GetPosition();
        m_HorseDirection = m_Horse.MTWW_Forward();
    }

    protected float YawShift(vector initial, vector current)
    {
        initial[1] = 0;
        current[1] = 0;
        return Math.Atan2(vector.Dot(vector.Up * initial, current), vector.Dot(initial, current)) * Math.RAD2DEG;
    }

    protected float HorizontalTravel(vector previous, vector current)
    {
        vector travel = current - previous;
        travel[1] = 0;
        return travel.Length();
    }

    protected void TraceHorseLedState()
    {
        m_TowHeld = m_TowHeld && m_Wagon.MTWW_GetHorse() == m_Horse && m_Horse.MTWW_GetTowWagon() == m_Wagon;
        m_MaxTowSeparation = Math.Max(m_MaxTowSeparation, vector.Distance(m_Wagon.GetPosition(), m_Horse.GetPosition()));
        if (MTWW_RunReinPoseTrace)
            TraceHeadlessReinPose();
        if (m_Phase != MTWWHorseLedPhase.MOVING_TURN)
            return;

        float horseYaw = m_HorseLedSteer * YawShift(m_HorseDirection, m_Horse.MTWW_Forward());
        float wagonYaw = m_HorseLedSteer * YawShift(m_WagonDirection, m_Wagon.GetDirection());
        int elapsed = GetGame().GetTime() - m_PhaseAt;
        if (m_FirstHorseYaw < 0 && horseYaw >= 8)
            m_FirstHorseYaw = elapsed;
        if (m_FirstWagonYaw < 0)
        {
            m_PeakYawLead = Math.Max(m_PeakYawLead, horseYaw - wagonYaw);
            if (wagonYaw >= 3)
                m_FirstWagonYaw = elapsed;
        }
    }

    protected void TraceHeadlessReinPose()
    {
        int now = GetGame().GetTime();
        if (now < m_NextReinPoseTrace)
            return;
        m_NextReinPoseTrace = now + 250;
        int steer;
        if (m_Phase == MTWWHorseLedPhase.STATIONARY_TURN || (m_Phase == MTWWHorseLedPhase.MOVING_TURN && now - m_PhaseAt < 3000))
            steer = m_HorseLedSteer;
        vector leftWrist = ReadFixtureBone("LeftHand");
        vector rightWrist = ReadFixtureBone("RightHand");
        vector leftMiddle = ReadFixtureBone("LeftHandMiddle1");
        vector rightMiddle = ReadFixtureBone("RightHandMiddle1");
        vector leftFoot = ReadFixtureBone("LeftFoot");
        vector rightFoot = ReadFixtureBone("RightFoot");
        vector leftPalm = leftWrist + (leftMiddle - leftWrist) * 0.68;
        vector rightPalm = rightWrist + (rightMiddle - rightWrist) * 0.68;
        bool ready = leftWrist != vector.Zero && rightWrist != vector.Zero && leftMiddle != vector.Zero && rightMiddle != vector.Zero && leftFoot != vector.Zero && rightFoot != vector.Zero;
        bool bench = MTWW_BenchCommand.Cast(m_Driver.GetCommand_Script()) != null;
        Print("[WesternWagonHeadlessReins] t=" + now + " requestedSteer=" + steer + " phase=" + m_Phase + " ready=" + ready + " bench=" + bench + " palms=" + m_Wagon.WorldToModel(leftPalm) + "/" + m_Wagon.WorldToModel(rightPalm) + " feet=" + m_Wagon.WorldToModel(leftFoot) + "/" + m_Wagon.WorldToModel(rightFoot));
    }

    protected vector ReadFixtureBone(string name)
    {
        int index = m_Driver.GetBoneIndexByName(name);
        if (index < 0)
            return vector.Zero;
        return m_Driver.GetBonePositionWS(index);
    }

    protected void BeginHorseLedTurn()
    {
        BeginPhase(MTWWHorseLedPhase.MOVING_TURN);
        m_FirstHorseYaw = -1;
        m_FirstWagonYaw = -1;
        m_PeakYawLead = 0;
    }

    protected bool ReportHorseLedIdle(string stage, int steer)
    {
        float horseTravel = HorizontalTravel(m_HorseBefore, m_Horse.GetPosition());
        float wagonTravel = HorizontalTravel(m_WagonBefore, m_Wagon.GetPosition());
        float horseYaw = YawShift(m_HorseDirection, m_Horse.MTWW_Forward());
        float wagonYaw = YawShift(m_WagonDirection, m_Wagon.GetDirection());
        bool horseTurn = Math.AbsFloat(horseYaw) < 3;
        if (steer != 0)
            horseTurn = steer * horseYaw > 8;
        bool pass = horseTurn && Math.AbsFloat(wagonYaw) < 3 && horseTravel < 0.12 && wagonTravel < 0.12;
        Print("[WesternWagonSteering] " + stage + " pass=" + pass + " horse travel=" + horseTravel + " wagon travel=" + wagonTravel + " horse yaw=" + horseYaw + " wagon yaw=" + wagonYaw);
        return pass;
    }

    protected bool ReportHorseLedTurn()
    {
        string stage = "W+D";
        if (m_HorseLedSteer < 0)
            stage = "W+A";
        float horseYaw = m_HorseLedSteer * YawShift(m_HorseDirection, m_Horse.MTWW_Forward());
        float wagonYaw = m_HorseLedSteer * YawShift(m_WagonDirection, m_Wagon.GetDirection());
        vector horseTravel = m_Horse.GetPosition() - m_HorseBefore;
        float forwardTravel = vector.Dot(m_HorseDirection, horseTravel);
        float acrossTravel = m_HorseLedSteer * vector.Dot(vector.Up * m_HorseDirection, horseTravel);
        float wagonTravel = vector.Dot(m_WagonDirection, m_Wagon.GetPosition() - m_WagonBefore);
        bool led = m_FirstHorseYaw >= 0 && m_FirstWagonYaw >= m_FirstHorseYaw && m_PeakYawLead > 4;
        bool pass = led && horseYaw > 10 && wagonYaw >= 3 && forwardTravel > 0.25 && acrossTravel > 0.04 && wagonTravel > 0.20;
        Print("[WesternWagonSteering] " + stage + " pass=" + pass + " signed horse yaw=" + horseYaw + " signed wagon yaw=" + wagonYaw + " peak lead degrees=" + m_PeakYawLead + " first horse 8deg ms=" + m_FirstHorseYaw + " first wagon 3deg ms=" + m_FirstWagonYaw + " horse forward travel=" + forwardTravel + " horse signed lateral travel=" + acrossTravel + " wagon forward travel=" + wagonTravel);
        return pass;
    }

    protected void SmokeHorseLed()
    {
        int elapsed = GetGame().GetTime() - m_PhaseAt;
        switch (m_Phase)
        {
            case MTWWHorseLedPhase.SETTLE:
                if (elapsed >= 1000)
                    BeginPhase(MTWWHorseLedPhase.START_STRAIGHT);
                return;
            case MTWWHorseLedPhase.START_STRAIGHT:
                m_Wagon.MTWW_SetDrive(m_Driver, 1, 0, false);
                if (elapsed >= 4000)
                    BeginHorseLedTurn();
                return;
            case MTWWHorseLedPhase.MOVING_TURN:
                // Keep pulling straight along the new heading so the trailing chassis can catch up.
                int turnSteer;
                if (elapsed < 3000)
                    turnSteer = m_HorseLedSteer;
                m_Wagon.MTWW_SetDrive(m_Driver, 1, turnSteer, false);
                if (elapsed >= 7300)
                {
                    m_MovingTurnPassed = ReportHorseLedTurn();
                    BeginPhase(MTWWHorseLedPhase.BRAKE);
                }
                return;
            case MTWWHorseLedPhase.BRAKE:
                m_Wagon.MTWW_SetDrive(m_Driver, 0, 0, false);
                if (elapsed >= 1300)
                    BeginPhase(MTWWHorseLedPhase.REVERSE);
                return;
            case MTWWHorseLedPhase.REVERSE:
                m_Wagon.MTWW_SetDrive(m_Driver, -1, 0, false);
                if (elapsed >= 2400)
                {
                    float horseReverse = vector.Dot(m_HorseBefore - m_Horse.GetPosition(), m_HorseDirection);
                    float wagonReverse = vector.Dot(m_WagonBefore - m_Wagon.GetPosition(), m_WagonDirection);
                    m_ReversePassed = horseReverse > 0.35 && wagonReverse > 0.30;
                    Print("[WesternWagonSteering] S pass=" + m_ReversePassed + " horse reverse=" + horseReverse + " wagon reverse=" + wagonReverse);
                    BeginPhase(MTWWHorseLedPhase.LEASE_DRIVE);
                }
                return;
            case MTWWHorseLedPhase.LEASE_DRIVE:
                m_Wagon.MTWW_SetDrive(m_Driver, 1, 0, false);
                if (elapsed >= 4000)
                {
                    float afterReverse = vector.Dot(m_Horse.GetPosition() - m_HorseBefore, m_HorseDirection);
                    m_LeaseDriveMoved = afterReverse > 0.35;
                    Print("[WesternWagonSteering] W resumed=" + m_LeaseDriveMoved + " horse forward=" + afterReverse);
                    BeginPhase(MTWWHorseLedPhase.LEASE_BRAKE);
                }
                return;
            case MTWWHorseLedPhase.LEASE_BRAKE:
                // Let the last W packet expire without sending a matching key-up.
                if (elapsed >= 1550)
                    BeginPhase(MTWWHorseLedPhase.LEASE_STOPPED);
                return;
            case MTWWHorseLedPhase.LEASE_STOPPED:
                if (elapsed >= 1300)
                {
                    int drive, steering;
                    bool trot;
                    m_Wagon.MTWW_ReadDrive(drive, steering, trot);
                    m_LeaseStopped = ReportHorseLedIdle("expired W input", 0) && drive == 0 && steering == 0 && !trot;
                    BeginPhase(MTWWHorseLedPhase.STATIONARY_TURN);
                }
                return;
            case MTWWHorseLedPhase.STATIONARY_TURN:
                m_Wagon.MTWW_SetDrive(m_Driver, 0, m_HorseLedSteer, false);
                if (elapsed >= 1900)
                {
                    string parkedControl = "D only";
                    if (m_HorseLedSteer < 0)
                        parkedControl = "A only";
                    m_StationaryTurnPassed = ReportHorseLedIdle(parkedControl, m_HorseLedSteer);
                    BeginPhase(MTWWHorseLedPhase.EXIT_SETTLE);
                }
                return;
            case MTWWHorseLedPhase.EXIT_SETTLE:
                m_Wagon.MTWW_SetDrive(m_Driver, 0, 0, false);
                if (elapsed >= 1000)
                    FinishHorseLedSmoke();
                return;
        }
    }

    protected void FinishHorseLedSmoke()
    {
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).Remove(SmokeHorseLed);
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).Remove(TraceMotion);
        bool towSafe = m_TowHeld && m_MaxTowSeparation < 5 && m_Driver.GetParent() == m_Wagon;
        bool leftSeat = m_Wagon.MTWW_LeaveSeat(m_Driver) && m_Driver.GetParent() != m_Wagon;
        bool parkedHitched = m_Wagon.MTWW_GetHorse() == m_Horse && m_Horse.MTWW_GetTowWagon() == m_Wagon;
        bool unhitched = m_Wagon.MTWW_Unhitch(m_Driver);
        bool cargoStayed = m_TestCargo && m_TestCargo.GetHierarchyParent() == m_Wagon;
        bool pass = m_StationaryTurnPassed && m_MovingTurnPassed && m_ReversePassed && m_LeaseDriveMoved && m_LeaseStopped;
        pass = pass && towSafe && leftSeat && parkedHitched && unhitched && cargoStayed;
        Print("[WesternWagonSteering] result=" + pass + " side=" + m_HorseLedSteer + " lease stopped=" + m_LeaseStopped + " tow held=" + towSafe + " max tow separation=" + m_MaxTowSeparation + " left seat=" + leftSeat + " parked hitched=" + parkedHitched + " unhitched=" + unhitched + " cargo retained=" + cargoStayed);
    }

    protected void SmokeDrive()
    {
        int elapsed = GetGame().GetTime() - m_PhaseAt;
        if (m_Phase == 1)
        {
            m_Wagon.MTWW_SetDrive(m_Driver, 1, 0, false);
            int walkTime = 4000;
            if (MTWW_RunSlopeSmoke)
                walkTime = 7000;
            if (elapsed >= walkTime)
            {
                m_WalkDistance = vector.Dot(m_Wagon.GetPosition() - m_WagonBefore, m_WagonDirection);
                m_HorseWalkDistance = vector.Dot(m_Horse.GetPosition() - m_HorseBefore, m_HorseDirection);
                ReportMovement("walk", m_WalkDistance, m_HorseWalkDistance);
                if (MTWW_RunSlopeSmoke)
                {
                    vector bottom = m_Wagon.GetPosition();
                    m_Descent = m_WagonBefore[1] - bottom[1];
                    BeginPhase(6);
                }
                else
                    BeginPhase(2);
            }
            return;
        }

        if (m_Phase == 2)
        {
            m_Wagon.MTWW_SetDrive(m_Driver, 1, 0, true);
            if (elapsed >= 4000)
            {
                m_TrotDistance = vector.Dot(m_Wagon.GetPosition() - m_WagonBefore, m_WagonDirection);
                m_HorseTrotDistance = vector.Dot(m_Horse.GetPosition() - m_HorseBefore, m_HorseDirection);
                ReportMovement("trot", m_TrotDistance, m_HorseTrotDistance);
                BeginPhase(3);
            }
            return;
        }

        if (m_Phase == 3)
        {
            m_Wagon.MTWW_SetDrive(m_Driver, 1, 1, false);
            if (elapsed >= 1800)
            {
                float alignment = Math.Clamp(vector.Dot(m_HorseDirection, m_Horse.MTWW_Forward()), -1, 1);
                m_TurnDegrees = Math.Acos(alignment) * Math.RAD2DEG;
                Print("[WesternWagonLab] turn degrees=" + m_TurnDegrees);
                ReportMovement("turn", vector.Distance(m_WagonBefore, m_Wagon.GetPosition()), vector.Distance(m_HorseBefore, m_Horse.GetPosition()));
                BeginPhase(4);
            }
            return;
        }

        if (m_Phase == 4)
        {
            m_Wagon.MTWW_SetDrive(m_Driver, 0, 0, false);
            if (elapsed >= 1100)
                BeginPhase(5);
            return;
        }

        if (m_Phase == 5)
        {
            m_Wagon.MTWW_SetDrive(m_Driver, -1, 0, false);
            if (elapsed >= 2300)
            {
                m_ReverseDistance = vector.Dot(m_WagonBefore - m_Wagon.GetPosition(), m_WagonDirection);
                m_HorseReverseDistance = vector.Dot(m_HorseBefore - m_Horse.GetPosition(), m_HorseDirection);
                ReportMovement("reverse", m_ReverseDistance, m_HorseReverseDistance);
                BeginPhase(6);
            }
            return;
        }

        m_Wagon.MTWW_SetDrive(m_Driver, 0, 0, false);
        if (m_Phase == 6 && elapsed >= 1600)
        {
            BeginPhase(7);
            return;
        }
        if (m_Phase != 7 || elapsed < 1600)
            return;

        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).Remove(SmokeDrive);
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).Remove(TraceMotion);
        float drift = vector.Distance(m_WagonBefore, m_Wagon.GetPosition());
        ReportSeatedPose("stopped");
        bool leftSeat = m_Wagon.MTWW_LeaveSeat(m_Driver) && m_Driver.GetParent() != m_Wagon;
        bool unhitched = m_Wagon.MTWW_Unhitch(m_Driver);
        bool cargoStayed = m_TestCargo && m_TestCargo.GetHierarchyParent() == m_Wagon;
        bool walk = m_WalkDistance > 1 && m_HorseWalkDistance > 1;
        bool trot = m_TrotDistance > m_WalkDistance * 1.15 && m_HorseTrotDistance > m_HorseWalkDistance * 1.15;
        bool reversing = m_ReverseDistance > 0.5 && m_HorseReverseDistance > 0.5;
        bool pass = walk && drift < 0.55 && leftSeat && unhitched && cargoStayed;
        if (MTWW_RunSlopeSmoke)
            pass = pass && m_Descent > 0.35;
        else
            pass = pass && trot && reversing && m_TurnDegrees > 8;
        Print("[WesternWagonLab] result=" + pass + " descent=" + m_Descent + " stop drift=" + drift + " left seat=" + leftSeat + " unhitched=" + unhitched + " cargo retained=" + cargoStayed);
    }

    protected void ReportMovement(string phase, float wagonTravel, float horseTravel)
    {
        Print("[WesternWagonLab] " + phase + " wagon travel=" + wagonTravel + " horse travel=" + horseTravel + " wagon start=" + m_WagonBefore + " wagon end=" + m_Wagon.GetPosition() + " horse start=" + m_HorseBefore + " horse end=" + m_Horse.GetPosition() + " horse initial forward=" + m_HorseDirection + " horse forward=" + m_Horse.MTWW_Forward() + " graph direction=" + m_Horse.GetAGDirection() + " horse native speed=" + m_Horse.GetHorseSpeed() + " wagon tow blocked=" + m_Wagon.MTWW_IsTowBlocked());
        // Optional tow block trace.
    }
};

Mission CreateCustomMission(string path)
{
    return new MTWWPlaytest();
}


