const bool MTWW_RunHorseProbeClient = false;

void main()
{
    if (MTWW_RunHorseProbeClient)
    {
        Hive hive = CreateHive();
        if (hive)
            hive.InitOffline();
    }
    GetGame().GetWorld().SetDate(2026, 6, 21, 12, 30);
}

class MTWWHorseProbe : MissionServer
{
    override void OnMissionStart()
    {
        super.OnMissionStart();
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(ProbeHorse, 3500, false);
    }

    protected void ProbeHorse()
    {
        vector point = "4335 0 10175.85";
        point[1] = GetGame().SurfaceY(point[0], point[2]);
        Horse_Base horse = Horse_Base.Cast(GetGame().CreateObjectEx("Animal_Horse_Brown", point, ECE_SETUP | ECE_CREATEPHYSICS | ECE_INITAI));
        if (!horse)
        {
            Print("[WesternWagonHorseProbe] FAIL unable to spawn the Workshop horse");
            return;
        }

        horse.SetWild(false);
        horse.SetDirection("0 0 1");
        horse.SetAnimalCmd(AnimalCmd.STAYHERE);
        horse.GetInventory().CreateAttachment("Bridle");
        Print("[WesternWagonHorseProbe] Spawned " + horse.GetType() + " at " + horse.GetPosition());
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(ReportHorse, 2500, false, horse);
    }

    override PlayerBase CreateCharacter(PlayerIdentity identity, vector pos, ParamsReadContext ctx, string characterName)
    {
        vector point = "4336.35 0 10173.30";
        point[1] = GetGame().SurfaceY(point[0], point[2]);
        return super.CreateCharacter(identity, point, ctx, characterName);
    }

    override void InvokeOnConnect(PlayerBase player, PlayerIdentity identity)
    {
        super.InvokeOnConnect(player, identity);
        if (player)
            Print("[WesternWagonHorseProbe] retail survivor connected alive=" + player.IsAlive() + " at " + player.GetPosition());
    }

    protected void ReportHorse(Horse_Base horse)
    {
        bool pass = horse && horse.IsAlive() && horse.HaveBridle() && horse.GetInputController() && horse.GetAIAgent();
        if (pass)
        {
            Print("[WesternWagonHorseProbe] PASS live bridled horse, native controller and AI ready. Position=" + horse.GetPosition() + " command=" + horse.GetAnimalCmd());
            int headBone = horse.GetBoneIndexByName("Head");
            int pelvisBone = horse.GetBoneIndexByName("Pelvis");
            if (headBone >= 0 && pelvisBone >= 0)
            {
                vector head = horse.WorldToModel(horse.GetBonePositionWS(headBone));
                vector pelvis = horse.WorldToModel(horse.GetBonePositionWS(pelvisBone));
                Print("[WesternWagonHorseProbe] native axis=" + horse.GetDirection() + " local head=" + head + " local pelvis=" + pelvis);
            }
        }
        else
            Print("[WesternWagonHorseProbe] FAIL horse never reached live native control state");
    }
};

Mission CreateCustomMission(string path)
{
    return new MTWWHorseProbe();
}
