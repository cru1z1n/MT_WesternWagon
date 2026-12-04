class CfgPatches
{
    class MT_WesternWagon
    {
        units[] = {"MT_WesternWagon"};
        weapons[] = {};
        requiredVersion = 0.1;
        requiredAddons[] = {"DZ_Data", "DZ_Scripts", "DZ_Gear_Containers", "Dayz_Horse"};
    };
};

class CfgMods
{
    class MT_WesternWagon
    {
        dir = "AMTMods/MT_WesternWagon";
        name = "Western Wagon";
        type = "mod";
        dependencies[] = {"World"};
        class defs
        {
            class worldScriptModule
            {
                value = "";
                files[] = {"AMTMods/MT_WesternWagon/scripts/4_World"};
            };
        };
    };
};

class CfgVehicles
{
    class Container_Base;
    class HouseNoDestruct;

    class MT_WesternWagon : Container_Base
    {
        scope = 2;
        displayName = "Western Freight Wagon";
        descriptionShort = "An open wooden freight wagon with a driver's bench and shafts for a single horse.";
        model = "\AMTMods\MT_WesternWagon\data\western_wagon.p3d";
        reversed = 0;
        animated = 0;
        weight = 125000;
        itemSize[] = {10, 10};
        heavyItem = 1;
        physLayer = "item_large";
        canBeDigged = 0;
        carveNavmesh = 0;
        forceFarBubble = 1;

        class Cargo
        {
            itemsCargoSize[] = {10, 14};
            openable = 0;
            allowOwnedCargoManipulation = 1;
        };

    };

    class MT_WesternWagonFrontVisual : HouseNoDestruct
    {
        scope = 1;
        model = "\AMTMods\MT_WesternWagon\data\western_front_truck.p3d";
    };

    class MT_WesternWagonWheelFLVisual : MT_WesternWagonFrontVisual
    {
        model = "\AMTMods\MT_WesternWagon\data\western_wheel_fl.p3d";
    };

    class MT_WesternWagonWheelFRVisual : MT_WesternWagonFrontVisual
    {
        model = "\AMTMods\MT_WesternWagon\data\western_wheel_fr.p3d";
    };

    class MT_WesternWagonWheelRLVisual : MT_WesternWagonFrontVisual
    {
        model = "\AMTMods\MT_WesternWagon\data\western_wheel_rl.p3d";
    };

    class MT_WesternWagonWheelRRVisual : MT_WesternWagonFrontVisual
    {
        model = "\AMTMods\MT_WesternWagon\data\western_wheel_rr.p3d";
    };

    class MT_WesternWagonHarnessVisual : HouseNoDestruct
    {
        scope = 1;
        model = "\AMTMods\MT_WesternWagon\data\western_harness.p3d";
    };

    class MT_WesternWagonLineVisual : HouseNoDestruct
    {
        scope = 1;
        model = "\AMTMods\MT_WesternWagon\data\western_line.p3d";
    };

    class MT_WesternWagonTraceVisual : MT_WesternWagonLineVisual
    {
        model = "\AMTMods\MT_WesternWagon\data\western_trace.p3d";
    };
};
