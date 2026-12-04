modded class PlayerBase
{
    protected static bool s_ReinExerciseUsed;
    protected MT_WesternWagon m_ReinExerciseWagon;
    protected MTWW_BenchCommand m_ReinExerciseBench;
    protected float m_ReinExerciseSeatedAt;
    protected float m_ReinExerciseStartedAt = -1;
    protected bool m_ReinExerciseFinished;

    override float MTWW_GetReinSteerTarget()
    {
        int steer;
        if (ReinPoseProbeStimulus(steer))
            return steer;
        return super.MTWW_GetReinSteerTarget();
    }

    override bool ReinPoseProbeStimulus(out int steer)
    {
        if (m_ReinExerciseFinished || !GetGame() || GetGame().IsDedicatedServer() || this != GetGame().GetPlayer())
            return false;
        if (s_ReinExerciseUsed && m_ReinExerciseStartedAt < 0)
            return false;

        MT_WesternWagon wagon = MTWW_GetLinkedWagon();
        MTWW_BenchCommand bench = MTWW_BenchCommand.Cast(GetCommand_Script());
        bool seated = wagon && bench && GetParent() == wagon && wagon.MTWW_GetDriver() == this && IsAlive() && !IsUnconscious();
        float now = GetGame().GetTickTime();
        if (!seated || wagon != m_ReinExerciseWagon || bench != m_ReinExerciseBench)
        {
            if (m_ReinExerciseStartedAt >= 0)
            {
                ReinPoseProbeFinish("seat changed");
                return false;
            }
            m_ReinExerciseWagon = null;
            m_ReinExerciseBench = null;
            if (seated)
            {
                m_ReinExerciseWagon = wagon;
                m_ReinExerciseBench = bench;
                m_ReinExerciseSeatedAt = now;
            }
            return false;
        }
        if (m_ReinExerciseStartedAt < 0)
        {
            if (now - m_ReinExerciseSeatedAt < 4.0)
                return false;
            s_ReinExerciseUsed = true;
            m_ReinExerciseStartedAt = now;
            Print("[WesternWagonReinExercise] started t=" + now);
        }

        float elapsed = now - m_ReinExerciseStartedAt;
        if (elapsed >= 4.8)
        {
            ReinPoseProbeFinish("complete");
            return false;
        }

        steer = 0;
        if (elapsed >= 1.1 && elapsed < 2.4)
            steer = -1;
        if (elapsed >= 3.5)
            steer = 1;
        return true;
    }

    protected void ReinPoseProbeFinish(string reason)
    {
        m_ReinExerciseFinished = true;
        m_ReinExerciseWagon = null;
        m_ReinExerciseBench = null;
        Print("[WesternWagonReinExercise] finished reason=" + reason);
    }
};
