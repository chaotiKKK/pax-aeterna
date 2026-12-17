#include "PaxCampaignBenchmark.h"

#include "Camera/CameraComponent.h"
#include "Containers/Ticker.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformProperties.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "PaxAppShellWidget.h"
#include "PaxBuildingVisualsActor.h"
#include "PaxCampaignFlow.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxGalaxyMapActor.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxGameUserSettings.h"
#include "PaxHoloTableActor.h"
#include "PaxOrbitCamera.h"
#include "PaxSelection.h"
#include "PaxSystemDetail.h"
#include "PaxSystemProjection.h"
#include "RenderTimer.h"
#include "RHIGlobals.h"
#include "UnrealClient.h"

namespace
{
constexpr int32 Seed = 42;
constexpr double PreparationTimeoutSeconds = 240.0;
constexpr double PreparationStepSeconds = 2.0; // Twenty real, paid simulation ticks at 10 Hz.
constexpr int32 PreparationStepsPerFrame = 4;
constexpr float CameraDistance = 12500.0f;
constexpr float CameraFov = 90.0f;
constexpr int32 InspectionPlanet = 12;
const TCHAR* Scenario = TEXT("Pax.Campaign.System64.v2");

struct FSample { double Frame, Game, Render, GPU; };
enum class EPhase { Waiting, Research, Infrastructure, Designs, Ships, Navigation, Ready };
struct FEmpirePreparation
{
    int32 HomePlanet = 0;
    int32 Designs[6] = {}; // Index is the stable domain HullId.
};
struct FProbe
{
    EPhase Phase = EPhase::Waiting;
    FEmpirePreparation Empires[2];
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<UPaxCampaignSubsystem> Session;
    TWeakObjectPtr<APaxGalaxyPlayerController> Controller;
    TWeakObjectPtr<APaxGalaxyCameraRig> Rig;
    TWeakObjectPtr<APaxGalaxyMapActor> Map;
    TWeakObjectPtr<APaxCampaignVisualsActor> Visuals;
    uint32 SavedAutoPauseMask = 0;
    bool bHasSavedMask = false;
    bool bFinished = false;
    bool bScreenshotRequested = false;
    bool bSettingsApplied = false;
    bool bPresentationInstalled = false;
    bool bExpandedHome = false;
    bool bPhysicalHome = false;
    bool bCombatFeedback = false;
    bool bPlanetClose = false;
    bool bPhysicalPreferenceOverridden = false,bSavedPhysicalPreference = false;
    bool bEdgeScrollPreferenceOverridden = false,bSavedEdgeScrollPreference = true;
    double InitialCameraDistance = CameraDistance;
    float Warmup = 10.0f;
    float Seconds = 60.0f;
    double Started = 0.0, PreparationStarted = 0.0, ReadyAt = 0.0, Previous = 0.0, MeasurementStartedAt = 0.0;
    double MeasurementStartUsedMiB = 0.0, PeakUsedMiB = 0.0, NextSoakLog = 0.0;
    double LastProgress = 0.0;
    int32 LastLoggedAlive = -1;
    EPhase LastLoggedPhase = EPhase::Ready;
    FString Output;
    FString InitialProfile;
    FVector InitialCameraLocation = FVector::ZeroVector;
    FVector InitialCameraFocus = FVector::ZeroVector;
    FRotator InitialCameraRotation = FRotator::ZeroRotator;
    uint64 FixtureTick = 0, FixtureHash = 0, MeasurementTick = 0;
    TArray<FSample> Samples;
};
FTSTicker::FDelegateHandle Handle;
TUniquePtr<FProbe> Probe;

FString EscapeJSON(FString Value)
{
    Value.ReplaceInline(TEXT("\\"),TEXT("\\\\")); Value.ReplaceInline(TEXT("\""),TEXT("\\\""));
    Value.ReplaceInline(TEXT("\r"),TEXT("\\r")); Value.ReplaceInline(TEXT("\n"),TEXT("\\n"));
    Value.ReplaceInline(TEXT("\t"),TEXT("\\t")); return Value;
}
const TCHAR* PhaseName(EPhase Phase)
{
    switch(Phase)
    {
    case EPhase::Waiting:return TEXT("waiting"); case EPhase::Research:return TEXT("research");
    case EPhase::Infrastructure:return TEXT("infrastructure"); case EPhase::Designs:return TEXT("designs");
    case EPhase::Ships:return TEXT("paid-ships"); case EPhase::Navigation:return TEXT("navigation");
    default:return TEXT("ready");
    }
}
void RestoreTransientSettings(FProbe& B)
{
    if(B.bEdgeScrollPreferenceOverridden)
    {if(auto* Settings=UPaxGameUserSettings::GetPaxSettings())Settings->SetEdgeScrollEnabled(B.bSavedEdgeScrollPreference);B.bEdgeScrollPreferenceOverridden=false;}
    if(B.bPhysicalPreferenceOverridden)
    {if(auto* Settings=UPaxGameUserSettings::GetPaxSettings())Settings->SetPhysicalScaleView(B.bSavedPhysicalPreference);B.bPhysicalPreferenceOverridden=false;}
    if(B.bHasSavedMask && B.Session.IsValid())
    {
        B.Session->SetAutoPauseMaskForTesting(B.SavedAutoPauseMask);
        B.bHasSavedMask=false;
    }
}
bool Fail(FProbe& B,const FString& Reason)
{
    B.bFinished=true;
    const FString JSON=FString::Printf(TEXT("{\"valid\":false,\"scenario\":\"%s\",\"phase\":\"%s\",\"failure\":\"%s\"}\n"),
        Scenario,PhaseName(B.Phase),*EscapeJSON(Reason));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(B.Output),true);
    FFileHelper::SaveStringToFile(JSON,*(B.Output+TEXT(".json")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp,Error,TEXT("PaxCampaignBenchmark INVALID phase=%s reason=%s output=%s"),PhaseName(B.Phase),*Reason,*B.Output);
    RestoreTransientSettings(B);
    FPlatformMisc::RequestExitWithStatus(false,2); return false;
}
int32 BuildingLevel(const FPaxCampaignPlanet& Planet,int32 Type)
{ for(const auto& Building:Planet.Buildings) if(Building.TypeId==Type) return Building.Level;return 0; }
void CountShips(const FPaxCampaign& Domain,int32 (&Counts)[2][6])
{
    for(const auto& Ship:Domain.GetState().Ships)
    {
        const auto* Design=Domain.FindDesign(Ship.DesignId,Ship.DesignRevision);
        if(Ship.Hull>0 && Ship.OwnerEmpireId>=0 && Ship.OwnerEmpireId<2 && Design && Design->HullId>=1 && Design->HullId<=5)
            ++Counts[Ship.OwnerEmpireId][Design->HullId];
    }
}
int32 AliveTotal(const FPaxCampaign& Domain)
{ int32 Count=0;for(const auto& Ship:Domain.GetState().Ships) if(Ship.Hull>0) ++Count;return Count; }
void LogProgress(FProbe& B,double Now)
{
    const FPaxCampaign& Domain=*B.Session->GetCampaign(); const int32 Alive=AliveTotal(Domain);
    if(B.LastLoggedPhase!=B.Phase || B.LastLoggedAlive!=Alive || Now-B.LastProgress>=5.0)
    {
        UE_LOG(LogTemp,Display,TEXT("PaxCampaignBenchmark prep phase=%s wall=%.1fs tick=%llu alive=%d jobs=%d research=%d/%d alloys=%d/%d"),
            PhaseName(B.Phase),Now-B.PreparationStarted,Domain.GetState().Tick,Alive,static_cast<int32>(Domain.GetState().Jobs.size()),
            static_cast<int32>(Domain.FindEmpire(0)->CompletedTechIds.size()),static_cast<int32>(Domain.FindEmpire(1)->CompletedTechIds.size()),
            Domain.FindEmpire(0)->Stock.Alloys,Domain.FindEmpire(1)->Stock.Alloys);
        B.LastProgress=Now; B.LastLoggedPhase=B.Phase; B.LastLoggedAlive=Alive;
    }
}
bool Command(FProbe& B,FPaxCampaignCommand C,int32 EmpireId,int32* OutId=nullptr)
{
    const auto Result=B.Session->ApplyAuthorityCommand(C,EmpireId);
    if(!Result) return Fail(B,FString::Printf(TEXT("paid command failed empire=%d kind=%d: %s"),EmpireId,static_cast<int32>(C.Kind),UTF8_TO_TCHAR(Result.Message.c_str())));
    if(OutId) *OutId=Result.EntityId;
    return true;
}
bool AdvancePreparation(FProbe& B)
{
    const uint64 Before=B.Session->GetCampaign()->GetState().Tick;
    // The real subsystem is paused between probe callbacks. This prevents its
    // automatic ticker adding wall-time ticks to the deterministic preparation.
    B.Session->SetUserPaused(false);
    B.Session->AdvanceForTesting(PreparationStepSeconds);
    B.Session->SetUserPaused(true);
    if(B.Session->GetCampaign()->GetState().Tick!=Before+20)
        return Fail(B,TEXT("preparation clock did not advance exactly twenty ticks; menu/autopause/speed changed"));
    return true;
}
bool TryPaid(FProbe& B,FPaxCampaignCommand C,int32 EmpireId,bool& Accepted)
{
    C.EmpireId=EmpireId;
    const auto Admission=B.Session->GetCampaign()->CanCommand(C);
    Accepted=Admission.Ok();
    if(!Accepted)
    {
        if(Admission.Error==EPaxCampaignError::InsufficientResources || Admission.Error==EPaxCampaignError::Busy) return true;
        return Fail(B,FString::Printf(TEXT("fixture command cannot become ready empire=%d kind=%d: %s"),EmpireId,static_cast<int32>(C.Kind),UTF8_TO_TCHAR(Admission.Message.c_str())));
    }
    return Command(B,C,EmpireId);
}
bool PrepareStep(FProbe& B)
{
    const FPaxCampaign& Domain=*B.Session->GetCampaign();
    if(B.bExpandedHome)
    {
        for(int32 EmpireId=0;EmpireId<2;++EmpireId)
        {
            FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::FleetAssign;C.DefinitionId=1;
            for(const auto& Ship:Domain.GetState().Ships)if(Ship.OwnerEmpireId==EmpireId && Ship.Hull>0)C.ShipIds.push_back(Ship.Id);
            if(!Command(B,C,EmpireId))return false;
            C.Kind=EPaxCampaignCommandKind::DefendOrbit;C.PlanetId=B.Empires[EmpireId].HomePlanet;
            if(!Command(B,C,EmpireId))return false;
        }
        for(int32 Step=0;Step<4;++Step)if(!AdvancePreparation(B))return false;
        B.Phase=EPhase::Ready;return true;
    }
    if(B.Phase==EPhase::Research)
    {
        bool Complete=true;
        for(int32 EmpireId=0;EmpireId<2;++EmpireId)
        {
            for(const auto& Tech:FPaxCampaignCatalog::Technologies()) if(Tech.Id<1000 && !Domain.HasTech(EmpireId,Tech.Id))
            {
                Complete=false;
                if(!Domain.FindEmpire(EmpireId)->ResearchTechId)
                {
                    FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Research;C.DefinitionId=Tech.Id;
                    bool Accepted=false;if(!TryPaid(B,C,EmpireId,Accepted)) return false;
                }
                break;
            }
        }
        if(Complete) B.Phase=EPhase::Infrastructure; else return AdvancePreparation(B);
    }
    if(B.Phase==EPhase::Infrastructure)
    {
        bool Complete=true;
        for(int32 EmpireId=0;EmpireId<2;++EmpireId)
        {
            const auto* Home=Domain.FindPlanet(B.Empires[EmpireId].HomePlanet);
            const int32 Building=BuildingLevel(*Home,5)<1 ? 5:BuildingLevel(*Home,2)<5 ? 2:0;
            if(Building)
            {
                Complete=false;FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Building;C.PlanetId=Home->Id;C.DefinitionId=Building;
                bool Accepted=false;if(!TryPaid(B,C,EmpireId,Accepted)) return false;
            }
        }
        if(Complete) B.Phase=EPhase::Designs; else return AdvancePreparation(B);
    }
    if(B.Phase==EPhase::Designs)
    {
        for(int32 EmpireId=0;EmpireId<2;++EmpireId) for(int32 Hull=2;Hull<=5;++Hull)
        {
            FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Design;
            C.Name="System64 "+std::to_string(Hull);C.HullId=Hull;C.CoreId=Hull==2 ? 6:Hull==3 ? 10:11;
            if(Hull==2) C.ModuleIds={1,5};
            else if(Hull==3) C.ModuleIds={1,2,4,8};
            else if(Hull==4) C.ModuleIds={1,2,3,4,5,8};
            else C.ModuleIds={7,1,2,3,4,5,8,9};
            if(!Command(B,C,EmpireId,&B.Empires[EmpireId].Designs[Hull])) return false;
        }
        B.Phase=EPhase::Ships;
    }
    if(B.Phase==EPhase::Ships)
    {
        int32 Counts[2][6]={};CountShips(Domain,Counts);
        constexpr int32 Targets[6]={0,1,16,8,4,3};
        bool Complete=true;
        for(int32 EmpireId=0;EmpireId<2;++EmpireId)
        {
            for(int32 Hull=2;Hull<=5;++Hull) if(Counts[EmpireId][Hull]<Targets[Hull])
            {
                Complete=false;FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Ship;C.PlanetId=B.Empires[EmpireId].HomePlanet;
                C.DesignId=B.Empires[EmpireId].Designs[Hull];C.Revision=1;
                bool Accepted=false;if(!TryPaid(B,C,EmpireId,Accepted)) return false;
                break;
            }
        }
        if(Complete && Domain.GetState().Jobs.empty()) B.Phase=EPhase::Navigation; else return AdvancePreparation(B);
    }
    if(B.Phase==EPhase::Navigation)
    {
        // Use actual authority group commands; one stable group per home planet.
        for(int32 EmpireId=0;EmpireId<2;++EmpireId) for(int32 Orbit=0;Orbit<3;++Orbit)
        {
            FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Navigate;C.PlanetId=(EmpireId==0 ? 1:32)*10+Orbit+1;
            for(const auto& Ship:Domain.GetState().Ships) if(Ship.Hull>0 && Ship.OwnerEmpireId==EmpireId && Ship.Id%3==Orbit) C.ShipIds.push_back(Ship.Id);
            if(!C.ShipIds.empty() && !Command(B,C,EmpireId)) return false;
        }
        // Five seconds of actual navigation is part of deterministic preparation.
        // Warmup then continues the live one-times-speed campaign normally.
        if(!AdvancePreparation(B)) return false;
        B.Phase=EPhase::Ready;
    }
    return true;
}
FString ProfileJSON(UWorld* World)
{
    const FIntPoint Size=World->GetGameViewport()->Viewport->GetSizeXY();
    FString Result=FString::Printf(TEXT("{\"viewportWidth\":%d,\"viewportHeight\":%d,\"engine\":\"%s\",\"cpu\":\"%s\",\"gpu\":\"%s\",\"settings\":{"),
        Size.X,Size.Y,*EscapeJSON(FEngineVersion::Current().ToString()),*EscapeJSON(FPlatformMisc::GetCPUBrand()),*EscapeJSON(GRHIAdapterName));
    bool First=true;
    for(const TCHAR* Name:{TEXT("sg.ViewDistanceQuality"),TEXT("sg.AntiAliasingQuality"),TEXT("sg.ShadowQuality"),TEXT("sg.GlobalIlluminationQuality"),
        TEXT("sg.ReflectionQuality"),TEXT("sg.PostProcessQuality"),TEXT("sg.TextureQuality"),TEXT("sg.EffectsQuality"),TEXT("sg.FoliageQuality"),TEXT("sg.ShadingQuality"),
        TEXT("r.AntiAliasingMethod"),TEXT("r.ScreenPercentage"),TEXT("r.SecondaryScreenPercentage.GameViewport"),TEXT("r.DynamicRes.OperationMode"),TEXT("r.VSync"),TEXT("t.MaxFPS"),TEXT("r.Nanite")})
    {
        const auto* Variable=IConsoleManager::Get().FindConsoleVariable(Name);
        Result+=FString::Printf(TEXT("%s\"%s\":\"%s\""),First ? TEXT(""):TEXT(","),Name,Variable ? *EscapeJSON(Variable->GetString()):TEXT("unavailable"));First=false;
    }
    return Result+TEXT("}}");
}
bool RequiredProfile()
{
    for(const TCHAR* Name:{TEXT("sg.ViewDistanceQuality"),TEXT("sg.AntiAliasingQuality"),TEXT("sg.ShadowQuality"),TEXT("sg.GlobalIlluminationQuality"),
        TEXT("sg.ReflectionQuality"),TEXT("sg.PostProcessQuality"),TEXT("sg.TextureQuality"),TEXT("sg.EffectsQuality"),TEXT("sg.FoliageQuality"),TEXT("sg.ShadingQuality")})
    {const auto* V=IConsoleManager::Get().FindConsoleVariable(Name);if(!V || V->GetInt()!=3) return false;}
    for(const TCHAR* Name:{TEXT("r.ScreenPercentage"),TEXT("r.SecondaryScreenPercentage.GameViewport")})
    {const auto* V=IConsoleManager::Get().FindConsoleVariable(Name);if(!V || !FMath::IsNearlyEqual(V->GetFloat(),100.0f)) return false;}
    for(const TCHAR* Name:{TEXT("r.DynamicRes.OperationMode"),TEXT("r.VSync"),TEXT("t.MaxFPS")})
    {const auto* V=IConsoleManager::Get().FindConsoleVariable(Name);if(!V || V->GetFloat()!=0.0f) return false;}
    return true;
}
bool ValidateFixture(FProbe& B)
{
    const FPaxCampaign& Domain=*B.Session->GetCampaign();const auto& State=Domain.GetState();
    const auto Valid=Domain.ValidateState();
    if(!Valid) return Fail(B,TEXT("domain validation: ")+FString(UTF8_TO_TCHAR(Valid.Message.c_str())));
    if(State.Setup.CombatFeedbackVersion!=(B.bCombatFeedback?1:0) || State.Setup.ResearchPacingVersion!=(B.bPlanetClose?1:0))
        return Fail(B,TEXT("actual campaign rules differ from the requested scenario"));
    if(B.bExpandedHome)
    {
        if(B.bPhysicalHome)
        {
            int32 HomeCount=0;for(const auto& Planet:State.Planets)if(Planet.SystemId==1)++HomeCount;
            if(State.Setup.PhysicalWorldVersion!=1||State.SimulationRulesVersion!=2||State.PhysicalWorldHash!=PaxPhysicalWorld::ModelHash()
                ||State.Setup.PlayerRace.PresetId!=2||State.Setup.AstronomicalDaysPerSimSecondMillionths!=10000||HomeCount!=6
                ||State.Planets.size()<128||State.Planets.size()>256)return Fail(B,TEXT("PhysicalWorld1 fixture/race/time/hash drift"));
        }
        else if(State.Setup.PhysicalWorldVersion!=0||State.SimulationRulesVersion!=1)return Fail(B,TEXT("legacy research-home world profile changed"));
        if(!State.Setup.bExpandedCatalog || State.Setup.SystemCount!=32 || State.Setup.Seed!=Seed || State.Ships.size()!=4 || !State.Jobs.empty() || !State.Battles.empty()
            || Domain.FindEmpire(0)->bAI || Domain.FindEmpire(1)->bAI || State.Fleets.size()!=2 || State.CatalogHash!=FPaxResearchCatalog::CatalogHash())return Fail(B,TEXT("expanded home fixture/profile drift"));
        for(const auto& Ship:State.Ships)if(Ship.Hull<=0 || Ship.TransitTicks || Ship.BattleId || !Ship.DefensePlanetId || Ship.OrderKind!=EPaxCampaignOrderKind::Navigate)return Fail(B,TEXT("expanded fleet did not keep its actual defence orbit"));
        int32 Completed=0;for(const auto& Planet:State.Planets)if(Planet.SystemId==1)for(const auto& Building:Planet.Buildings)Completed+=Building.Level;
        if(Completed!=2)return Fail(B,TEXT("expanded home needs exactly two actual completed starter buildings in the focused system"));
        return true;
    }
    if(State.Setup.SystemCount!=32 || State.Setup.Seed!=Seed || State.Systems.size()!=32 || State.Planets.size()!=96 || State.Ships.size()!=64
        || !State.Jobs.empty() || !State.Battles.empty() || Domain.FindEmpire(0)->bAI || Domain.FindEmpire(1)->bAI)
        return Fail(B,TEXT("fixture needs exactly 64 retained/live ships, 32 systems, 96 planets, no jobs/battles and both AIs disabled"));
    int32 Counts[2][6]={};CountShips(Domain,Counts);constexpr int32 Expected[6]={0,1,16,8,4,3};
    for(int32 Empire=0;Empire<2;++Empire) for(int32 Hull=1;Hull<=5;++Hull)
        if(Counts[Empire][Hull]!=Expected[Hull]) return Fail(B,TEXT("per-empire mixed hull composition differs from protocol"));
    for(const auto& Ship:State.Ships)
        if(Ship.Hull<=0 || Ship.TransitTicks || Ship.BattleId || Ship.OrderKind!=EPaxCampaignOrderKind::Navigate || !Ship.NavigationPlanetId
            || Ship.SystemId!=(Ship.OwnerEmpireId==0 ? 1:32)) return Fail(B,TEXT("all 64 live ships must follow planets in their separate home systems"));
    return true;
}
bool InstallPresentation(FProbe& B)
{
    auto* PC=B.Controller.Get();if(!PC || !PC->GetAppShell()) return Fail(B,TEXT("actual local campaign shell/controller missing"));
    PC->GetAppShell()->ShowScreen(EPaxAppScreen::Galaxy);PC->RequestCampaignHome();
    auto* Rig=Cast<APaxGalaxyCameraRig>(PC->GetViewTarget());if(!Rig || !Rig->GetOrbitComponent() || !Rig->GetCameraComponent()) return Fail(B,TEXT("normal galaxy orbit rig was not installed"));
    B.Rig=Rig; auto* Orbit=Rig->GetOrbitComponent();
    Orbit->Orbit(-Orbit->GetYaw(),(B.bExpandedHome ? -35.0f : -55.0f)-Orbit->GetPitch());
    int32 Maps=0,VisualActors=0;
    for(TActorIterator<APaxGalaxyMapActor> It(B.World.Get());It;++It){B.Map=*It;++Maps;}
    for(TActorIterator<APaxCampaignVisualsActor> It(B.World.Get());It;++It){B.Visuals=*It;++VisualActors;}
    if(Maps!=1 || VisualActors!=1 || !B.Map.IsValid() || !B.Visuals.IsValid()) return Fail(B,TEXT("requires one real map and one live campaign visual actor"));
    const FVector StarPosition=B.Map->FindStarPositionById(1);
    if(B.bPhysicalHome)
    {
        B.Map->EnterSystemView(1);
        B.Map->SetSystemViewMode(B.bPlanetClose?EPaxSystemViewMode::TacticalOverview:EPaxSystemViewMode::PhysicalScale);
        Orbit->SetDistanceBounds(50.0,FMath::Max(150000.0,8.0*B.Map->GetSystemViewRadius()));
        Orbit->Focus(StarPosition,static_cast<float>(B.Map->GetSystemCameraDistance()));
        for(TActorIterator<APaxHoloTableActor> It(B.World.Get());It;++It){It->SetLayers(true,true,false,true);It->RefreshPresentation();}
    }
    else
    {
        Orbit->Focus(StarPosition,CameraDistance);
    }
    Rig->GetCameraComponent()->SetFieldOfView(CameraFov);Orbit->Apply();
    auto* Selection=PC->GetSelection();
    if(Selection && Selection->GetSelectedSystemId()!=1) Selection->SelectAtWorldPosition(StarPosition);
    if(PC->GetAppShell()->GetSelectedSystemId()!=1) PC->GetAppShell()->SelectSystem(1);
    if(!Orbit->GetTarget().Equals(StarPosition,1.0) || !Selection || Selection->GetSelectedSystemId()!=1)
        return Fail(B,TEXT("system 1 focus/selection did not match the actual domain star"));
    TArray<int32> Selected;
    for(const auto& Ship:B.Session->GetCampaign()->GetState().Ships) if(Ship.OwnerEmpireId==0 && Ship.Hull>0) Selected.Add(Ship.Id);
    PC->SelectCampaignShips(Selected);B.Visuals->RefreshState();
    if(B.Visuals->GetLiveVisualCount()!=(B.bExpandedHome ? 4:64) || PC->GetCampaignSelectedShips().Num()!=(B.bExpandedHome ? 2:32)) return Fail(B,TEXT("actual ship assemblies or owned RTS selection count differ from protocol"));
    if(B.bPlanetClose)
    {
        if(B.Empires[0].HomePlanet!=InspectionPlanet) return Fail(B,TEXT("inspection home planet differs from protocol"));
        // The inspector will commit at the next frame boundary before the camera is pinned.
        PC->GetAppShell()->OpenPlanet(1,InspectionPlanet);
    }
    return true;
}
bool PinPresentationCamera(FProbe& B)
{
    // Offscreen benchmark windows can sit under a real desktop cursor at the
    // viewport edge, which would otherwise pan the pinned camera via edge scroll.
    if (!B.bEdgeScrollPreferenceOverridden)
    {
        if (auto* Settings=UPaxGameUserSettings::GetPaxSettings())
        {
            B.bSavedEdgeScrollPreference=Settings->GetEdgeScrollEnabled();
            Settings->SetEdgeScrollEnabled(false);
            B.bEdgeScrollPreferenceOverridden=true;
        }
    }
    auto* Rig = B.Rig.Get();
    auto* Orbit = Rig ? Rig->GetOrbitComponent() : nullptr;
    if (!Orbit || !Rig->GetCameraComponent()) return Fail(B,TEXT("benchmark orbit rig disappeared"));
    if (B.bPlanetClose)
    {
        FVector PlanetPosition;
        if (!B.Map.IsValid() || !B.Map->GetPlanetPosition(InspectionPlanet, PlanetPosition))
            return Fail(B,TEXT("inspection planet is missing"));
        Orbit->Orbit(-Orbit->GetYaw(), -35.0f-Orbit->GetPitch());
        Orbit->Focus(PlanetPosition, float(FMath::Max(20., B.Map->GetPlanetDisplayRadius(InspectionPlanet)*4.)));
        Orbit->Apply();
    }
    B.InitialCameraLocation=Rig->GetCameraComponent()->GetComponentLocation();B.InitialCameraRotation=Rig->GetCameraComponent()->GetComponentRotation();B.InitialCameraFocus=Orbit->GetTarget();
    B.InitialCameraDistance=Orbit->GetDistance();
    return true;
}
bool PhysicalPresentationIntact(FProbe& B)
{
    if(!B.bPhysicalHome)return true;
    if(!B.Map.IsValid()||!B.Visuals.IsValid()||!B.Rig.IsValid()||!B.Session.IsValid()
        ||!B.Map->IsPhysicalSystemModel()||B.Map->GetFocusedSystemId()!=1||B.Map->GetSystemViewMode()!=EPaxSystemViewMode::PhysicalScale
        ||!B.Map->GetActorScale3D().Equals(FVector::OneVector,1e-6))return false;
    const auto Projection=B.Map->GetSystemProjection(1);
    if(Projection.Mode!=EPaxSystemViewMode::PhysicalScale||!FMath::IsNearlyEqual(Projection.WorldUnitsPerAU,100000.0,.001)
            ||!FMath::IsNearlyEqual(static_cast<double>(B.Rig->GetOrbitComponent()->GetDistance()),B.InitialCameraDistance,.2)
        ||!FMath::IsNearlyEqual(B.InitialCameraDistance,B.Map->GetSystemCameraDistance(),1.0))return false;
    int32 Own=0,Foreign=0;
    for(const auto& Ship:B.Session->GetCampaign()->GetState().Ships)
    {FVector Position;if(Ship.Hull>0&&B.Visuals->GetShipWorldPosition(Ship.Id,Position)){if(Ship.OwnerEmpireId==0)++Own;else ++Foreign;}}
    return Own==2&&Foreign==0;
}
bool PlanetPresentationIntact(FProbe& B)
{
    const auto* Orbit=B.Rig->GetOrbitComponent();
    const auto* Camera=B.Rig->GetCameraComponent();
    const auto* Detail=B.Map->GetSystemDetail();
    FVector PlanetPosition;
    FTransform Surface;
    double SurfaceRadius=0.0;
    return B.Map->IsPhysicalSystemModel() && B.Map->GetFocusedSystemId()==1
        && B.Map->GetSystemViewMode()==EPaxSystemViewMode::TacticalOverview
        && B.Controller->GetAppShell()->GetSelectedPlanetId()==InspectionPlanet
        && FMath::IsNearlyEqual(double(Orbit->GetDistance()),B.InitialCameraDistance,.1)
        && FMath::IsNearlyEqual(FVector::Distance(Camera->GetComponentLocation(),Orbit->GetTarget()),B.InitialCameraDistance,.2)
        && B.Map->GetPlanetPosition(InspectionPlanet,PlanetPosition)
        && Orbit->GetTarget().Equals(PlanetPosition,FMath::Max(5.,B.InitialCameraDistance*.01))
        && Detail && Detail->GetPlanetSurfaceFrame(InspectionPlanet,Surface,SurfaceRadius) && SurfaceRadius>0.
        && Surface.GetLocation().Equals(PlanetPosition,FMath::Max(5.,B.InitialCameraDistance*.01));
}
bool PresentationIntact(FProbe& B)
{
    if(!B.Rig.IsValid() || !B.Map.IsValid() || !B.Visuals.IsValid() || !B.Controller.IsValid() || !B.Session.IsValid())
    { UE_LOG(LogTemp,Warning,TEXT("PaxCampaignBenchmark presentation mismatch: actor/session reference became invalid")); return false; }
    const auto* Camera=B.Rig->GetCameraComponent();const auto* Shell=B.Controller->GetAppShell();
    const bool bIntact = Camera && Shell && Shell->GetScreen()==(B.bPlanetClose?EPaxAppScreen::Planet:EPaxAppScreen::Galaxy) && Shell->IsInViewport() && Shell->IsVisible()
        && B.Controller->GetViewTarget()==B.Rig.Get() && (B.bPlanetClose || Camera->GetComponentLocation().Equals(B.InitialCameraLocation,.1))
        && Camera->GetComponentRotation().Equals(B.InitialCameraRotation,.01) && FMath::IsNearlyEqual(Camera->FieldOfView,CameraFov,.01f)
        && Shell->GetSelectedSystemId()==1 && B.Controller->GetSelection() && B.Controller->GetSelection()->GetSelectedSystemId()==1
        && B.Controller->GetCampaignSelectedShips().Num()==(B.bExpandedHome ? 2:32) && B.Session->GetSpeed()==1 && !B.Session->IsPaused()
        && (B.bPlanetClose?PlanetPresentationIntact(B):PhysicalPresentationIntact(B));
    if (!bIntact)
    {
        const FString PauseReason = B.Session->GetPauseReason();
        UE_LOG(LogTemp,Warning,TEXT("PaxCampaignBenchmark presentation mismatch: camera=%d shell=%d screen=%d inViewport=%d visible=%d viewTarget=%d camLocationDelta=%.3f camRotationEquals=%d fov=%.3f shellSystem=%d pcSelectionSystem=%d selectedShips=%d speed=%d paused=%d pauseReason=%s physical=%d"),
            Camera != nullptr, Shell != nullptr, Shell ? static_cast<int32>(Shell->GetScreen()) : -1, Shell ? Shell->IsInViewport() : false, Shell ? Shell->IsVisible() : false,
            B.Controller->GetViewTarget() == B.Rig.Get(), Camera ? FVector::Distance(Camera->GetComponentLocation(), B.InitialCameraLocation) : -1.0,
            Camera ? Camera->GetComponentRotation().Equals(B.InitialCameraRotation,.01) : false, Camera ? Camera->FieldOfView : -1.f,
            Shell ? Shell->GetSelectedSystemId() : -1, B.Controller->GetSelection() ? B.Controller->GetSelection()->GetSelectedSystemId() : -1,
            B.Controller->GetCampaignSelectedShips().Num(), B.Session->GetSpeed(), B.Session->IsPaused(), *PauseReason,
            B.bPlanetClose ? PlanetPresentationIntact(B) : PhysicalPresentationIntact(B));
    }
    return bIntact;
}
double Percentile(TArray<double> Values,double P)
{if(Values.IsEmpty()) return 0.0;Values.Sort();return Values[FMath::Clamp(FMath::CeilToInt((Values.Num()-1)*P),0,Values.Num()-1)];}
bool Complete(FProbe& B)
{
    if(!ValidateFixture(B) || !PresentationIntact(B)) return B.bFinished ? false:Fail(B,TEXT("final presentation drifted"));
    const double EndUsedMiB=FPlatformMemory::GetStats().UsedPhysical/(1024.0*1024.0);
    const double StartUsedMiB=B.MeasurementStartUsedMiB>0.0 ? B.MeasurementStartUsedMiB:EndUsedMiB;
    const double MemoryDeltaMiB=EndUsedMiB-StartUsedMiB;
    const double MemoryDeltaPercent=StartUsedMiB>0.0 ? MemoryDeltaMiB*100.0/StartUsedMiB:0.0;
    if(B.Visuals->GetLiveVisualCount()!=(B.bExpandedHome ? 4:64) || B.Map->GetFocusedSystemId()!=1) return Fail(B,TEXT("final visual assemblies or focused system drifted"));
    auto* Buildings=B.Map->GetBuildingVisuals();
    const int32 Surface=Buildings ? Buildings->GetRenderedCount(EPaxResearchBuildingScope::Planet):0;
    const int32 Orbital=Buildings ? Buildings->GetRenderedCount(EPaxResearchBuildingScope::Orbital):0;
    const int32 SystemBuildings=Buildings ? Buildings->GetRenderedCount(EPaxResearchBuildingScope::System):0;
    if(B.bExpandedHome && (Surface!=2 || Orbital!=0 || SystemBuildings!=0))return Fail(B,TEXT("expanded home starter buildings were not actually rendered"));
    APaxHoloTableActor* Hologram=nullptr;
    if(B.bExpandedHome)
    {
        int32 HologramActors=0;
        for(TActorIterator<APaxHoloTableActor> It(B.World.Get());It;++It) {Hologram=*It;++HologramActors;}
        if(HologramActors!=1 || !Hologram || Hologram->IsHidden()
            || (!B.bPlanetClose && (Hologram->GetGridLineCount()<50 || Hologram->GetGridLineCount()>180))
            || Hologram->GetAsteroidCount()!=72 || Hologram->GetPlanetPinCount()!=(B.bPhysicalHome?6:3)
            || Hologram->GetShipPinCount()!=2 || Hologram->GetGasRingCount()!=(B.bPhysicalHome?2:1)
            || !FMath::IsNearlyEqual(B.Rig->GetOrbitComponent()->GetPitch(),-35.f,.001f))
            return Fail(B,TEXT("expanded home hologram/reference perspective was not actually rendered"));
    }
    if(ProfileJSON(B.World.Get())!=B.InitialProfile || !RequiredProfile()) return Fail(B,TEXT("render profile changed during measurement"));
    if(B.Samples.IsEmpty() || IFileManager::Get().FileSize(*(B.Output+TEXT(".png")))<=0) return Fail(B,TEXT("missing timing samples or completed screenshot"));
    FString CSV(TEXT("FrameMs,GameThreadMs,RenderThreadMs,GPUFrameMs\n"));TArray<double> Frames,Games,Renders,GPUs;double Total=0.0;
    for(const auto& S:B.Samples)
    {
        if(!FMath::IsFinite(S.Frame) || !FMath::IsFinite(S.Game) || !FMath::IsFinite(S.Render) || !FMath::IsFinite(S.GPU)
            || S.Frame<=0 || S.Game<=0 || S.Render<=0 || S.GPU<0) return Fail(B,TEXT("nonfinite or invalid CPU/frame/GPU sample"));
        CSV+=FString::Printf(TEXT("%.6f,%.6f,%.6f,%.6f\n"),S.Frame,S.Game,S.Render,S.GPU);
        Frames.Add(S.Frame);Games.Add(S.Game);Renders.Add(S.Render);if(S.GPU>0) GPUs.Add(S.GPU);Total+=S.Frame;
    }
    if(GPUs.IsEmpty()) return Fail(B,TEXT("GPU timer produced no positive samples; a real rendered RHI is required"));
    int32 Actors=0;for(TActorIterator<AActor> It(B.World.Get());It;++It) ++Actors;
    const auto& State=B.Session->GetCampaign()->GetState();
    FString JSON=FString::Printf(TEXT("{\n\"valid\":true,\n\"scenario\":\"%s\",\n\"comparisonScope\":\"standalone campaign candidate stress probe; no legacy baseline equivalence\",\n\"profile\":%s,\n\"seed\":%d,\n\"systems\":32,\n\"liveShips\":64,\n\"perEmpireShips\":[32,32],\n\"perEmpireHulls\":{\"ark\":1,\"corvette\":16,\"cruiser\":8,\"lineShip\":4,\"flagship\":3},\n\"focusedSystemId\":1,\n\"focusedSystemShips\":32,\n\"selectedShips\":32,\n\"shipVisualAssemblies\":%d,\n\"aiEnabled\":[false,false],\n\"autopauseSuppressedInMemory\":true,\n\"speed\":1,\n\"preparationWallSeconds\":%.6f,\n\"fixtureTick\":%llu,\n\"fixtureStateHash\":\"%llu\",\n\"measurementStartTick\":%llu,\n\"finalTick\":%llu,\n\"finalStateHash\":\"%llu\",\n\"domainFormatVersion\":%d,\n\"domainRulesVersion\":%d,\n\"cameraLocation\":[%.6f,%.6f,%.6f],\n\"cameraFocus\":[%.6f,%.6f,%.6f],\n\"cameraYaw\":0,\n\"cameraPitch\":%d,\n\"cameraDistanceCm\":12500,\n\"cameraFovDegrees\":90,\n\"samples\":%d,\n\"warmupSeconds\":%.3f,\n\"requestedMeasureSeconds\":%.3f,\n\"measuredSeconds\":%.6f,\n\"frameP50Ms\":%.6f,\n\"frameP95Ms\":%.6f,\n\"frameP99Ms\":%.6f,\n\"meanFps\":%.6f,\n\"gameP95Ms\":%.6f,\n\"renderP95Ms\":%.6f,\n\"gpuP95Ms\":%.6f,\n\"gpuValidSamples\":%d,\n\"actors\":%d,\n\"processUsedMiB\":%.3f,\n\"measurementStartUsedMiB\":%.3f,\n\"peakProcessUsedMiB\":%.3f,\n\"processUsedDeltaMiB\":%.3f,\n\"processUsedDeltaPercent\":%.6f,\n\"timingBoundary\":\"engine frame intervals; asynchronous CPU/GPU samples; offscreen is not display presentation timing\"\n}\n"),
        Scenario,*B.InitialProfile,Seed,B.Visuals->GetLiveVisualCount(),B.ReadyAt-B.PreparationStarted,B.FixtureTick,B.FixtureHash,B.MeasurementTick,State.Tick,
        B.Session->GetCampaign()->StateHash(),FPaxCampaign::FormatVersion,FPaxCampaign::RulesVersion,
        B.InitialCameraLocation.X,B.InitialCameraLocation.Y,B.InitialCameraLocation.Z,B.InitialCameraFocus.X,B.InitialCameraFocus.Y,B.InitialCameraFocus.Z,FMath::RoundToInt(B.Rig->GetOrbitComponent()->GetPitch()),
        B.Samples.Num(),B.Warmup,B.Seconds,Total/1000.0,Percentile(Frames,.5),Percentile(Frames,.95),Percentile(Frames,.99),B.Samples.Num()*1000.0/Total,
        Percentile(Games,.95),Percentile(Renders,.95),Percentile(GPUs,.95),GPUs.Num(),Actors,EndUsedMiB,StartUsedMiB,B.PeakUsedMiB,MemoryDeltaMiB,MemoryDeltaPercent);
    if(B.bExpandedHome)
    {
        JSON.ReplaceInline(TEXT("\"liveShips\":64"),TEXT("\"liveShips\":4"));
        JSON.ReplaceInline(TEXT("\"perEmpireShips\":[32,32]"),TEXT("\"perEmpireShips\":[2,2]"));
        JSON.ReplaceInline(TEXT("\"perEmpireHulls\":{\"ark\":1,\"corvette\":16,\"cruiser\":8,\"lineShip\":4,\"flagship\":3}"),TEXT("\"perEmpireHulls\":{\"racialCombatHull\":1,\"racialColonyHull\":1}"));
        JSON.ReplaceInline(TEXT("\"focusedSystemShips\":32"),TEXT("\"focusedSystemShips\":2"));
        JSON.ReplaceInline(TEXT("\"selectedShips\":32"),TEXT("\"selectedShips\":2"));
    }
    int32 CompletedBuildings=0;for(const auto& Planet:State.Planets)if(Planet.SystemId==1)for(const auto& Building:Planet.Buildings)CompletedBuildings+=Building.Level;
    JSON=JSON.LeftChop(2)+FString::Printf(TEXT(",\n\"expandedCatalog\":%s,\n\"catalogHash\":\"%s\",\n\"focusedCompletedBuildings\":%d,\n\"renderedBuildings\":[%d,%d,%d]\n}\n"),B.bExpandedHome ? TEXT("true"):TEXT("false"),UTF8_TO_TCHAR(State.CatalogHash.c_str()),CompletedBuildings,Surface,Orbital,SystemBuildings);
    if(B.bExpandedHome)
    {
        JSON=JSON.LeftChop(2)+FString::Printf(TEXT(",\n\"hologram\":{\"gridLines\":%d,\"asteroids\":%d,\"planetPins\":%d,\"shipPins\":%d,\"gasRings\":%d}\n}\n"),
            Hologram->GetGridLineCount(),Hologram->GetAsteroidCount(),Hologram->GetPlanetPinCount(),Hologram->GetShipPinCount(),Hologram->GetGasRingCount());
    }
    if(B.bPhysicalHome)
    {
        const auto Bytes=B.Session->GetCampaign()->Serialize();int32 ActualFormat=0,ActualRules=0;
        if(Bytes.size()<28)return Fail(B,TEXT("physical domain did not serialize"));
        FMemory::Memcpy(&ActualFormat,Bytes.data()+8,4);FMemory::Memcpy(&ActualRules,Bytes.data()+12,4);
        const int32 ExpectedFormat=B.bPlanetClose?FPaxCampaign::ResearchPacingFormatVersion
            :B.bCombatFeedback?FPaxCampaign::CombatFeedbackFormatVersion:FPaxCampaign::PhysicalFormatVersion;
        if(ActualFormat!=ExpectedFormat||ActualRules!=2)return Fail(B,TEXT("physical domain serialized format/rules mismatch"));
        JSON.ReplaceInline(TEXT("\"domainFormatVersion\":3"),*FString::Printf(TEXT("\"domainFormatVersion\":%d"),ActualFormat));
        JSON.ReplaceInline(TEXT("\"domainRulesVersion\":1"),*FString::Printf(TEXT("\"domainRulesVersion\":%d"),ActualRules));
        JSON.ReplaceInline(TEXT("\"cameraDistanceCm\":12500"),*FString::Printf(TEXT("\"cameraDistanceCm\":%.6f"),B.InitialCameraDistance));
        FString Ids;int32 HomeCount=0;
        for(const auto& Planet:State.Planets)if(Planet.SystemId==1){if(HomeCount++)Ids+=TEXT(",");Ids+=FString::FromInt(Planet.Id);}
        const auto Projection=B.Map->GetSystemProjection(1);
        JSON=JSON.LeftChop(2)+FString::Printf(TEXT(",\n\"physicalWorldVersion\":1,\n\"physicalWorldHash\":\"%s\",\n\"totalPlanets\":%d,\n\"homePlanetCount\":%d,\n\"homePlanetIds\":[%s],\n\"homeColonyId\":%d,\n\"astronomicalDaysPerSimSecondMillionths\":%lld,\n\"projectionMode\":\"PhysicalScale\",\n\"viewContext\":\"System\",\n\"worldUnitsPerAU\":%.6f,\n\"navigationUnitsPerAU\":%.6f,\n\"systemViewRadiusCm\":%.6f,\n\"cameraFramingReferenceCm\":%.6f,\n\"cameraMaximumDistanceCm\":%.6f,\n\"visibleOwnShips\":2,\n\"visibleForeignShips\":0,\n\"decorativeAsteroids\":true\n}\n"),
            UTF8_TO_TCHAR(State.PhysicalWorldHash.c_str()),static_cast<int32>(State.Planets.size()),HomeCount,*Ids,B.Empires[0].HomePlanet,State.Setup.AstronomicalDaysPerSimSecondMillionths,
            Projection.WorldUnitsPerAU,Projection.NavigationUnitsPerAU,B.Map->GetSystemViewRadius(),B.Map->GetSystemCameraDistance(),static_cast<double>(B.Rig->GetOrbitComponent()->GetMaximumDistance()));
        JSON=JSON.LeftChop(2)+FString::Printf(TEXT(",\n\"playerRacePreset\":%d,\n\"playerRaceKey\":\"%s\",\n\"physicalViewPreferenceOverriddenInMemory\":%s\n}\n"),
            State.Setup.PlayerRace.PresetId,UTF8_TO_TCHAR(B.Session->GetCampaign()->GetEmpireRaceKey(0).c_str()),B.bPhysicalPreferenceOverridden?TEXT("true"):TEXT("false"));
        if(B.bPlanetClose)
        {
            JSON.ReplaceInline(TEXT("standalone campaign candidate stress probe; no legacy baseline equivalence"),TEXT("live planet inspector with fixed relative camera; warmup and screenshot excluded"));
            JSON.ReplaceInline(TEXT("\"projectionMode\":\"PhysicalScale\""),TEXT("\"projectionMode\":\"TacticalOverview\""));
            JSON.ReplaceInline(TEXT("\"viewContext\":\"System\""),TEXT("\"viewContext\":\"Planet\""));
            JSON=JSON.LeftChop(2)+FString::Printf(TEXT(",\n\"inspectedPlanetId\":%d,\n\"cameraTracksOrbit\":true,\n\"systemGuidesVisible\":%s,\n\"researchPacingVersion\":%d,\n\"combatFeedbackVersion\":%d,\n\"warmupActualSeconds\":%.6f,\n\"buildConfiguration\":\"%s\",\n\"requiresCookedData\":%s\n}\n"),
                InspectionPlanet,B.Map->ShouldShowSystemGuides()?TEXT("true"):TEXT("false"),State.Setup.ResearchPacingVersion,
                State.Setup.CombatFeedbackVersion,B.MeasurementStartedAt-B.ReadyAt,LexToString(FApp::GetBuildConfiguration()),
                FPlatformProperties::RequiresCookedData()?TEXT("true"):TEXT("false"));
        }
        else if(B.bCombatFeedback)
        {
#if UE_BUILD_SHIPPING
            constexpr bool Shipping=true;
#else
            constexpr bool Shipping=false;
#endif
#if PLATFORM_ANDROID
            constexpr const TCHAR* IdentityField=TEXT("androidPackage");
            const FString Identity=FPlatformProcess::GetGameBundleId();
#else
            constexpr const TCHAR* IdentityField=TEXT("executable");
            const FString Identity=FPlatformProcess::ExecutablePath();
#endif
            if(State.NextCombatShotSequence!=1||!State.CombatShotJournal.empty()||!State.ActiveBattleReports.empty()||!State.BattleReports.empty())
                return Fail(B,TEXT("peaceful PhysicalHome.v2 unexpectedly exercised combat"));
            JSON.ReplaceInline(TEXT("standalone campaign candidate stress probe; no legacy baseline equivalence"),TEXT("peaceful PhysicalWorld1 home orbit with CombatFeedback1; no active-combat performance claim"));
            JSON=JSON.LeftChop(2)+FString::Printf(TEXT(",\n\"combatFeedbackVersion\":%d,\n\"combatPerformanceEvidence\":false,\n\"actualCombatShots\":0,\n\"shipping\":%s,\n\"requiresCookedData\":%s,\n\"%s\":\"%s\"\n}\n"),
                State.Setup.CombatFeedbackVersion,Shipping?TEXT("true"):TEXT("false"),FPlatformProperties::RequiresCookedData()?TEXT("true"):TEXT("false"),IdentityField,*EscapeJSON(Identity));
        }
    }
    const bool SavedCSV=FFileHelper::SaveStringToFile(CSV,*(B.Output+TEXT(".csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    const bool SavedJSON=FFileHelper::SaveStringToFile(JSON,*(B.Output+TEXT(".json")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    if(!SavedCSV || !SavedJSON) return Fail(B,TEXT("could not write complete CSV/JSON evidence"));
    B.bFinished=true;RestoreTransientSettings(B);
    UE_LOG(LogTemp,Display,TEXT("PaxCampaignBenchmark COMPLETE scenario=%s samples=%d gpuSamples=%d output=%s"),Scenario,B.Samples.Num(),GPUs.Num(),*B.Output);
    FPlatformMisc::RequestExitWithStatus(false,0);return false;
}
bool Tick(float)
{
    if(!Probe || Probe->bFinished) return false;
    auto& B=*Probe;const double Now=FPlatformTime::Seconds();
    if(B.Phase==EPhase::Waiting)
    {
        UWorld* World=nullptr;
        if(GEngine) for(const auto& Context:GEngine->GetWorldContexts())
            if(Context.WorldType==EWorldType::Game && Context.World() && Context.World()->HasBegunPlay()) {World=Context.World();break;}
        if(!World || !World->GetGameViewport() || !World->GetGameViewport()->Viewport)
            return Now-B.Started<60.0 ? true:Fail(B,TEXT("no active rendered game world within sixty seconds"));
        if(!PaxCampaignFlow::IsEnabled(World) || World->GetNetMode()!=NM_Standalone) return Fail(B,TEXT("requires normal standalone campaign mode, not DemoRound/LAN/legacy benchmark"));
        if(!B.bSettingsApplied)
        {
            for(const TCHAR* C:{TEXT("sg.ViewDistanceQuality 3"),TEXT("sg.AntiAliasingQuality 3"),TEXT("sg.ShadowQuality 3"),TEXT("sg.GlobalIlluminationQuality 3"),
                TEXT("sg.ReflectionQuality 3"),TEXT("sg.PostProcessQuality 3"),TEXT("sg.TextureQuality 3"),TEXT("sg.EffectsQuality 3"),TEXT("sg.FoliageQuality 3"),TEXT("sg.ShadingQuality 3"),
                TEXT("t.MaxFPS 0"),TEXT("r.VSync 0"),TEXT("r.ScreenPercentage 100"),TEXT("r.SecondaryScreenPercentage.GameViewport 100"),TEXT("r.DynamicRes.OperationMode 0"),
                TEXT("r.GPUStatsEnabled 1"),TEXT("r.SetRes 1920x1080w")}) GEngine->Exec(World,C);
            B.bSettingsApplied=true;
        }
        auto* PC=Cast<APaxGalaxyPlayerController>(World->GetFirstPlayerController());
        auto* Session=World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>():nullptr;
        if(!PC || !PC->GetLocalPlayer() || !PC->GetAppShell() || PC->GetAppShell()->IsStudioIntroActive()
            || !Session || World->GetGameViewport()->Viewport->GetSizeXY()!=FIntPoint(1920,1080))
            return Now-B.Started<60.0 ? true:Fail(B,TEXT("requires local shell, real session and 1920x1080 viewport"));
        if(!RequiredProfile()) return Fail(B,TEXT("Epic/native/no-vsync/no-cap profile could not be applied"));
        B.World=World;B.Controller=PC;B.Session=Session;B.PreparationStarted=Now;
        for(int32 Kind=0;Kind<=static_cast<int32>(EPaxCampaignEventKind::JumpDetected);++Kind) if(Session->GetAutoPause(Kind)) B.SavedAutoPauseMask|=1u<<Kind;
        B.bHasSavedMask=true;Session->SetAutoPauseMaskForTesting(0);
        if(B.bPhysicalHome)
        {
            auto* Settings=UPaxGameUserSettings::GetPaxSettings();if(!Settings)return Fail(B,TEXT("physical view settings class missing"));
            B.bSavedPhysicalPreference=Settings->GetPhysicalScaleView();B.bPhysicalPreferenceOverridden=true;
            Settings->SetPhysicalScaleView(!B.bPlanetClose); // In-memory setter only; no Apply/SaveSettings call.
        }
        FPaxCampaignSetup Setup;Setup.Seed=Seed;Setup.SystemCount=32;Setup.bExpandedCatalog=B.bExpandedHome;Setup.PhysicalWorldVersion=B.bPhysicalHome?1:0;
        Setup.CombatFeedbackVersion=B.bCombatFeedback?1:0;
        Setup.ResearchPacingVersion=B.bPlanetClose?1:0;
        // These versioned probes deliberately use their original domain format
        // (3/4/5/6). New-game defaults must not upgrade the historical fixture.
        Setup.GalaxyFogOfWarVersion=0;
        if(B.bPhysicalHome){Setup.PlayerRace.PresetId=2;Setup.AstronomicalDaysPerSimSecondMillionths=10000;}
        if(!Session->NewCampaign(Setup)) return Fail(B,TEXT("NewCampaign failed: ")+Session->GetLastError());
        for(int32 Empire=0;Empire<2;++Empire)
        {
            if(!Session->SetEmpireAIForTesting(Empire,false)) return Fail(B,TEXT("could not disable actual empire AI"));
            for(const auto& Planet:Session->GetCampaign()->GetState().Planets) if(Planet.OwnerEmpireId==Empire) {B.Empires[Empire].HomePlanet=Planet.Id;break;}
            if(!B.Empires[Empire].HomePlanet) return Fail(B,TEXT("NewCampaign did not create both home colonies"));
        }
        PC->GetAppShell()->ShowScreen(EPaxAppScreen::Galaxy);Session->SetSpeed(1);Session->SetMenuPaused(false);Session->AcknowledgeEventPause();Session->SetUserPaused(true);
        B.Phase=EPhase::Research;
    }
    if(!B.World.IsValid() || !B.Session.IsValid() || !B.Controller.IsValid() || !B.Controller->GetAppShell())
        return Fail(B,TEXT("campaign world/session/controller changed"));
    const auto* Shell = B.Controller->GetAppShell();
    if(B.Phase!=EPhase::Ready)
    {
        if(Now-B.PreparationStarted>=PreparationTimeoutSeconds) return Fail(B,TEXT("paid preparation exceeded 240 seconds"));
        if (Shell->GetScreen() != EPaxAppScreen::Galaxy) return true;
        for(int32 Step=0;Step<PreparationStepsPerFrame && B.Phase!=EPhase::Ready;++Step) if(!PrepareStep(B)) return false;
        if(FPlatformTime::Seconds()-B.PreparationStarted>=PreparationTimeoutSeconds) return Fail(B,TEXT("paid preparation exceeded 240 seconds"));
        LogProgress(B,FPlatformTime::Seconds());
        if(B.Phase!=EPhase::Ready) return true;
    }
    if (B.ReadyAt == 0.0)
    {
        if (!B.bPresentationInstalled)
        {
            if (!ValidateFixture(B) || !InstallPresentation(B)) return false;
            B.bPresentationInstalled = true;
        }
        if (B.bPlanetClose && Shell->GetScreen() != EPaxAppScreen::Planet)
            return Now-B.PreparationStarted < PreparationTimeoutSeconds || Fail(B,TEXT("planet inspector did not finish opening"));
        if (!PinPresentationCamera(B)) return false;
        B.FixtureTick=B.Session->GetCampaign()->GetState().Tick;B.FixtureHash=B.Session->GetCampaign()->StateHash();
        B.InitialProfile=ProfileJSON(B.World.Get());B.ReadyAt=B.Previous=FPlatformTime::Seconds();B.Session->SetUserPaused(false);
        UE_LOG(LogTemp,Display,TEXT("PaxCampaignBenchmark READY scenario=%s prep=%.2fs fixtureTick=%llu hash=%llu warmup=%.1f measure=%.1f profile=%s"),
            Scenario,B.ReadyAt-B.PreparationStarted,B.FixtureTick,B.FixtureHash,B.Warmup,B.Seconds,*B.InitialProfile);
        return true;
    }
    if(!PresentationIntact(B)) return Fail(B,TEXT("camera, shell, selection, speed or pause state changed"));
    const double Elapsed=Now-B.ReadyAt;
    if(!B.bScreenshotRequested && Elapsed>=B.Warmup-1.0)
    {FScreenshotRequest::RequestScreenshot(B.Output+TEXT(".png"),true,false);B.bScreenshotRequested=true;}
    if(Elapsed>=B.Warmup && B.MeasurementStartedAt==0.0)
    {
        if(FScreenshotRequest::IsScreenshotRequested() || IFileManager::Get().FileSize(*(B.Output+TEXT(".png")))<=0)
            return Fail(B,TEXT("screenshot readback was not complete before the measurement boundary"));
        B.MeasurementStartedAt=B.Previous=Now;B.MeasurementTick=B.Session->GetCampaign()->GetState().Tick;
        B.Samples.Reserve(FMath::Max(1024,FMath::CeilToInt(B.Seconds*180.0f)));
        B.MeasurementStartUsedMiB=FPlatformMemory::GetStats().UsedPhysical/(1024.0*1024.0);
        B.PeakUsedMiB=B.MeasurementStartUsedMiB;
        B.NextSoakLog=Now+300.0;
        UE_LOG(LogTemp,Display,TEXT("PaxCampaignBenchmark MEASURING warmupActual=%.3fs startTick=%llu startUsedMiB=%.3f"),Elapsed,B.MeasurementTick,B.MeasurementStartUsedMiB);
        return true; // No interval spanning screenshot work or the warmup boundary.
    }
    const double MeasuredElapsed=B.MeasurementStartedAt>0.0 ? Now-B.MeasurementStartedAt:0.0;
    if(B.MeasurementStartedAt>0.0 && MeasuredElapsed<B.Seconds)
    {
        B.Samples.Add({(Now-B.Previous)*1000.0,FPlatformTime::ToMilliseconds(GGameThreadTime),FPlatformTime::ToMilliseconds(GRenderThreadTime),FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles())});
        const double CurrentUsedMiB=FPlatformMemory::GetStats().UsedPhysical/(1024.0*1024.0);
        B.PeakUsedMiB=FMath::Max(B.PeakUsedMiB,CurrentUsedMiB);
        if(B.Seconds>=3600.0f && Now>=B.NextSoakLog)
        {
            UE_LOG(LogTemp,Display,TEXT("PaxCampaignBenchmark SOAK elapsed=%.1fs samples=%d usedMiB=%.3f peakUsedMiB=%.3f"),MeasuredElapsed,B.Samples.Num(),CurrentUsedMiB,B.PeakUsedMiB);
            B.NextSoakLog+=300.0;
        }
    }
    B.Previous=Now;
    return B.MeasurementStartedAt==0.0 || MeasuredElapsed<B.Seconds ? true:Complete(B);
}
}

void StartPaxCampaignBenchmark()
{
    // This first gate precedes allocation, ticker registration, files and travel.
    if((!FParse::Param(FCommandLine::Get(),TEXT("PaxCampaignBenchmark")) && !FParse::Param(FCommandLine::Get(),TEXT("PaxCampaignResearchHome"))
        && !FParse::Param(FCommandLine::Get(),TEXT("PaxCampaignPhysicalHome"))) || Handle.IsValid()) return;
    Probe=MakeUnique<FProbe>();auto& B=*Probe;B.Started=FPlatformTime::Seconds();
    B.bPhysicalHome=FParse::Param(FCommandLine::Get(),TEXT("PaxCampaignPhysicalHome"));
    B.bPlanetClose=FParse::Param(FCommandLine::Get(),TEXT("PaxCampaignPlanetClose"));
    B.bCombatFeedback=B.bPlanetClose||FParse::Param(FCommandLine::Get(),TEXT("PaxCampaignCombatFeedback"));
    B.bExpandedHome=B.bPhysicalHome||FParse::Param(FCommandLine::Get(),TEXT("PaxCampaignResearchHome"));
    Scenario=B.bPlanetClose?TEXT("Pax.Campaign.PlanetClose.v1"):
        B.bPhysicalHome?(B.bCombatFeedback?TEXT("Pax.Campaign.PhysicalHome.v2"):TEXT("Pax.Campaign.PhysicalHome.v1")):B.bExpandedHome?TEXT("Pax.Campaign.ResearchHome.v1"):TEXT("Pax.Campaign.System64.v2");
    B.Output=FPaths::ProjectSavedDir()/TEXT("QualityUpgrade/benchmarks/Campaign-System64-v1");
    FParse::Value(FCommandLine::Get(),TEXT("PaxCampaignBenchmarkOutput="),B.Output);
    B.Output=FPaths::ConvertRelativePathToFull(B.Output);
    FParse::Value(FCommandLine::Get(),TEXT("PaxCampaignBenchmarkWarmup="),B.Warmup);
    FParse::Value(FCommandLine::Get(),TEXT("PaxCampaignBenchmarkSeconds="),B.Seconds);
    for(const TCHAR* Extension:{TEXT(".csv"),TEXT(".json"),TEXT(".png")})
        if(IFileManager::Get().FileExists(*(B.Output+Extension)))
        {UE_LOG(LogTemp,Error,TEXT("PaxCampaignBenchmark refuses an existing output prefix: %s"),*B.Output);B.bFinished=true;FPlatformMisc::RequestExitWithStatus(false,2);return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("PaxBenchmark"))) {Fail(B,TEXT("campaign and legacy benchmark flags are mutually exclusive"));return;}
    if(B.bCombatFeedback&&!B.bPhysicalHome){Fail(B,TEXT("CombatFeedback and PlanetClose require the physical-home probe"));return;}
    if(B.bPhysicalHome&&(FParse::Param(FCommandLine::Get(),TEXT("PaxCampaignBenchmark"))||FParse::Param(FCommandLine::Get(),TEXT("PaxCampaignResearchHome"))))
    {Fail(B,TEXT("physical-home and legacy campaign benchmark flags are mutually exclusive"));return;}
    if(!FMath::IsFinite(B.Warmup) || B.Warmup<2.0f || B.Warmup>60.0f || (B.Seconds!=30.0f && B.Seconds!=60.0f && B.Seconds!=3600.0f))
    {Fail(B,TEXT("warmup must be finite in [2,60], measurement must be 30, 60 or 3600 seconds"));return;}
    if(!IFileManager::Get().MakeDirectory(*FPaths::GetPath(B.Output),true)) {Fail(B,TEXT("cannot create output directory"));return;}
    UE_LOG(LogTemp,Display,TEXT("PaxCampaignBenchmark waiting scenario=%s output=%s"),Scenario,*B.Output);
    Handle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
}
void StopPaxCampaignBenchmark()
{
    if(Handle.IsValid()) {FTSTicker::GetCoreTicker().RemoveTicker(Handle);Handle.Reset();}
    if(Probe) {RestoreTransientSettings(*Probe);Probe.Reset();}
}
