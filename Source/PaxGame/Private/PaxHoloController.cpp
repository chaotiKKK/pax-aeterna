#include "PaxGalaxyPlayerController.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxGalaxyMapActor.h"
#include "PaxHoloSystemWidget.h"
#include "PaxHoloTableActor.h"
#include "PaxOrbitCamera.h"
#include "PaxSelection.h"
#include "Engine/World.h"

bool APaxGalaxyPlayerController::ProcessCampaignOrbitCursor()
{
    if (!IsCampaignMode() || !ContextGesture.IsActive()) {return false;}
    if (!AllowsCampaignOrderInput()) {ContextGesture.Cancel();bOrbitHeld=false;return true;}
    float X=0.f,Y=0.f;if(!GetMousePosition(X,Y)) {ContextGesture.Cancel();bOrbitHeld=false;return true;}
    const FVector2D Cursor(X,Y),Delta=Cursor-ContextCursor;ContextCursor=Cursor;
    // Absolute viewport pixels keep the six-pixel gesture threshold independent
    // of UPlayerInput's axis sensitivity, acceleration and event frequency.
    bOrbitHeld=ContextGesture.MoveTo(Cursor);
    if (!bOrbitHeld || Delta.IsNearlyZero()) {return true;}
    if (ActiveBattleViewId>0 && CampaignVisuals)
        CampaignVisuals->OrbitBattle(float(Delta.X)*OrbitSensitivity,-float(Delta.Y)*OrbitSensitivity);
    else if (AllowsStrategicInput() && OrbitCamera)
        OrbitCamera->Orbit(float(Delta.X)*OrbitSensitivity,-float(Delta.Y)*OrbitSensitivity);
    return true;
}

void APaxGalaxyPlayerController::RefreshHoloPresentation()
{
    auto* Session=CampaignSession();
    const bool Expanded=Session && Session->HasActiveGame() && Session->IsNetworkSynchronized()
        && Session->GetCampaign()->GetState().Setup.bExpandedCatalog;
    if (!Expanded || !MapActor || !CampaignVisuals || !AppShell || !OrbitCamera)
    {
        if (HoloTable) {HoloTable->SetActorHiddenInGame(true);}
        return;
    }
    if (!IsValid(HoloTable))
    {
        FActorSpawnParameters Params;Params.Owner=this;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        HoloTable=GetWorld()->SpawnActor<APaxHoloTableActor>(Params);
        if (HoloTable) {HoloTable->BindCampaign(Session,MapActor,CampaignVisuals,OrbitCamera);}
    }
    const auto Screen=AppShell->GetScreen();
    if(MapActor->IsPhysicalSystemModel())
    {
        if(LastHoloProjectionRevision!=MapActor->GetProjectionRevision())
        {
            LastHoloProjectionRevision=MapActor->GetProjectionRevision();
            if(MapActor->GetFocusedSystemId()>0&&AllowsStrategicInput())HandleHoloCameraPreset(2);
        }
    }
    if (HoloTable)
    {
        HoloTable->SetActorHiddenInGame(Screen!=EPaxAppScreen::Galaxy && Screen!=EPaxAppScreen::Planet);
    }
    AppShell->SetHoloContext(MapActor,OrbitCamera,CampaignVisuals,HoloTable);
    auto* Holo=AppShell->GetHoloSystemWidget();
    if (Holo && BoundHoloSystem.Get()!=Holo)
    {
        if (auto* Previous=BoundHoloSystem.Get())
        {
            Previous->OnCameraPreset.RemoveAll(this);Previous->OnPlanetFocus.RemoveAll(this);Previous->OnPlanetBuild.RemoveAll(this);Previous->OnLayersChanged.RemoveAll(this);
        }
        BoundHoloSystem=Holo;
        Holo->OnCameraPreset.AddUObject(this,&ThisClass::HandleHoloCameraPreset);
        Holo->OnPlanetFocus.AddUObject(this,&ThisClass::FocusCampaignPlanet);
        Holo->OnPlanetBuild.AddWeakLambda(this,[this](int32 PlanetId)
        {if(AppShell&&PlanetId>0){AppShell->ShowPlanet(PlanetId);}});
        Holo->OnLayersChanged.AddWeakLambda(this,[this](bool Orbits,bool Resources,bool Sensors,bool Vectors)
        {if(HoloTable){HoloTable->SetLayers(Orbits,Resources,Sensors,Vectors);}});
    }
}

