#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Tests/AutomationEditorCommon.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MaterialDomain.h"
#include "MaterialExpressionIO.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "PaxCampaignSubsystem.h"
#include "PaxAssetLibrary.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxGalaxyMapActor.h"
#include "PaxHoloTableActor.h"
#include "PaxOrbitCamera.h"
#include "PaxSystemDetail.h"
#include "PaxSystemProjection.h"
#include "UObject/Script.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/GarbageCollection.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxMeshCacheReloadTest,"Pax.Campaign.World.MeshCacheReloadAfterGC",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxMeshCacheReloadTest::RunTest(const FString&)
{
    // Asset libraries do not own the meshes. A full collection between two
    // campaign worlds must therefore be followed by a fresh package load.
    if(!FAutomationEditorCommonUtils::CreateNewMap())return false;
    UPaxAssetLibrary::ClearCache();
    const TFunction<UStaticMesh*()> Loaders[]={
        []{return UPaxAssetLibrary::LoadShipMesh(0);},
        []{return UPaxAssetLibrary::LoadPlanetMesh(1);},
        []{return UPaxAssetLibrary::LoadStationMesh();},
        []{return UPaxAssetLibrary::LoadAsteroidMesh(0);}};
    TArray<TWeakObjectPtr<UStaticMesh>> Before;
    for(const auto& Load:Loaders)
    {
        UStaticMesh* Mesh=Load();
        TestNotNull(TEXT("Actual production mesh is initially loadable"),Mesh);
        Before.Add(Mesh);
    }
    CollectGarbage(RF_NoFlags);
    int32 Expired=0;for(const auto& Mesh:Before)Expired+=!Mesh.IsValid();
    TestTrue(TEXT("The fixture actually expires at least one non-owning mesh cache entry"),Expired>0);
    for(const auto& Load:Loaders)
        TestNotNull(TEXT("An expired cache entry must reload its actual production mesh"),Load());
    return true;
}

