#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/PackageName.h"
#include "Algo/Find.h"
#include "Tests/AutomationEditorCommon.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/BodySetup.h"
#include "PaxShipVisualCatalog.h"
#include "PaxShipVisualComponent.h"
#include "PaxSurvivalShipPresentation.h"
#include "FPaxCampaign.h"
#include "UObject/SoftObjectPath.h"

namespace
{
struct FMeshyHullCase
{
    int32 HullId;
    const TCHAR* Package;
    int32 SurvivalArchetypeId;
    int32 ExactHardpoints;
    bool bCruiser=false;
};

constexpr FMeshyHullCase OptionalHulls[] = {
    {3009, TEXT("/Game/Pax/Generated/Meshy/VisualOverhaul_20261127/Meshes/SM_MeshyCorvette_Terran"), 1, 0},
    {3051, TEXT("/Game/Pax/Generated/Meshy/VisualOverhaul_20261127/Meshes/SM_MeshyCorvette_Organic"), 11, 0},
    {3034, TEXT("/Game/Pax/Generated/Meshy/VisualOverhaul_20261127/Meshes/SM_MeshyCorvette_Crystalline"), 21, 0},
    {3008, TEXT("/Game/Pax/Meshy/CommandShips/SM_MeshyCommand_Terran"), 0, 10},
    {3043, TEXT("/Game/Pax/Meshy/CommandShips/SM_MeshyCommand_Organic"), 0, 17},
    {3035, TEXT("/Game/Pax/Meshy/CommandShips/SM_MeshyCommand_Crystalline"), 0, 10},
    {3010, TEXT("/Game/Pax/Meshy/CruisersAndRaid/SM_MeshyCruiser_Terran"), 0, 14, true},
    {3053, TEXT("/Game/Pax/Meshy/CruisersAndRaid/SM_MeshyCruiser_Organic"), 0, 14, true},
    {3028, TEXT("/Game/Pax/Meshy/CruisersAndRaid/SM_MeshyCruiser_Crystalline"), 0, 15, true},
};

UPaxShipVisualComponent* NewAssembly(UWorld* World)
{
    auto* Owner=World->SpawnActor<AActor>();
    auto* Visual=NewObject<UPaxShipVisualComponent>(Owner);
    Owner->AddInstanceComponent(Visual);Owner->SetRootComponent(Visual);Visual->RegisterComponent();
    Owner->SetActorLocation(FVector(410.,870.,235.));Owner->SetActorRotation(FRotator(0.,37.,0.));
    return Visual;
}
int32 ResearchedCore()
{
    for(const auto& Core:FPaxCampaignCatalog::Cores())if(Core.Id>=10000)return Core.Id;
    return 0;
}
int32 ResearchedWeapon()
{
    for(const auto& Module:FPaxCampaignCatalog::Modules())
        if(Module.Id>=20000&&Module.Kind==EPaxCampaignModuleKind::Weapon)return Module.Id;
    return 0;
}
bool SameBounds(const FBox& A,const FBox& B)
{return A.IsValid&&B.IsValid&&A.Min.Equals(B.Min,.001)&&A.Max.Equals(B.Max,.001);}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxMeshyCorvetteContract,"Pax.Campaign.Visual.MeshyStarterCorvetteContract",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxMeshyCorvetteContract::RunTest(const FString&)
{
    int32 OptionalCount=0;
    for(const auto& Hull:FPaxCampaignCatalog::Hulls())
    {
        const FString Optional=FPaxShipVisualCatalog::OptionalHullAssetPath(Hull.Id);
        if(!Optional.IsEmpty())
        {
            ++OptionalCount;
            TestTrue(TEXT("Only the named starter, command, cruiser and colony hulls admit an optional mesh"),
                     Algo::FindBy(OptionalHulls,Hull.Id,&FMeshyHullCase::HullId)!=nullptr
                     || Hull.Id==3007 || Hull.Id==3050 || Hull.Id==3030);
        }
    }
    TestEqual(TEXT("The twelve named catalogue identities admit optional Meshy hulls"),OptionalCount,12);
    for(const FMeshyHullCase& Hull:OptionalHulls)
    {
        const FString Expected=FString(Hull.Package)+TEXT(".")+FPackageName::GetLongPackageAssetName(Hull.Package);
        TestEqual(FString::Printf(TEXT("Hull %d uses its exact admitted optional object path"),Hull.HullId),
                  FPaxShipVisualCatalog::OptionalHullAssetPath(Hull.HullId),Expected);
        if(Hull.SurvivalArchetypeId)
            TestEqual(TEXT("Survival retains the same existing campaign hull ID"),
                      FPaxSurvivalShipPresentation::PlayerHullId(Hull.SurvivalArchetypeId),Hull.HullId);
        FPaxHullVisualRecipe Stock;
        if(TestTrue(TEXT("The canonical stock recipe still resolves"),FPaxShipVisualCatalog::GetHull(Hull.HullId,Stock)))
        {
            TestTrue(TEXT("The canonical asset remains the stable nonoptional fallback"),Stock.AssetPath.StartsWith(TEXT("/Game/Pax/Ships/Styles/")));
            if(Hull.ExactHardpoints)
                TestEqual(TEXT("The cruiser or command ship retains its exact original hardpoint count"),Stock.HardpointsCm.Num(),Hull.ExactHardpoints);
            else
                TestTrue(TEXT("Original full six-weapon mounting capacity is preserved"),Stock.HardpointsCm.Num()>=6);
        }
    }
    for(int32 Hull:{1,2,3,4,5,-1,999999})
        TestTrue(TEXT("Legacy hulls and invalid identities do not admit a replacement"),FPaxShipVisualCatalog::OptionalHullAssetPath(Hull).IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxMeshyCorvetteFallback,"Pax.Campaign.Visual.MeshyStarterCorvetteFallback",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxMeshyCorvetteFallback::RunTest(const FString&)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    ON_SCOPE_EXIT{UPaxShipVisualComponent::SetOptionalHullLoaderForTesting({});};
    const int32 Core=ResearchedCore(),Weapon=ResearchedWeapon();
    for(const FMeshyHullCase& Case:OptionalHulls)
    {
        const int32 Hull=Case.HullId;
        auto* Visual=NewAssembly(World);ON_SCOPE_EXIT{Visual->GetOwner()->Destroy();};
        FPaxHullVisualRecipe Stock;FPaxShipVisualCatalog::GetHull(Hull,Stock);
        UPaxShipVisualComponent::SetOptionalHullLoaderForTesting([](const FString&){return static_cast<UStaticMesh*>(nullptr);});
        if(!TestTrue(TEXT("Missing optional package keeps a complete real stock assembly"),Visual->SetDesign(Hull,Core,{Weapon},FLinearColor::Blue)))return false;
        TestEqual(TEXT("Missing optional mesh retains the original stock UObject path"),Visual->GetMeshes()[0]->GetStaticMesh()->GetPathName(),Stock.AssetPath);
        const FBox Bounds=Visual->GetLocalVisualBounds();FTransform Muzzle;
        if(!TestTrue(TEXT("Stock muzzle is available"),Visual->GetMuzzleTransform(0,Muzzle)))return false;
        UStaticMesh* Invalid=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
        Visual->Clear();UPaxShipVisualComponent::SetOptionalHullLoaderForTesting([Invalid](const FString&){return Invalid;});
        if(!TestTrue(TEXT("An invalid optional LOD contract falls back without rejecting the design"),Visual->SetDesign(Hull,Core,{Weapon},FLinearColor::Blue)))return false;
        TestEqual(TEXT("Invalid optional asset cannot replace the stock hull"),Visual->GetMeshes()[0]->GetStaticMesh()->GetPathName(),Stock.AssetPath);
        TestTrue(TEXT("Fallback keeps exact original selection and display bounds"),SameBounds(Bounds,Visual->GetLocalVisualBounds()));
        FTransform After;
        TestTrue(TEXT("Fallback keeps the actual world muzzle"),Visual->GetMuzzleTransform(0,After)&&After.Equals(Muzzle,.001));
        auto* Previous=Visual->GetMeshes()[0].Get();
        TestFalse(TEXT("Invalid refit is still rejected"),Visual->SetDesign(Hull,Core,{999999},FLinearColor::Blue));
        TestEqual(TEXT("Rejected refit preserves the last valid hull component"),Visual->GetMeshes()[0].Get(),Previous);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxMeshyCorvetteImportedPackages,"Pax.Campaign.Visual.MeshyStarterCorvetteImportedPackages",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxMeshyCorvetteImportedPackages::RunTest(const FString&)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    ON_SCOPE_EXIT{UPaxShipVisualComponent::SetOptionalHullLoaderForTesting({});};
    const int32 Core=ResearchedCore(),Weapon=ResearchedWeapon();
    int32 VerifiedStarters=0,VerifiedCommandShips=0,VerifiedCruisers=0;
    for(const FMeshyHullCase& Case:OptionalHulls)
    {
        const int32 Hull=Case.HullId;
        const FString Path=FPaxShipVisualCatalog::OptionalHullAssetPath(Hull);
        if(!FPackageName::DoesPackageExist(FSoftObjectPath(Path).GetLongPackageName()))
        {AddInfo(FString::Printf(TEXT("SKIPPED optional Meshy hull %d: package is not installed."),Hull));continue;}
        auto* Imported=LoadObject<UStaticMesh>(nullptr,*Path);
        if(!TestNotNull(TEXT("The actual installed Meshy hull package loads"),Imported))continue;
        TestEqual(TEXT("The actual imported hull owns three LODs"),Imported->GetNumLODs(),3);
        TestTrue(TEXT("The imported hull retains simple query collision for individual RTS clicks"),
                 Imported->GetBodySetup()&&Imported->GetBodySetup()->AggGeom.GetElementCount()>0);
        auto* Baseline=NewAssembly(World);auto* Visual=NewAssembly(World);
        ON_SCOPE_EXIT{Baseline->GetOwner()->Destroy();Visual->GetOwner()->Destroy();};
        TArray<int32> Weapons;
        Weapons.Init(Weapon,FMath::Max(1,Case.ExactHardpoints));
        UPaxShipVisualComponent::SetOptionalHullLoaderForTesting([](const FString&){return static_cast<UStaticMesh*>(nullptr);});
        if(!TestTrue(TEXT("The exact stock reference design assembles"),Baseline->SetDesign(Hull,Core,Weapons,FLinearColor::Blue)))return false;
        UPaxShipVisualComponent::SetOptionalHullLoaderForTesting({}); // Actual package loading in the success branch.
        if(!TestTrue(TEXT("The same existing design assembles with its installed optional mesh"),Visual->SetDesign(Hull,Core,Weapons,FLinearColor::Blue)))return false;
        TestEqual(TEXT("The real installed optional hull is selected"),Visual->GetMeshes()[0]->GetStaticMesh().Get(),Imported);
        TestEqual(TEXT("Hull identity is unchanged"),Visual->GetHullId(),Hull);TestEqual(TEXT("Core identity is unchanged"),Visual->GetCoreId(),Core);
        TestEqual(TEXT("Original hull/core/weapon separation is preserved"),Visual->GetPartCount(),Baseline->GetPartCount());
        for(int32 Slot=0;Slot<Imported->GetStaticMaterials().Num();++Slot)
            TestEqual(TEXT("The new hull retains each native imported PBR material"),Visual->GetMeshes()[0]->GetMaterial(Slot),Imported->GetMaterial(Slot));
        TestTrue(TEXT("The existing equipment retains its faction material"),Cast<UMaterialInstanceDynamic>(Visual->GetMeshes()[1]->GetMaterial(0))!=nullptr);
        TestTrue(TEXT("Optional geometry keeps exact original selection and display bounds"),SameBounds(Baseline->GetLocalVisualBounds(),Visual->GetLocalVisualBounds()));
        Baseline->SetDisplayMaxDimension(280.f);Visual->SetDisplayMaxDimension(280.f);
        TestTrue(TEXT("The Survival and physical display scales remain identical"),Baseline->GetRelativeScale3D().Equals(Visual->GetRelativeScale3D(),.0001));
        for(int32 Slot=0;Slot<Weapons.Num();++Slot)
        {
            FTransform Before,After;
            TestTrue(FString::Printf(TEXT("Hull %d keeps the actual muzzle at hardpoint %d fixed in world space"),Hull,Slot),
                     Baseline->GetMuzzleTransform(Slot,Before)&&Visual->GetMuzzleTransform(Slot,After)&&Before.Equals(After,.001));
        }
        auto* Unchanged=Visual->GetMeshes()[0].Get();
        TestTrue(TEXT("An unchanged refresh is accepted"),Visual->SetDesign(Hull,Core,Weapons,FLinearColor::Blue));
        TestEqual(TEXT("An unchanged refresh retains its actual hull component"),Visual->GetMeshes()[0].Get(),Unchanged);
        const TArray<int32> RefitWeapons=Case.ExactHardpoints?TArray<int32>{Weapon}:TArray<int32>{Weapon,Weapon};
        TestTrue(TEXT("A valid refit retains the same hull ID and accepts a different original loadout"),Visual->SetDesign(Hull,Core,RefitWeapons,FLinearColor::Blue));
        TestEqual(TEXT("The actual optional hull survives a valid refit"),Visual->GetMeshes()[0]->GetStaticMesh().Get(),Imported);
        if(Visual->GetMeshes()[0]->GetStaticMesh()==Imported)
        {
            if(Case.bCruiser)++VerifiedCruisers;
            else if(Case.ExactHardpoints)++VerifiedCommandShips;
            else ++VerifiedStarters;
        }
    }
    if(VerifiedStarters==3)AddInfo(TEXT("PAX_MESHY_STARTER_CORVETTES_IMPORTED_PACKAGES_VERIFIED count=3"));
    if(VerifiedCommandShips==3)AddInfo(TEXT("PAX_MESHY_COMMAND_SHIPS_IMPORTED_PACKAGES_VERIFIED count=3"));
    if(VerifiedCruisers==3)AddInfo(TEXT("PAX_MESHY_CRUISERS_IMPORTED_PACKAGES_VERIFIED count=3"));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxMeshyKineticTurretAssembly,"Pax.Campaign.Visual.MeshyKineticTurretAssembly",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxMeshyKineticTurretAssembly::RunTest(const FString&)
{
    int32 Weapon=0;
    for(const auto& Module:FPaxCampaignCatalog::Modules())
    {
        if(Module.Id>=20000&&Module.Kind==EPaxCampaignModuleKind::Weapon&&Module.Family=="kinetik")
        {Weapon=Module.Id;break;}
    }
    if(!TestTrue(TEXT("The expanded catalog contains a real kinetic weapon"),Weapon>=20000))return false;
    const FString Path=TEXT("/Game/Pax/Meshy/CruisersAndRaid/SM_MeshyTurret_Kinetic.SM_MeshyTurret_Kinetic");
    TestEqual(TEXT("Terran kinetic weapons resolve the exact optional turret"),FPaxShipVisualCatalog::OptionalModuleAssetPath(Weapon,0),Path);
    TestTrue(TEXT("Organic and crystalline kinetic weapons keep their faction parts"),
        FPaxShipVisualCatalog::OptionalModuleAssetPath(Weapon,1).IsEmpty()
        &&FPaxShipVisualCatalog::OptionalModuleAssetPath(Weapon,2).IsEmpty());
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    auto* Stock=NewAssembly(World);auto* Visual=NewAssembly(World);
    ON_SCOPE_EXIT{UPaxShipVisualComponent::SetOptionalHullLoaderForTesting({});Stock->GetOwner()->Destroy();Visual->GetOwner()->Destroy();};
    const int32 Core=ResearchedCore();
    UPaxShipVisualComponent::SetOptionalHullLoaderForTesting([](const FString&){return static_cast<UStaticMesh*>(nullptr);});
    if(!TestTrue(TEXT("Terran line cruiser assembles with the canonical kinetic module"),Stock->SetDesign(3010,Core,{Weapon},FLinearColor::Blue)))return false;
    UPaxShipVisualComponent::SetOptionalHullLoaderForTesting({});
    if(!TestTrue(TEXT("The same loadout assembles without a testing asset loader"),Visual->SetDesign(3010,Core,{Weapon},FLinearColor::Blue)))return false;
    FTransform Before,After;
    TestTrue(TEXT("The turret preserves the canonical world muzzle"),Stock->GetMuzzleTransform(0,Before)
        &&Visual->GetMuzzleTransform(0,After)&&After.Equals(Before,.001));
    TestTrue(TEXT("The turret preserves the assembled display envelope"),SameBounds(Stock->GetLocalVisualBounds(),Visual->GetLocalVisualBounds()));
    if(FPackageName::DoesPackageExist(FSoftObjectPath(Path).GetLongPackageName()))
    {
        const auto* Mesh=Visual->GetMeshes()[2]->GetStaticMesh().Get();
        if(!TestNotNull(TEXT("The actual ship weapon is a mesh"),Mesh))return false;
        TestEqual(TEXT("The assembled turret uses the actual installed Meshy path"),Mesh->GetPathName(),Path);
        TestEqual(TEXT("The turret keeps its own PBR material"),Visual->GetMeshes()[2]->GetMaterial(0),Mesh->GetMaterial(0));
        if(Mesh->GetPathName()==Path){AddInfo(TEXT("PAX_MESHY_KINETIC_TURRET_ASSEMBLY_VERIFIED"));}
    }
    else
    {
        TestEqual(TEXT("Absent optional turret retains the canonical Module asset"),Visual->GetMeshes()[2]->GetStaticMesh().Get(),Stock->GetMeshes()[2]->GetStaticMesh().Get());
    }
    return true;
}