void APaxGalaxyPlayerController::ShowCampaignSystem(int32 SystemId)
{
    const auto* Session = CampaignSession();
    if (!IsCampaignMode() || !Session || !Session->HasActiveGame() || !Session->IsNetworkSynchronized()
        || !AppShell || !MapActor || !Selection || !MapActor->GetStarSystemIds().Contains(SystemId)) { return; }
    if (AppShell->GetScreen() != EPaxAppScreen::Galaxy)
    {
        PendingCampaignMapDestination = SystemId;
        AppShell->ShowScreen(EPaxAppScreen::Galaxy);
        return;
    }
    if (!AllowsStrategicInput()) { return; }
    if (MapActor->GetFocusedSystemId() != SystemId) { AppShell->RememberWorkspaceLocation(); }
    ApplyCampaignSystemFocus(SystemId);
    RefreshCampaignPresentation();
}

void APaxGalaxyPlayerController::ApplyCampaignSystemFocus(int32 SystemId)
{
    if (!MapActor || !Selection || !MapActor->GetStarSystemIds().Contains(SystemId)) { return; }
    if (AppShell->GetSelectedSystemId() != SystemId) { AppShell->SelectSystem(SystemId); }
    Selection->SelectAtWorldPosition(MapActor->FindStarPositionById(SystemId));
    FocusSelectedSystem();
    LastHoloProjectionRevision = MapActor->GetProjectionRevision();
    if (auto* Holo = AppShell->GetHoloSystemWidget()) { Holo->SelectStar(false); }
}

void APaxGalaxyPlayerController::FocusCampaignStar(int32 SystemId)
{
    if (!AllowsStrategicInput() || !AppShell || !MapActor || !Selection || SystemId <= 0) { return; }
    if (MapActor->GetFocusedSystemId() != SystemId)
    {
        ShowCampaignSystem(SystemId);
        return;
    }
    if (AppShell->GetScreen() != EPaxAppScreen::Galaxy) { AppShell->ShowScreen(EPaxAppScreen::Galaxy); }
    Selection->SelectAtWorldPosition(MapActor->FindStarPositionById(SystemId));
    LastHoloProjectionRevision = MapActor->GetProjectionRevision();
    HandleHoloCameraPreset(0);
}

void APaxGalaxyPlayerController::HandleHoloCameraPreset(int32 Preset)
{
    if (Preset<0 || Preset>2 || !AllowsStrategicInput() || !MapActor || !OrbitCamera) {return;}
    const int32 SystemId=MapActor->GetFocusedSystemId();
    if (SystemId<=0) {return;}
    FollowedPlanetId=0;
    const bool Physical=MapActor->IsPhysicalSystemModel();
    if(Physical)OrbitCamera->SetDistanceBounds(50.,FMath::Max(150000.,MapActor->GetSystemViewRadius()*8.));
    else OrbitCamera->SetMinimumDistance(1500.f);
    const float Distance=Physical?float(Preset==0?FMath::Max(50.,MapActor->GetSystemStarRadius()*10.):MapActor->GetSystemCameraDistance()):(Preset==0 ? 4500.f : 12500.f);
    const float Pitch=Preset==1 ? -85.f : -35.f;
    OrbitCamera->TransitionTo(MapActor->FindStarPositionById(SystemId),Distance,Pitch,OrbitCamera->GetYaw());
    if (Preset==0 && BoundHoloSystem.IsValid()) {BoundHoloSystem->SelectStar(true);}
}