namespace
{
struct FScopedPaxPlanetMeshes
{
    TStrongObjectPtr<UStaticMesh> Core,Rings;
    TStrongObjectPtr<UMaterialInstanceDynamic> SurfaceA,SurfaceB;
    TArray<TStrongObjectPtr<UMaterialInstanceDynamic>> OceanSurfaces;
    explicit FScopedPaxPlanetMeshes(bool bHasOceanPack=false)
        :Core(DuplicateObject<UStaticMesh>(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")),GetTransientPackage())),
         Rings(DuplicateObject<UStaticMesh>(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")),GetTransientPackage())),
         SurfaceA(UMaterialInstanceDynamic::Create(UMaterial::GetDefaultMaterial(MD_Surface),GetTransientPackage())),
         SurfaceB(UMaterialInstanceDynamic::Create(UMaterial::GetDefaultMaterial(MD_Surface),GetTransientPackage()))
    {
        Core->GetStaticMaterials()={FStaticMaterial(SurfaceA.Get()),FStaticMaterial(SurfaceB.Get())};
        Rings->GetStaticMaterials()={FStaticMaterial(SurfaceB.Get())};
        Core->UpdateUVChannelData(true);Rings->UpdateUVChannelData(true);
        // A ring's outer extent deliberately exceeds its core. Its bounds must
        // neither shrink that core nor become the planet's surface radius.
        Rings->SetExtendedBounds(FBoxSphereBounds(FVector::ZeroVector,FVector(200.,200.,1.),283.));
        UPaxAssetLibrary::SetPhysicalPlanetMeshLoaderForTesting([this](const FString& Path)->UStaticMesh*
        {
            if(!Path.StartsWith(TEXT("/Game/Pax/UserAssets/20261117/Meshes/")))return nullptr;
            if(Path.Contains(TEXT("SM_User_Sun.")))return nullptr;
            return Path.Contains(TEXT("Saturn_Rings"))?Rings.Get():Core.Get();
        });
        if(bHasOceanPack)for(int32 Index=0;Index<4;++Index)
        {
            OceanSurfaces.Emplace(UMaterialInstanceDynamic::Create(UMaterial::GetDefaultMaterial(MD_Surface),GetTransientPackage()));
        }
        UPaxAssetLibrary::SetPhysicalPlanetMaterialLoaderForTesting([this](const FString& Path)->UMaterialInterface*
        {
            for(int32 Index=0;Index<OceanSurfaces.Num();++Index)
            {
                const FString Name=FString::Printf(TEXT("MI_PaxOceanWorld_%02d"),Index);
                if(Path==TEXT("/Game/Pax/Materials/OceanWorlds/")+Name+TEXT(".")+Name)return OceanSurfaces[Index].Get();
            }
            return nullptr;
        });
    }
    ~FScopedPaxPlanetMeshes()
    {
        UPaxAssetLibrary::SetPhysicalPlanetMaterialLoaderForTesting({});
        UPaxAssetLibrary::SetPhysicalPlanetMeshLoaderForTesting({});
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPlanetAppearanceSelectionTest,"Pax.Campaign.Physical.PlanetAppearanceSelection",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPlanetAppearanceSelectionTest::RunTest(const FString&)
{
    const int32 Seed=713;
    const FName OceanA=UPaxAssetLibrary::PlanetAppearanceVariant(1,Seed,1,12);
    const FName OceanB=UPaxAssetLibrary::PlanetAppearanceVariant(1,Seed,1,13);
    TestNotEqual(TEXT("Adjacent Sol ocean worlds receive different coastline maps"),OceanA,OceanB);
    TestEqual(TEXT("The same published identity selects an ocean map again"),UPaxAssetLibrary::PlanetAppearanceVariant(1,Seed,1,12),OceanA);
    TSet<FName> OceanPalette;
    for(int32 PlanetId=11;PlanetId<=14;++PlanetId)
    {
        const FName Variant=UPaxAssetLibrary::PlanetAppearanceVariant(1,Seed,1,PlanetId);
        TestTrue(TEXT("An ocean appearance names a member of the authored set"),Variant.ToString().StartsWith(TEXT("OceanWorld_")));
        OceanPalette.Add(Variant);
    }
    TestEqual(TEXT("A run of four orbit identities uses all four authored maps"),OceanPalette.Num(),4);
    TSet<FName> SeededOceanMaps;
    for(int32 Offset=0;Offset<16;++Offset)SeededOceanMaps.Add(UPaxAssetLibrary::PlanetAppearanceVariant(1,Seed+Offset,1,12));
    TestTrue(TEXT("The galaxy seed also varies ocean maps"),SeededOceanMaps.Num()>1);
    const FName RockA=UPaxAssetLibrary::PlanetAppearanceVariant(0,Seed,1,11),RockB=UPaxAssetLibrary::PlanetAppearanceVariant(0,Seed,1,14);
    TestTrue(TEXT("Rock variants are Mars and Moon without creating domain moons"),
        (RockA==TEXT("Mars")&&RockB==TEXT("Moon"))||(RockA==TEXT("Moon")&&RockB==TEXT("Mars")));
    const FName GasA=UPaxAssetLibrary::PlanetAppearanceVariant(2,Seed,1,15),GasB=UPaxAssetLibrary::PlanetAppearanceVariant(2,Seed,1,16);
    TestTrue(TEXT("The two actual home gas IDs select Jupiter and Saturn"),
        (GasA==TEXT("Jupiter")&&GasB==TEXT("Saturn"))||(GasA==TEXT("Saturn")&&GasB==TEXT("Jupiter")));
    TestEqual(TEXT("Appearance is deterministic for the same saved identity"),UPaxAssetLibrary::PlanetAppearanceVariant(2,Seed,1,15),GasA);
    TestTrue(TEXT("The seed participates in the stable visual choice"),UPaxAssetLibrary::PlanetAppearanceVariant(2,Seed+1,1,15)!=GasA);
    TestTrue(TEXT("Unsupported body types have no imported appearance"),UPaxAssetLibrary::PlanetAppearanceVariant(-1,Seed,1,15).IsNone());
    {
        FScopedPaxPlanetMeshes Assets;
        const auto Imported=UPaxAssetLibrary::LoadPhysicalPlanetAppearance(1,Seed,1,12);
        TestTrue(TEXT("An older install falls back to the original imported Earth"),Imported.bImportedCore&&Imported.CoreMesh==Assets.Core.Get());
        TestNull(TEXT("A missing ocean variant never replaces imported Earth material slots"),Imported.SurfaceMaterial);
        UPaxAssetLibrary::SetPhysicalPlanetMeshLoaderForTesting([](const FString&)->UStaticMesh*{return nullptr;});
        for(int32 Type=0;Type<3;++Type)
        {
            const auto Missing=UPaxAssetLibrary::LoadPhysicalPlanetAppearance(Type,Seed,1,12+Type);
            TestTrue(TEXT("A missing optional import falls back to the actual existing type mesh"),!Missing.bImportedCore&&Missing.CoreMesh==UPaxAssetLibrary::LoadPlanetMesh(Type));
            TestNull(TEXT("A missing core cannot leave an orphan imported ring"),Missing.RingsMesh);
            TestNull(TEXT("An absent variant also leaves no stale material override"),Missing.SurfaceMaterial);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPlanetAppearanceRendererTest,"Pax.Campaign.Physical.PlanetAppearanceRenderer",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPlanetAppearanceRendererTest::RunTest(const FString&)
{
    FEditorScriptExecutionGuard ScriptExecution;
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    FScopedPaxPlanetMeshes Assets(true);
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
    if(!TestTrue(TEXT("Appearance fixture uses the real physical campaign"),Session->NewCampaign(Setup)))return false;
    Session->SetAutoPauseMaskForTesting(0);Session->SetUserPaused(true);
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());
    auto* Rig=World->SpawnActor<APaxGalaxyCameraRig>();Map->SetOrbitCamera(Rig->GetOrbitComponent());
    auto* Table=World->SpawnActor<APaxHoloTableActor>();Table->BindCampaign(Session.Get(),Map,nullptr,Rig->GetOrbitComponent());
    Map->EnterSystemView(1);
    const uint64 OriginalHash=Session->GetCampaign()->StateHash();
    for(auto Mode:{EPaxSystemViewMode::PhysicalScale,EPaxSystemViewMode::TacticalOverview})
    {
        Map->SetSystemViewMode(Mode);Map->UpdateSystemDetail(1,float(Map->GetSystemCameraDistance()));
        Rig->GetOrbitComponent()->Focus(Map->FindStarPositionById(1),float(Map->GetSystemCameraDistance()));
        auto* Detail=Map->GetSystemDetail();if(!TestNotNull(TEXT("Both view modes have an actual renderer"),Detail))return false;
        Table->RefreshPresentation();
        TArray<UStaticMeshComponent*> Parts;Detail->GetComponents(Parts);
        int32 GasCount=0,ImportedRings=0;
        TSet<UMaterialInterface*> AppliedOceanMaterials;
        for(const auto& Planet:Session->GetCampaign()->GetState().Planets)
        {
            if(Planet.SystemId!=1||Planet.bDestroyed)continue;
            UStaticMeshComponent* Core=nullptr;
            for(auto* Part:Parts)if(Detail->GetPlanetIdForComponent(Part)==Planet.Id){Core=Part;break;}
            if(!TestNotNull(TEXT("Picking remains attached to each original planet ID"),Core))continue;
            if(Planet.TypeId==1)
            {
                const auto ExpectedOcean=UPaxAssetLibrary::LoadPhysicalPlanetAppearance(Planet.TypeId,Setup.Seed,1,Planet.Id);
                TestNotNull(TEXT("Each selected ocean variant loads its own authored surface"),ExpectedOcean.SurfaceMaterial);
                TestTrue(TEXT("Ocean variants reuse the canonical UV sphere"),Core->GetStaticMesh()==UPaxAssetLibrary::LoadPlanetMesh(1));
                TestTrue(TEXT("The renderer actually binds the selected ocean material"),Core->GetMaterial(0)==ExpectedOcean.SurfaceMaterial);
                if(ExpectedOcean.SurfaceMaterial)AppliedOceanMaterials.Add(Core->GetMaterial(0));
            }
            else
            {
                TestTrue(TEXT("The admitted core is the loaded imported mesh"),Core->GetStaticMesh()==Assets.Core.Get());
                TestTrue(TEXT("Both imported core material slots remain intact"),Core->GetMaterial(0)==Assets.SurfaceA.Get()&&Core->GetMaterial(1)==Assets.SurfaceB.Get());
            }
            FTransform Frame;double Radius=0.;Detail->GetPlanetSurfaceFrame(Planet.Id,Frame,Radius);
            const double Expected=Map->GetSystemProjection(1).BodyRadius(double(Planet.Physical.RadiusKm),Planet.TypeId==2?EPaxAstralBodyKind::GasGiant:EPaxAstralBodyKind::RockyPlanet);
            TestTrue(TEXT("Core surface frames keep the exact physical or labelled schematic radius"),FMath::IsNearlyEqual(Radius,Expected,1.e-5));
            FVector Position;Map->GetPlanetPosition(Planet.Id,Position);
            TestTrue(TEXT("The imported core retains the shared planet position"),Frame.GetLocation().Equals(Position,1.e-5));
            if(Planet.TypeId==2)++GasCount;
            const bool Saturn=UPaxAssetLibrary::PlanetAppearanceVariant(Planet.TypeId,Setup.Seed,1,Planet.Id)==TEXT("Saturn");
            TestEqual(TEXT("Only the selected Saturn has an actual imported ring"),Detail->HasImportedPlanetRings(Planet.Id),Saturn);
            for(auto* Part:Parts)if(Part->GetFName()==FName(*FString::Printf(TEXT("ImportedPlanetRings_%d"),Planet.Id)))
            {
                ++ImportedRings;
                TestTrue(TEXT("The separate ring retains its imported mesh and material"),Part->GetStaticMesh()==Assets.Rings.Get()&&Part->GetMaterial(0)==Assets.SurfaceB.Get());
                TestTrue(TEXT("Core and ring retain one common authored import scale"),Part->GetAttachParent()==Core&&Part->GetRelativeScale3D().Equals(FVector::OneVector,1.e-8));
                TestTrue(TEXT("The ring cannot intercept planet picking or physics"),Part->GetCollisionEnabled()==ECollisionEnabled::NoCollision&&!Part->GetGenerateOverlapEvents()&&Detail->GetPlanetIdForComponent(Part)==0);
            }
            for(auto* Part:Parts)if(Part->GetFName().ToString().StartsWith(TEXT("PhysicalAtmosphere_"))||Part->GetFName().ToString().StartsWith(TEXT("PhysicalClouds_")))
                TestTrue(TEXT("Cloud and atmosphere shells never duplicate the imported multipart core"),Part->GetStaticMesh()!=Assets.Core.Get()&&Part->GetStaticMesh()!=Assets.Rings.Get());
        }
        TestEqual(TEXT("The two rendered ocean worlds have different materials in either view mode"),AppliedOceanMaterials.Num(),2);
        TestEqual(TEXT("Home rendering contains exactly one imported Saturn ring"),ImportedRings,1);
        TestEqual(TEXT("Gas ring semantics count bodies with either real representation"),Table->GetGasRingCount(),GasCount);
        TArray<UInstancedStaticMeshComponent*> Batches;Table->GetComponents(Batches);
        int32 BandSegments=0;for(auto* Batch:Batches)if(Batch->GetFName()==TEXT("GasRingBands"))BandSegments=Batch->GetInstanceCount();
        TestEqual(TEXT("A Saturn with imported rings receives no second procedural ring system"),BandSegments,4*128*(GasCount-1));
        const int32 ComponentCount=Parts.Num();for(int32 Tick=0;Tick<10;++Tick)Detail->RefreshAnimation();
        Parts.Reset();Detail->GetComponents(Parts);TestEqual(TEXT("Paused presentation does not recreate imported components per frame"),Parts.Num(),ComponentCount);
        TestEqual(TEXT("Appearance selection and both render scales cannot modify campaign authority"),Session->GetCampaign()->StateHash(),OriginalHash);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxMeshyGasAppearanceTest,"Pax.Campaign.Physical.MeshyGasAppearance",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxMeshyGasAppearanceTest::RunTest(const FString&)
{
    FEditorScriptExecutionGuard ScriptExecution;
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    FScopedPaxPlanetMeshes Assets;
    TStrongObjectPtr<UStaticMesh> Meshy(DuplicateObject<UStaticMesh>(Assets.Core.Get(),GetTransientPackage()));
    TStrongObjectPtr<UStaticMesh> Invalid(DuplicateObject<UStaticMesh>(Assets.Core.Get(),GetTransientPackage()));
    // Different geometry bounds and material order expose wrong fallback or overrides.
    Meshy->SetExtendedBounds(FBoxSphereBounds(FVector::ZeroVector,FVector(180.,160.,170.),300.));
    Meshy->GetStaticMaterials()={FStaticMaterial(Assets.SurfaceB.Get()),FStaticMaterial(Assets.SurfaceA.Get())};
    Meshy->UpdateUVChannelData(true);
    Invalid->SetExtendedBounds(FBoxSphereBounds(FVector::ZeroVector,FVector::ZeroVector,0.));
    const FString MeshyPath=TEXT("/Game/Pax/Generated/Meshy/SystemAssets_20261127/Meshes/SM_System_GasGiant_Meshy01.SM_System_GasGiant_Meshy01");
    UStaticMesh* Candidate=Meshy.Get();bool bLegacyAvailable=true;
    TArray<FString> Requests;
    UPaxAssetLibrary::SetPhysicalPlanetMeshLoaderForTesting([&](const FString& Path)->UStaticMesh*
    {
        Requests.Add(Path);
        if(Path==MeshyPath)return Candidate;
        if(!bLegacyAvailable||!Path.StartsWith(TEXT("/Game/Pax/UserAssets/20261117/Meshes/"))||Path.Contains(TEXT("SM_User_Sun.")))return nullptr;
        return Path.Contains(TEXT("Saturn_Rings"))?Assets.Rings.Get():Assets.Core.Get();
    });
    constexpr int32 Seed=713,JupiterId=16,SaturnId=15;
    const auto Selected=UPaxAssetLibrary::LoadPhysicalPlanetAppearance(2,Seed,1,JupiterId);
    TestEqual(TEXT("A new mesh keeps the saved Jupiter appearance identity"),Selected.Variant,FName(TEXT("Jupiter")));
    TestTrue(TEXT("The optional Meshy core takes precedence over the legacy Jupiter"),Selected.bImportedCore&&Selected.CoreMesh==Meshy.Get());
    TestNull(TEXT("The Meshy core retains all source material slots instead of a global override"),Selected.SurfaceMaterial);
    TestNull(TEXT("The ringless Meshy Jupiter does not acquire a Saturn ring"),Selected.RingsMesh);

    Requests.Reset();
    const auto Saturn=UPaxAssetLibrary::LoadPhysicalPlanetAppearance(2,Seed,1,SaturnId);
    TestTrue(TEXT("Saturn retains its original core and separately normalized ring"),Saturn.Variant==TEXT("Saturn")&&Saturn.CoreMesh==Assets.Core.Get()&&Saturn.RingsMesh==Assets.Rings.Get());
    TestFalse(TEXT("Saturn does not even request the optional Jupiter replacement"),Requests.Contains(MeshyPath));
    for(UStaticMesh* MissingOrInvalid:{static_cast<UStaticMesh*>(nullptr),Invalid.Get()})
    {
        Candidate=MissingOrInvalid;
        const auto Fallback=UPaxAssetLibrary::LoadPhysicalPlanetAppearance(2,Seed,1,JupiterId);
        TestTrue(TEXT("A missing or zero-size Meshy core falls back to the original imported Jupiter"),Fallback.bImportedCore&&Fallback.CoreMesh==Assets.Core.Get());
        TestNull(TEXT("The imported fallback leaves its authored material slots intact"),Fallback.SurfaceMaterial);
        TestNull(TEXT("The imported fallback never adds an orphan ring"),Fallback.RingsMesh);
    }
    Candidate=nullptr;bLegacyAvailable=false;
    const auto OlderPackage=UPaxAssetLibrary::LoadPhysicalPlanetAppearance(2,Seed,1,JupiterId);
    TestTrue(TEXT("A package without either optional import keeps the existing generic gas mesh"),!OlderPackage.bImportedCore&&OlderPackage.CoreMesh==UPaxAssetLibrary::LoadPlanetMesh(2));
    TestNull(TEXT("The generic fallback has no stale material override"),OlderPackage.SurfaceMaterial);

    Candidate=Meshy.Get();bLegacyAvailable=true;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    FPaxCampaignSetup Setup;Setup.Seed=Seed;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;
    if(!TestTrue(TEXT("The Meshy renderer fixture creates a real physical campaign"),Session->NewCampaign(Setup)))return false;
    Session->SetAutoPauseMaskForTesting(0);Session->SetUserPaused(true);
    const auto* Planet=Session->GetCampaign()->FindPlanet(JupiterId);
    if(!TestTrue(TEXT("The saved home identity is a real gas planet"),Planet&&Planet->SystemId==1&&Planet->TypeId==2))return false;
    const uint64 Before=Session->GetCampaign()->StateHash();
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());
    auto* Rig=World->SpawnActor<APaxGalaxyCameraRig>();Map->SetOrbitCamera(Rig->GetOrbitComponent());
    Map->EnterSystemView(1);
    for(auto Mode:{EPaxSystemViewMode::PhysicalScale,EPaxSystemViewMode::TacticalOverview})
    {
        Map->SetSystemViewMode(Mode);Map->UpdateSystemDetail(1,float(Map->GetSystemCameraDistance()));
        auto* Detail=Map->GetSystemDetail();if(!TestNotNull(TEXT("Both system scales have a real renderer"),Detail))return false;
        TArray<UStaticMeshComponent*> Parts;Detail->GetComponents(Parts);
        UStaticMeshComponent* Body=nullptr;
        for(auto* Part:Parts)if(Detail->GetPlanetIdForComponent(Part)==JupiterId){Body=Part;break;}
        if(!TestNotNull(TEXT("The replacement remains pickable using the original planet identity"),Body))continue;
        TestTrue(TEXT("The real system renderer uses the Meshy geometry"),Body->GetStaticMesh()==Meshy.Get());
        TestTrue(TEXT("The real system renderer preserves both Meshy material slots in order"),Body->GetMaterial(0)==Assets.SurfaceB.Get()&&Body->GetMaterial(1)==Assets.SurfaceA.Get());
        const double ExpectedRadius=Map->GetSystemProjection(1).BodyRadius(double(Planet->Physical.RadiusKm),EPaxAstralBodyKind::GasGiant);
        const double ActualRadius=double(Body->GetStaticMesh()->GetBounds().BoxExtent.GetMax())*Body->GetRelativeScale3D().GetMax();
        TestTrue(TEXT("Authored Meshy bounds cannot alter the physical or tactical planet radius"),FMath::IsNearlyEqual(ActualRadius,ExpectedRadius,1.e-5));
        TestFalse(TEXT("The replacement does not create imported Jupiter rings"),Detail->HasImportedPlanetRings(JupiterId));
        TestTrue(TEXT("The original Saturn keeps its separate imported ring in both scales"),Detail->HasImportedPlanetRings(SaturnId));
        TestEqual(TEXT("Optional presentation never changes simulation or save authority"),Session->GetCampaign()->StateHash(),Before);
    }
    return true;
}

// Verify live imported content when installed, with an explicit info-only skip
// for checkouts and public packages which omit this optional presentation asset.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxMeshyGasImportedPackageTest,"Pax.Campaign.Physical.MeshyGasImportedPackage",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxMeshyGasImportedPackageTest::RunTest(const FString&)
{
    FEditorScriptExecutionGuard ScriptExecution;
    UPaxAssetLibrary::SetPhysicalPlanetMeshLoaderForTesting({});
    UPaxAssetLibrary::SetPhysicalPlanetMaterialLoaderForTesting({});
    UPaxAssetLibrary::ClearCache();
    const TCHAR* Path=TEXT("/Game/Pax/Generated/Meshy/SystemAssets_20261127/Meshes/SM_System_GasGiant_Meshy01.SM_System_GasGiant_Meshy01");
    if(!FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(FString(Path))))
    {
        AddInfo(TEXT("PAX_MESHY_GAS_IMPORTED_PACKAGE_SKIPPED: optional local package absent; live content assertions not executed."));
        return true;
    }
    TStrongObjectPtr<UStaticMesh> Imported(LoadObject<UStaticMesh>(nullptr,Path));
    if(!TestNotNull(TEXT("The admitted Meshy gas package actually loads from disk"),Imported.Get()))return false;
    TestEqual(TEXT("The admitted source contains three actual engine LODs"),Imported->GetNumLODs(),3);
    const auto& Slots=Imported->GetStaticMaterials();
    if(!TestTrue(TEXT("The real package carries its imported surface material slots"),Slots.Num()>0))return false;
    for(const auto& Slot:Slots)
        TestTrue(TEXT("Each real surface slot references this separate Meshy material package"),
            Slot.MaterialInterface&&Slot.MaterialInterface->GetPathName().StartsWith(TEXT("/Game/Pax/Generated/Meshy/SystemAssets_20261127/")));
    const auto Appearance=UPaxAssetLibrary::LoadPhysicalPlanetAppearance(2,713,1,16);
    TestTrue(TEXT("The production asset loader selects the actual admitted Meshy package"),Appearance.bImportedCore&&Appearance.CoreMesh==Imported.Get());
    TestNull(TEXT("Real-package selection leaves the imported materials authoritative"),Appearance.SurfaceMaterial);
    TestEqual(TEXT("The admitted source does not create a new save identity"),Appearance.Variant,FName(TEXT("Jupiter")));

    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    FPaxCampaignSetup Setup;Setup.Seed=713;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;
    if(!TestTrue(TEXT("Real imported rendering uses a physical campaign"),Session->NewCampaign(Setup)))return false;
    Session->SetAutoPauseMaskForTesting(0);Session->SetUserPaused(true);
    const uint64 Before=Session->GetCampaign()->StateHash();
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());
    auto* Rig=World->SpawnActor<APaxGalaxyCameraRig>();Map->SetOrbitCamera(Rig->GetOrbitComponent());
    Map->EnterSystemView(1);
    for(auto Mode:{EPaxSystemViewMode::PhysicalScale,EPaxSystemViewMode::TacticalOverview})
    {
        Map->SetSystemViewMode(Mode);Map->UpdateSystemDetail(1,float(Map->GetSystemCameraDistance()));
        auto* Detail=Map->GetSystemDetail();if(!TestNotNull(TEXT("A real imported package reaches both system renderers"),Detail))return false;
        TArray<UStaticMeshComponent*> Parts;Detail->GetComponents(Parts);
        UStaticMeshComponent* Body=nullptr;
        for(auto* Part:Parts)if(Detail->GetPlanetIdForComponent(Part)==16){Body=Part;break;}
        if(!TestNotNull(TEXT("The original planet ID resolves to the real imported surface"),Body))continue;
        TestTrue(TEXT("The real renderer binds the admitted geometry without a stub loader"),Body->GetStaticMesh()==Imported.Get());
        for(int32 Slot=0;Slot<Slots.Num();++Slot)
            TestTrue(TEXT("Every real imported material survives the system renderer"),Body->GetMaterial(Slot)==Slots[Slot].MaterialInterface);
        TestEqual(TEXT("Admitted presentation cannot mutate the campaign/save state"),Session->GetCampaign()->StateHash(),Before);
    }
    if(!HasAnyErrors())AddInfo(TEXT("PAX_MESHY_GAS_IMPORTED_PACKAGE_VERIFIED: real package, LODs, materials and both system renderers checked without a stub loader."));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxLavaAppearanceTest,"Pax.Campaign.Physical.LavaAppearance",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxLavaAppearanceTest::RunTest(const FString&)
{
    FEditorScriptExecutionGuard ScriptExecution;
    TestEqual(TEXT("Only an intensely irradiated inner rocky body selects Lava"),UPaxAssetLibrary::PlanetAppearanceVariant(0,71,1,11,.4),FName(TEXT("Lava")));
    TestTrue(TEXT("The irradiation boundary is strict and keeps the rocky alternatives"),UPaxAssetLibrary::PlanetAppearanceVariant(0,71,1,11,.75)!=TEXT("Lava"));
    TestTrue(TEXT("An outer rock never uses Lava"),UPaxAssetLibrary::PlanetAppearanceVariant(0,71,1,11,2.)!=TEXT("Lava"));
    TestEqual(TEXT("The same radiation index cannot reclassify an ocean world"),UPaxAssetLibrary::PlanetAppearanceVariant(1,71,1,12,.4),UPaxAssetLibrary::PlanetAppearanceVariant(1,71,1,12));
    TestTrue(TEXT("Gas remains Jupiter or Saturn even near its star"),UPaxAssetLibrary::PlanetAppearanceVariant(2,71,1,15,.4)!=TEXT("Lava"));
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    FScopedPaxPlanetMeshes Assets;
    TArray<FString> Requests;
    UPaxAssetLibrary::SetPhysicalPlanetMeshLoaderForTesting([&](const FString& Path)->UStaticMesh*
    {Requests.Add(Path);if(Path.Contains(TEXT("SM_User_Sun.")))return nullptr;return Path.Contains(TEXT("Saturn_Rings"))?Assets.Rings.Get():Assets.Core.Get();});
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;
    if(!Session->NewCampaign(Setup))return false;
    Session->SetAutoPauseMaskForTesting(0);Session->SetUserPaused(true);
    const uint64 Before=Session->GetCampaign()->StateHash();
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());Map->EnterSystemView(1);
    const auto* Star=Session->GetCampaign()->FindSystem(1);if(!Star)return false;
    int32 ActualLava=0;
    for(const auto& Planet:Session->GetCampaign()->GetState().Planets)if(Planet.SystemId==1&&Planet.TypeId==0&&!Planet.bDestroyed)
    {
        const double Index=(double(Planet.Physical.Orbit.SemiMajorAxisAuMillionths)/PaxPhysicalWorld::Million)/FMath::Sqrt(double(Star->Physical.LuminositySolarMillionths)/PaxPhysicalWorld::Million);
        ActualLava+=Index>0.&&Index<.75;
    }
    TestTrue(TEXT("The actual home fixture has at least one irradiated rocky orbit"),ActualLava>0);
    int32 LavaRequests=0;for(const auto& Path:Requests)LavaRequests+=Path.Contains(TEXT("SM_User_Lava."));
    TestEqual(TEXT("The real renderer selects Lava using stored stellar luminosity and orbital AU"),LavaRequests,ActualLava);
    TestEqual(TEXT("A hot-rock visual never changes names, types, research or save authority"),Session->GetCampaign()->StateHash(),Before);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxImportedSunAppearanceTest,"Pax.Campaign.Physical.ImportedSunAppearance",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxImportedSunAppearanceTest::RunTest(const FString&)
{
    FEditorScriptExecutionGuard ScriptExecution;
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    FScopedPaxPlanetMeshes Planets;
    UStaticMesh* SourceSphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if(!TestNotNull(TEXT("The solar fixture uses the actual engine sphere"),SourceSphere)||SourceSphere->GetStaticMaterials().IsEmpty())return false;
    const auto SphereUV=SourceSphere->GetStaticMaterials()[0].UVChannelData;
    if(!TestTrue(TEXT("The real sphere's source material slot has initialized UV density data"),SphereUV.IsInitialized()))return false;
    TStrongObjectPtr<UStaticMesh> Sun(DuplicateObject<UStaticMesh>(SourceSphere,GetTransientPackage()));
    TStrongObjectPtr<UMaterial> SourceMaterial(NewObject<UMaterial>(GetTransientPackage()));
    SourceMaterial->SetShadingModel(MSM_Unlit);
    auto* Tint=NewObject<UMaterialExpressionVectorParameter>(SourceMaterial.Get());Tint->ParameterName=TEXT("StarTint");Tint->DefaultValue=FLinearColor::White;
    auto* Brightness=NewObject<UMaterialExpressionScalarParameter>(SourceMaterial.Get());Brightness->ParameterName=TEXT("Brightness");Brightness->DefaultValue=1.f;
    auto* Time=NewObject<UMaterialExpressionScalarParameter>(SourceMaterial.Get());Time->ParameterName=TEXT("SimTime");Time->DefaultValue=0.f;
    auto* Radiance=NewObject<UMaterialExpressionMultiply>(SourceMaterial.Get());Radiance->A.Connect(0,Tint);Radiance->B.Connect(0,Brightness);
    auto* ClockInput=NewObject<UMaterialExpressionMultiply>(SourceMaterial.Get());ClockInput->A.Connect(0,Time);ClockInput->ConstB=0.f;
    auto* Emission=NewObject<UMaterialExpressionAdd>(SourceMaterial.Get());Emission->A.Connect(0,Radiance);Emission->B.Connect(0,ClockInput);
    UMaterialExpression* Expressions[]={Tint,Brightness,Time,Radiance,ClockInput,Emission};
    for(auto* Expression:Expressions)SourceMaterial->GetExpressionCollection().AddExpression(Expression);
    SourceMaterial->GetExpressionInputForProperty(MP_EmissiveColor)->Connect(0,Emission);SourceMaterial->PostEditChange();SourceMaterial->EnsureIsComplete();
    Sun->GetStaticMaterials()={FStaticMaterial(SourceMaterial.Get()),FStaticMaterial(SourceMaterial.Get())};
    // Sphere geometry really uses section/slot 0. Slot 1 intentionally tests
    // the per-material MID contract without pretending to add new triangles.
    // FMeshUVChannelInfo::IsInitialized additionally requires a nonzero
    // density. That is appropriate for used slot 0, but not unused slot 1:
    // UpdateUVChannelData correctly initializes the latter to zero densities.
    auto DescribeUV=[&](const TCHAR* Phase)
    {
        AddInfo(FString::Printf(TEXT("SolarFixtureUV %s renderData=%d compiling=%d"),Phase,Sun->GetRenderData()!=nullptr,Sun->IsCompiling()));
        for(int32 Slot=0;Slot<Sun->GetStaticMaterials().Num();++Slot)
        {
            const auto& UV=Sun->GetStaticMaterials()[Slot].UVChannelData;
            AddInfo(FString::Printf(TEXT("SolarFixtureUV %s slot=%d rawInitialized=%d hasNonzeroDensity=%d densities=%.6g,%.6g,%.6g,%.6g"),
                Phase,Slot,UV.bInitialized,UV.IsInitialized(),UV.LocalUVDensities[0],UV.LocalUVDensities[1],UV.LocalUVDensities[2],UV.LocalUVDensities[3]));
        }
    };
    DescribeUV(TEXT("beforeInitialization"));
    Sun->GetStaticMaterials()[0].UVChannelData=SphereUV;
    Sun->GetStaticMaterials()[1].UVChannelData=FMeshUVChannelInfo(0.f);
    DescribeUV(TEXT("beforeUpdate"));
    Sun->UpdateUVChannelData(true);
    DescribeUV(TEXT("afterUpdate"));
    for(const auto& Slot:Sun->GetStaticMaterials())
        if(!TestTrue(TEXT("Every transient solar material slot has initialized UV metadata, including its unused slot"),Slot.UVChannelData.bInitialized))return false;
    if(!TestTrue(TEXT("The actually used sphere slot retains a real nonzero UV density"),Sun->GetStaticMaterials()[0].UVChannelData.IsInitialized()))return false;
    UPaxAssetLibrary::SetPhysicalPlanetMeshLoaderForTesting([&](const FString& Path)->UStaticMesh*
    {
        if(Path.Contains(TEXT("SM_User_Sun.")))return Sun.Get();
        return Path.Contains(TEXT("Saturn_Rings"))?Planets.Rings.Get():Planets.Core.Get();
    });
    TestTrue(TEXT("The optional Sun loader admits the separate confirmed stellar asset"),UPaxAssetLibrary::LoadPhysicalStarMesh()==Sun.Get());
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;
    if(!Session->NewCampaign(Setup))return false;
    Session->SetAutoPauseMaskForTesting(0);Session->SetUserPaused(true);
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());Map->EnterSystemView(1);
    const auto* Star=Session->GetCampaign()->FindSystem(1);if(!Star)return false;
    auto Check=[&]()
    {
        auto* Detail=Map->GetSystemDetail();if(!Detail)return;
        auto* Surface=Detail->GetStellarSurface();
        TestTrue(TEXT("The actual stellar surface uses the imported core rather than its fallback sphere"),Surface&&Surface->GetStaticMesh()==Sun.Get());
        if(!Surface)return;
        FTransform Pose;Surface->GetInstanceTransform(0,Pose,false);
        const double Radius=Surface->GetStaticMesh()->GetBounds().BoxExtent.GetMax()*Pose.GetScale3D().GetMax();
        TestTrue(TEXT("Imported stellar core preserves either exact AU radius or the labelled overview radius"),FMath::IsNearlyEqual(Radius,Map->GetSystemProjection(1).BodyRadius(Map->GetSystemProjection(1).StarRadiusKm,EPaxAstralBodyKind::Star),.001));
        for(int32 Slot=0;Slot<2;++Slot)
        {
            auto* MID=Cast<UMaterialInstanceDynamic>(Surface->GetMaterial(Slot));
            TestTrue(TEXT("Every imported stellar slot retains its own source material parent"),MID&&MID->Parent.Get()==SourceMaterial.Get());
            if(!MID)continue;
            TestTrue(TEXT("Imported stellar tint is based on actual stored temperature"),MID->K2_GetVectorParameterValue(TEXT("StarTint")).Equals(FLinearColor::MakeFromColorTemperature(float(Star->Physical.TemperatureKelvin)),.001f));
            TestTrue(TEXT("Imported surface retains explicit normalized emission brightness"),FMath::IsNearlyEqual(MID->K2_GetScalarParameterValue(TEXT("Brightness")),24.f,.001f));
            const double Fraction=FMath::Clamp(Session->GetClockRemainder()/FPaxCampaign::TickSeconds,0.,.999999);
            TestTrue(TEXT("Every imported slot uses the stored astronomical clock"),FMath::IsNearlyEqual(double(MID->K2_GetScalarParameterValue(TEXT("SimTime"))),Session->GetCampaign()->GetAstronomicalDays(Fraction),.00001));
        }
    };
    for(auto Mode:{EPaxSystemViewMode::PhysicalScale,EPaxSystemViewMode::TacticalOverview})
    {
        Map->SetSystemViewMode(Mode);Map->UpdateSystemDetail(1,float(Map->GetSystemCameraDistance()));Check();
    }
    Session->SetUserPaused(false);Session->AdvanceForTesting(3.);Session->SetUserPaused(true);
    const uint64 AfterClock=Session->GetCampaign()->StateHash();Map->GetSystemDetail()->RefreshAnimation();Check();
    TestEqual(TEXT("Stellar material updates cannot modify simulation authority"),Session->GetCampaign()->StateHash(),AfterClock);
    UPaxAssetLibrary::SetPhysicalPlanetMeshLoaderForTesting([](const FString&)->UStaticMesh*{return nullptr;});
    TestNull(TEXT("A missing optional Sun leaves the procedural fallback available"),UPaxAssetLibrary::LoadPhysicalStarMesh());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPhysicalProjectionTest,"Pax.Campaign.Physical.ProjectionContract",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPhysicalProjectionTest::RunTest(const FString&)
{
    FPaxSystemProjection Projection;Projection.NavigationUnitsPerAU=900.;Projection.InnerOrbitAU=.18;Projection.OuterOrbitAU=30.;
    Projection.Mode=EPaxSystemViewMode::PhysicalScale;
    TestTrue(TEXT("Strict distances use the one AU-to-world factor"),Projection.ToLocalWorld(FVector(1800.,0,0)).Equals(FVector(200000.,0,0),.0001));
    const double EarthRadius=6371./PaxPhysicalWorld::AuKm*Projection.WorldUnitsPerAU;
    TestTrue(TEXT("Strict body radii use exactly the same AU-to-world factor"),FMath::IsNearlyEqual(Projection.BodyRadius(6371.,EPaxAstralBodyKind::RockyPlanet),EarthRadius,1.e-8));
    TestTrue(TEXT("Strict stellar radius is not inflated to a display minimum"),FMath::IsNearlyEqual(Projection.BodyRadius(695700.,EPaxAstralBodyKind::Star),695700./PaxPhysicalWorld::AuKm*Projection.WorldUnitsPerAU,1.e-8));
    const FVector Positions[]={FVector::ZeroVector,FVector(180.,-450.,90.),FVector(-7100.,400.,-33.),FVector(27000.,0,0)};
    for (auto Mode:{EPaxSystemViewMode::PhysicalScale,EPaxSystemViewMode::TacticalOverview})
    {
        Projection.Mode=Mode;
        for (const auto& Position:Positions)
            TestTrue(TEXT("Navigation survives either projection without unit drift"),Projection.ToNavigation(Projection.ToLocalWorld(Position)).Equals(Position,1.e-6));
    }
    Projection.Mode=EPaxSystemViewMode::TacticalOverview;
    TestTrue(TEXT("Readable overview has a deliberate bounded outer radius"),FMath::IsNearlyEqual(Projection.RadiusForAU(30.),FPaxSystemProjection::OverviewOuterRadius,.0001));
    TestTrue(TEXT("Readable overview preserves orbital ordering"),Projection.RadiusForAU(.18)<Projection.RadiusForAU(1.)&&Projection.RadiusForAU(1.)<Projection.RadiusForAU(30.));
    TestTrue(TEXT("Readable bodies are independently enlarged and cannot be called uniform scale"),Projection.BodyRadius(6371.,EPaxAstralBodyKind::RockyPlanet)>EarthRadius*5.);
    TestTrue(TEXT("The overview star scales independently of planets"),FMath::IsNearlyEqual(Projection.BodyRadius(695700.,EPaxAstralBodyKind::Star),650.,.001));
    TestTrue(TEXT("An Earth-sized tactical planet has a larger usable silhouette"),FMath::IsNearlyEqual(Projection.BodyRadius(6371.,EPaxAstralBodyKind::RockyPlanet),6371./16.,.001));
    TestTrue(TEXT("Tactical gas giants use a distinct larger size range"),FMath::IsNearlyEqual(Projection.BodyRadius(60000.,EPaxAstralBodyKind::GasGiant),60000./105.,.001));
    TestTrue(TEXT("Schematic star and largest rocky world have a clear gap at the innermost orbit"),
        Projection.RadiusForAU(Projection.InnerOrbitAU)-Projection.BodyRadius(695700.,EPaxAstralBodyKind::Star)-Projection.BodyRadius(10000.,EPaxAstralBodyKind::RockyPlanet)>=500.);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPhysicalSystemWorldTest,"Pax.Campaign.Physical.SystemWorld",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPhysicalSystemWorldTest::RunTest(const FString&)
{
    FEditorScriptExecutionGuard ScriptExecution;
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if (!World) return false;
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
    if (!TestTrue(TEXT("The native fixture starts an actual PhysicalWorld1 campaign"),Session->NewCampaign(Setup))) return false;
    Session->SetAutoPauseMaskForTesting(0);Session->SetEmpireAIForTesting(1,false);Session->SetUserPaused(true);
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());
    auto* Visuals=World->SpawnActor<APaxCampaignVisualsActor>();Visuals->BindCampaign(Session.Get(),Map);
    auto* Rig=World->SpawnActor<APaxGalaxyCameraRig>();Map->SetOrbitCamera(Rig->GetOrbitComponent());
    auto* Table=World->SpawnActor<APaxHoloTableActor>();Table->BindCampaign(Session.Get(),Map,Visuals,Rig->GetOrbitComponent());
    const uint64 OriginalHash=Session->GetCampaign()->StateHash();
    Map->EnterSystemView(1);Map->UpdateSystemDetail(1,5000000.f);
    TestEqual(TEXT("Physical system context survives zooming past the old detail threshold"),Map->GetFocusedSystemId(),1);
    auto* Detail=Map->GetSystemDetail();if (!TestNotNull(TEXT("Explicit physical view owns real system detail"),Detail)) return false;
    int32 Count=0;for(const auto& Planet:Session->GetCampaign()->GetState().Planets) if(Planet.SystemId==1&&!Planet.bDestroyed)++Count;
    TestTrue(TEXT("The actual generated system contains four to eight planets"),Count>=4&&Count<=8);
    TestEqual(TEXT("Every actual physical planet receives a surface and position"),Detail->GetPlanetPositions().Num(),Count);
    Map->SetSystemViewMode(EPaxSystemViewMode::PhysicalScale);Map->UpdateSystemDetail(1,5000000.f);Detail=Map->GetSystemDetail();
    Rig->GetOrbitComponent()->Focus(Map->FindStarPositionById(1),float(Map->GetSystemCameraDistance()));
    Visuals->RefreshState();Table->RefreshPresentation();
    const auto Zone=Session->GetCampaign()->GetHabitableZoneAU(1);FVector2D ZoneRadii;
    TestTrue(TEXT("The real stellar habitable zone has rendered inner and outer boundaries"),Detail->GetHabitableZoneRenderRadii(ZoneRadii));
    TestTrue(TEXT("Strict HZ boundaries use the exact same AU scale as the planets"),
        FMath::IsNearlyEqual(ZoneRadii.X,Zone.X*Map->GetWorldUnitsPerAU(),.01)&&FMath::IsNearlyEqual(ZoneRadii.Y,Zone.Y*Map->GetWorldUnitsPerAU(),.01));
    TArray<UInstancedStaticMeshComponent*> DetailBatches;Detail->GetComponents(DetailBatches);
    const auto* HZ=DetailBatches.FindByPredicate([](const UInstancedStaticMeshComponent* Batch){return Batch->GetFName()==TEXT("HabitableZone");});
    TestTrue(TEXT("HZ proof refers to actual collision-free render geometry"),HZ&&(*HZ)->GetInstanceCount()>=128&&(*HZ)->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
    for(const auto& Planet:Session->GetCampaign()->GetState().Planets)
    {
        if(Planet.SystemId!=1||Planet.bDestroyed)continue;
        FVector WorldPosition;const bool HasPosition=Map->GetPlanetPosition(Planet.Id,WorldPosition);
        TestTrue(TEXT("All physical planets have a shared projected position"),HasPosition);
        const auto Physical=Session->GetCampaign()->GetPlanetPhysicalPositionAU(Planet.Id);
        const FVector Expected=Map->FindStarPositionById(1)+Map->GetActorTransform().TransformVector(FVector(Physical.X,Physical.Y,Physical.Z)*Map->GetWorldUnitsPerAU());
        if(HasPosition)TestTrue(TEXT("Strict world position preserves actual AU XYZ"),WorldPosition.Equals(Expected,.01));
        FTransform Frame;double Radius=0.;
        TestTrue(TEXT("The body frame is owned by the actual planet mesh"),Detail->GetPlanetSurfaceFrame(Planet.Id,Frame,Radius));
        TestTrue(TEXT("The rendered physical body uses its recorded kilometre radius"),FMath::IsNearlyEqual(Radius,double(Planet.Physical.RadiusKm)/PaxPhysicalWorld::AuKm*Map->GetWorldUnitsPerAU(),.001));
    }
    TestEqual(TEXT("The hologram pins enumerate the whole actual system"),Table->GetPlanetPinCount(),Count);
    TestTrue(TEXT("Subpixel bodies have separate cartographic symbols instead of inflated meshes"),Table->GetBodySymbolCount()>=Count);
    int32 LocalShips=0,ForeignShips=0;
    for(const auto& Ship:Session->GetCampaign()->GetState().Ships)
    {
        if(Ship.Hull<=0)continue;
        FVector Position;const bool Visible=Visuals->GetShipWorldPosition(Ship.Id,Position);
        if(Ship.SystemId==1&&!Ship.TransitTicks)
        {
            ++LocalShips;TestTrue(TEXT("Local ships remain represented at their shared projected location"),Visible);
            FBox Bounds;if(Visuals->GetShipWorldBounds(Ship.Id,Bounds))TestTrue(TEXT("Authored metre-sized hulls remain smaller than planetary bodies in strict mode"),Bounds.GetSize().GetMax()<.01);
        }
        else {++ForeignShips;TestFalse(TEXT("The isolated system never shows ships from another system"),Visible);}
    }
    TestTrue(TEXT("The real fixture includes a remote empire for the isolation regression"),ForeignShips>0);
    TestEqual(TEXT("Tiny local hulls have separate ship symbols"),Table->GetShipSymbolCount(),LocalShips);
    TestEqual(TEXT("The deterministic orbit-gap decoration retains its bounded own-mesh pool"),Table->GetAsteroidCount(),APaxHoloTableActor::AsteroidCapacity);
    TestTrue(TEXT("Camera maximum follows physical extent instead of the old galaxy clamp"),Rig->GetOrbitComponent()->GetMaximumDistance()>Map->GetSystemCameraDistance());
    const uint64 BeforeModeRevision=Map->GetProjectionRevision();
    const uint64 BeforeGuideRevision=Table->GetStaticGuideRevision();
    Map->SetSystemViewMode(EPaxSystemViewMode::TacticalOverview);Map->UpdateSystemDetail(1,5000000.f);Table->RefreshPresentation();
    TestTrue(TEXT("A paused view-mode change invalidates the shared projection"),Map->GetProjectionRevision()>BeforeModeRevision);
    TestTrue(TEXT("A different projection rebuilds the stationary guides"),Table->GetStaticGuideRevision()>BeforeGuideRevision);
    TestTrue(TEXT("Readable system camera bounds follow the shared projected extent"),Map->GetSystemCameraDistance()>Map->GetSystemViewRadius());
    TestEqual(TEXT("View mode, detail and camera operations never change campaign authority"),Session->GetCampaign()->StateHash(),OriginalHash);
    const uint64 StationaryGuides=Table->GetStaticGuideRevision();
    FVector InitialRock,MovingRock;
    TestTrue(TEXT("The cached belt has a visible reference rock"),Table->GetAsteroidAnchor(InitialRock));
    Session->SetUserPaused(false);
    Session->AdvanceForTesting(4*FPaxCampaign::TickSeconds);
    Table->RefreshPresentation();
    TestEqual(TEXT("Running the campaign does not upload the fixed grid, rim or stellar pin again"),Table->GetStaticGuideRevision(),StationaryGuides);
    TestTrue(TEXT("The same cached orbit still moves its rendered asteroid"),Table->GetAsteroidAnchor(MovingRock)&&!InitialRock.Equals(MovingRock,.0001));
    TestEqual(TEXT("A moving belt keeps all of its render instances"),Table->GetAsteroidCount(),APaxHoloTableActor::AsteroidCapacity);
    Rig->GetOrbitComponent()->Focus(Map->FindStarPositionById(1),float(Map->GetSystemCameraDistance()));
    Table->RefreshPresentation();
    TestTrue(TEXT("Changing camera depth refreshes pixel-sized guide geometry"),Table->GetStaticGuideRevision()>StationaryGuides);
    Map->LeaveSystemView();Map->UpdateSystemDetail(1,100.f);Table->RefreshPresentation();
    TestEqual(TEXT("Leaving the explicit context remains galaxy view even while camera is near"),Map->GetFocusedSystemId(),0);
    TestEqual(TEXT("Leaving physical view clears all local guides"),Table->GetPlanetPinCount(),0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPhysicalInspectionGuidesTest,"Pax.Campaign.Physical.InspectionGuides",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPhysicalInspectionGuidesTest::RunTest(const FString&)
{
    FEditorScriptExecutionGuard ScriptExecution;
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;
    if(!TestTrue(TEXT("The fixture starts the real physical campaign"),Session->NewCampaign(Setup)))return false;
    Session->SetUserPaused(true);
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();
    Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());
    auto* Rig=World->SpawnActor<APaxGalaxyCameraRig>();
    auto* Controller=World->SpawnActor<APlayerController>();
    if(!TestNotNull(TEXT("The fixture can spawn a real player controller"),Controller))return false;
    if(!Controller->PlayerCameraManager)Controller->SpawnPlayerCameraManager();
    if(!World->GetFirstPlayerController())World->AddController(Controller);
    if(!TestNotNull(TEXT("The fixture owns a camera manager"),Controller->PlayerCameraManager.Get()))return false;
    Controller->SetViewTarget(Rig);
    if(!TestTrue(TEXT("Guide resizing reads this real active camera"),World->GetFirstPlayerController()==Controller
        && Controller->GetViewTarget()==Rig))return false;
    auto* Orbit=Rig->GetOrbitComponent();
    Map->SetOrbitCamera(Orbit);Map->EnterSystemView(1);
    auto* Detail=Map->GetSystemDetail();
    if(!TestNotNull(TEXT("The map creates the actual physical system detail"),Detail))return false;
    TArray<UInstancedStaticMeshComponent*> Batches;Detail->GetComponents(Batches);
    const auto* Orbits=Batches.FindByPredicate([](const UInstancedStaticMeshComponent* Batch)
        {return Batch->GetFName()==TEXT("OrbitLines");});
    const auto* Zone=Batches.FindByPredicate([](const UInstancedStaticMeshComponent* Batch)
        {return Batch->GetFName()==TEXT("HabitableZone");});
    if(!TestTrue(TEXT("Both guide pools contain rendered geometry"),Orbits&&Zone
        &&(*Orbits)->GetInstanceCount()>0&&(*Zone)->GetInstanceCount()>0))return false;

    const FVector Star=Map->FindStarPositionById(1);
    const float OverviewDistance=float(Map->GetSystemCameraDistance());
    Orbit->Focus(Star,OverviewDistance);
    Detail->RefreshAnimation();
    const auto ReadWidths=[&]()
    {
        TArray<double> Widths;
        for(const auto* Batch:{*Orbits,*Zone})
            for(int32 Index=0;Index<Batch->GetInstanceCount();++Index)
            {
                FTransform Transform;Batch->GetInstanceTransform(Index,Transform,false);
                Widths.Add(Transform.GetScale3D().Y);
            }
        return Widths;
    };
    const TArray<double> OverviewWidths=ReadWidths();
    TestTrue(TEXT("Orbit and zone guides are visible in the system overview"),(*Orbits)->IsVisible()&&(*Zone)->IsVisible());

    FVector Planet;
    if(!TestTrue(TEXT("The home planet is a real inspectable body"),Map->GetPlanetPosition(12,Planet)))return false;
    Orbit->Focus(Planet,OverviewDistance*.1f);Detail->RefreshAnimation();
    TestTrue(TEXT("The planetary close-up hides both guide layers"),!(*Orbits)->IsVisible()&&!(*Zone)->IsVisible());
    TestTrue(TEXT("Moving into a planetary close-up does not reupload the hidden guide transforms"),ReadWidths()==OverviewWidths);

    Detail->SetOrbitLinesVisible(false);
    Orbit->Focus(Star,OverviewDistance*1.5f);Detail->RefreshAnimation();
    TestTrue(TEXT("The explicit filter preserves hidden guide geometry while the camera moves"),ReadWidths()==OverviewWidths);
    Detail->SetOrbitLinesVisible(true);Detail->RefreshAnimation();
    TestTrue(TEXT("Revealed guides resize for the new camera, including while the campaign is paused"),
        (*Orbits)->IsVisible()&&(*Zone)->IsVisible()&&ReadWidths()!=OverviewWidths);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDestroyedTargetProjectionTest,"Pax.Campaign.Physical.DestroyedTargetProjection",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxDestroyedTargetProjectionTest::RunTest(const FString&)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;
    if(!Session->NewCampaign(Setup))return false;
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());
    auto& State=const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
    FPaxCampaignPlanet* Planet=nullptr;FPaxCampaignShip* Ship=nullptr;
    for(auto& Candidate:State.Planets)if(Candidate.OwnerEmpireId==0){Planet=&Candidate;break;}
    if(!Planet)return false;
    for(auto& Candidate:State.Ships)if(Candidate.OwnerEmpireId==0&&Candidate.SystemId==Planet->SystemId&&Candidate.Hull>0){Ship=&Candidate;break;}
    if(!Ship)return false;
    Map->SetSystemViewMode(EPaxSystemViewMode::TacticalOverview);Map->EnterSystemView(Planet->SystemId);
    // An ability can destroy a world while a recorded arrival still references
    // it. Only the fixture's real records establish this transitional state.
    Ship->OrderKind=EPaxCampaignOrderKind::Navigate;Ship->NavigationPlanetId=Planet->Id;Ship->bNavigationArrived=true;
    Planet->bDestroyed=true;
    FVector Unavailable;TestFalse(TEXT("The destroyed target has no renderable body position"),Map->GetPlanetPosition(Planet->Id,Unavailable));
    const FVector Expected=Map->NavigationToWorld(Ship->SystemId,Map->GetShipNavigationPosition(Ship->Id,0.));
    const uint64 Hash=Session->GetCampaign()->StateHash();
    TestFalse(TEXT("The fixture's actual navigation fallback is distinct from the world origin"),Expected.IsNearlyZero());
    TestTrue(TEXT("An arrived ship with a destroyed target keeps its normal navigation projection"),Map->GetShipDisplayPosition(Ship->Id,0.).Equals(Expected,1.e-8));
    TestTrue(TEXT("The missing-target guard cannot rewrite the arrived command"),Session->GetCampaign()->StateHash()==Hash);
    return true;
}
