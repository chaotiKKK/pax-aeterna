#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/BodySetup.h"
#include "PaxShipVisualCatalog.h"
#include "PaxShipVisualComponent.h"
#include "FPaxCampaign.h"

namespace
{
struct FArkCase
{
    int32 HullId;
    const char* Key;
    const char* Race;
    const TCHAR* Asset;
    const TCHAR* Stock;
};
constexpr FArkCase Arks[] = {
    {3007, "sh_kolonie", "terran",
     TEXT("/Game/Pax/Meshy/TrafficAndArks/SM_MeshyArk_Terran.SM_MeshyArk_Terran"),
     TEXT("/Game/Pax/Ships/Styles/Industrial/SM_sh_kolonie.SM_sh_kolonie")},
    {3050, "sh_org_samenkapsel", "organisch",
     TEXT("/Game/Pax/Meshy/TrafficAndArks/SM_MeshyArk_Organic.SM_MeshyArk_Organic"),
     TEXT("/Game/Pax/Ships/Styles/Organic/SM_sh_org_samenkapsel.SM_sh_org_samenkapsel")},
    {3030, "sh_kri_garten", "kristallin",
     TEXT("/Game/Pax/Meshy/TrafficAndArks/SM_MeshyArk_Crystalline.SM_MeshyArk_Crystalline"),
     TEXT("/Game/Pax/Ships/Styles/Crystalline/SM_sh_kri_garten.SM_sh_kri_garten")},
};

UPaxShipVisualComponent* NewArkAssembly(UWorld* World)
{
    auto* Owner = World->SpawnActor<AActor>();
    if (!Owner) return nullptr;
    auto* Visual = NewObject<UPaxShipVisualComponent>(Owner);
    Owner->AddInstanceComponent(Visual);
    Owner->SetRootComponent(Visual);
    Visual->RegisterComponent();
    Owner->SetActorLocation(FVector(410., 870., 235.));
    Owner->SetActorRotation(FRotator(0., 37., 0.));
    return Visual;
}

int32 ArkTestCore()
{
    for (const auto& Core : FPaxCampaignCatalog::Cores()) if (Core.Id >= 10000) return Core.Id;
    return 0;
}
int32 ArkTestWeapon()
{
    for (const auto& Module : FPaxCampaignCatalog::Modules())
        if (Module.Id >= 20000 && Module.Kind == EPaxCampaignModuleKind::Weapon) return Module.Id;
    return 0;
}
bool SameArkBounds(const FBox& A, const FBox& B)
{
    return A.IsValid && B.IsValid && A.Min.Equals(B.Min, .001) && A.Max.Equals(B.Max, .001);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxMeshyColonyArkContract, "Pax.Campaign.Visual.MeshyColonyArkContract",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxMeshyColonyArkContract::RunTest(const FString&)
{
    for (const auto& Ark : Arks)
    {
        const auto* Definition = FPaxCampaignCatalog::Hull(Ark.HullId);
        if (!TestNotNull(TEXT("The existing colonization hull identity resolves"), Definition)) continue;
        TestEqual(TEXT("The gameplay colonization key is unchanged"), FString(UTF8_TO_TCHAR(Definition->Key.c_str())), FString(UTF8_TO_TCHAR(Ark.Key)));
        TestEqual(TEXT("The ark retains its existing race"), FString(UTF8_TO_TCHAR(Definition->RaceKey.c_str())), FString(UTF8_TO_TCHAR(Ark.Race)));
        TestEqual(TEXT("Each race resolves its exact optional colony ark object"),
                  FPaxShipVisualCatalog::OptionalHullAssetPath(Ark.HullId), FString(Ark.Asset));
        FPaxHullVisualRecipe Stock;
        if (TestTrue(TEXT("The stock colony recipe remains available"), FPaxShipVisualCatalog::GetHull(Ark.HullId, Stock)))
        {
            TestEqual(TEXT("The original asset remains the stable fallback"), Stock.AssetPath, FString(Ark.Stock));
            TestEqual(TEXT("All seven original colony visual mounts are retained"), Stock.HardpointsCm.Num(), 7);
        }
    }
    // In particular the legacy title ark is not a new gameplay colony identity.
    TestTrue(TEXT("Legacy ark is not redirected to a race-specific colony asset"),
             FPaxShipVisualCatalog::OptionalHullAssetPath(1).IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxMeshyColonyArkFallback, "Pax.Campaign.Visual.MeshyColonyArkFallback",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxMeshyColonyArkFallback::RunTest(const FString&)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) return false;
    ON_SCOPE_EXIT { UPaxShipVisualComponent::SetOptionalHullLoaderForTesting({}); };
    const int32 Core = ArkTestCore(), Weapon = ArkTestWeapon();
    for (const auto& Ark : Arks)
    {
        auto* Visual = NewArkAssembly(World);
        if (!TestNotNull(TEXT("The real colony assembly is created"), Visual)) return false;
        ON_SCOPE_EXIT { Visual->GetOwner()->Destroy(); };
        UPaxShipVisualComponent::SetOptionalHullLoaderForTesting([](const FString&) { return static_cast<UStaticMesh*>(nullptr); });
        if (!TestTrue(TEXT("Absent optional ark preserves a complete existing design"),
                      Visual->SetDesign(Ark.HullId, Core, {Weapon, Weapon}, FLinearColor::Blue))) return false;
        TestEqual(TEXT("The absent optional ark uses the actual stock asset"), Visual->GetMeshes()[0]->GetStaticMesh()->GetPathName(), FString(Ark.Stock));
        const FBox Bounds = Visual->GetLocalVisualBounds();
        FTransform Before;
        if (!TestTrue(TEXT("The original individual weapon muzzle exists"), Visual->GetMuzzleTransform(1, Before))) return false;
        UStaticMesh* Invalid = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
        if (!TestNotNull(TEXT("The invalid-geometry fixture loads a real mesh"), Invalid)) return false;
        Visual->Clear();
        UPaxShipVisualComponent::SetOptionalHullLoaderForTesting([Invalid](const FString&) { return Invalid; });
        if (!TestTrue(TEXT("Invalid optional geometry falls back without rejecting the colony design"),
                      Visual->SetDesign(Ark.HullId, Core, {Weapon, Weapon}, FLinearColor::Blue))) return false;
        TestEqual(TEXT("Invalid optional geometry cannot replace the stock colony hull"), Visual->GetMeshes()[0]->GetStaticMesh()->GetPathName(), FString(Ark.Stock));
        TestTrue(TEXT("Fallback preserves the selection and display envelope"), SameArkBounds(Bounds, Visual->GetLocalVisualBounds()));
        FTransform After;
        TestTrue(TEXT("Fallback preserves the actual world weapon muzzle"), Visual->GetMuzzleTransform(1, After) && Before.Equals(After, .001));
        auto* Previous = Visual->GetMeshes()[0].Get();
        TestFalse(TEXT("An invalid refit remains rejected"), Visual->SetDesign(Ark.HullId, Core, {999999}, FLinearColor::Blue));
        TestEqual(TEXT("Rejected refit preserves the last valid colony assembly"), Visual->GetMeshes()[0].Get(), Previous);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxMeshyColonyArkImportedPackages, "Pax.Campaign.Visual.MeshyColonyArkImportedPackages",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxMeshyColonyArkImportedPackages::RunTest(const FString&)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) return false;
    ON_SCOPE_EXIT { UPaxShipVisualComponent::SetOptionalHullLoaderForTesting({}); };
    const int32 Core = ArkTestCore(), Weapon = ArkTestWeapon();
    int32 Verified = 0;
    for (const auto& Ark : Arks)
    {
        const FString Path(Ark.Asset);
        if (!FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Path)))
        {
            AddInfo(FString::Printf(TEXT("SKIPPED optional Meshy colony ark %d: package is not installed."), Ark.HullId));
            continue;
        }
        auto* Imported = LoadObject<UStaticMesh>(nullptr, *Path);
        if (!TestNotNull(TEXT("The installed Meshy colony package loads"), Imported)) continue;
        TestEqual(TEXT("The imported colony ark owns three LODs"), Imported->GetNumLODs(), 3);
        TestTrue(TEXT("The imported colony ark has individual query collision"),
                 Imported->GetBodySetup() && Imported->GetBodySetup()->AggGeom.GetElementCount() > 0);
        auto* Baseline = NewArkAssembly(World);
        auto* Visual = NewArkAssembly(World);
        if (!Baseline || !Visual)
        {
            if (Baseline) Baseline->GetOwner()->Destroy();
            if (Visual) Visual->GetOwner()->Destroy();
            AddError(TEXT("Could not create the real reference and imported colony assemblies."));
            return false;
        }
        ON_SCOPE_EXIT { Baseline->GetOwner()->Destroy(); Visual->GetOwner()->Destroy(); };
        const TArray<int32> Modules = {Weapon, Weapon};
        UPaxShipVisualComponent::SetOptionalHullLoaderForTesting([](const FString&) { return static_cast<UStaticMesh*>(nullptr); });
        if (!TestTrue(TEXT("The existing stock colony design assembles"), Baseline->SetDesign(Ark.HullId, Core, Modules, FLinearColor::Blue))) return false;
        UPaxShipVisualComponent::SetOptionalHullLoaderForTesting({}); // The success branch loads the installed package.
        if (!TestTrue(TEXT("The same colony design assembles with the installed ark"), Visual->SetDesign(Ark.HullId, Core, Modules, FLinearColor::Blue))) return false;
        TestEqual(TEXT("The actual optional colony hull is selected"), Visual->GetMeshes()[0]->GetStaticMesh().Get(), Imported);
        TestEqual(TEXT("The colonization hull identity is unchanged"), Visual->GetHullId(), Ark.HullId);
        TestEqual(TEXT("The separate core identity is unchanged"), Visual->GetCoreId(), Core);
        TestEqual(TEXT("Original hull, core and modules remain separate"), Visual->GetPartCount(), Baseline->GetPartCount());
        TestEqual(TEXT("The native PBR material is retained on the imported hull"), Visual->GetMeshes()[0]->GetMaterial(0), Imported->GetMaterial(0));
        TestTrue(TEXT("Existing equipment retains the faction material"), Cast<UMaterialInstanceDynamic>(Visual->GetMeshes()[1]->GetMaterial(0)) != nullptr);
        TestTrue(TEXT("Selection and display bounds remain exact"), SameArkBounds(Baseline->GetLocalVisualBounds(), Visual->GetLocalVisualBounds()));
        TestTrue(TEXT("The rendered hull fits the original hull envelope"), SameArkBounds(
            Baseline->GetMeshes()[0]->GetStaticMesh()->GetBoundingBox(),
            Imported->GetBoundingBox().TransformBy(Visual->GetMeshes()[0]->GetRelativeTransform())));
        Baseline->SetDisplayMaxDimension(280.f);
        Visual->SetDisplayMaxDimension(280.f);
        TestTrue(TEXT("Overview scaling remains identical"), Baseline->GetRelativeScale3D().Equals(Visual->GetRelativeScale3D(), .0001));
        for (int32 Slot = 0; Slot < Modules.Num(); ++Slot)
        {
            FTransform Before, After;
            TestTrue(TEXT("Existing weapon orders still use the same world muzzle"),
                     Baseline->GetMuzzleTransform(Slot, Before) && Visual->GetMuzzleTransform(Slot, After) && Before.Equals(After, .001));
        }
        auto* Previous = Visual->GetMeshes()[0].Get();
        TestTrue(TEXT("An unchanged refresh remains accepted"), Visual->SetDesign(Ark.HullId, Core, Modules, FLinearColor::Blue));
        TestEqual(TEXT("An unchanged refresh retains the live colony component"), Visual->GetMeshes()[0].Get(), Previous);
        TestTrue(TEXT("An existing valid module refit remains accepted"), Visual->SetDesign(Ark.HullId, Core, {Weapon}, FLinearColor::Blue));
        TestEqual(TEXT("A module refit retains the actual imported colony hull"), Visual->GetMeshes()[0]->GetStaticMesh().Get(), Imported);
        if (Visual->GetMeshes()[0]->GetStaticMesh() == Imported) ++Verified;
    }
    if (Verified == 3) AddInfo(TEXT("PAX_MESHY_COLONY_ARKS_IMPORTED_PACKAGES_VERIFIED count=3"));
    return true;
}
