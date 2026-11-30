#include "PaxGalaxyPlayerController.h"

#include "Engine/GameInstance.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxFleetSelectionWidget.h"
#include "PaxGamepadSubsystem.h"
#include "PaxOrbitCamera.h"

bool APaxGalaxyPlayerController::CanUseGamepadMap() const
{
    if (!AppShell || !AllowsCampaignOrderInput()) { return false; }
    const auto Screen=AppShell->GetScreen();
    return Screen==EPaxAppScreen::Galaxy || (Screen==EPaxAppScreen::Battle && ActiveBattleViewId>0);
}

void APaxGalaxyPlayerController::ActivateGamepadMap(int32 Seat)
{
    if (GamepadSelectionSeat && GamepadSelectionSeat!=Seat) { return; }
    if (!GamepadMapSeat)
    {
        int32 Width=0,Height=0;
        GetViewportSize(Width,Height);
        if (Width<=0 || Height<=0) { return; }
        GamepadCursor=FVector2D(Width*.5,Height*.5);
        CancelCampaignSelection();
    }
    GamepadMapSeat=Seat;
    if (AppShell) { AppShell->SetGamepadPresentation(true,true); }
}

void APaxGalaxyPlayerController::ReleaseGamepadSeat(int32 Seat)
{
    if (Seat!=0 && GamepadMapSeat!=Seat) { return; }
    if (GamepadSelectionSeat) { CancelCampaignSelection(); }
    GamepadMapSeat=0;
    if (FleetSelectionHud) { FleetSelectionHud->SetGamepadCursor(false,FVector2D::ZeroVector,false); }
    if (AppShell) { AppShell->SetGamepadPresentation(false,false); }
}

bool APaxGalaxyPlayerController::HandleGamepadAxis(FKey Key,const FPaxGamepadInput& Input,int32 Seat)
{
    if (!IsCampaignMode() || !AppShell) { return false; }
    if (CanUseGamepadMap() && (Key==EKeys::Gamepad_RightX || Key==EKeys::Gamepad_RightY) && Input.bManualAim)
    {
        ActivateGamepadMap(Seat);
    }
    return GamepadMapSeat!=0 && CanUseGamepadMap();
}

void APaxGalaxyPlayerController::TickGamepadControls(float DeltaTime)
{
    if (!GamepadMapSeat) { return; }
    if (!CanUseGamepadMap()) { ReleaseGamepadSeat(0); return; }
    auto* Input=GetGameInstance() ? GetGameInstance()->GetSubsystem<UPaxGamepadSubsystem>() : nullptr;
    const auto Sample=Input ? Input->GetSeatInput(GamepadMapSeat) : FPaxGamepadInput();
    if (!Sample.bConnected) { ReleaseGamepadSeat(0); return; }
    int32 Width=0,Height=0;
    GetViewportSize(Width,Height);
    if (Width<=0 || Height<=0) { return; }

    const double Dt=FMath::Clamp(static_cast<double>(DeltaTime),0.,.065);
    GamepadCursor+=FVector2D(Sample.Aim.X,-Sample.Aim.Y)*(FMath::Min(Width,Height)*.92*Dt);
    GamepadCursor.X=FMath::Clamp(GamepadCursor.X,1.,FMath::Max(1.,Width-2.));
    GamepadCursor.Y=FMath::Clamp(GamepadCursor.Y,1.,FMath::Max(1.,Height-2.));
    if (GamepadSelectionSeat)
    {
        CampaignDragEnd=GamepadCursor;
        bCampaignMarquee|=FVector2D::Distance(CampaignDragStart,CampaignDragEnd)>=MarqueeDistance;
        if (FleetSelectionHud) { FleetSelectionHud->SetMarquee(bCampaignMarquee,CampaignDragStart,CampaignDragEnd); }
    }
    if (FleetSelectionHud) { FleetSelectionHud->SetGamepadCursor(true,GamepadCursor,IsCampaignTouchOverUi(GamepadCursor)); }

    if (Sample.Move.IsNearlyZero() || GamepadSelectionSeat) { return; }
    if (ActiveBattleViewId>0 && CampaignVisuals)
    {
        if (Sample.RightTrigger>.5f) { CampaignVisuals->OrbitBattle(Sample.Move.X*Dt*85.,Sample.Move.Y*Dt*70.); }
        else { CampaignVisuals->PanBattle(Sample.Move.X*Dt*3600.,Sample.Move.Y*Dt*3600.); }
    }
    else if (OrbitCamera && AllowsStrategicInput())
    {
        const double Scale=FMath::Clamp(OrbitCamera->GetDistance()*.68,75.,120000.)*Dt;
        FollowedPlanetId=0;
        if (Sample.RightTrigger>.5f) { OrbitCamera->Orbit(Sample.Move.X*Dt*85.,Sample.Move.Y*Dt*70.); }
        else { OrbitCamera->Pan(Sample.Move.X*Scale,Sample.Move.Y*Scale); }
    }
}

