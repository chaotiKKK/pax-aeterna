#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "PaxCampaignSubsystem.h"
#include "PaxBuildingVisualsActor.h"
#include "PaxGalaxyMapActor.h"
#include "PaxSystemDetail.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    bool GrantFacilityFixtureTech(FPaxCampaign& Campaign,int32 TechId)
    {
        if (Campaign.HasTech(0,TechId)) {return true;}
        const auto* Tech=FPaxResearchCatalog::Tech(TechId);
        if (!Tech) {return false;}
        for (int32 Prerequisite:Tech->Prerequisites)
        {
            if (!GrantFacilityFixtureTech(Campaign,Prerequisite)) {return false;}
        }
        auto& State=const_cast<FPaxCampaignState&>(Campaign.GetState());
        State.Empires[0].CompletedTechIds.push_back(TechId);
        Campaign.InvalidateDerivedStats();
        return true;
    }

    UInstancedStaticMeshComponent* FindCompletedFacility(APaxBuildingVisualsActor& Visuals,const FString& Path)
    {
        TArray<UInstancedStaticMeshComponent*> Batches;
        Visuals.GetComponents(Batches);
        for (auto* Batch:Batches)
        {
            if (Batch->IsVisible()&&Batch->GetInstanceCount()==1&&Batch->GetStaticMesh()
                &&Batch->GetStaticMesh()->GetPathName()==Path) {return Batch;}
        }
        return nullptr;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCompletedBuildingProjectionTest,"Pax.Campaign.Buildings.CompletionAndScopes",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxCompletedBuildingProjectionTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if (!World) {return false;}
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;
    if (!Session->NewCampaign(Setup)) {return false;}
    Session->SetAutoPauseMaskForTesting(0);Session->SetEmpireAIForTesting(1,false);
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());Map->UpdateSystemDetail(1,12000);
    auto* Visuals=Map->GetBuildingVisuals();
    if (!TestNotNull(TEXT("Focused map owns the actual construction projection"),Visuals)) {return false;}
    Visuals->RefreshState();
    const auto* Power=FPaxResearchCatalog::BuildingByKey("pb_kraft_1");
    const auto* Farm=FPaxResearchCatalog::BuildingByKey("pb_farm_1");
    const auto* Orbital=FPaxResearchCatalog::BuildingByKey("ob_werft_1");
    const auto* System=FPaxResearchCatalog::BuildingByKey("sb_kommando_1");
    const auto* Administration=FPaxResearchCatalog::TechByKey("soz_verwaltung_2");
    if (!TestNotNull(TEXT("Canonical surface building"),Power)||!TestNotNull(TEXT("Unbuilt unlocked farm"),Farm)||!TestNotNull(TEXT("Canonical orbital building"),Orbital)||!TestNotNull(TEXT("Canonical system building"),System)||!TestNotNull(TEXT("System-command research"),Administration)) {return false;}
    TestEqual(TEXT("Surface recipe uses the admitted canonical asset"),APaxBuildingVisualsActor::BuildingMeshPath(Power->Id),FString(TEXT("/Game/Pax/Buildings/Planet/SM_pb_kraft_1.SM_pb_kraft_1")));
    TestEqual(TEXT("Orbital recipe uses its actual scope"),APaxBuildingVisualsActor::BuildingMeshPath(Orbital->Id),FString(TEXT("/Game/Pax/Buildings/Orbital/SM_ob_werft_1.SM_ob_werft_1")));
    TestEqual(TEXT("System recipe uses its actual scope"),APaxBuildingVisualsActor::BuildingMeshPath(System->Id),FString(TEXT("/Game/Pax/Buildings/System/SM_sb_kommando_1.SM_sb_kommando_1")));
    TestEqual(TEXT("Only the two completed starter buildings are planned"),Visuals->GetPlannedCount(EPaxResearchBuildingScope::Planet),2);
    auto Build=[&](int32 Id)
    {
        FPaxCampaignCommand Cmd;Cmd.Kind=EPaxCampaignCommandKind::Building;Cmd.EmpireId=0;Cmd.PlanetId=11;Cmd.DefinitionId=Id;
        return Session->SubmitCommand(Cmd);
    };
    auto FinishJobs=[&]()
    {
        for (int32 Step=0;Step<4096&&!Session->GetCampaign()->GetState().Jobs.empty();++Step) {Session->AdvanceForTesting(.25);}
        Map->GetSystemDetail()->RefreshAnimation();Visuals->RefreshState();Visuals->RefreshAnimation();
    };
    if (!TestTrue(TEXT("A real surface construction is paid and queued"),Build(Farm->Id))) {return false;}
    Visuals->RefreshState();
    TestEqual(TEXT("Queued work never appears as a finished building"),Visuals->GetPlannedCount(EPaxResearchBuildingScope::Planet),2);
    FinishJobs();
    TestEqual(TEXT("Completed construction contributes one additional surface instance"),Visuals->GetPlannedCount(EPaxResearchBuildingScope::Planet),3);
    if (!TestTrue(TEXT("Actual unlocked orbital yard is queued"),Build(Orbital->Id))) {return false;}FinishJobs();
    TestEqual(TEXT("Orbital construction has its own scope"),Visuals->GetPlannedCount(EPaxResearchBuildingScope::Orbital),1);
    FPaxCampaignCommand Research;Research.Kind=EPaxCampaignCommandKind::Research;Research.DefinitionId=Administration->Id;
    if (!TestTrue(TEXT("System-command prerequisite starts normally"),Session->SubmitCommand(Research))) {return false;}
    for (int32 Step=0;Step<8192&&!Session->GetCampaign()->HasTech(0,Administration->Id);++Step) {Session->AdvanceForTesting(.25);}
    if (!TestTrue(TEXT("Real FP-per-minute research unlocks the system building"),Session->GetCampaign()->HasTech(0,Administration->Id))) {return false;}
    if (!TestTrue(TEXT("Actual system building is paid and queued"),Build(System->Id))) {return false;}FinishJobs();
    TestEqual(TEXT("System construction is represented once in the focused system"),Visuals->GetPlannedCount(EPaxResearchBuildingScope::System),1);
    const uint64 Revision=Visuals->GetStructureRevision();
    TArray<UInstancedStaticMeshComponent*> Before;Visuals->GetComponents(Before);
    int32 ActualInstances=0;
    for (auto* Batch:Before)
    {
        ActualInstances+=Batch->GetInstanceCount();
        TestTrue(TEXT("Real building batches use geometry without selection-blocking collision"),Batch->GetStaticMesh()!=nullptr&&Batch->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
    }
    TestEqual(TEXT("Completed entries produce five actual instanced meshes"),ActualInstances,5);
    Visuals->RefreshState();Visuals->RefreshState();
    TArray<UInstancedStaticMeshComponent*> After;Visuals->GetComponents(After);
    TestTrue(TEXT("Unchanged state retains pooled render batches"),Before==After);
    TestEqual(TEXT("Clock-only refresh never rebuilds structural state"),Visuals->GetStructureRevision(),Revision);
    // Final acceptance requires the actual imported meshes, never primitives.
    TestEqual(TEXT("Every completed surface instance uses admitted geometry"),Visuals->GetRenderedCount(EPaxResearchBuildingScope::Planet),3);
    TestEqual(TEXT("Every completed orbital instance uses admitted geometry"),Visuals->GetRenderedCount(EPaxResearchBuildingScope::Orbital),1);
    TestEqual(TEXT("Every completed system instance uses admitted geometry"),Visuals->GetRenderedCount(EPaxResearchBuildingScope::System),1);
    FTransform Pose;
    if (TestTrue(TEXT("Completed orbital construction exposes its actual pose"),Visuals->GetBuildingWorldTransform(11,Orbital->Id,0,Pose)))
    {
        Session->SetUserPaused(true);Session->AdvanceForTesting(10);Map->GetSystemDetail()->RefreshAnimation();Visuals->RefreshAnimation();
        FTransform Paused;TestTrue(TEXT("Pause freezes orbital construction"),Visuals->GetBuildingWorldTransform(11,Orbital->Id,0,Paused)&&Pose.Equals(Paused,.001));
        Session->SetSaveDirectoryForTesting(FPaths::ProjectSavedDir()/TEXT("QualityUpgrade/BuildingVisualTests")/FGuid::NewGuid().ToString(EGuidFormats::Digits));
        if (!Session->SaveSlot(1)) {return false;}
        Session->SetUserPaused(false);Session->AdvanceForTesting(3);
        if (!Session->LoadSlot(1)) {return false;}
        Map->GetSystemDetail()->RefreshAnimation();Visuals->RefreshState();Visuals->RefreshAnimation();
        FTransform Reloaded;TestTrue(TEXT("Save/load reconstructs the same construction pose"),Visuals->GetBuildingWorldTransform(11,Orbital->Id,0,Reloaded)&&Pose.Equals(Reloaded,.001));
    }
    Session->SetUserPaused(false);Session->NewCampaign(Setup);Visuals->RefreshState();
    TestEqual(TEXT("Same-seed generation replacement removes old construction"),Visuals->GetPlannedCount(EPaxResearchBuildingScope::Planet),2);
    TestEqual(TEXT("Same-seed generation removes old orbital construction"),Visuals->GetPlannedCount(EPaxResearchBuildingScope::Orbital),0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxMeshyFacilityProjectionTest,"Pax.Campaign.Buildings.MeshyFacilityProjection",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxMeshyFacilityProjectionTest::RunTest(const FString&)
{
    struct FFacilityCase
    {
        int32 Id;
        EPaxResearchBuildingScope Scope;
        const TCHAR* Leaf;
        const TCHAR* Folder=TEXT("Facilities");
    };
    const FFacilityCase Facilities[] = {
        {2106,EPaxResearchBuildingScope::Planet,TEXT("SM_MeshyFacility_PlanetYard")},
        {2030,EPaxResearchBuildingScope::Orbital,TEXT("SM_MeshyFacility_OrbitalYard")},
        {2114,EPaxResearchBuildingScope::System,TEXT("SM_MeshyFacility_GasSkimmer")},
        {2039,EPaxResearchBuildingScope::Planet,TEXT("SM_MeshyFacility_FactoryHall"),TEXT("CruisersAndRaid")},
    };
    int32 Registered=0;
    for (const auto& Definition:FPaxResearchCatalog::Buildings())
    {
        if (!APaxBuildingVisualsActor::OptionalBuildingMeshPath(Definition.Id).IsEmpty()) {++Registered;}
    }
    TestEqual(TEXT("Only the four named facilities admit optional replacements"),Registered,4);
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) {return false;}
    auto* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog=true;
    if (!Session->NewCampaign(Setup)) {return false;}
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1,false);
    const FPaxCampaign& Domain=*Session->GetCampaign();
    constexpr int32 Home=11,HomeSystem=1;
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();
    Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);
    Map->BindCampaign(Session.Get());
    Map->UpdateSystemDetail(HomeSystem,12000);
    auto* Visuals=Map->GetBuildingVisuals();
    auto* Stock=World->SpawnActor<APaxBuildingVisualsActor>();
    if (!TestNotNull(TEXT("The focused map owns the real facility projection"),Visuals)
        ||!TestNotNull(TEXT("The stock comparison actor exists"),Stock)) {return false;}
    Stock->UseStockBuildingMeshesForTesting();
    Stock->BindCampaign(Session.Get(),Map->GetSystemDetail(),HomeSystem);
    int32 InstalledCount=0;
    for (const FFacilityCase& Facility:Facilities)
    {
        const FString Name(Facility.Leaf);
        const FString Package=FString::Printf(TEXT("/Game/Pax/Meshy/%s/%s"),Facility.Folder,*Name);
        const FString OptionalPath=Package+TEXT(".")+Name;
        TestEqual(TEXT("The exact facility object path is explicit"),APaxBuildingVisualsActor::OptionalBuildingMeshPath(Facility.Id),OptionalPath);
        const auto* Definition=FPaxResearchCatalog::Building(Facility.Id);
        if (!TestTrue(TEXT("The facility retains its canonical building scope"),Definition&&Definition->Scope==Facility.Scope)
            ||!TestTrue(TEXT("Fixture prepares real construction prerequisites"),GrantFacilityFixtureTech(const_cast<FPaxCampaign&>(Domain),Definition->RequiredTechId))) {return false;}

        FPaxCampaignCommand Build;
        Build.Kind=EPaxCampaignCommandKind::Building;
        Build.EmpireId=0;
        Build.PlanetId=Home;
        Build.DefinitionId=Facility.Id;
        if (!TestTrue(TEXT("A real facility construction is paid and queued"),Session->SubmitCommand(Build))) {return false;}
        FTransform Pose;
        TestFalse(TEXT("A queued facility has no rendered building instance"),Visuals->GetBuildingWorldTransform(Home,Facility.Id,0,Pose));
        for (int32 Step=0;Step<4096&&!Domain.GetState().Jobs.empty();++Step) {Session->AdvanceForTesting(.25);}
        if (!TestTrue(TEXT("The real construction job completed"),Domain.GetState().Jobs.empty())) {return false;}
        const uint64 StateHash=Domain.StateHash();
        Visuals->RefreshState();
        Stock->RefreshState();
        Visuals->RefreshAnimation();
        Stock->RefreshAnimation();
        FTransform StockPose;
        if (!TestTrue(TEXT("Completed facilities expose both actual instance transforms"),Visuals->GetBuildingWorldTransform(Home,Facility.Id,0,Pose)
            &&Stock->GetBuildingWorldTransform(Home,Facility.Id,0,StockPose))) {return false;}
        if (!TestTrue(TEXT("The facility keeps the original world anchor and rotation"),Pose.GetLocation().Equals(StockPose.GetLocation(),.001)
            &&Pose.GetRotation().Equals(StockPose.GetRotation(),.0001))
            ||!TestEqual(TEXT("Facility projection never rewrites campaign state"),Domain.StateHash(),StateHash)) {return false;}

        const FString StockPath=APaxBuildingVisualsActor::BuildingMeshPath(Facility.Id);
        const bool bInstalled=FPackageName::DoesPackageExist(Package);
        const auto* StockBatch=FindCompletedFacility(*Stock,StockPath);
        const auto* Batch=FindCompletedFacility(*Visuals,bInstalled?OptionalPath:StockPath);
        if (!TestNotNull(TEXT("The canonical visual remains available as a real fallback"),StockBatch)
            ||!TestNotNull(bInstalled?TEXT("The completed job renders its installed Meshy asset")
                :TEXT("Without the optional package the completed job renders its exact canonical stock asset"),Batch)) {return false;}
        const double Diameter=Batch->GetStaticMesh()->GetBounds().BoxExtent.GetMax()*Pose.GetScale3D().GetMax();
        const double StockDiameter=StockBatch->GetStaticMesh()->GetBounds().BoxExtent.GetMax()*StockPose.GetScale3D().GetMax();
        if (!TestTrue(TEXT("Completed facility visuals do not block selection"),Batch->GetCollisionEnabled()==ECollisionEnabled::NoCollision)
            ||!TestTrue(TEXT("The displayed diameter remains equal to the stock facility"),FMath::IsNearlyEqual(Diameter,StockDiameter,.001))) {return false;}
        if (bInstalled)
        {
            const FBox StockBounds=StockBatch->GetStaticMesh()->GetBoundingBox();
            const FBox ImportedBounds=Batch->GetStaticMesh()->GetBoundingBox();
            const double Tolerance=FMath::Max(1.0,StockBounds.GetSize().GetMax()*.01);
            const auto* Material=Cast<UMaterialInstanceDynamic>(Batch->GetMaterial(0));
            FLinearColor Accent;
            if (!TestTrue(TEXT("The imported facility respects the canonical model pivot"),ImportedBounds.GetCenter().Equals(StockBounds.GetCenter(),Tolerance))
                ||!TestTrue(TEXT("The native imported PBR instance receives the same faction accent"),Material
                    &&Material->GetVectorParameterValue(FMaterialParameterInfo(TEXT("AccentColor")),Accent)
                    &&Accent.Equals(FLinearColor(.21f,.78f,1.f),.001f))) {return false;}
            ++InstalledCount;
        }
        else
        {
            AddInfo(FString::Printf(TEXT("Optional facility %d is absent; real completed-job stock fallback verified."),Facility.Id));
        }
    }
    if (InstalledCount==UE_ARRAY_COUNT(Facilities))
    {
        AddInfo(TEXT("PAX_MESHY_COMPLETED_FACILITIES_VERIFIED count=4"));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxExpandedCelestialScaleTest,"Pax.Campaign.Buildings.CelestialScale",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxExpandedCelestialScaleTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if (!World) {return false;}
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(42,8);
    FTransform Star;Map->GetStarsComponent()->GetInstanceTransform(0,Star,false);
    const float MeshRadius=Map->GetStarsComponent()->GetStaticMesh()->GetBounds().BoxExtent.GetMax();
    TestTrue(TEXT("Legacy solar scale retains the original 350cm radius"),FMath::IsNearlyEqual(MeshRadius*Star.GetScale3D().GetMax(),350.,.1));
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;if (!Session->NewCampaign(Setup)) {return false;}
    Map->BindCampaign(Session.Get());Map->UpdateSystemDetail(1,12000);
    Map->GetStarsComponent()->GetInstanceTransform(0,Star,false);
    const double SunRadius=MeshRadius*Star.GetScale3D().GetMax();
    TestTrue(TEXT("Expanded sun is a visibly larger celestial body"),SunRadius>=900&&SunRadius<=1000);
    auto* Detail=Map->GetSystemDetail();if (!TestNotNull(TEXT("Real focused system detail"),Detail)) {return false;}
    TArray<UStaticMeshComponent*> Meshes;Detail->GetComponents(Meshes);int32 Surfaces=0;
    for (UStaticMeshComponent* Mesh:Meshes)
    {
        if (!Mesh->GetName().StartsWith(TEXT("Planet"))||!Mesh->IsVisible()||!Mesh->GetStaticMesh()) {continue;}
        ++Surfaces;const double Radius=Mesh->GetStaticMesh()->GetBounds().BoxExtent.GetMax()*Mesh->GetComponentScale().GetMax();
        TestTrue(TEXT("Every actual planet is smaller than its sun"),Radius<SunRadius&&Radius>=250&&Radius<=440);
    }
    TestEqual(TEXT("Focused scale checks actual imported planet geometry"),Surfaces,3);
    TestNotNull(TEXT("Focused system owns its construction projection"),Map->GetBuildingVisuals());
    return true;
}
