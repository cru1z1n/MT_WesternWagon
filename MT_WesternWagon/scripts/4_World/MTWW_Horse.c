class MTWW_HarnessCommand : DayZAnimalCommandScript
{
    static const float MTWW_HARNESS_TURN_LIMIT = 50.0;
    static const float MTWW_WALK_SPEED = 1.35;
    static const float MTWW_TROT_SPEED = 2.50;
    // The stock gallop root travels roughly 4.35 m in 0.60 s. Its graph input is a separate value.
    static const float MTWW_GALLOP_SPEED = 7.25;
    static const float MTWW_WALK_GAIT = 3.0;
    static const float MTWW_TROT_GAIT = 3.8;
    static const float MTWW_GALLOP_GAIT = 4.5;
    protected Horse_Base m_Horse;
    protected DayzHorseST m_Graph;
    protected int m_Direction;
    protected float m_Speed;
    protected float m_Gait;
    protected float m_YawRate;
    protected float m_Yaw;
    protected float m_FacingSign;
    protected bool m_Active;
    protected ref array<Object> m_HorseIgnore = new array<Object>;
    protected ref array<Object> m_HorseHits = new array<Object>;

    void MTWW_HarnessCommand(DayZAnimal animal)
    {
        m_Horse = Horse_Base.Cast(animal);
        m_Graph = m_Horse.GetAnimST();
        m_Direction = m_Horse.GetAnimInterface().BindVariableFloat("direction");
        m_Yaw = m_Horse.MTWW_GetHarnessHeading();
        m_FacingSign = m_Horse.MTWW_GetFacingSign();
        m_Active = true;
    }

    float GetGait()
    {
        return m_Gait;
    }

    override void PreAnimUpdate(float pDt)
    {
        MT_WesternWagon wagon = m_Horse.MTWW_GetTowWagon();
        m_Active = wagon && wagon.MTWW_GetHorse() == m_Horse && m_Horse.IsAlive();
        if (!m_Active)
        {
            m_Gait = 0;
            return;
        }

        int drive, steer;
        bool boost;
        wagon.MTWW_ReadDrive(drive, steer, boost);
        if (drive * m_Speed < 0)
            m_Speed = 0;
        bool obstructed;
        if (drive > 0 || m_Speed > 0.01)
            obstructed = wagon.MTWW_BlocksHorseTravel(1) || !CanTravel(wagon, true);
        else if (drive < 0 || m_Speed < -0.01)
            obstructed = wagon.MTWW_BlocksHorseTravel(-1) || !CanTravel(wagon, false);

        float targetSpeed;
        if (drive > 0)
        {
            targetSpeed = MTWW_WALK_SPEED;
            if (boost && !m_Horse.IsHorseWounded())
                targetSpeed = MTWW_GALLOP_SPEED;
        }
        if (drive < 0)
            targetSpeed = -0.90;

        float dt = Math.Clamp(pDt, 0, 0.08);
        float accelerate = 3.2;
        if (targetSpeed == MTWW_GALLOP_SPEED)
        {
            // Gather speed quickly at a walk, then build the gallop over a longer stride.
            float trotApproach = Math.Clamp((m_Speed - MTWW_WALK_SPEED) / (MTWW_TROT_SPEED - MTWW_WALK_SPEED), 0, 1);
            accelerate = Math.Lerp(3.2, 1.60, trotApproach);
        }
        float decelerate = 4.8;
        if (drive > 0 && m_Speed > MTWW_TROT_SPEED && targetSpeed == MTWW_WALK_SPEED)
            decelerate = 3.6;
        if (obstructed)
            m_Speed = 0;
        else
            m_Speed += Math.Clamp(targetSpeed - m_Speed, -dt * decelerate, dt * accelerate);

        m_Gait = 0;
        float trotBlend = Math.Clamp((m_Speed - MTWW_WALK_SPEED) / (MTWW_TROT_SPEED - MTWW_WALK_SPEED), 0, 1);
        float gallopBlend = Math.Clamp((m_Speed - MTWW_TROT_SPEED) / (MTWW_GALLOP_SPEED - MTWW_TROT_SPEED), 0, 1);
        if (m_Speed > 0.03)
        {
            m_Gait = Math.Lerp(MTWW_WALK_GAIT, MTWW_TROT_GAIT, trotBlend);
            m_Gait = Math.Lerp(m_Gait, MTWW_GALLOP_GAIT, gallopBlend);
        }
        if (m_Speed < -0.03)
            m_Gait = 2.65;
        float direction;
        if (m_Speed < -0.03)
            direction = 180;
        // Heading belongs to the horse. A rate change at low speed makes a parked turn gentler.
        float speed = Math.AbsFloat(m_Speed);
        float turnRate = Math.Lerp(28.0, 42.0, Math.Clamp(speed / MTWW_WALK_SPEED, 0, 1));
        turnRate = Math.Lerp(turnRate, 30.0, trotBlend);
        m_YawRate = steer * Math.Lerp(turnRate, 21.0, gallopBlend);
        if (dt > 0)
        {
            vector draft = wagon.MTWW_GetDraftDirection(m_Horse.GetPosition());
            vector facing = Vector(m_Yaw, 0, 0).AnglesToVector() * m_FacingSign;
            float shoulderAngle = wagon.MTWW_GetPullAngle(draft, facing);
            // Let the rider turn back toward the shafts immediately, but ease near the harness limit.
            if (m_YawRate * shoulderAngle > 0)
                m_YawRate = m_YawRate * Math.Clamp((MTWW_HARNESS_TURN_LIMIT - Math.AbsFloat(shoulderAngle)) / 12.0, 0, 1);
            float requested = shoulderAngle + m_YawRate * dt;
            float limitedTurn = Math.Clamp(requested, -MTWW_HARNESS_TURN_LIMIT, MTWW_HARNESS_TURN_LIMIT) - shoulderAngle;
            m_YawRate = Math.Clamp(limitedTurn / dt, -42.0, 42.0);
        }

        if (m_Graph)
        {
            m_Graph.SetWild(this, false);
            m_Graph.SetSpeed(this, m_Gait);
            m_Graph.SetTurn(this, m_YawRate * dt * 6.2);
            m_Graph.SetLookXAngle(this, m_YawRate * 0.28);
        }
        if (m_Direction >= 0)
            PreAnim_SetFloat(m_Direction, direction);
    }

    protected bool CanTravel(MT_WesternWagon wagon, bool forward)
    {
        m_HorseIgnore.Clear();
        m_HorseHits.Clear();
        m_HorseIgnore.Insert(m_Horse);
        m_HorseIgnore.Insert(wagon);
        PlayerBase driver = wagon.MTWW_GetDriver();
        if (driver)
            m_HorseIgnore.Insert(driver);
        float probeHeight = 1.25;
        float probeDistance = -m_FacingSign;
        vector probeSize = "0.68 1.25 1.26";
        if (forward)
        {
            probeHeight = 1.45;
            probeDistance = 1.5 * m_FacingSign;
            probeSize = "0.72 1.48 1.46";
        }
        vector probe = m_Horse.ModelToWorld(Vector(0, probeHeight, probeDistance));
        GetGame().IsBoxColliding(probe, m_Horse.GetOrientation(), probeSize, m_HorseIgnore, m_HorseHits);
        foreach (Object hit : m_HorseHits)
        {
            if (hit && !hit.IsBush() && !hit.IsDayZCreature())
                return false;
        }
        return true;
    }

    override void PrePhysUpdate(float pDt)
    {
        if (!m_Active)
            return;
        float dt = Math.Clamp(pDt, 0, 0.08);
        vector nativeDelta;
        PrePhys_GetTranslation(nativeDelta);
        PrePhys_SetTranslation(Vector(0, nativeDelta[1], m_Speed * dt * m_FacingSign));
        m_Yaw = Math.NormalizeAngle(m_Yaw + m_YawRate * dt);
        float correction = Math.DiffAngle(m_Yaw, m_Horse.GetOrientation()[0]);
        if (Math.AbsFloat(correction) > 0.06)
        {
            vector rotation[3];
            float turn[4];
            Math3D.YawPitchRollMatrix(Vector(correction, 0, 0), rotation);
            Math3D.MatrixToQuat(rotation, turn);
            PrePhys_SetRotation(turn);
        }
    }

    override bool PostPhysUpdate(float pDt)
    {
        if (m_Active)
        {
            vector basis[3];
            float rotation[4];
            PostPhys_GetRotation(rotation);
            Math3D.QuatToMatrix(rotation, basis);
            vector orientation = Math3D.MatrixToAngles(basis);
            // Recover heading only when animation or a contact actually displaced it.
            if (Math.AbsFloat(Math.DiffAngle(m_Yaw, orientation[0])) > 0.35)
            {
                orientation[0] = m_Yaw;
                Math3D.YawPitchRollMatrix(orientation, basis);
                Math3D.MatrixToQuat(basis, rotation);
                PostPhys_SetRotation(rotation);
            }
        }
        return m_Active;
    }
};

