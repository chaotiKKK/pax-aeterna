#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "PaxCampaignFlightHeight.h"
#include "PaxCampaignSubsystem.h"
#include "PaxFleetGlyphsActor.h"
#include "PaxGalaxyMapActor.h"
#include "PaxOrbitCamera.h"
#include "PaxVisualHotpathObserver.h"
#include "UObject/Script.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFleetSystemGlyphTest,"Pax.Campaign.Fleets.SystemGlyphs",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxFleetSystemGlyphTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if (!World) return false;
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;if (!Session->NewCampaign(Setup)) return false;
    Session->SetAutoPauseMaskForTesting(0);Session->SetEmpireAIForTesting(1,false);
    TArray<int32> OwnShips;
    for (const auto& Ship:Session->GetCampaign()->GetState().Ships) if (Ship.OwnerEmpireId==0&&Ship.Hull>0) OwnShips.Add(Ship.Id);
    OwnShips.Sort();if (OwnShips.Num()!=2) return false;
    FPaxCampaignCommand Assign;Assign.Kind=EPaxCampaignCommandKind::FleetAssign;Assign.DefinitionId=4;
    for (int32 Id:OwnShips) Assign.ShipIds.push_back(Id);
    if (!TestTrue(TEXT("Two actual own ships are assigned to fleet four through authority"),Session->SubmitCommand(Assign))) return false;
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());
    auto* Rig=World->SpawnActor<APaxGalaxyCameraRig>();
    auto* PC=World->SpawnActor<APlayerController>();if (!PC||!Rig) return false;
    if (World->GetFirstPlayerController()!=PC) World->AddController(PC);
    if (!PC->PlayerCameraManager)
    {PC->PlayerCameraManager=World->SpawnActor<APlayerCameraManager>();PC->PlayerCameraManager->InitializeFor(PC);}
    PC->bAutoManageActiveCameraTarget=false;PC->SetViewTarget(Rig);
    Rig->GetOrbitComponent()->Focus(Map->FindStarPositionById(1),12500);
    Rig->GetOrbitComponent()->Orbit(0,-35.f-Rig->GetOrbitComponent()->GetPitch());
    auto* Glyphs=World->SpawnActor<APaxFleetGlyphsActor>();Glyphs->BindCampaign(Session.Get(),Map);
    TArray<UStaticMeshComponent*> Before;Glyphs->GetComponents(Before);UStaticMeshComponent* Pick=nullptr;
    int32 Number=0;TArray<int32> Members;
    for (auto* Mesh:Before) if (Glyphs->ResolveFleetHit(Mesh,Number,Members)) {Pick=Mesh;break;}
    if (!TestNotNull(TEXT("The existing own overview component is available for reuse"),Pick)) return false;
    Map->UpdateSystemDetail(1,12500);Glyphs->SetOverviewVisible(false);Glyphs->RefreshState();
    TestEqual(TEXT("System groups remain opt-in by default"),Glyphs->GetGlyphCount(),0);
    Glyphs->SetSystemVisible(true);Glyphs->RefreshState();
    TestEqual(TEXT("The focused system exposes its actual local fleet cohort"),Glyphs->GetGlyphCount(),1);
    TestTrue(TEXT("The same pooled badge selects exactly the two local own members"),Glyphs->ResolveFleetHit(Pick,Number,Members)&&Number==4&&Members==OwnShips);
    const uint64 Hash=Session->GetCampaign()->StateHash();
    FVector Mean=FVector::ZeroVector;double MeanHeight=0.;
    for (int32 Id:OwnShips)
    {
        const auto Local=Session->GetCampaign()->GetShipLocalPosition(Id);
        Mean+=FVector(Local.X,Local.Y,0);MeanHeight+=PaxCampaignFlightHeight::ForExpanded(Local.X,Local.Y);
    }
    Mean/=OwnShips.Num();MeanHeight/=OwnShips.Num();Mean.Z=FMath::Max(MeanHeight,PaxCampaignFlightHeight::ForExpanded(Mean.X,Mean.Y));
    FVector Reported;
    TestTrue(TEXT("System badge uses actual member mean XY and the shared stellar clearance"),Glyphs->GetGlyphWorldLocation(0,4,1,Reported)
        &&Reported.Equals(Map->FindStarPositionById(1)+Map->GetActorTransform().TransformVector(Mean),.01));
    const auto* Camera=Rig->GetCameraComponent();
    const double Depth=FVector::DotProduct(Pick->GetComponentLocation()-Camera->GetComponentLocation(),Camera->GetForwardVector());
    const double UnitsPerPixel=2.*Depth*FMath::Tan(FMath::DegreesToRadians(Camera->FieldOfView*.5))/1920.;
    const double Diagonal=Pick->GetStaticMesh()->GetBounds().BoxExtent.Y*2.*Pick->GetComponentScale().Y*FMath::Sqrt(2.);
    TestTrue(TEXT("The system diamond has a stable 24-pixel tip-to-tip target"),FMath::IsNearlyEqual(Diagonal/UnitsPerPixel,24.,.15));
    FHitResult Hit;FCollisionQueryParams Query;Query.bTraceComplex=true;
    const FVector Center=Pick->GetComponentLocation();
    TestTrue(TEXT("A real camera-facing ray hits the displayed system fleet target"),World->LineTraceSingleByChannel(Hit,
        Center-Camera->GetForwardVector()*1500.,Center+Camera->GetForwardVector()*1500.,ECC_Visibility,Query)&&Hit.GetComponent()==Pick);
    TStrongObjectPtr<UPaxVisualHotpathObserver> Observer(NewObject<UPaxVisualHotpathObserver>());
    Pick->OnComponentCollisionSettingsChangedEvent.AddDynamic(Observer.Get(),&UPaxVisualHotpathObserver::OnCollisionSettingsChanged);
    Glyphs->RefreshState();Glyphs->SetSystemVisible(true);Glyphs->RefreshState();
    TestEqual(TEXT("Unchanged system groups never churn query physics settings"),Observer->Changes,0);
    Pick->OnComponentCollisionSettingsChangedEvent.RemoveDynamic(Observer.Get(),&UPaxVisualHotpathObserver::OnCollisionSettingsChanged);
    TArray<UStaticMeshComponent*> After;Glyphs->GetComponents(After);
    TestTrue(TEXT("System/overview modes retain the same pooled components"),Before==After);
    TestEqual(TEXT("Group presentation cannot move ships or mutate fleet state"),Session->GetCampaign()->StateHash(),Hash);
    // Real travel splits the cohort. The departing member must disappear from system picking.
    const auto Reachable=Session->GetCampaign()->GetReachableSystemIds(0,1);if (Reachable.empty()) return false;
    FPaxCampaignCommand Move;Move.Kind=EPaxCampaignCommandKind::Move;Move.ShipId=OwnShips[1];Move.DestinationSystemId=Reachable[0];
    if (!TestTrue(TEXT("An actual group member starts a legal intersystem journey"),Session->SubmitCommand(Move))) return false;
    Glyphs->RefreshState();
    TestTrue(TEXT("System group selection excludes the real transit member"),Glyphs->ResolveFleetHit(Pick,Number,Members)&&Members==TArray<int32>{OwnShips[0]});
    TestFalse(TEXT("Transit members never acquire a local system badge"),Glyphs->GetGlyphWorldLocationForShip(OwnShips[1],Reported));
    bool CountShown=false;TArray<UTextRenderComponent*> Labels;Glyphs->GetComponents(Labels);
    for (const auto* Label:Labels) if (Label->IsVisible()&&Label->Text.ToString()==TEXT("Flotte 4 · 1/2")) CountShown=true;
    TestTrue(TEXT("The system label reports one local member out of two living fleet members"),CountShown);
    // An isolated battle-state fixture verifies adapter filtering independently of combat simulation.
    auto& State=const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
    for (auto& Ship:State.Ships) if (Ship.Id==OwnShips[0]) Ship.BattleId=123;
    Glyphs->RefreshState();TestEqual(TEXT("Battle participants are excluded from system group targets"),Glyphs->GetGlyphCount(),0);
    TestFalse(TEXT("No stale badge can select a now-filtered battle participant"),Glyphs->ResolveFleetHit(Pick,Number,Members));
    for (auto& Ship:State.Ships) if (Ship.Id==OwnShips[0]) Ship.BattleId=0;
    Glyphs->RefreshState();Glyphs->SetSystemVisible(false);
    TestEqual(TEXT("Disabling the optional layer removes local targets"),Glyphs->GetGlyphCount(),0);
    Map->UpdateSystemDetail(0,999999);Glyphs->SetOverviewVisible(true);Glyphs->RefreshState();
    TestEqual(TEXT("Overview semantics still show stationary and travelling location cohorts"),Glyphs->GetGlyphCount(),2);
    FPaxCampaignSetup Legacy;Session->NewCampaign(Legacy);Map->BindCampaign(Session.Get());Map->UpdateSystemDetail(1,12500);
    Glyphs->SetOverviewVisible(false);Glyphs->SetSystemVisible(true);Glyphs->RefreshState();
    TestEqual(TEXT("Optional system badges never activate in legacy campaigns"),Glyphs->GetGlyphCount(),0);
    return true;
}
