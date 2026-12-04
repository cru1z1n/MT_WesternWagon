class MTWW_ReinAnimation
{
    static const int WAGON_VEHICLE_TYPE = 27;
    static const string GRAPH_MARKER = "MTWW_WagonReinGraph";

    static float Blend(float current, float target, float elapsed)
    {
        float weight = 1.0 - Math.Pow(0.5, Math.Clamp(elapsed, 0, 0.12) / 0.075);
        return Math.Lerp(current, target, weight);
    }
};

class MTWW_BenchCommand : HumanCommandScript
{
    protected PlayerBase m_Driver;
    protected int m_VehicleTypeVar;
    protected int m_BenchVehicleType;
    protected int m_Enter;
    protected int m_Exit;
    protected int m_Steering;
    protected float m_Turn;
    protected float m_ExitTime;
    protected bool m_Leaving;

    void MTWW_BenchCommand(Human person)
    {
        m_Driver = PlayerBase.Cast(person);
        HumanAnimInterface graph = person.GetAnimInterface();
        m_VehicleTypeVar = graph.BindVariableInt("VehicleType");
        m_BenchVehicleType = VehicleAnimInstances.V3S;
        if (graph.BindVariableBool(MTWW_ReinAnimation.GRAPH_MARKER) >= 0)
            m_BenchVehicleType = MTWW_ReinAnimation.WAGON_VEHICLE_TYPE;
        m_Enter = graph.BindCommand("CMD_Vehicle_GetIn");
        m_Exit = graph.BindCommand("CMD_Vehicle_GetOut");
        m_Steering = graph.BindVariableFloat("VehicleSteering");
    }

    override void OnActivate()
    {
        if (m_Driver && m_Driver.MTWW_GetLinkedWagon())
        {
            m_Driver.MTWW_SetRemoteReinSteering(true);
            m_Driver.MTWW_SetBenchPhysics(true);
        }
        if (m_VehicleTypeVar >= 0 && m_Enter >= 0)
        {
            PreAnim_SetInt(m_VehicleTypeVar, m_BenchVehicleType);
            PreAnim_CallCommand(m_Enter, 0, 0);
        }
    }

    override void OnDeactivate()
    {
        if (m_Driver)
        {
            m_Driver.MTWW_SetRemoteReinSteering(false);
            m_Driver.MTWW_SetBenchPhysics(false);
        }
    }

    float GetReinSteering()
    {
        return m_Turn;
    }

    override void PreAnimUpdate(float pDt)
    {
        if (!m_Driver || !m_Driver.MTWW_GetLinkedWagon() || !m_Driver.IsAlive() || m_Driver.IsUnconscious())
        {
            if (m_Driver)
                m_Driver.MTWW_SetBenchPhysics(false);
            if (!m_Leaving && m_Exit >= 0)
                PreAnim_CallCommand(m_Exit, 0, 0);
            m_Leaving = true;
            m_ExitTime += pDt;
            return;
        }
        if (m_Steering >= 0)
        {
            m_Turn = MTWW_ReinAnimation.Blend(m_Turn, m_Driver.MTWW_GetReinSteerTarget(), pDt);
            PreAnim_SetFloat(m_Steering, m_Turn);
        }
    }

    override void PrePhysUpdate(float pDt)
    {
        if (!m_Leaving)
            PrePhys_SetTranslation(vector.Zero);
    }

    override bool PostPhysUpdate(float pDt)
    {
        if (!m_Leaving && m_Driver && m_Driver.IsAlive() && !m_Driver.IsUnconscious())
        {
            MT_WesternWagon wagon = m_Driver.MTWW_GetLinkedWagon();
            if (wagon)
            {
                vector driverRoot = m_Driver.GetPosition();
                vector physicsOrigin;
                PostPhys_GetPosition(physicsOrigin);
                vector seat = m_Driver.MTWW_GetBenchOrigin(wagon);
                float heightError = seat[1] - driverRoot[1];
                float distance = Math.AbsFloat(heightError);
                // The wagon-relative attachment carries horizontal movement.
                if (distance > 0.05 && distance < 1.0 && vector.DistanceSq(physicsOrigin, driverRoot) < 1.44)
                {
                    physicsOrigin[1] = physicsOrigin[1] + heightError * Math.Clamp(pDt * 10.0, 0, 1);
                    PostPhys_SetPosition(physicsOrigin);
                }
            }
        }
        return !m_Leaving || m_ExitTime < 0.35;
    }
};

