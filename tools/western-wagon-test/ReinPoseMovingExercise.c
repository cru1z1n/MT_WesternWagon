modded class PlayerBase
{
    protected static bool s_MovingReinUsed;
    protected MT_WesternWagon m_MovingReinWagon;
    protected MTWW_BenchCommand m_MovingReinBench;
    protected float m_MovingReinSeatedAt;
    protected float m_MovingReinStartedAt = -1;
    protected bool m_MovingReinFinished;

    override protected bool MTWW_KeyDown(int action)
    {
        if (action != UAMoveForward && action != UAMoveBack && action != UAMoveLeft && action != UAMoveRight && action != UATurbo)
            return super.MTWW_KeyDown(action);
        string episode, stage;
        int steer;
        bool trot;
        if (!ReinPoseProbeMotion(episode, stage, steer, trot))
            return super.MTWW_KeyDown(action);
        if (action == UAMoveForward)
            return stage != "brake";
        if (action == UAMoveLeft)
            return steer < 0;
        if (action == UAMoveRight)
            return steer > 0;
        if (action == UATurbo)
            return trot && stage != "brake";
        return false;
    }

    override bool ReinPoseProbeStimulus(out int steer)
    {
        string episode, stage;
        bool trot;
        return ReinPoseProbeMotion(episode, stage, steer, trot);
    }

    int ReinPoseProbeFilmFrame()
    {
        string episode, stage;
        int steer;
        bool trot;
        if (ReinPoseProbeMotion(episode, stage, steer, trot))
            return 2;
        if (m_MovingReinBench && !m_MovingReinFinished)
            return 1;
        return 0;
    }

    override bool ReinPoseProbeMotion(out string episode, out string stage, out int steer, out bool trot)
    {
        if (m_MovingReinFinished || !GetGame() || GetGame().IsDedicatedServer() || this != PlayerBase.Cast(GetGame().GetPlayer()))
            return false;
        if (s_MovingReinUsed && m_MovingReinStartedAt < 0)
            return false;

        MT_WesternWagon wagon = MTWW_GetLinkedWagon();
        MTWW_BenchCommand bench = MTWW_BenchCommand.Cast(GetCommand_Script());
        bool seated = wagon && bench && GetParent() == wagon && wagon.MTWW_GetDriver() == this && IsAlive() && !IsUnconscious();
        bool menuOpen = GetGame().GetUIManager().GetMenu() != null;
        float now = GetGame().GetTickTime();
        if (!seated || menuOpen || wagon != m_MovingReinWagon || bench != m_MovingReinBench)
        {
            if (m_MovingReinStartedAt >= 0)
            {
                FinishMovingReinProbe("interrupted");
                return false;
            }
            m_MovingReinWagon = null;
            m_MovingReinBench = null;
            if (seated && !menuOpen)
            {
                m_MovingReinWagon = wagon;
                m_MovingReinBench = bench;
                m_MovingReinSeatedAt = now;
                Print("[WesternWagonMovingReinExercise] seated t=" + now + " startAfter=8");
            }
            return false;
        }
        if (m_MovingReinStartedAt < 0)
        {
            if (now - m_MovingReinSeatedAt < 8.0)
                return false;
            s_MovingReinUsed = true;
            m_MovingReinStartedAt = now;
            Print("[WesternWagonMovingReinExercise] started t=" + now);
        }

        float elapsed = now - m_MovingReinStartedAt;
        if (elapsed >= 40.0)
        {
            FinishMovingReinProbe("complete");
            return false;
        }

        int leg = Math.Floor(elapsed / 10.0);
        float legTime = elapsed - leg * 10.0;
        bool left = leg % 2 == 0;
        trot = leg >= 2;
        episode = "walk_right";
        if (!trot && left)
            episode = "walk_left";
        if (trot && left)
            episode = "trot_left";
        if (trot && !left)
            episode = "trot_right";
        stage = "approach";
        steer = 0;
        if (legTime >= 8.9)
            stage = "brake";
        else if (legTime >= 5.7)
            stage = "follow";
        else if (legTime >= 3.3)
        {
            stage = "turn";
            steer = 1;
            if (left)
                steer = -1;
        }
        return true;
    }

    protected void FinishMovingReinProbe(string reason)
    {
        m_MovingReinFinished = true;
        m_MovingReinWagon = null;
        m_MovingReinBench = null;
        Print("[WesternWagonMovingReinExercise] finished reason=" + reason + " t=" + GetGame().GetTickTime());
    }
};
