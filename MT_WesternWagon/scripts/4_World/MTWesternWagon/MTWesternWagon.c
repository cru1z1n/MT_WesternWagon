class MT_WesternWagon : Container_Base
{
    protected static const float MTWW_FRONT_AXLE = 0.97;
    protected static const float MTWW_REAR_AXLE = 1.03;
    protected static const float MTWW_HORSE_OFFSET = 3.05;
    protected static const float MTWW_HALF_TRACK = 0.93;
    protected static const float MTWW_TURN_RANGE = 35.0;

    protected float m_MTWW_FrontPhase = 0.5;
    protected float m_MTWW_LastTowStep;
    protected vector m_MTWW_LastDraftPosition;
    protected int m_MTWW_PendingTowDirection;
    protected bool m_MTWW_TowPoseReady;
    protected int m_MTWW_TowBlockedDirection;
    protected string m_MTWW_TowBlockReason;
    protected ref array<Object> m_MTWW_Ignore = new array<Object>;
    protected ref array<Object> m_MTWW_Overlap = new array<Object>;
    protected ref array<ref RaycastRVResult> m_MTWW_FloorHits = new array<ref RaycastRVResult>;
    protected ref RaycastRVParams m_MTWW_FloorRay;

    protected Horse_Base m_MTWW_HitchedHorse;
    protected PlayerBase m_MTWW_Driver;
    protected PlayerBase m_MTWW_ViewDriver;
    protected bool m_MTWW_HorseHitched;
    protected bool m_MTWW_DriverSeated;
    protected bool m_MTWW_ExitRequested;
    protected int m_MTWW_Drive;
    protected int m_MTWW_Steer;
    protected bool m_MTWW_Trot;
    protected float m_MTWW_LastControls;

    void MT_WesternWagon()
    {
        RegisterNetSyncVariableFloat("m_MTWW_FrontPhase", 0, 1, 3);
        RegisterNetSyncVariableObject("m_MTWW_HitchedHorse");
        RegisterNetSyncVariableObject("m_MTWW_Driver");
        RegisterNetSyncVariableBool("m_MTWW_HorseHitched");
        RegisterNetSyncVariableBool("m_MTWW_DriverSeated");
        RegisterNetSyncVariableInt("m_MTWW_Steer", -1, 1);
    }

    override bool CanPutIntoHands(EntityAI parent)
    {
        return false;
    }

    override bool CanPutInCargo(EntityAI parent)
    {
        return false;
    }

    vector MTWW_GetSeatWorld()
    {
        if (MemoryPointExists("driver_seat")) return ModelToWorld(GetMemoryPointPos("driver_seat"));
        return ModelToWorld("0 1.74 0.79");
    }

    vector MTWW_GetExitWorld()
    {
        vector localExit = "-1.48 0 0.34";
        if (MemoryPointExists("driver_exit")) localExit = GetMemoryPointPos("driver_exit");
        if (localExit[0] < 0) localExit[0] = Math.Min(localExit[0], -1.42);
        else localExit[0] = Math.Max(localExit[0], 1.42);
        vector exitPosition = ModelToWorld(localExit);
        m_MTWW_Ignore.Clear();
        m_MTWW_Ignore.Insert(this);
        Horse_Base horse = MTWW_GetHorse();
        PlayerBase driver = MTWW_GetDriver();
        if (horse) m_MTWW_Ignore.Insert(horse);
        if (driver) m_MTWW_Ignore.Insert(driver);
        exitPosition = MTWW_SeatExitGround(exitPosition);
        if (MTWW_ClearVolume(exitPosition + "0 0.8 0", GetOrientation(), "0.62 1.5 0.62")) return exitPosition;
        localExit[0] = -localExit[0];
        exitPosition = ModelToWorld(localExit);
        exitPosition = MTWW_SeatExitGround(exitPosition);
        if (MTWW_ClearVolume(exitPosition + "0 0.8 0", GetOrientation(), "0.62 1.5 0.62")) return exitPosition;
        exitPosition = ModelToWorld("0 0 -1.95");
        exitPosition = MTWW_SeatExitGround(exitPosition);
        return exitPosition;
    }

    protected vector MTWW_SeatExitGround(vector point)
    {
        float ground = MTWW_GroundHeight(point);
        point[1] = ground + 0.03;
        return point;
    }

    bool MTWW_CanAlignHorse(Horse_Base horse)
    {
        if (!horse) return false;
        vector relative = WorldToModel(horse.GetPosition());
        if (Math.AbsFloat(relative[0]) > 0.65 || Math.AbsFloat(relative[1]) > 0.85 || Math.AbsFloat(relative[2] - MTWW_HORSE_OFFSET) > 0.80) return false;
        vector facing = MTWW_PlanarDirection(horse.MTWW_Forward());
        return vector.Dot(facing, MTWW_PlanarDirection(GetDirection())) > 0.88;
    }

    void MTWW_OnHitchChanged()
    {
        if (!GetGame() || !GetGame().IsServer()) return;
        m_MTWW_TowBlockReason = "";
        m_MTWW_TowBlockedDirection = 0;
        m_MTWW_TowPoseReady = false;
        GetGame().GetCallQueue(CALL_CATEGORY_GAMEPLAY).Remove(MTWW_UpdateTow);
        Horse_Base horse = MTWW_GetHorse();
        if (horse)
        {
            m_MTWW_LastDraftPosition = horse.GetPosition();
            m_MTWW_PendingTowDirection = 0;
            m_MTWW_LastTowStep = GetGame().GetTickTime();
            GetGame().GetCallQueue(CALL_CATEGORY_GAMEPLAY).CallLater(MTWW_UpdateTow, 50, true);
        }
        else
        {
            MTWW_EndTravelInterpolation();
            MTWW_SetFrontPhase(0.5);
        }
    }

    bool MTWW_IsTowBlocked()
    {
        return m_MTWW_TowBlockReason != "";
    }

    bool MTWW_BlocksHorseTravel(int direction)
    {
        return MTWW_IsTowBlocked() && m_MTWW_TowBlockedDirection == direction;
    }

    string MTWW_GetTowBlockReason()
    {
        return m_MTWW_TowBlockReason;
    }

    protected void MTWW_EndTravelInterpolation()
    {
        vector stopped[4];
        GetTransform(stopped);
        MoveInTime(stopped, 0.001);
    }

    protected void MTWW_BlockTravel(string reason, int direction)
    {
        if (m_MTWW_TowBlockReason == "") MTWW_EndTravelInterpolation();
        m_MTWW_TowBlockReason = reason;
        m_MTWW_TowBlockedDirection = direction;
    }

    protected vector MTWW_PlanarDirection(vector direction)
    {
        direction[1] = 0;
        if (direction.LengthSq() < 0.00001) return "0 0 1";
        direction.Normalize();
        return direction;
    }

    float MTWW_GetPullAngle(vector forward, vector draftDirection)
    {
        forward = MTWW_PlanarDirection(forward);
        draftDirection[1] = 0;
        if (draftDirection.LengthSq() < 0.00001) return 0;
        float right = vector.Dot((vector.Up * forward), draftDirection);
        float ahead = vector.Dot(forward, draftDirection);
        return Math.Atan2(right, ahead) * Math.RAD2DEG;
    }

    vector MTWW_GetDraftDirection(vector horsePosition)
    {
        vector axle = GetPosition() + MTWW_PlanarDirection(GetDirection()) * MTWW_FRONT_AXLE;
        return MTWW_PlanarDirection(horsePosition - axle);
    }

    protected float MTWW_GetShaftPhase(vector chassisForward, vector draftDirection)
    {
        float angle = MTWW_GetPullAngle(chassisForward, draftDirection);
        return Math.Clamp(0.5 + angle / (2 * MTWW_TURN_RANGE), 0, 1);
    }

    protected float MTWW_GroundHeight(vector point)
    {
        float ground = GetGame().SurfaceY(point[0], point[2]);
        if (!m_MTWW_FloorRay)
        {
            m_MTWW_FloorRay = new RaycastRVParams(vector.Zero, vector.Zero, this);
            m_MTWW_FloorRay.flags = CollisionFlags.ALLOBJECTS;
            m_MTWW_FloorRay.type = ObjIntersectGeom;
            m_MTWW_FloorRay.sorted = true;
        }
        m_MTWW_FloorRay.begPos = point + "0 0.50 0";
        m_MTWW_FloorRay.endPos = point - "0 0.60 0";
        m_MTWW_FloorHits.Clear();
        if (DayZPhysics.RaycastRVProxy(m_MTWW_FloorRay, m_MTWW_FloorHits, m_MTWW_Ignore))
        {
            foreach (RaycastRVResult hit : m_MTWW_FloorHits)
            {
                Object support = hit.parent;
                if (!support) support = hit.obj;
                if (support && (support.IsBush() || support.IsTree() || ItemBase.Cast(support) || DayZCreature.Cast(support) || PlayerBase.Cast(support))) continue;
                return Math.Max(ground, hit.pos[1]);
            }
        }
        return ground;
    }

    protected bool MTWW_ClearVolume(vector center, vector orientation, vector size)
    {
        m_MTWW_Overlap.Clear();
        if (!GetGame().IsBoxCollidingGeometry(center, orientation, size, ObjIntersectGeom, ObjIntersectView, m_MTWW_Ignore, m_MTWW_Overlap)) return true;
        if (!m_MTWW_Overlap.Count()) return false;
        foreach (Object contact : m_MTWW_Overlap)
        {
            if (!contact) return false;
            if (contact.IsBush()) continue;
            ItemBase item = ItemBase.Cast(contact);
            if (item && !item.IsHeavyBehaviour()) continue;
            return false;
        }
        return true;
    }

    protected bool MTWW_BuildTowPose(vector center, vector bodyForward, vector axleForward, out vector pose[4])
    {
        vector frontRight = (vector.Up * axleForward) * MTWW_HALF_TRACK;
        vector rearRight = (vector.Up * bodyForward) * MTWW_HALF_TRACK;
        vector front = center + bodyForward * MTWW_FRONT_AXLE;
        vector rear = center - bodyForward * MTWW_REAR_AXLE;
        float frontL = MTWW_GroundHeight(front - frontRight);
        float frontR = MTWW_GroundHeight(front + frontRight);
        float rearL = MTWW_GroundHeight(rear - rearRight);
        float rearR = MTWW_GroundHeight(rear + rearRight);
        float frontAverage = (frontL + frontR) * 0.5;
        float rearAverage = (rearL + rearR) * 0.5;
        if (Math.AbsFloat(frontAverage - rearAverage) > 1.0) return false;
        if (Math.AbsFloat(frontR - frontL) > 0.88 || Math.AbsFloat(rearR - rearL) > 0.88) return false;
        float ground = (frontAverage * MTWW_REAR_AXLE + rearAverage * MTWW_FRONT_AXLE) / (MTWW_FRONT_AXLE + MTWW_REAR_AXLE);
        if (Math.AbsFloat(ground - center[1]) > 0.35) return false;

        vector forward = bodyForward;
        vector across = (vector.Up * bodyForward);
        forward[1] = (frontAverage - rearAverage) / (MTWW_FRONT_AXLE + MTWW_REAR_AXLE);
        across[1] = (frontR + rearR - frontL - rearL) / (MTWW_HALF_TRACK * 4);
        forward.Normalize();
        vector up = (forward * across).Normalized();
        pose[0] = (up * forward);
        pose[1] = up;
        pose[2] = forward;
        center[1] = ground + 0.018;
        pose[3] = center;
        return true;
    }

    protected void MTWW_UpdateTow()
    {
        float now = GetGame().GetTickTime();
        float elapsed = Math.Clamp(now - m_MTWW_LastTowStep, 0.025, 0.10);
        m_MTWW_LastTowStep = now;
        Horse_Base horse = MTWW_GetHorse();
        if (!horse || !horse.IsAlive())
        {
            MTWW_BreakHitch();
            return;
        }
        vector current = GetPosition();
        vector horsePosition = horse.GetPosition();
        if (vector.DistanceSq(current, horsePosition) > 27.04)
        {
            MTWW_BreakHitch();
            return;
        }

        vector draftTravel = horsePosition - m_MTWW_LastDraftPosition;
        draftTravel[1] = 0;
        bool horseMoved = draftTravel.LengthSq() > 0.000036;
        if (!horseMoved && m_MTWW_PendingTowDirection == 0 && m_MTWW_TowPoseReady && !MTWW_IsTowBlocked()) return;

        vector currentForward = MTWW_PlanarDirection(GetDirection());
        vector currentFront = current + currentForward * MTWW_FRONT_AXLE;
        vector rear = current - currentForward * MTWW_REAR_AXLE;
        vector pull = horsePosition - currentFront;
        pull[1] = 0;
        if (pull.LengthSq() < 0.36)
        {
            MTWW_BreakHitch();
            return;
        }

        int travelDirection = m_MTWW_PendingTowDirection;
        if (m_MTWW_TowBlockedDirection != 0) travelDirection = m_MTWW_TowBlockedDirection;
        if (travelDirection == 0) travelDirection = 1;
        vector advance;
        int pending;
        if (horseMoved || m_MTWW_PendingTowDirection != 0)
        {
            // A change in the horse's heading alone does not move either axle.
            // The drawbar follows the horse's displacement and the rear axle trails the front.
            vector frontTarget = horsePosition - pull.Normalized() * (MTWW_HORSE_OFFSET - MTWW_FRONT_AXLE);
            frontTarget[1] = currentFront[1];
            advance = frontTarget - currentFront;
            if (horseMoved)
            {
                travelDirection = 1;
                if (vector.Dot(draftTravel, horse.MTWW_Forward()) < -0.002) travelDirection = -1;
            }
            float distance = advance.Length();
            float budget = Math.Clamp(elapsed * 9.5, 0.32, 0.95);
            if (distance > budget)
            {
                advance = advance * (budget / distance);
                pending = travelDirection;
            }
        }

        m_MTWW_Ignore.Clear();
        m_MTWW_Ignore.Insert(this);
        m_MTWW_Ignore.Insert(horse);
        PlayerBase driver = MTWW_GetDriver();
        if (driver) m_MTWW_Ignore.Insert(driver);
        vector pose[4];
        float support = current[1];
        float frontPhase;
        // Gallop updates may cover several tenths of a metre. Check the route before publishing one pose.
        int steps = Math.Max(1, Math.Ceil(advance.Length() / 0.32));
        for (int step = 1; step <= steps; step++)
        {
            vector front = currentFront + advance * (step * 1.0 / steps);
            vector bodyForward = currentForward;
            if (horseMoved || m_MTWW_PendingTowDirection != 0)
            {
                bodyForward = MTWW_PlanarDirection(front - rear);
                // At the axle's travel limit the body follows and keeps the shafts from folding under.
                float pullAngle = MTWW_GetPullAngle(bodyForward, horsePosition - front);
                float excess = pullAngle - Math.Clamp(pullAngle, -MTWW_TURN_RANGE, MTWW_TURN_RANGE);
                if (Math.AbsFloat(excess) > 0.001)
                    bodyForward = Vector(bodyForward.VectorToAngles()[0] + excess, 0, 0).AnglesToVector();
            }
            vector center = front - bodyForward * MTWW_FRONT_AXLE;
            center[1] = support;
            frontPhase = MTWW_GetShaftPhase(bodyForward, horsePosition - front);
            float frontYaw = bodyForward.VectorToAngles()[0] + (frontPhase - 0.5) * (2 * MTWW_TURN_RANGE);
            vector axleForward = Vector(frontYaw, 0, 0).AnglesToVector();
            string block = MTWW_CheckTowPose(center, bodyForward, axleForward, driver, pose);
            if (block != "")
            {
                MTWW_BlockTravel(block, travelDirection);
                return;
            }
            support = pose[3][1];
        }

        m_MTWW_TowBlockReason = "";
        m_MTWW_TowBlockedDirection = 0;
        m_MTWW_TowPoseReady = true;
        m_MTWW_LastDraftPosition = horsePosition;
        m_MTWW_PendingTowDirection = pending;
        vector oldPose[4];
        GetTransform(oldPose);
        if (vector.DistanceSq(pose[3], oldPose[3]) > 0.000009 || vector.DistanceSq(pose[2], oldPose[2]) > 0.00004 || vector.DistanceSq(pose[1], oldPose[1]) > 0.00004)
        {
            // Native MoveInTime updates the validated server pose immediately and blends it on clients.
            MoveInTime(pose, elapsed);
        }
        MTWW_SetFrontPhase(frontPhase);
    }

    protected string MTWW_CheckTowPose(vector center, vector bodyForward, vector axleForward, PlayerBase driver, out vector pose[4])
    {
        if (!MTWW_BuildTowPose(center, bodyForward, axleForward, pose)) return "wheel support";
        vector orientation = Math3D.MatrixToAngles(pose);
        if (!MTWW_ClearVolume(Vector(0, 0.91, 0).Multiply4(pose), orientation, "2.02 0.84 2.78")) return "chassis clearance";
        if (driver && !MTWW_ClearVolume(Vector(0, 2.15, 0.82).Multiply4(pose), orientation, "0.68 0.72 0.75")) return "driver clearance";
        return "";
    }

    protected void MTWW_SetFrontPhase(float phase)
    {
        if (Math.AbsFloat(m_MTWW_FrontPhase - phase) <= 0.003) return;
        m_MTWW_FrontPhase = phase;
        SetSynchDirty();
    }

    Horse_Base MTWW_GetHorse()
    {
        if (m_MTWW_HorseHitched)
            return m_MTWW_HitchedHorse;
        return null;
    }

    PlayerBase MTWW_GetDriver()
    {
        if (m_MTWW_DriverSeated)
            return m_MTWW_Driver;
        return null;
    }

    float MTWW_GetDriverSteering()
    {
        if (!m_MTWW_DriverSeated) return 0;
        return m_MTWW_Steer;
    }

    bool MTWW_GetReinHand(bool left, vector chassis[4], out vector world)
    {
        PlayerBase driver = MTWW_GetDriver();
        return driver && driver.MTWW_GetReinHand(left, chassis, world);
    }

    protected bool MTWW_CanInteract(PlayerBase player)
    {
        return player && player.IsAlive() && !player.IsUnconscious() && !player.GetParent() && !player.GetItemInHands() && !IsRuined() && !IsSetForDeletion() && !GetHierarchyParent() && vector.DistanceSq(player.GetPosition(), GetPosition()) < 6.25;
    }

    protected Horse_Base MTWW_FindHorse(PlayerBase player)
    {
        array<Object> nearby = new array<Object>;
        array<CargoBase> proxies = new array<CargoBase>;
        vector shaft = ModelToWorld("0 0 3.05");
        GetGame().GetObjectsAtPosition3D(shaft, 2.0, nearby, proxies);
        Horse_Base best;
        float bestDistance = 4.0;
        foreach (Object candidate : nearby)
        {
            Horse_Base horse = Horse_Base.Cast(candidate);
            if (!horse || !horse.MTWW_CanHitchFor(player) || !MTWW_CanAlignHorse(horse))
                continue;
            float distance = vector.DistanceSq(horse.GetPosition(), shaft);
            if (distance < bestDistance)
            {
                bestDistance = distance;
                best = horse;
            }
        }
        return best;
    }

    bool MTWW_CanHitch(PlayerBase player)
    {
        return !m_MTWW_HorseHitched && MTWW_CanInteract(player) && MTWW_FindHorse(player) != null;
    }

    bool MTWW_Hitch(PlayerBase player)
    {
        if (!GetGame().IsServer() || m_MTWW_HorseHitched || !MTWW_CanInteract(player))
            return false;
        Horse_Base horse = MTWW_FindHorse(player);
        if (!horse || !horse.MTWW_BeginHarness(this, player))
            return false;
        m_MTWW_HitchedHorse = horse;
        m_MTWW_HorseHitched = true;
        MTWW_OnHitchChanged();
        SetSynchDirty();
        return true;
    }

    bool MTWW_CanUnhitch(PlayerBase player)
    {
        Horse_Base horse = MTWW_GetHorse();
        if (!horse || m_MTWW_DriverSeated || !MTWW_CanInteract(player))
            return false;
        return !horse.IsHorseLocked() || horse.GetOwnerId() == player.GetAnimalOwnerID();
    }

    bool MTWW_Unhitch(PlayerBase player)
    {
        if (!GetGame().IsServer() || !MTWW_CanUnhitch(player))
            return false;
        MTWW_BreakHitch();
        return true;
    }

    void MTWW_BreakHitch()
    {
        if (!GetGame() || !GetGame().IsServer() || !m_MTWW_HorseHitched)
            return;
        PlayerBase driver = MTWW_GetDriver();
        if (driver)
            MTWW_ReleaseDriver(driver, MTWW_GetExitWorld());
        Horse_Base horse = MTWW_GetHorse();
        m_MTWW_HitchedHorse = null;
        m_MTWW_HorseHitched = false;
        if (horse)
            horse.MTWW_EndHarness(this);
        MTWW_OnHitchChanged();
        SetSynchDirty();
    }

    bool MTWW_CanTakeSeat(PlayerBase player)
    {
        Horse_Base horse = MTWW_GetHorse();
        if (!horse || !horse.IsAlive() || m_MTWW_DriverSeated || !MTWW_CanInteract(player))
            return false;
        return !horse.IsHorseLocked() || horse.GetOwnerId() == player.GetAnimalOwnerID();
    }

    bool MTWW_TakeSeat(PlayerBase player)
    {
        if (!GetGame().IsServer() || !MTWW_CanTakeSeat(player))
            return false;
        m_MTWW_Driver = player;
        m_MTWW_DriverSeated = true;
        if (!player.MTWW_LinkWagon(this))
        {
            m_MTWW_Driver = null;
            m_MTWW_DriverSeated = false;
            return false;
        }
        MTWW_ClearDrive();
        SetSynchDirty();
        return true;
    }

    bool MTWW_LeaveSeat(PlayerBase player)
    {
        if (!GetGame().IsServer() || !player || player != MTWW_GetDriver() || player.GetParent() != this)
            return false;
        m_MTWW_ExitRequested = true;
        MTWW_ClearDrive();
        if (MTWW_IsStopped())
            MTWW_FinishExit(player);
        return true;
    }

    protected bool MTWW_IsStopped()
    {
        Horse_Base horse = MTWW_GetHorse();
        if (!horse)
            return true;
        vector velocity = GetVelocity(horse);
        velocity[1] = 0;
        return velocity.LengthSq() < 0.0625 && horse.GetHorseSpeed() < 0.12;
    }

    protected void MTWW_FinishExit(PlayerBase driver)
    {
        m_MTWW_ExitRequested = false;
        vector position = MTWW_GetExitWorld();
        array<Object> excluded = {this, driver};
        Horse_Base horse = MTWW_GetHorse();
        if (horse)
            excluded.Insert(horse);
        if (GetGame().IsBoxCollidingGeometry(position + "0 0.88 0", vector.Zero, "0.45 1.55 0.45", ObjIntersectGeom, ObjIntersectView, excluded))
        {
            driver.MessageImportant("There is no room beside the wagon.");
            return;
        }
        MTWW_ReleaseDriver(driver, position);
    }

    void MTWW_ReleaseInvalidDriver(PlayerBase driver)
    {
        if (GetGame().IsServer() && driver && driver == MTWW_GetDriver())
            MTWW_ReleaseDriver(driver, MTWW_GetExitWorld());
    }

    protected void MTWW_ReleaseDriver(PlayerBase driver, vector exitPosition)
    {
        m_MTWW_Driver = null;
        m_MTWW_DriverSeated = false;
        m_MTWW_ExitRequested = false;
        MTWW_ClearDrive();
        driver.MTWW_UnlinkWagon(this, exitPosition);
        SetSynchDirty();
    }

    protected void MTWW_ClearDrive()
    {
        m_MTWW_Drive = 0;
        MTWW_SetSteering(0);
        m_MTWW_Trot = false;
        m_MTWW_LastControls = 0;
    }

    protected void MTWW_SetSteering(int steer)
    {
        if (m_MTWW_Steer == steer) return;
        m_MTWW_Steer = steer;
        SetSynchDirty();
    }

    bool MTWW_HorseDriveAllowed()
    {
        PlayerBase driver = MTWW_GetDriver();
        return driver && driver.GetParent() == this && driver.IsAlive() && !driver.IsUnconscious() && !m_MTWW_ExitRequested;
    }

    void MTWW_SetDrive(PlayerBase player, int drive, int steer, bool trot)
    {
        if (!GetGame().IsServer() || !player || player != MTWW_GetDriver() || !MTWW_HorseDriveAllowed())
            return;
        m_MTWW_Drive = Math.Clamp(drive, -1, 1);
        MTWW_SetSteering(Math.Clamp(steer, -1, 1));
        m_MTWW_Trot = trot && m_MTWW_Drive > 0;
        m_MTWW_LastControls = GetGame().GetTickTime();
    }

    void MTWW_ReadDrive(out int drive, out int steer, out bool trot)
    {
        drive = 0;
        steer = 0;
        trot = false;
        PlayerBase driver = MTWW_GetDriver();
        if (!driver)
            return;
        if (!driver.IsAlive() || driver.IsUnconscious() || driver.GetParent() != this)
        {
            MTWW_ReleaseInvalidDriver(driver);
            return;
        }
        if (m_MTWW_ExitRequested)
        {
            if (MTWW_IsStopped())
                MTWW_FinishExit(driver);
            return;
        }
        if (GetGame().GetTickTime() - m_MTWW_LastControls > 0.65)
        {
            if (GetGame().IsServer()) MTWW_SetSteering(0);
            return;
        }
        drive = m_MTWW_Drive;
        steer = m_MTWW_Steer;
        trot = m_MTWW_Trot;
    }

    override void SetActions()
    {
        super.SetActions();
        AddAction(ActionMTWW_Hitch);
        AddAction(ActionMTWW_Unhitch);
        AddAction(ActionMTWW_Drive);
    }

    override void OnVariablesSynchronized()
    {
        super.OnVariablesSynchronized();
        PlayerBase driver = MTWW_GetDriver();
        if (driver != m_MTWW_ViewDriver)
        {
            if (m_MTWW_ViewDriver)
                m_MTWW_ViewDriver.MTWW_UnlinkWagon(this, MTWW_GetExitWorld());
            m_MTWW_ViewDriver = driver;
        }
        if (driver)
            driver.MTWW_LinkWagon(this);
    }

    override void EEDelete(EntityAI parent)
    {
        if (GetGame()) GetGame().GetCallQueue(CALL_CATEGORY_GAMEPLAY).Remove(MTWW_UpdateTow);
        if (GetGame() && GetGame().IsServer())
            MTWW_BreakHitch();
        if (GetGame() && m_MTWW_ViewDriver)
            m_MTWW_ViewDriver.MTWW_UnlinkWagon(this, MTWW_GetExitWorld());
        super.EEDelete(parent);
    }
};