modded class PlayerBase
{
    static const int MTWW_CONTROL_INPUT = 7804380;
    protected MT_WesternWagon m_MTWW_Link;
    protected dBlock m_MTWW_CollisionBlock;
    protected bool m_MTWW_BenchPhysicsSuppressed;
    protected int m_MTWW_RemoteSteeringVar = -1;
    protected float m_MTWW_RemoteReinSteer;
    protected bool m_MTWW_ExitArmed;
    protected bool m_MTWW_SendExit;
    protected float m_MTWW_NextPacket;
    protected float m_MTWW_VisualSteer;
    protected int m_MTWW_LastDrive;
    protected int m_MTWW_LastSteer;
    protected bool m_MTWW_LastTrot;
    protected vector m_MTWW_ReinPalm[2];

    MT_WesternWagon MTWW_GetLinkedWagon()
    {
        if (m_MTWW_Link && GetParent() == m_MTWW_Link)
            return m_MTWW_Link;
        return null;
    }

    bool MTWW_LinkWagon(MT_WesternWagon wagon)
    {
        if (!wagon || wagon.MTWW_GetDriver() != this || (GetParent() && GetParent() != wagon))
            return false;
        if (MTWW_GetLinkedWagon() == wagon)
            return true;
        m_MTWW_Link = wagon;
        m_MTWW_ExitArmed = false;
        m_MTWW_SendExit = false;
        m_MTWW_NextPacket = 0;
        m_MTWW_VisualSteer = 0;
        m_MTWW_ReinPalm[0] = vector.Zero;
        m_MTWW_ReinPalm[1] = vector.Zero;
        if (!m_MTWW_CollisionBlock)
            m_MTWW_CollisionBlock = dBodyCollisionBlock(this, wagon);
        if (GetParent() != wagon)
        {
            vector localFrame[4];
            MTWW_SeatFrame(wagon, localFrame);
            LinkToLocalSpaceOf(wagon, localFrame);
        }
        if (GetParent() == wagon)
        {
            MTWW_SetRemoteReinSteering(true);
            MTWW_SetBenchPhysics(true);
            return true;
        }
        MTWW_UnlinkWagon(wagon, vector.Zero);
        return false;
    }

    void MTWW_UnlinkWagon(MT_WesternWagon wagon, vector exitPosition)
    {
        if (m_MTWW_Link != wagon)
            return;
        m_MTWW_Link = null;
        m_MTWW_VisualSteer = 0;
        MTWW_SetRemoteReinSteering(false);
        MTWW_SetBenchPhysics(false);
        if (GetParent() == wagon)
        {
            UnlinkFromLocalSpace();
            if (GetGame().IsServer() || IsControlledPlayer())
                SetPosition(exitPosition);
        }
        if (m_MTWW_CollisionBlock)
        {
            dBodyRemoveBlock(this, m_MTWW_CollisionBlock);
            m_MTWW_CollisionBlock = null;
        }
    }

    void MTWW_SetRemoteReinSteering(bool seated)
    {
        if (GetInstanceType() != DayZPlayerInstanceType.INSTANCETYPE_REMOTE)
            return;
        if (seated)
        {
            if (m_MTWW_RemoteSteeringVar < 0)
                m_MTWW_RemoteSteeringVar = GetAnimInterface().BindVariableFloat("VehicleSteering");
            return;
        }
        if (m_MTWW_RemoteSteeringVar >= 0)
            AnimSetFloat(m_MTWW_RemoteSteeringVar, 0);
        m_MTWW_RemoteSteeringVar = -1;
        m_MTWW_RemoteReinSteer = 0;
    }

    void MTWW_SetBenchPhysics(bool seated)
    {
        if (seated == m_MTWW_BenchPhysicsSuppressed)
            return;
        if (seated && (!MTWW_GetLinkedWagon() || !IsAlive() || IsUnconscious() || !dBodyIsSet(this)))
            return;
        m_MTWW_BenchPhysicsSuppressed = seated;
        if (!dBodyIsSet(this))
            return;
        // Keep the linked command in charge of placement above the wagon bed.
        dBodyEnableGravity(this, !seated);
        if (seated)
            dBodyActive(this, ActiveState.INACTIVE);
        else
            dBodyActive(this, ActiveState.ALWAYS_ACTIVE);
    }

    vector MTWW_GetBenchOrigin(MT_WesternWagon wagon)
    {
        vector seat = wagon.WorldToModel(wagon.MTWW_GetSeatWorld());
        // The native truck driver pose places its pelvis above the command origin.
        seat[1] = seat[1] - 0.05;
        return wagon.ModelToWorld(seat);
    }

    protected void MTWW_SeatFrame(MT_WesternWagon wagon, out vector localFrame[4])
    {
        vector parent[4], upright[4];
        wagon.GetTransform(parent);
        vector heading = parent[2];
        heading[1] = 0;
        heading.Normalize();
        Math3D.DirectionAndUpMatrix(heading, vector.Up, upright);
        upright[3] = MTWW_GetBenchOrigin(wagon);
        Math3D.MatrixInvMultiply4(parent, upright, localFrame);
    }

    override void OnPhysMove(float dt, vector transform[4])
    {
        super.OnPhysMove(dt, transform);
        MT_WesternWagon wagon = MTWW_GetLinkedWagon();
        if (wagon)
            MTWW_SeatFrame(wagon, transform);
    }

    override bool HeadingModel(float pDt, SDayZPlayerHeadingModel pModel)
    {
        if (MTWW_GetLinkedWagon())
            return false;
        return super.HeadingModel(pDt, pModel);
    }

    override bool CanJump()
    {
        return !MTWW_GetLinkedWagon() && super.CanJump();
    }

    override bool CanClimb(int climbType, SHumanCommandClimbResult climbRes)
    {
        return !MTWW_GetLinkedWagon() && super.CanClimb(climbType, climbRes);
    }

    override bool ModCommandHandlerBefore(float pDt, int pCurrentCommandID, bool pCurrentCommandFinished)
    {
        if (super.ModCommandHandlerBefore(pDt, pCurrentCommandID, pCurrentCommandFinished))
            return true;
        MT_WesternWagon wagon = MTWW_GetLinkedWagon();
        if (!wagon || !IsAlive() || IsUnconscious())
            return false;
        if (!GetGame().IsDedicatedServer() && IsControlledPlayer())
            MTWW_PollDriverInput(wagon);
        if (GetInputController())
            GetInputController().OverrideMovementSpeed(HumanInputControllerOverrideType.ONE_FRAME, 0);
        if (pCurrentCommandID == DayZPlayerConstants.COMMANDID_MOVE)
        {
            StartCommand_Script(new MTWW_BenchCommand(this));
            return true;
        }
        return false;
    }

    float MTWW_GetReinSteerTarget()
    {
        MT_WesternWagon wagon = MTWW_GetLinkedWagon();
        if (!wagon) return 0;
        if (!GetGame().IsDedicatedServer() && this == PlayerBase.Cast(GetGame().GetPlayer()))
            return m_MTWW_VisualSteer;
        return wagon.MTWW_GetDriverSteering();
    }

    float MTWW_GetReinSteering()
    {
        if (!MTWW_GetLinkedWagon()) return 0;
        MTWW_BenchCommand command = MTWW_BenchCommand.Cast(GetCommand_Script());
        if (command) return command.GetReinSteering();
        if (m_MTWW_RemoteSteeringVar >= 0) return m_MTWW_RemoteReinSteer;
        return MTWW_GetReinSteerTarget();
    }

    override void EOnFrame(IEntity other, float timeSlice)
    {
        super.EOnFrame(other, timeSlice);
        if (m_MTWW_RemoteSteeringVar < 0 || MTWW_BenchCommand.Cast(GetCommand_Script())) return;
        MT_WesternWagon wagon = MTWW_GetLinkedWagon();
        if (!wagon) return;
        m_MTWW_RemoteReinSteer = MTWW_ReinAnimation.Blend(m_MTWW_RemoteReinSteer, wagon.MTWW_GetDriverSteering(), timeSlice);
        AnimSetFloat(m_MTWW_RemoteSteeringVar, m_MTWW_RemoteReinSteer);
    }

    bool MTWW_GetReinHand(bool left, vector chassis[4], out vector world)
    {
        if (!IsAlive() || IsUnconscious()) return false;
        int sideIndex = 1;
        string wristName = "RightHand";
        string knuckleName = "RightHandMiddle1";
        vector neutral = "0.215 1.979 1.139";
        vector palmOffset = "-0.0591 -0.0095 -0.0031";
        if (left)
        {
            sideIndex = 0;
            wristName = "LeftHand";
            knuckleName = "LeftHandMiddle1";
            neutral[0] = -0.215;
            palmOffset = "0.0591 0.0095 0.0031";
        }
        vector frame[4];
        GetRenderTransform(frame);
        int wristBone = GetBoneIndexByName(wristName);
        // Survivor joints use signed bone keys. Only -1 indicates lookup failure.
        if (wristBone != -1)
        {
            vector wrist = GetBonePositionMS(wristBone);
            if (wrist != vector.Zero && vector.DistanceSq(wrist.Multiply4(frame), neutral.Multiply4(chassis)) < 0.81)
            {
                // The finger bones can drop out independently at a lower animation LOD.
                // The equivalent grip point on the wrist still follows the same hand.
                vector wristPose[4];
                GetBoneTransformMS(wristBone, wristPose);
                vector palm = wrist + palmOffset.Multiply3(wristPose);
                int knuckleBone = GetBoneIndexByName(knuckleName);
                if (knuckleBone != -1)
                {
                    vector knuckle = GetBonePositionMS(knuckleBone);
                    float span = vector.DistanceSq(wrist, knuckle);
                    if (span > 0.0004 && span < 0.045) palm = wrist + (knuckle - wrist) * 0.68;
                }
                m_MTWW_ReinPalm[sideIndex] = palm;
            }
        }
        vector sample = m_MTWW_ReinPalm[sideIndex];
        if (sample == vector.Zero) return false;
        world = sample.Multiply4(frame);
        return true;
    }

    protected bool MTWW_KeyDown(int action)
    {
        UAInput key = GetUApi().GetInputByID(action);
        return key && key.LocalValue() > 0.5;
    }

    protected bool MTWW_KeyPressed(int action)
    {
        UAInput key = GetUApi().GetInputByID(action);
        return key && key.LocalPress();
    }

    protected void MTWW_PollDriverInput(MT_WesternWagon wagon)
    {
        int drive, steer;
        bool trot;
        if (!GetGame().GetUIManager().GetMenu())
        {
            if (MTWW_KeyDown(UAMoveBack))
                drive = -1;
            else if (MTWW_KeyDown(UAMoveForward))
                drive = 1;
            if (MTWW_KeyDown(UAMoveRight))
                steer++;
            if (MTWW_KeyDown(UAMoveLeft))
                steer--;
            trot = drive > 0 && MTWW_KeyDown(UATurbo);
            if (m_MTWW_ExitArmed && (MTWW_KeyPressed(UAAction) || MTWW_KeyPressed(UAGetOver)))
                m_MTWW_SendExit = true;
            m_MTWW_ExitArmed = !MTWW_KeyDown(UAAction) && !MTWW_KeyDown(UAGetOver);
        }
        m_MTWW_VisualSteer = steer;
        float now = GetGame().GetTickTime();
        if (!m_MTWW_SendExit && now < m_MTWW_NextPacket && drive == m_MTWW_LastDrive && steer == m_MTWW_LastSteer && trot == m_MTWW_LastTrot)
            return;
        if (GetGame().IsServer())
        {
            if (m_MTWW_SendExit)
                wagon.MTWW_LeaveSeat(this);
            else
                wagon.MTWW_SetDrive(this, drive, steer, trot);
        }
        else
        {
            if (!ScriptInputUserData.CanStoreInputUserData())
                return;
            ScriptInputUserData input = new ScriptInputUserData;
            input.Write(MTWW_CONTROL_INPUT);
            input.Write(drive);
            input.Write(steer);
            input.Write(trot);
            input.Write(m_MTWW_SendExit);
            input.Send();
        }
        m_MTWW_LastDrive = drive;
        m_MTWW_LastSteer = steer;
        m_MTWW_LastTrot = trot;
        m_MTWW_SendExit = false;
        m_MTWW_NextPacket = now + 0.18;
    }

    override bool OnInputUserDataProcess(int userDataType, ParamsReadContext ctx)
    {
        if (userDataType != MTWW_CONTROL_INPUT)
            return super.OnInputUserDataProcess(userDataType, ctx);
        MT_WesternWagon wagon = MTWW_GetLinkedWagon();
        if (!GetGame().IsServer() || !wagon || wagon.MTWW_GetDriver() != this)
            return true;
        int drive, steer;
        bool trot, leave;
        if (ctx.Read(drive) && ctx.Read(steer) && ctx.Read(trot) && ctx.Read(leave))
        {
            if (leave)
                wagon.MTWW_LeaveSeat(this);
            else
                wagon.MTWW_SetDrive(this, drive, steer, trot);
        }
        return true;
    }

    protected void MTWW_ReleaseSeatIfLinked()
    {
        if (GetGame() && GetGame().IsServer() && m_MTWW_Link)
            m_MTWW_Link.MTWW_ReleaseInvalidDriver(this);
    }

    override void EEKilled(Object killer)
    {
        MTWW_SetRemoteReinSteering(false);
        MTWW_SetBenchPhysics(false);
        MTWW_ReleaseSeatIfLinked();
        super.EEKilled(killer);
    }

    override void OnDisconnect()
    {
        MTWW_SetRemoteReinSteering(false);
        MTWW_SetBenchPhysics(false);
        MTWW_ReleaseSeatIfLinked();
        super.OnDisconnect();
    }
};