bool APaxGalaxyPlayerController::HandleGamepadButton(const FKeyEvent& Event,bool bPressed,int32 Seat)
{
    if (!IsCampaignMode() || !AppShell) { return false; }
    const FKey Key=Event.GetKey();
    if (AppShell->IsStudioIntroActive())
    {
        if (bPressed && !Event.IsRepeat()) { AppShell->SkipStudioIntro(); AppShell->FocusGamepadControls(); }
        return true;
    }
    const bool Select=Key==EKeys::Gamepad_FaceButton_Bottom;
    const bool Back=Key==EKeys::Gamepad_FaceButton_Right;
    const bool Order=Key==EKeys::Gamepad_FaceButton_Left;
    const bool Switch=Key==EKeys::Gamepad_FaceButton_Top;
    const bool Shoulder=Key==EKeys::Gamepad_LeftShoulder || Key==EKeys::Gamepad_RightShoulder;
    const bool Map=GamepadMapSeat!=0 && CanUseGamepadMap();

    if (!bPressed && Select && Seat==GamepadSelectionSeat)
    {
        EndCampaignSelectionAt(GamepadCursor,true);
        return true;
    }
    if (!bPressed || Event.IsRepeat()) { return Map&&(Select||Back||Order||Switch||Shoulder); }
    AppShell->SetGamepadPresentation(true,Map);

    if (Key==EKeys::Gamepad_Special_Right)
    {
        if (AppShell->GetScreen()>=EPaxAppScreen::Galaxy && !AppShell->IsGamepadModalOpen()) { OnCampaignPause(); }
        return true;
    }
    if (Back)
    {
        if (Map)
        {
            ReleaseGamepadSeat(0);
            AppShell->SetGamepadPresentation(true,false);
            AppShell->FocusGamepadControls();
            return true;
        }
        return AppShell->HandleGamepadBack();
    }
    if (Switch)
    {
        if (CanUseGamepadMap())
        {
            if (Map) { ReleaseGamepadSeat(0); AppShell->SetGamepadPresentation(true,false); AppShell->FocusGamepadControls(); }
            else { ActivateGamepadMap(Seat); }
        }
        else { AppShell->FocusGamepadResearchCanvas(); }
        return true;
    }
    if (Map)
    {
        if (GamepadSelectionSeat && GamepadSelectionSeat!=Seat) { return true; }
        ActivateGamepadMap(Seat);
        if (Select)
        {
            if (!IsCampaignTouchOverUi(GamepadCursor))
            {
                const auto* Input=GetGameInstance()?GetGameInstance()->GetSubsystem<UPaxGamepadSubsystem>():nullptr;
                BeginCampaignSelectionAt(GamepadCursor,Input&&Input->GetSeatInput(Seat).LeftTrigger>.5f);
                GamepadSelectionSeat=Seat;
            }
            return true;
        }
        if (Order) { IssueCampaignContextOrder(&GamepadCursor); return true; }
        if (Shoulder)
        {
            const float Steps=Key==EKeys::Gamepad_RightShoulder?1.f:-1.f;
            if (ActiveBattleViewId>0 && CampaignVisuals) { CampaignVisuals->ZoomBattle(Steps); }
            else if (OrbitCamera && AllowsStrategicInput()) { OrbitCamera->SmoothZoom(Steps); }
            return true;
        }
    }
    if (Shoulder && AppShell->CycleGamepadWorkspace(Key==EKeys::Gamepad_RightShoulder?1:-1)) { return true; }
    if (Order && AppShell->OpenGamepadTextEntry()) { return true; }
    AppShell->FocusGamepadControls();
    return false;
}