modded class Horse_Base
{
    protected MT_WesternWagon m_MTWW_TowWagon;
    protected bool m_MTWW_InHarness;
    protected int m_MTWW_HarnessFacing;
    protected float m_MTWW_HarnessHeading;
    protected dBlock m_MTWW_WagonCollision;

    void Horse_Base()
    {
        RegisterNetSyncVariableBool("m_MTWW_InHarness");
        RegisterNetSyncVariableInt("m_MTWW_HarnessFacing", -1, 1);
    }

    bool MTWW_IsInHarness()
    {
        return m_MTWW_InHarness;
    }

    MT_WesternWagon MTWW_GetTowWagon()
    {
        return m_MTWW_TowWagon;
    }

    float MTWW_GetHarnessHeading()
    {
        return m_MTWW_HarnessHeading;
    }

    float MTWW_GetFacingSign()
    {
        if (m_MTWW_HarnessFacing != 0)
            return m_MTWW_HarnessFacing;
        return MTWW_ReadAnatomicalFacing();
    }

    vector MTWW_Forward()
    {
        return GetDirection() * MTWW_GetFacingSign();
    }

    protected int MTWW_ReadAnatomicalFacing()
    {
        int headBone = GetBoneIndexByName("Head");
        if (headBone < 0)
            headBone = GetBoneIndexByName("Reins_Bn_Head_L");
        int bodyBone = GetBoneIndexByName("Pelvis");
        if (bodyBone < 0)
            bodyBone = GetBoneIndexByName("spine1");
        if (headBone >= 0 && bodyBone >= 0)
        {
            vector head = WorldToModel(GetBonePositionWS(headBone));
            vector body = WorldToModel(GetBonePositionWS(bodyBone));
            float difference = head[2] - body[2];
            if (difference > 0.40 && difference < 2.80)
                return 1;
            if (difference < -0.40 && difference > -2.80)
                return -1;
        }
        // The current stock horse faces model -Z when its bones have not streamed in.
        return -1;
    }

    bool MTWW_CanHitchFor(PlayerBase player)
    {
        if (!player || m_MTWW_InHarness || !IsAlive() || IsSetForDeletion() || !HaveBridle())
            return false;
        // Hunterz keeps the wild flag server-local. The bridle and owner stream to clients.
        if (GetGame().IsServer() && IsWild())
            return false;
        if (GetRiderId() != 0 || GetAnimalCmd() == AnimalCmd.PLRCONTROL || GetAnimalCmd() == AnimalCmd.LEADING || IsJumping())
            return false;
        return !IsHorseLocked() || GetOwnerId() == player.GetAnimalOwnerID();
    }

    bool MTWW_BeginHarness(MT_WesternWagon wagon, PlayerBase player)
    {
        if (!GetGame().IsServer() || !wagon || !MTWW_CanHitchFor(player))
            return false;
        m_MTWW_TowWagon = wagon;
        m_MTWW_InHarness = true;
        m_MTWW_HarnessFacing = MTWW_ReadAnatomicalFacing();
        m_MTWW_HarnessHeading = GetOrientation()[0];
        m_MTWW_WagonCollision = dBodyCollisionBlock(this, wagon);
        SetAnimalCmd(AnimalCmd.TAME);
        SetLifetime(360000);
        SetSynchDirty();
        return true;
    }

    void MTWW_EndHarness(MT_WesternWagon wagon)
    {
        if (!GetGame().IsServer() || !wagon || m_MTWW_TowWagon != wagon)
            return;
        m_MTWW_TowWagon = null;
        m_MTWW_InHarness = false;
        if (m_MTWW_WagonCollision)
        {
            dBodyRemoveBlock(this, m_MTWW_WagonCollision);
            m_MTWW_WagonCollision = null;
        }
        m_AGDirection = 0;
        m_HorseTurn = 0;
        DayZAnimalInputController controller = GetInputController();
        if (controller)
        {
            controller.OverrideHeading(false, 0);
            controller.OverrideTurnSpeed(false, 0);
            controller.OverrideMovementSpeed(false, 0);
        }
        if (m_AIAgent)
            m_AIAgent.SetKeepInIdle(false);
        if (IsAlive() && !IsSetForDeletion())
            SetAnimalCmd(AnimalCmd.STAYHERE);
        SetSynchDirty();
    }

    override bool ModCommandHandlerAfter(float pDt, int pCurrentCommandID, bool pCurrentCommandFinished)
    {
        MT_WesternWagon wagon = m_MTWW_TowWagon;
        if (!GetGame() || !GetGame().IsServer() || !wagon)
            return super.ModCommandHandlerAfter(pDt, pCurrentCommandID, pCurrentCommandFinished);
        if (!IsAlive() || !HaveBridle() || IsSetForDeletion() || wagon.IsSetForDeletion() || wagon.MTWW_GetHorse() != this || GetRiderId() != 0)
        {
            wagon.MTWW_BreakHitch();
            MTWW_EndHarness(wagon);
            return super.ModCommandHandlerAfter(pDt, pCurrentCommandID, pCurrentCommandFinished);
        }
        if (GetAnimalCmd() != AnimalCmd.TAME)
            SetAnimalCmd(AnimalCmd.TAME);
        MTWW_HarnessCommand command = MTWW_HarnessCommand.Cast(GetCommand_Script());
        if (command)
        {
            bool wounded = GetHealth("", "") < GetMaxHealth("", "");
            if (IsHorseWounded() != wounded)
                SetHorseWounded();
            float gait = command.GetGait();
            if (Math.AbsFloat(GetHorseSpeed() - gait) >= 0.001)
            {
                // Native locomotion needs the movement intent as well as the animation graph.
                DayZAnimalInputController controller = GetInputController();
                if (controller)
                    controller.OverrideMovementSpeed(true, gait);
                SetHorseSpeed(gait);
            }
            return true;
        }
        bool handled = super.ModCommandHandlerAfter(pDt, pCurrentCommandID, pCurrentCommandFinished);
        if (m_AIAgent)
            m_AIAgent.SetKeepInIdle(true);
        if (!handled && pCurrentCommandID == DayZAnimalConstants.COMMANDID_MOVE)
        {
            StartCommand_Script(new MTWW_HarnessCommand(this));
            return true;
        }
        return handled;
    }

    override void EEKilled(Object killer)
    {
        if (GetGame() && GetGame().IsServer() && m_MTWW_TowWagon)
            m_MTWW_TowWagon.MTWW_BreakHitch();
        super.EEKilled(killer);
    }

    override void EEDelete(EntityAI parent)
    {
        if (GetGame() && GetGame().IsServer() && m_MTWW_TowWagon)
            m_MTWW_TowWagon.MTWW_BreakHitch();
        super.EEDelete(parent);
    }
};

modded class ActionControlHorse
{
    override bool ActionCondition(PlayerBase player, ActionTarget target, ItemBase item)
    {
        Horse_Base horse = Horse_Base.Cast(target.GetObject());
        return horse && !horse.MTWW_IsInHarness() && super.ActionCondition(player, target, item);
    }
};

modded class ActionLeadHorse
{
    override bool ActionCondition(PlayerBase player, ActionTarget target, ItemBase item)
    {
        Horse_Base horse = Horse_Base.Cast(target.GetObject());
        return horse && !horse.MTWW_IsInHarness() && super.ActionCondition(player, target, item);
    }
};

modded class ActionStayHereHorse
{
    override bool ActionCondition(PlayerBase player, ActionTarget target, ItemBase item)
    {
        Horse_Base horse = Horse_Base.Cast(target.GetObject());
        return horse && !horse.MTWW_IsInHarness() && super.ActionCondition(player, target, item);
    }
};
