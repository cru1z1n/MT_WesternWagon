class MTWWGallopWindow
{
    protected int m_FirstAt;
    protected int m_LastAt;
    protected vector m_WagonStart;
    protected vector m_WagonEnd;
    protected vector m_HorseStart;
    protected vector m_HorseEnd;
    protected float m_GaitSum;
    int Samples;
    float PeakGait;

    void Observe(int now, vector wagon, vector horse, float gait)
    {
        if (Samples == 0)
        {
            m_FirstAt = now;
            m_WagonStart = wagon;
            m_HorseStart = horse;
        }
        m_LastAt = now;
        m_WagonEnd = wagon;
        m_HorseEnd = horse;
        m_GaitSum = m_GaitSum + gait;
        PeakGait = Math.Max(PeakGait, gait);
        Samples++;
    }

    int Duration()
    {
        return m_LastAt - m_FirstAt;
    }

    float AverageGait()
    {
        if (!Samples)
            return 0;
        return m_GaitSum / Samples;
    }

    float Travel(bool horse)
    {
        vector change = m_WagonEnd - m_WagonStart;
        if (horse)
            change = m_HorseEnd - m_HorseStart;
        change[1] = 0;
        return change.Length();
    }

    float ForwardTravel(bool horse, vector heading)
    {
        vector change = m_WagonEnd - m_WagonStart;
        if (horse)
            change = m_HorseEnd - m_HorseStart;
        change[1] = 0;
        return vector.Dot(change, heading);
    }

    float Speed(bool horse)
    {
        if (Duration() == 0)
            return 0;
        return Travel(horse) * 1000.0 / Duration();
    }

    void Report(string label)
    {
        Print("[WesternWagonGallop] " + label + " samples=" + Samples + " window ms=" + Duration() + " avg native gait=" + AverageGait() + " peak native gait=" + PeakGait + " horse travel=" + Travel(true) + " wagon travel=" + Travel(false) + " horse m/s=" + Speed(true) + " wagon m/s=" + Speed(false));
    }
};

class MTWWGallopSmoke
{
    protected MT_WesternWagon m_Wagon;
    protected Horse_Base m_Horse;
    protected PlayerBase m_Driver;
    protected EntityAI m_Cargo;
    protected ref MTWWGallopWindow m_Walk = new MTWWGallopWindow;
    protected ref MTWWGallopWindow m_Trot = new MTWWGallopWindow;
    protected ref MTWWGallopWindow m_Gallop = new MTWWGallopWindow;
    protected ref MTWWGallopWindow m_Released = new MTWWGallopWindow;
    protected ref MTWWGallopWindow m_Stop = new MTWWGallopWindow;
    protected int m_Step;
    protected int m_StepAt;
    protected int m_TrotAt = -1;
    protected int m_GallopAt = -1;
    protected int m_ReleasedWalkAt = -1;
    protected int m_BoostDuration;
    protected int m_Blocked;
    protected int m_NextTraceAt;
    protected float m_MaxTowSeparation;
    protected float m_BoostEndGait;
    protected vector m_WagonForward;
    protected vector m_HorseForward;
    protected vector m_WagonWalkStart;
    protected vector m_HorseWalkStart;

    void MTWWGallopSmoke(MT_WesternWagon wagon, Horse_Base horse, PlayerBase driver, EntityAI cargo)
    {
        m_Wagon = wagon;
        m_Horse = horse;
        m_Driver = driver;
        m_Cargo = cargo;
    }

    void Start()
    {
        m_StepAt = GetGame().GetTime();
        m_WagonForward = m_Wagon.GetDirection();
        m_HorseForward = m_Horse.MTWW_Forward();
        m_WagonWalkStart = m_Wagon.GetPosition();
        m_HorseWalkStart = m_Horse.GetPosition();
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(Sample, 100, true);
        Print("[WesternWagonGallop] started with W only");
    }

    protected bool HitchIntact()
    {
        return m_Wagon && m_Horse && m_Driver && m_Wagon.MTWW_GetHorse() == m_Horse && m_Horse.MTWW_GetTowWagon() == m_Wagon && m_Wagon.MTWW_GetDriver() == m_Driver && m_Driver.GetParent() == m_Wagon;
    }

    protected void Sample()
    {
        if (!HitchIntact())
        {
            GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).Remove(Sample);
            Print("[WesternWagonGallop] result=false hitch intact=false step=" + m_Step);
            return;
        }

        int now = GetGame().GetTime();
        int elapsed = now - m_StepAt;
        int drive = 1;
        if (m_Step == 3)
            drive = 0;
        // Step 1 uses one uninterrupted stream of Shift+W for both boost windows.
        m_Wagon.MTWW_SetDrive(m_Driver, drive, 0, m_Step == 1);
        vector horse = m_Horse.GetPosition();
        vector wagon = m_Wagon.GetPosition();
        float gait = m_Horse.GetHorseSpeed();
        m_MaxTowSeparation = Math.Max(m_MaxTowSeparation, vector.Distance(wagon, horse));
        if (m_Wagon.MTWW_IsTowBlocked())
            m_Blocked++;
        if (now >= m_NextTraceAt)
        {
            m_NextTraceAt = now + 300;
            Print("[WesternWagonGallopMotion] step=" + m_Step + " elapsed=" + elapsed + " gait=" + gait + " wagon=" + wagon + " horse=" + horse + " blocked=" + m_Wagon.MTWW_IsTowBlocked());
        }

