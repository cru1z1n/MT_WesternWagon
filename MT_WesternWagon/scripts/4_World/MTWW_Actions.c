class ActionMTWW_Wagon : ActionInteractBase
{
    void ActionMTWW_Wagon()
    {
        m_CommandUID = DayZPlayerConstants.CMD_ACTIONMOD_INTERACTONCE;
        m_StanceMask = DayZPlayerConstants.STANCEMASK_ERECT | DayZPlayerConstants.STANCEMASK_CROUCH;
    }

    override void CreateConditionComponents()
    {
        m_ConditionItem = new CCINone;
        m_ConditionTarget = new CCTObject(2.4);
    }

    protected MT_WesternWagon MTWW_GetWagon(ActionTarget target)
    {
        if (target)
            return MT_WesternWagon.Cast(target.GetObject());
        return null;
    }
};

class ActionMTWW_Hitch : ActionMTWW_Wagon
{
    void ActionMTWW_Hitch()
    {
        m_Text = "Hitch horse to wagon";
    }

    override bool ActionCondition(PlayerBase player, ActionTarget target, ItemBase item)
    {
        MT_WesternWagon wagon = MTWW_GetWagon(target);
        return wagon && wagon.MTWW_CanHitch(player);
    }

    override void OnExecuteServer(ActionData action_data)
    {
        super.OnExecuteServer(action_data);
        MT_WesternWagon wagon = MTWW_GetWagon(action_data.m_Target);
        if (wagon)
            wagon.MTWW_Hitch(action_data.m_Player);
    }
};

class ActionMTWW_Unhitch : ActionMTWW_Wagon
{
    void ActionMTWW_Unhitch()
    {
        m_Text = "Unhitch horse";
    }

    override bool ActionCondition(PlayerBase player, ActionTarget target, ItemBase item)
    {
        MT_WesternWagon wagon = MTWW_GetWagon(target);
        return wagon && wagon.MTWW_CanUnhitch(player);
    }

    override void OnExecuteServer(ActionData action_data)
    {
        super.OnExecuteServer(action_data);
        MT_WesternWagon wagon = MTWW_GetWagon(action_data.m_Target);
        if (wagon)
            wagon.MTWW_Unhitch(action_data.m_Player);
    }
};

class ActionMTWW_Drive : ActionMTWW_Wagon
{
    void ActionMTWW_Drive()
    {
        m_Text = "Take the reins";
    }

    override bool ActionCondition(PlayerBase player, ActionTarget target, ItemBase item)
    {
        MT_WesternWagon wagon = MTWW_GetWagon(target);
        return wagon && wagon.MTWW_CanTakeSeat(player);
    }

    override void OnExecuteServer(ActionData action_data)
    {
        super.OnExecuteServer(action_data);
        MT_WesternWagon wagon = MTWW_GetWagon(action_data.m_Target);
        if (wagon)
            wagon.MTWW_TakeSeat(action_data.m_Player);
    }
};

modded class ActionConstructor
{
    override void RegisterActions(TTypenameArray actions)
    {
        super.RegisterActions(actions);
        actions.Insert(ActionMTWW_Hitch);
        actions.Insert(ActionMTWW_Unhitch);
        actions.Insert(ActionMTWW_Drive);
    }
};
