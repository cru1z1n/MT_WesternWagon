class CfgPatches
{
    class MT_WesternWagonReinPoseProbe
    {
        units[] = {};
        weapons[] = {};
        requiredVersion = 0.1;
        requiredAddons[] = {"MT_WesternWagon"};
    };
};

class CfgMods
{
    class MT_WesternWagonReinPoseProbe
    {
        dir = "AMTTests/WesternWagonReinPoseProbe";
        name = "Western Wagon local rein pose probe";
        type = "mod";
        dependencies[] = {"World"};
        class defs
        {
            class worldScriptModule
            {
                value = "";
                files[] = {"AMTTests/WesternWagonReinPoseProbe/scripts/4_World"};
            };
        };
    };
};