        if (m_Step == 0)
        {
            // The first native walking clip can wake late after spawning the offscreen horse.
            bool moving = vector.Dot(horse - m_HorseWalkStart, m_HorseForward) > 0.15 && vector.Dot(wagon - m_WagonWalkStart, m_WagonForward) > 0.15;
            if (elapsed >= 1500 && (moving || m_Walk.Samples > 0))
                m_Walk.Observe(now, wagon, horse, gait);
            if (elapsed >= 10500 || (m_Walk.Duration() >= 1800 && MovesForward(m_Walk)))
                Advance(now, "holding Shift+W");
            return;
        }
        if (m_Step == 1)
        {
            if (m_GallopAt < 0 && gait >= 3.65 && gait <= 4.10)
            {
                if (m_TrotAt < 0)
                    m_TrotAt = elapsed;
                m_Trot.Observe(now, wagon, horse, gait);
            }
            if (gait >= 4.43)
            {
                if (m_GallopAt < 0)
                    m_GallopAt = elapsed;
                m_Gallop.Observe(now, wagon, horse, gait);
            }
            else if (m_Gallop.Samples > 0)
            {
                m_Gallop = new MTWWGallopWindow;
            }
            // The dedicated engine may evaluate an unrendered horse on a slower cadence.
            if (elapsed >= 14500 || (elapsed >= 6500 && m_Gallop.Duration() >= 2000))
            {
                m_BoostDuration = elapsed;
                m_BoostEndGait = gait;
                Advance(now, "released Shift, holding W");
            }
            return;
        }
        if (m_Step == 2)
        {
            bool backAtWalk = gait >= 2.90 && gait <= 3.10;
            if (backAtWalk && m_ReleasedWalkAt < 0)
                m_ReleasedWalkAt = elapsed;
            if (elapsed >= 2300 && backAtWalk)
            {
                m_Released.Observe(now, wagon, horse, gait);
            }
            else if (m_Released.Samples > 0)
            {
                m_Released = new MTWWGallopWindow;
            }
            if (elapsed >= 7800 || m_Released.Duration() >= 1750)
                Advance(now, "released W to stop");
            return;
        }

        if (elapsed >= 1650)
            m_Stop.Observe(now, wagon, horse, gait);
        if (elapsed >= 3150)
            Finish();
    }

    protected void Advance(int now, string controls)
    {
        m_Step++;
        m_StepAt = now;
        Print("[WesternWagonGallop] " + controls + " at=" + now);
    }

    protected bool SimilarSpeedAfterRelease(bool horse)
    {
        float walk = m_Walk.Speed(horse);
        float released = m_Released.Speed(horse);
        return released >= walk * 0.7 && released <= walk * 1.3 && released < m_Gallop.Speed(horse) * 0.85;
    }

    protected bool MovesForward(MTWWGallopWindow window)
    {
        return window.ForwardTravel(true, m_HorseForward) > 0.25 && window.ForwardTravel(false, m_WagonForward) > 0.25;
    }

    protected void Finish()
    {
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).Remove(Sample);
        m_Walk.Report("walk");
        m_Trot.Report("early trot");
        m_Gallop.Report("sustained gallop");
        m_Released.Report("walk after releasing Shift");
        m_Stop.Report("stopped");
        bool walk = m_Walk.AverageGait() >= 2.90 && m_Walk.AverageGait() <= 3.10 && m_Walk.Duration() >= 1500 && MovesForward(m_Walk);
        bool progressed = m_Trot.Duration() >= 300 && m_TrotAt >= 0 && m_GallopAt > m_TrotAt && m_Gallop.Duration() >= 1500 && m_Gallop.PeakGait >= 4.48 && m_BoostEndGait >= 4.43;
        bool faster = MovesForward(m_Trot) && MovesForward(m_Gallop) && m_Trot.Speed(true) > m_Walk.Speed(true) * 1.15 && m_Trot.Speed(false) > m_Walk.Speed(false) * 1.15;
        faster = faster && m_Gallop.Speed(true) > m_Trot.Speed(true) * 1.55 && m_Gallop.Speed(false) > m_Trot.Speed(false) * 1.55;
        bool released = m_Released.Duration() >= 1200 && MovesForward(m_Released) && SimilarSpeedAfterRelease(true) && SimilarSpeedAfterRelease(false);
        bool stopped = m_Stop.PeakGait < 0.06 && m_Stop.Travel(true) < 0.12 && m_Stop.Travel(false) < 0.12;
        bool cargo = m_Cargo && m_Cargo.GetHierarchyParent() == m_Wagon;
        bool hitched = HitchIntact() && m_MaxTowSeparation < 5;
        bool pass = walk && progressed && faster && released && stopped && cargo && hitched;
        Print("[WesternWagonGallop] result=" + pass + " walk=" + walk + " progressive gait=" + progressed + " actual speed increase=" + faster + " W-only release=" + released + " complete stop=" + stopped + " hitch intact=" + hitched + " cargo=" + cargo + " trot onset ms=" + m_TrotAt + " gallop onset ms=" + m_GallopAt + " held boost ms=" + m_BoostDuration + " W-only walk returned ms=" + m_ReleasedWalkAt + " max tow separation=" + m_MaxTowSeparation + " block samples=" + m_Blocked);
    }
};
