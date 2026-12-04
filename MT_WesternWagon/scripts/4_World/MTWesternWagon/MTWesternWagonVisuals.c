modded class MT_WesternWagon
{
    protected Object m_MTWW_Harness;
    protected Horse_Base m_MTWW_HarnessHorse;
    protected int m_MTWW_HarnessPivot = -1;
    protected float m_MTWW_FittedFacing;
    protected bool m_MTWW_HasHarnessSocket;
    protected bool m_MTWW_TriedHarnessParent;
    protected vector m_MTWW_HarnessSocket[4];
    protected vector m_MTWW_LastHarnessBone[4];
    static const int MTWW_REIN_SPANS = 4;
    static const int MTWW_STRAPS_PER_SIDE = 6;
    protected ref array<Object> m_MTWW_Lines = new array<Object>;
    protected ref array<Object> m_MTWW_RunningGear = new array<Object>;
    protected ref array<string> m_MTWW_GearTypes = {"MT_WesternWagonFrontVisual", "MT_WesternWagonWheelFLVisual", "MT_WesternWagonWheelFRVisual", "MT_WesternWagonWheelRLVisual", "MT_WesternWagonWheelRRVisual"};
    protected float m_MTWW_WheelCycles[4];
    protected float m_MTWW_WheelTargetCycles[4];
    protected vector m_MTWW_LastWheelPoints[4];
    protected bool m_MTWW_HasWheelPoints;
    protected float m_MTWW_RenderFrontPhase = 0.5;

    override void EEInit()
    {
        super.EEInit();
        if (!GetGame().IsDedicatedServer()) GetGame().GetUpdateQueue(CALL_CATEGORY_GAMEPLAY).Insert(MTWW_UpdateArt);
    }

    protected void MTWW_UpdateArt(float dt)
    {
        if (!GetGame().GetPlayer() || IsSetForDeletion()) return;
        vector chassis[4];
        GetRenderTransform(chassis);
        MTWW_UpdateFrontArt(dt, chassis);
        MTWW_UpdateRunningGear(dt, chassis);
        MTWW_UpdateTack(chassis);
    }

    protected void MTWW_UpdateFrontArt(float dt, vector chassis[4])
    {
        float target = m_MTWW_FrontPhase;
        Horse_Base horse = MTWW_GetHorse();
        if (horse)
        {
            vector horsePose[4];
            horse.GetRenderTransform(horsePose);
            vector axle = chassis[3] + chassis[2] * MTWW_FRONT_AXLE;
            vector draft = horsePose[3] - axle;
            if (vector.Dot(draft, chassis[2]) > 0.40) target = MTWW_GetShaftPhase(chassis[2], draft);
        }
        if (!m_MTWW_HasWheelPoints) m_MTWW_RenderFrontPhase = target;
        else
        {
            float follow = 1.0 - Math.Pow(0.5, Math.Clamp(dt, 0, 0.10) / 0.055);
            m_MTWW_RenderFrontPhase = Math.Lerp(m_MTWW_RenderFrontPhase, target, follow);
        }
    }

    protected void MTWW_UpdateTack(vector chassis[4])
    {
        Horse_Base horse = MTWW_GetHorse();
        if (!horse || horse.IsSetForDeletion())
        {
            MTWW_ClearArt();
            return;
        }
        float sign = horse.MTWW_GetFacingSign();
        if (horse != m_MTWW_HarnessHorse || sign != m_MTWW_FittedFacing)
        {
            MTWW_ClearArt();
            m_MTWW_HarnessHorse = horse;
            m_MTWW_FittedFacing = sign;
        }

        vector horsePose[4], tackPose[4];
        horse.GetRenderTransform(horsePose);
        if (!MTWW_UpdateHarnessPose(horse, sign, horsePose, tackPose)) return;
        horsePose[0] = horsePose[0] * sign;
        horsePose[2] = horsePose[2] * sign;

        while (m_MTWW_Lines.Count() < 2 * MTWW_STRAPS_PER_SIDE)
        {
            string type = "MT_WesternWagonLineVisual";
            if (m_MTWW_Lines.Count() % MTWW_STRAPS_PER_SIDE == 0) type = "MT_WesternWagonTraceVisual";
            Object line = GetGame().CreateObjectEx(type, chassis[3], ECE_LOCAL | ECE_NOSURFACEALIGN | ECE_NOLIFETIME);
            if (!line) return;
            m_MTWW_Lines.Insert(line);
        }
        vector leftGrip, rightGrip;
        PlayerBase driver = MTWW_GetDriver();
        bool leftHeld = driver && MTWW_GetReinHand(true, chassis, leftGrip);
        bool rightHeld = driver && MTWW_GetReinHand(false, chassis, rightGrip);
        float reinSteer;
        if (leftHeld || rightHeld) reinSteer = driver.MTWW_GetReinSteering();
        MTWW_UpdateTackSide(horse, sign, true, 0, chassis, horsePose, tackPose, leftHeld, leftGrip, reinSteer);
        MTWW_UpdateTackSide(horse, sign, false, MTWW_STRAPS_PER_SIDE, chassis, horsePose, tackPose, rightHeld, rightGrip, reinSteer);
    }

    protected bool MTWW_UpdateHarnessPose(Horse_Base horse, float sign, vector horsePose[4], out vector tackPose[4])
    {
        vector bone[4];
        bool boneReady = MTWW_ReadHarnessBone(horse, bone);
        if (!boneReady && !m_MTWW_HasHarnessSocket) return false;

        if (!m_MTWW_HasHarnessSocket)
        {
            // Calibrate the original fit against this horse's first complete body pose.
            vector fitting[4];
            fitting[0] = Vector(sign, 0, 0);
            fitting[1] = vector.Up;
            fitting[2] = Vector(0, 0, sign);
            fitting[3] = Vector(0, 1.19, sign * 0.38);
            Math3D.MatrixInvMultiply4(bone, fitting, m_MTWW_HarnessSocket);
            Math3D.MatrixOrthogonalize4(m_MTWW_HarnessSocket);
            m_MTWW_HasHarnessSocket = true;
        }

        vector modelPose[4];
        Math3D.MatrixMultiply4(m_MTWW_LastHarnessBone, m_MTWW_HarnessSocket, modelPose);
        Math3D.MatrixMultiply4(horsePose, modelPose, tackPose);
        if (!m_MTWW_Harness)
            m_MTWW_Harness = GetGame().CreateObjectEx("MT_WesternWagonHarnessVisual", tackPose[3], ECE_LOCAL | ECE_NOSURFACEALIGN | ECE_NOLIFETIME);
        if (!m_MTWW_Harness) return false;

        if (m_MTWW_Harness.GetParent() == horse)
        {
            vector rendered[4];
            m_MTWW_Harness.GetRenderTransform(rendered);
            if (vector.DistanceSq(rendered[3], tackPose[3]) < 0.12 && vector.Dot(rendered[2], tackPose[2]) > 0.65)
            {
                for (int element = 0; element < 4; element++) tackPose[element] = rendered[element];
                return true;
            }
            if (!boneReady) m_MTWW_TriedHarnessParent = false;
            horse.RemoveChild(m_MTWW_Harness, true);
        }

        if (boneReady && !m_MTWW_TriedHarnessParent)
        {
            m_MTWW_TriedHarnessParent = true;
            m_MTWW_Harness.SetTransform(m_MTWW_HarnessSocket);
            if (horse.AddChild(m_MTWW_Harness, m_MTWW_HarnessPivot)) return true;
        }

        // Even without native parenting, project the fitted socket through the
        // same sampled body bone. Keep the last good sample while it streams.
        m_MTWW_Harness.SetTransform(tackPose);
        return true;
    }

    protected bool MTWW_ReadHarnessBone(Horse_Base horse, out vector bone[4])
    {
        if (m_MTWW_HarnessPivot < 0)
        {
            m_MTWW_HarnessPivot = horse.GetBoneIndexByName("Spine1");
            if (m_MTWW_HarnessPivot < 0) m_MTWW_HarnessPivot = horse.GetBoneIndexByName("Spine");
            if (m_MTWW_HarnessPivot < 0) m_MTWW_HarnessPivot = horse.GetBoneIndexByName("Pelvis");
            if (m_MTWW_HarnessPivot < 0) return false;
        }
        horse.GetBoneTransformMS(m_MTWW_HarnessPivot, bone);
        vector origin = bone[3];
        if (origin[1] < 0.65 || origin[1] > 2.1 || Math.AbsFloat(origin[0]) > 0.70 || Math.AbsFloat(origin[2]) > 1.1)
            return false;
        if (vector.Dot(bone[0], bone[0]) < 0.64 || vector.Dot(bone[1], bone[1]) < 0.64 || vector.Dot(bone[2], bone[2]) < 0.64)
            return false;
        for (int element = 0; element < 4; element++) m_MTWW_LastHarnessBone[element] = bone[element];
        return true;
    }

    protected void MTWW_UpdateTackSide(Horse_Base horse, float sign, bool left, int lineIndex, vector chassis[4], vector horsePose[4], vector tackPose[4], bool held, vector hand, float reinSteer)
    {
        float side = 1;
        string tracePoint = "harness_trace_r";
        string guidePoint = "harness_guide_r";
        string barPoint = "trace_bar_r";
        string parkPoint = "reins_park_r";
        if (left)
        {
            side = -1;
            tracePoint = "harness_trace_l";
            guidePoint = "harness_guide_l";
            barPoint = "trace_bar_l";
            parkPoint = "reins_park_l";
        }
        vector traceEnd = MTWW_TackPoint(m_MTWW_Harness, tracePoint, Vector(side * 0.308, 0.020, 0.018), tackPose);
        vector traceOnWagon = MTWW_FrontLocalPoint(side * 0.60, 0.868, 0.55);
        vector traceStart = traceOnWagon.Multiply4(chassis);
        Object front = MTWW_GetFrontTruck();
        if (front && front.MemoryPointExists(barPoint))
        {
            vector frontPose[4];
            front.GetRenderTransform(frontPose);
            traceStart = front.GetMemoryPointPos(barPoint).Multiply4(frontPose);
        }
        MTWW_FitLine(m_MTWW_Lines[lineIndex], traceStart, traceEnd);

        vector bitOnHorse = MTWW_ReinBit(horse, left, side, sign);
        vector bit = bitOnHorse.Multiply4(horsePose);
        vector guide = MTWW_TackPoint(m_MTWW_Harness, guidePoint, Vector(side * 0.15, 0.306, -0.313), tackPose);
        if (!held)
        {
            hand = MTWW_TackPoint(this, parkPoint, Vector(side * 0.612, 1.878, 0.744), chassis);
        }
        float sag = Math.Min(0.105, vector.Distance(hand, guide) * 0.043);
        if (held) sag = sag * (1.0 - side * reinSteer * 0.68);
        else sag = sag * 1.35;

        vector last = hand;
        for (int span = 1; span <= MTWW_REIN_SPANS; span++)
        {
            float t = span / (MTWW_REIN_SPANS * 1.0);
            vector next = hand + (guide - hand) * t - vector.Up * (4.0 * sag * t * (1.0 - t));
            // Overlap the joins by a millimeter. The palm and brass guide stay at the exact endpoints.
            vector seam = (next - last).Normalized() * 0.001;
            vector from = last;
            vector to = next;
            if (span > 1) from = from - seam;
            if (span < MTWW_REIN_SPANS) to = to + seam;
            MTWW_FitLine(m_MTWW_Lines[lineIndex + span], from, to);
            last = next;
        }
        MTWW_FitLine(m_MTWW_Lines[lineIndex + MTWW_REIN_SPANS + 1], guide, bit);
    }

    protected vector MTWW_TackPoint(Object part, string selection, vector fallback, vector pose[4])
    {
        if (part.MemoryPointExists(selection)) fallback = part.GetMemoryPointPos(selection);
        return fallback.Multiply4(pose);
    }

    protected vector MTWW_ReinBit(Horse_Base horse, bool left, float side, float sign)
    {
        string first = "Reins_Bn_Head_R";
        string second = "Reins_Bn_Head_L";
        if (left)
        {
            first = "Reins_Bn_Head_L";
            second = "Reins_Bn_Head_R";
        }
        vector bit;
        if (MTWW_ReadBitBone(horse, first, side, sign, bit) || MTWW_ReadBitBone(horse, second, side, sign, bit)) return bit;
        int jawIndex = horse.GetBoneIndexByName("Jaw");
        if (jawIndex >= 0)
        {
            vector jaw = horse.GetBonePositionMS(jawIndex);
            float ahead = jaw[2] * sign;
            if (jaw[1] > 0.74 && jaw[1] < 1.90 && ahead > 0.65 && ahead < 1.54)
                return Vector(side * 0.145, jaw[1] - 0.022, ahead + 0.12);
        }
        return Vector(side * 0.145, 1.35, 1.20);
    }

    protected bool MTWW_ReadBitBone(Horse_Base horse, string name, float side, float sign, out vector bit)
    {
        int index = horse.GetBoneIndexByName(name);
        if (index < 0) return false;
        bit = horse.GetBonePositionMS(index);
        bit[0] = bit[0] * sign;
        bit[2] = bit[2] * sign;
        float lateral = bit[0] * side;
        return bit[1] > 0.74 && bit[1] < 2.15 && bit[2] > 0.65 && bit[2] < 1.72 && lateral > 0.055 && lateral < 0.35;
    }

    protected vector MTWW_FrontLocalPoint(float x, float y, float fromAxle)
    {
        float radians = (m_MTWW_RenderFrontPhase - 0.5) * 2.0 * MTWW_TURN_RANGE * Math.DEG2RAD;
        float sine = Math.Sin(radians);
        float cosine = Math.Cos(radians);
        return Vector(x * cosine + fromAxle * sine, y, MTWW_FRONT_AXLE + fromAxle * cosine - x * sine);
    }

    Object MTWW_GetFrontTruck()
    {
        if (m_MTWW_RunningGear.Count() == 0) return null;
        return m_MTWW_RunningGear[0];
    }

    protected void MTWW_UpdateRunningGear(float dt, vector chassis[4])
    {
        while (m_MTWW_RunningGear.Count() < m_MTWW_GearTypes.Count())
        {
            string type = m_MTWW_GearTypes[m_MTWW_RunningGear.Count()];
            Object gear = GetGame().CreateObjectEx(type, GetPosition(), ECE_LOCAL | ECE_NOSURFACEALIGN | ECE_NOLIFETIME);
            if (!gear) return;
            m_MTWW_RunningGear.Insert(gear);
        }
        vector pose[4];
        vector frontDirection = MTWW_FrontLocalPoint(0, 0, 1) - MTWW_FrontLocalPoint(0, 0, 0);
        vector frontAcross = vector.Up * frontDirection;
        pose[0] = frontAcross;
        pose[1] = vector.Up;
        pose[2] = frontDirection;
        pose[3] = Vector(0, 0.526, MTWW_FRONT_AXLE);
        MTWW_ApplyGearPose(m_MTWW_RunningGear[0], pose, chassis);

        vector points[4];
        points[0] = MTWW_FrontLocalPoint(-MTWW_HALF_TRACK, 0.52, 0);
        points[1] = MTWW_FrontLocalPoint(MTWW_HALF_TRACK, 0.52, 0);
        points[2] = Vector(-MTWW_HALF_TRACK, 0.60, -MTWW_REAR_AXLE);
        points[3] = Vector(MTWW_HALF_TRACK, 0.60, -MTWW_REAR_AXLE);
        // Axles stay on the chassis pose. Ease only the rotation accrued from each wheel's travel.
        float spinBlend = 1.0 - Math.Pow(0.5, Math.Clamp(dt, 0, 0.10) / 0.05);
        // A long render frame can cover more than the normal jump threshold at a gallop.
        float sampleLimit = Math.Max(0.806, Math.Clamp(dt, 0, 0.20) * 8.6 + 0.09);
        for (int i = 0; i < 4; i++)
        {
            vector forward = "0 0 1";
            vector across = "1 0 0";
            float radius = 0.60;
            if (i < 2)
            {
                forward = frontDirection;
                across = frontAcross;
                radius = 0.52;
            }
            vector point = points[i].Multiply4(chassis);
            vector travel = point - m_MTWW_LastWheelPoints[i];
            m_MTWW_LastWheelPoints[i] = point;
            if (m_MTWW_HasWheelPoints && travel.LengthSq() < sampleLimit * sampleLimit)
            {
                float roll = vector.Dot(travel, forward.Multiply3(chassis)) / (Math.PI2 * radius);
                m_MTWW_WheelTargetCycles[i] = m_MTWW_WheelTargetCycles[i] + roll;
            }
            else m_MTWW_WheelTargetCycles[i] = m_MTWW_WheelCycles[i];
            float spinError = m_MTWW_WheelTargetCycles[i] - m_MTWW_WheelCycles[i];
            if (Math.AbsFloat(spinError) < 0.00015) m_MTWW_WheelCycles[i] = m_MTWW_WheelTargetCycles[i];
            else m_MTWW_WheelCycles[i] = m_MTWW_WheelCycles[i] + spinError * spinBlend;
            float completed = Math.Floor(m_MTWW_WheelCycles[i]);
            m_MTWW_WheelCycles[i] = m_MTWW_WheelCycles[i] - completed;
            m_MTWW_WheelTargetCycles[i] = m_MTWW_WheelTargetCycles[i] - completed;
            float angle = m_MTWW_WheelCycles[i] * Math.PI2;
            float sine = Math.Sin(angle);
            float cosine = Math.Cos(angle);
            pose[0] = across;
            pose[1] = vector.Up * cosine + forward * sine;
            pose[2] = forward * cosine - vector.Up * sine;
            pose[3] = points[i];
            MTWW_ApplyGearPose(m_MTWW_RunningGear[i + 1], pose, chassis);
        }
        m_MTWW_HasWheelPoints = true;
    }

    protected void MTWW_ApplyGearPose(Object part, vector localPose[4], vector chassis[4])
    {
        // These local visual objects have no physics. Keep a single world pose for the whole frame.
        vector pose[4], previous[4];
        Math3D.MatrixMultiply4(chassis, localPose, pose);
        part.GetTransform(previous);
        if (vector.DistanceSq(previous[3], pose[3]) < 0.00000025 && vector.DistanceSq(previous[2], pose[2]) < 0.000001 && vector.DistanceSq(previous[1], pose[1]) < 0.000001) return;
        part.SetTransform(pose);
    }

    protected void MTWW_FitLine(Object line, vector start, vector end)
    {
        vector segment = end - start;
        float length = segment.Length();
        vector direction = "0 0 1";
        if (length > 0.001) direction = segment * (1.0 / length);
        vector up = (direction * vector.Up) * direction;
        if (up.LengthSq() < 0.001) up = (direction * Vector(1, 0, 0)) * direction;
        vector worldPose[4];
        Math3D.DirectionAndUpMatrix(direction, up.Normalized(), worldPose);
        // Both leather models span -0.5 to +0.5 m along local Z.
        worldPose[2] = worldPose[2] * Math.Max(length, 0.001);
        worldPose[3] = (start + end) * 0.5;
        line.SetTransform(worldPose);
    }

    protected void MTWW_ClearArt()
    {
        if (m_MTWW_Harness)
        {
            if (m_MTWW_HarnessHorse && m_MTWW_Harness.GetParent() == m_MTWW_HarnessHorse)
                m_MTWW_HarnessHorse.RemoveChild(m_MTWW_Harness, false);
            GetGame().ObjectDelete(m_MTWW_Harness);
            m_MTWW_Harness = null;
        }
        m_MTWW_HarnessHorse = null;
        m_MTWW_HarnessPivot = -1;
        m_MTWW_FittedFacing = 0;
        m_MTWW_HasHarnessSocket = false;
        m_MTWW_TriedHarnessParent = false;
        foreach (Object line : m_MTWW_Lines)
        {
            if (!line) continue;
            GetGame().ObjectDelete(line);
        }
        m_MTWW_Lines.Clear();
    }

    override void EEDelete(EntityAI parent)
    {
        if (GetGame())
        {
            GetGame().GetUpdateQueue(CALL_CATEGORY_GAMEPLAY).Remove(MTWW_UpdateArt);
            MTWW_ClearArt();
            foreach (Object gear : m_MTWW_RunningGear)
            {
                if (!gear) continue;
                GetGame().ObjectDelete(gear);
            }
            m_MTWW_RunningGear.Clear();
        }
        super.EEDelete(parent);
    }
};
