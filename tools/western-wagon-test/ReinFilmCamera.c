modded class DayZPlayerCameraBase
{
    protected void MTWW_ApplyReinFilmCamera(DayZPlayerCameraResult result)
    {
        PlayerBase driver = PlayerBase.Cast(m_pPlayer);
        if (!driver || driver != GetGame().GetPlayer())
            return;
        int frame = driver.ReinPoseProbeFilmFrame();
        if (frame == 0)
            return;
        MT_WesternWagon wagon = driver.MTWW_GetLinkedWagon();
        if (!wagon || driver.GetParent() != wagon)
            return;

        // Both shots follow the rendered wagon. This camera is only packed with the isolated test.
        vector eye = "1.30 2.77 2.54";
        vector target = "0 1.94 1.14";
        float fov = 0.80;
        if (frame == 1)
        {
            eye = "3.95 3.08 0.98";
            target = "0 1.35 1.53";
            fov = 0.93;
        }
        wagon.GetRenderTransform(result.m_OwnerTM);
        result.m_bOwnerTMOverride = true;
        result.m_fPositionModelSpace = 1;
        result.m_fUseHeading = 0;
        result.m_iDirectBone = -1;
        result.m_iDirectBoneMode = 0;
        result.m_fInsideCamera = 0;
        result.m_fDistance = 0;
        result.m_fPredictCollisionRadius = 0;
        result.m_fNearPlane = 0.05;
        result.m_fFovAbsolute = fov;
        result.m_fFovMultiplier = 1;
        result.m_fIgnoreParentRoll = 0;
        result.m_fIgnoreParentPitch = 0;
        result.m_fIgnoreParentYaw = 0;
        result.m_bUpdateEveryFrame = true;
        result.m_CollisionIgnoreEntity = wagon;
        Math3D.DirectionAndUpMatrix((target - eye).Normalized(), vector.Up, result.m_CameraTM);
        result.m_CameraTM[3] = eye;
    }
}

modded class DayZPlayerCamera1stPerson
{
    override void OnUpdate(float pDt, out DayZPlayerCameraResult pOutResult)
    {
        super.OnUpdate(pDt, pOutResult);
        MTWW_ApplyReinFilmCamera(pOutResult);
    }
}

modded class DayZPlayerCamera3rdPersonErc
{
    override void OnUpdate(float pDt, out DayZPlayerCameraResult pOutResult)
    {
        super.OnUpdate(pDt, pOutResult);
        MTWW_ApplyReinFilmCamera(pOutResult);
    }
}
