modded class PlayerBase
{
    bool ReinPoseProbeStimulus(out int steer)
    {
        steer = 0;
        return false;
    }

    bool ReinPoseProbeMotion(out string episode, out string stage, out int steer, out bool trot)
    {
        return false;
    }
};

modded class MT_WesternWagon
{
    protected float m_ReinPoseProbeNext;
    protected bool m_ReinPoseProbeReadGraph;

    override protected void MTWW_UpdateTack(vector chassis[4])
    {
        super.MTWW_UpdateTack(chassis);

        // The normal client has already rendered and pooled both leather reins.
        PlayerBase driver = MTWW_GetDriver();
        if (!driver || driver != GetGame().GetPlayer() || driver.GetParent() != this)
            return;

        float now = GetGame().GetTickTime();
        if (now < m_ReinPoseProbeNext)
            return;
        m_ReinPoseProbeNext = now + 0.10;

        ReinPoseProbeRecordMotion(driver, now, chassis);
        vector driverPose[4];
        driver.GetRenderTransform(driverPose);
        vector leftPalm, rightPalm, leftWrist, rightWrist, leftFoot, rightFoot, pelvis, leftRein, rightRein;
        string leftBones, rightBones, leftReference, rightReference;
        bool leftPalmReady = ReinPoseProbeHand(driver, true, driverPose, leftPalm, leftWrist, leftReference, leftBones);
        bool rightPalmReady = ReinPoseProbeHand(driver, false, driverPose, rightPalm, rightWrist, rightReference, rightBones);
        bool leftFootReady = ReinPoseProbeBone(driver, "LeftFoot", driverPose, leftFoot);
        bool rightFootReady = ReinPoseProbeBone(driver, "RightFoot", driverPose, rightFoot);
        bool pelvisReady = ReinPoseProbeBone(driver, "Pelvis", driverPose, pelvis);
        bool leftReinReady = ReinPoseProbeLineHead(1, leftRein);
        bool rightReinReady = ReinPoseProbeLineHead(MTWW_STRAPS_PER_SIDE + 1, rightRein);
        bool benchReady = MTWW_BenchCommand.Cast(driver.GetCommand_Script()) != null;
        if (benchReady && !m_ReinPoseProbeReadGraph)
        {
            m_ReinPoseProbeReadGraph = true;
            bool activeGraph = driver.GetAnimInterface().BindVariableBool("MTWW_WagonReinGraph") >= 0;
            Print("[WesternWagonClientReinsGraph] active=" + activeGraph);
        }
        bool ready = leftPalmReady && rightPalmReady && leftFootReady && rightFootReady && pelvisReady && leftReinReady && rightReinReady && benchReady;
        int steer = ReinPoseProbeInput(driver);
        float leftGap = -1;
        float rightGap = -1;
        if (leftPalmReady && leftReinReady)
            leftGap = vector.Distance(leftPalm, leftRein);
        if (rightPalmReady && rightReinReady)
            rightGap = vector.Distance(rightPalm, rightRein);
        string references = " refs=" + leftReference + "/" + rightReference;
        string gapDetails = " gaps=" + leftGap + "/" + rightGap;
        string boneDetails = " leftBones=" + leftBones + " rightBones=" + rightBones;
        if (!ready)
        {
            if (leftPalmReady)
                boneDetails = boneDetails + " leftWagon=" + ReinPoseProbeLocal(leftPalm, chassis);
            if (rightPalmReady)
                boneDetails = boneDetails + " rightWagon=" + ReinPoseProbeLocal(rightPalm, chassis);
            Print("[WesternWagonClientReins] t=" + now + " steer=" + steer + " ready=false bench=" + benchReady + " palms=" + leftPalmReady + "/" + rightPalmReady + " lines=" + leftReinReady + "/" + rightReinReady + references + gapDetails + boneDetails);
            return;
        }

        float crossedGap = Math.Min(vector.Distance(leftPalm, rightRein), vector.Distance(rightPalm, leftRein));
        string diagnostic;
        if (leftReference != "knuckle" || rightReference != "knuckle")
            diagnostic = boneDetails;
        Print("[WesternWagonClientReins] t=" + now + " steer=" + steer + " ready=true palms=" + ReinPoseProbeLocal(leftPalm, chassis) + "/" + ReinPoseProbeLocal(rightPalm, chassis) + " reins=" + ReinPoseProbeLocal(leftRein, chassis) + "/" + ReinPoseProbeLocal(rightRein, chassis) + " feet=" + ReinPoseProbeLocal(leftFoot, chassis) + "/" + ReinPoseProbeLocal(rightFoot, chassis) + " pelvis=" + ReinPoseProbeLocal(pelvis, chassis) + gapDetails + " crossed=" + crossedGap + references + " wrists=" + ReinPoseProbeLocal(leftWrist, chassis) + "/" + ReinPoseProbeLocal(rightWrist, chassis) + diagnostic);
    }

    protected void ReinPoseProbeRecordMotion(PlayerBase driver, float now, vector chassis[4])
    {
        string episode, stage;
        int steer;
        bool trot;
        if (!driver.ReinPoseProbeMotion(episode, stage, steer, trot))
            return;
        Horse_Base horse = MTWW_GetHorse();
        if (!horse)
            return;
        vector horsePose[4];
        horse.GetRenderTransform(horsePose);
        vector horseFacing = horsePose[2] * horse.MTWW_GetFacingSign();
        Print("[WesternWagonMovingReins] t=" + now + " episode=" + episode + " stage=" + stage + " steer=" + steer + " trot=" + trot + " wagon=" + chassis[3] + " wagonFacing=" + chassis[2] + " horse=" + horsePose[3] + " horseFacing=" + horseFacing);
        Print("[WesternWagonClientGait] t=" + now + " gait=" + horse.GetHorseSpeed());
    }

    protected bool ReinPoseProbeBone(PlayerBase driver, string name, vector pose[4], out vector point)
    {
        int index = driver.GetBoneIndexByName(name);
        if (index == -1)
            return false;
        vector bone = driver.GetBonePositionMS(index);
        if (bone == vector.Zero)
            return false;
        point = bone.Multiply4(pose);
        return true;
    }

    protected bool ReinPoseProbeHand(PlayerBase driver, bool left, vector pose[4], out vector point, out vector wristWorld, out string handSource, out string detail)
    {
        string wristName = "RightHand";
        string middleName = "RightHandMiddle1";
        vector gripOffset = "-0.0591 -0.0095 -0.0031";
        if (left)
        {
            wristName = "LeftHand";
            middleName = "LeftHandMiddle1";
            gripOffset = "0.0591 0.0095 0.0031";
        }
        int wristBone = driver.GetBoneIndexByName(wristName);
        int middleBone = driver.GetBoneIndexByName(middleName);
        handSource = "unavailable";
        detail = wristBone.ToString() + "/" + middleBone.ToString();
        // Named human bone keys are signed hashes, so only -1 signals absence.
        if (wristBone == -1)
            return false;
        vector wrist = driver.GetBonePositionMS(wristBone);
        vector middle;
        if (middleBone != -1)
            middle = driver.GetBonePositionMS(middleBone);
        vector hand = middle - wrist;
        float span = hand.LengthSq();
        detail = detail + "@" + wrist + "/" + middle + " spanSq=" + span;
        if (wrist == vector.Zero || wrist.LengthSq() > 9)
        {
            vector worldBone = driver.GetBonePositionWS(wristBone);
            vector simulated[4];
            driver.GetTransform(simulated);
            detail = detail + " worldWrist=" + worldBone;
            if (worldBone == vector.Zero || vector.DistanceSq(worldBone, simulated[3]) > 9)
                return false;
            vector localWrist = ReinPoseProbeLocal(worldBone, simulated);
            wristWorld = localWrist.Multiply4(pose);
            handSource = "wrist_only";
            point = wristWorld;
            return true;
        }

        wristWorld = wrist.Multiply4(pose);
        if (middleBone != -1 && middle != vector.Zero && span > 0.0004 && span < 0.045)
        {
            handSource = "knuckle";
            point = (wrist + hand * 0.68).Multiply4(pose);
            return true;
        }

        // Read the native wrist matrix independently of the production rope attachment.
        vector wristPose[4];
        driver.GetBoneTransformMS(wristBone, wristPose);
        vector wristOffset = gripOffset.Multiply3(wristPose);
        float offsetLengthSq = wristOffset.LengthSq();
        if (vector.DistanceSq(wrist, wristPose[3]) < 0.0009 && offsetLengthSq > 0.0025 && offsetLengthSq < 0.0049)
        {
            handSource = "wrist_transform";
            point = (wrist + wristOffset).Multiply4(pose);
            return true;
        }

        handSource = "wrist_only";
        point = wristWorld;
        detail = detail + " transformOrigin=" + wristPose[3] + " transformOffsetSq=" + offsetLengthSq;
        return true;
    }

    protected bool ReinPoseProbeLineHead(int index, out vector point)
    {
        if (index >= m_MTWW_Lines.Count())
            return false;
        Object line = m_MTWW_Lines[index];
        if (!line || !line.MemoryPointExists("line_start"))
            return false;
        vector renderedLine[4];
        line.GetRenderTransform(renderedLine);
        point = line.GetMemoryPointPos("line_start").Multiply4(renderedLine);
        return true;
    }

    protected vector ReinPoseProbeLocal(vector point, vector chassis[4])
    {
        vector offset = point - chassis[3];
        return Vector(vector.Dot(offset, chassis[0]), vector.Dot(offset, chassis[1]), vector.Dot(offset, chassis[2]));
    }

    protected int ReinPoseProbeInput(PlayerBase driver)
    {
        int steer;
        if (driver.ReinPoseProbeStimulus(steer))
            return steer;
        steer = 0;
        UAInput left = GetUApi().GetInputByID(UAMoveLeft);
        UAInput right = GetUApi().GetInputByID(UAMoveRight);
        if (left && left.LocalValue() > 0.5)
            steer--;
        if (right && right.LocalValue() > 0.5)
            steer++;
        return steer;
    }
};
