#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "PaxShipVisualCatalog.h"
#include "PaxShipVisualComponent.h"
#include "PaxShipPreviewActor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "TextureResource.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/Crc.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MaterialShared.h"
#include "Materials/MaterialRenderProxy.h"
#include "RenderingThread.h"
#include "RHIGlobals.h"
#include "FPaxCampaign.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxExpandedStyleCatalogTest,"Pax.Campaign.Visual.ExpandedStyleCatalog",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxExpandedStyleCatalogTest::RunTest(const FString& Parameters)
{
    int32 Counts[3]={0,0,0};
    for(const auto& Hull:FPaxCampaignCatalog::Hulls())
    {
        if(Hull.Id<3000)continue;
        FPaxHullVisualRecipe Recipe;
        if(!TestTrue(TEXT("Every canonical hull resolves its own geometry"),FPaxShipVisualCatalog::GetHull(Hull.Id,Recipe)))continue;
        const int32 Style=Hull.RaceKey=="organisch" ? 1:Hull.RaceKey=="kristallin" ? 2:0;
        ++Counts[Style];
        const FString Directory=Style==1 ? TEXT("/Organic/"):Style==2 ? TEXT("/Crystalline/"):TEXT("/Industrial/");
        TestTrue(TEXT("Hull geometry follows its original race, including captured designs"),Recipe.AssetPath.Contains(Directory));
        TestTrue(TEXT("Research expansion has enough real hardpoints"),Recipe.HardpointsCm.Num()>=Hull.ModuleSlots+5);
        TestNotNull(TEXT("Canonical imported hull exists"),LoadObject<UStaticMesh>(nullptr,*Recipe.AssetPath));
    }
    TestEqual(TEXT("Terran hull count"),Counts[0],26);TestEqual(TEXT("Organic hull count"),Counts[1],16);TestEqual(TEXT("Crystal hull count"),Counts[2],15);
    for(const auto& Module:FPaxCampaignCatalog::Modules())if(Module.Id>=20000)
    {
        for(int32 Style=0;Style<3;++Style)
        {
            FPaxModuleVisualRecipe Recipe;
            TestTrue(TEXT("Every researched module family resolves in every original ship style"),FPaxShipVisualCatalog::GetModule(Module.Id,Recipe,Style));
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxExpandedStyleAssemblyTest,"Pax.Campaign.Visual.ExpandedStyleAssembly",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxExpandedStyleAssemblyTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    AActor* Owner=World->SpawnActor<AActor>();
    UPaxShipVisualComponent* Visual=NewObject<UPaxShipVisualComponent>(Owner);
    Owner->AddInstanceComponent(Visual);Owner->SetRootComponent(Visual);Visual->RegisterComponent();
    int32 Core=0;for(const auto& Definition:FPaxCampaignCatalog::Cores())if(Definition.Id>=10000){Core=Definition.Id;break;}
    TSet<FString> Paths;
    for(const std::string Race:{std::string("terran"),std::string("organisch"),std::string("kristallin")})
    {
        const FPaxCampaignHullDefinition* Hull=nullptr;
        for(const auto& Definition:FPaxCampaignCatalog::Hulls())if(Definition.Id>=3000 && Definition.RaceKey==Race){Hull=&Definition;break;}
        if(!Hull){AddError(TEXT("Race hull missing"));continue;}
        TArray<int32> Modules;
        for(const auto& Definition:FPaxCampaignCatalog::Modules())if(Definition.Id>=20000 && Definition.Kind==EPaxCampaignModuleKind::Weapon){Modules.Add(Definition.Id);break;}
        if(!TestTrue(TEXT("The actual researched assembly loads"),Visual->SetDesign(Hull->Id,Core,Modules,FLinearColor(.1f,.7f,1.f)))){AddError(Visual->GetLastError());continue;}
        Paths.Add(Visual->GetMeshes()[0]->GetStaticMesh()->GetPathName());
        Visual->SetDisplayMaxDimension(100.f);
        TestTrue(TEXT("Wide organic and crystalline ships obey the same physical size bound"),FMath::IsNearlyEqual(Visual->GetLocalVisualBounds().GetSize().GetMax()*Visual->GetRelativeScale3D().X,100.,.01));
        TestEqual(TEXT("Hull, core and weapon remain separate visible parts"),Visual->GetPartCount(),3);
        FTransform Muzzle;TestTrue(TEXT("The installed weapon has an actual world muzzle"),Visual->GetMuzzleTransform(0,Muzzle));
    }
    TestEqual(TEXT("All three styles use different hull assets"),Paths.Num(),3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxThreeStylePreviewsTest,"Pax.Campaign.Visual.ThreeStylePreviews",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxThreeStylePreviewsTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    const auto* CoreTech=FPaxResearchCatalog::TechByKey("energie_reaktor_1");if(!CoreTech)return false;
    const char* Races[]={"terran","organisch","kristallin"};
    const char* Weapons[]={"waf_kinetik_1","waf_plasma_1","waf_laser_1"};
    const TCHAR* Files[]={TEXT("flagship-industrial.png"),TEXT("flagship-organic.png"),TEXT("flagship-crystalline.png")};
    const FString Directory=FPaths::ProjectSavedDir()/TEXT("QualityUpgrade/captures/expanded-styles");
    IFileManager::Get().MakeDirectory(*Directory,true);TSet<uint32> Images;
    for(int32 Style=0;Style<3;++Style)
    {
        const FPaxCampaignHullDefinition* Hull=nullptr;
        for(const auto& Definition:FPaxCampaignCatalog::Hulls())if(Definition.Id>=3000 && Definition.RaceKey==Races[Style] && (!Hull || Definition.Tier>Hull->Tier))Hull=&Definition;
        const auto* WeaponTech=FPaxResearchCatalog::TechByKey(Weapons[Style]);if(!Hull || !WeaponTech){AddError(TEXT("Canonical race assembly missing"));continue;}
        auto* Preview=APaxShipPreviewActor::SpawnFor(World);
        TArray<int32> Modules;Modules.Init(20000+WeaponTech->Id,FMath::Min(8,Hull->ModuleSlots));
        if(!TestTrue(TEXT("Every racial capital ship assembles before capture"),Preview && Preview->SetDesign(Hull->Id,10000+CoreTech->Id,Modules,FLinearColor(.1f,.7f,1.f))))continue;
        Preview->SetPreviewActive(true);if(!TestTrue(TEXT("A real styled scene is captured"),Preview->CaptureIfNeeded(true)))continue;
        TArray<FColor> Pixels;
        if(!TestTrue(TEXT("Capture returns actual rendered pixels"),Preview->GetRenderTarget()->GameThread_GetRenderTargetResource()->ReadPixels(Pixels)))continue;
        int32 Lit=0;for(const FColor& Pixel:Pixels)if(Pixel.R>50 || Pixel.G>50 || Pixel.B>50)++Lit;
        TestTrue(TEXT("The capital ship is visibly lit, not an empty background"),Lit>500);
        Images.Add(FCrc::MemCrc32(Pixels.GetData(),Pixels.Num()*sizeof(FColor)));
        UKismetRenderingLibrary::ExportRenderTarget(World,Preview->GetRenderTarget(),Directory,Files[Style]);
        if(Style==1)
        {
            auto* Material=Cast<UMaterialInstanceDynamic>(Preview->GetVisual()->GetMeshes()[0]->GetMaterial(0));
            if(Material) { AddInfo(FString::Printf(TEXT("Organic material=%s body=%s accent=%s"),*Material->GetMaterial()->GetPathName(),*Material->K2_GetVectorParameterValue(TEXT("BodyColor")).ToString(),*Material->K2_GetVectorParameterValue(TEXT("AccentColor")).ToString())); }
            if(Material)
            {
                const FMaterialResource* Resource=Material->GetMaterial()->GetMaterialResource(GMaxRHIShaderPlatform);
                AddInfo(FString::Printf(TEXT("Organic shader resource=%d map=%d complete=%d finished=%d errors=%s"),Resource!=nullptr,Resource&&Resource->GetGameThreadShaderMap()!=nullptr,Resource&&Resource->IsGameThreadShaderMapComplete(),Resource&&Resource->IsCompilationFinished(),Resource ? *FString::Join(Resource->GetCompileErrors(),TEXT(" | ")):TEXT("none")));
                FString Used;const FMaterialRenderProxy* Proxy=Material->GetRenderProxy();const auto Feature=World->GetFeatureLevel();
                ENQUEUE_RENDER_COMMAND(PaxInspectOrganicMaterial)([Proxy,Feature,&Used](FRHICommandListImmediate&)
                {const FMaterialRenderProxy* Fallback=nullptr;const FMaterial& Draw=Proxy->GetMaterialWithFallback(Feature,Fallback);Used=Draw.GetFriendlyName();});
                FlushRenderingCommands();AddInfo(TEXT("Organic rendering-thread material=")+Used);
            }
            auto Green=[](const TArray<FColor>& Image){int32 Count=0;for(const FColor& P:Image)if(int32(P.G)>int32(P.R)+12 && int32(P.G)>int32(P.B)+3 && P.G>50)++Count;return Count;};
            const int32 FirstGreen=Green(Pixels);
            TestTrue(TEXT("The first organic preview uses its green body material"),FirstGreen>500);
            Preview->RotatePreview(0,0);Preview->CaptureIfNeeded(true);Pixels.Reset();Preview->GetRenderTarget()->GameThread_GetRenderTargetResource()->ReadPixels(Pixels);
            AddInfo(FString::Printf(TEXT("Organic green body pixels first=%d repeated=%d"),FirstGreen,Green(Pixels)));
            UKismetRenderingLibrary::ExportRenderTarget(World,Preview->GetRenderTarget(),Directory,TEXT("organic-repeat.png"));
        }
        Preview->SetPreviewActive(false);Preview->Destroy();
    }
    TestEqual(TEXT("All three styles produce distinct actual game previews"),Images.Num(),3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPreviewVerticalFramingTest,"Pax.Campaign.Visual.PreviewVerticalFraming",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPreviewVerticalFramingTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    auto* Preview=APaxShipPreviewActor::SpawnFor(World);
    if(!Preview || !Preview->SetDesign(2,6,{1,5},FLinearColor(.1f,.7f,1.f)))return false;
    Preview->RotatePreview(45.f,50.f); // Actual supported inspection orbit: yaw0, pitch75.
    auto* Capture=Preview->FindComponentByClass<USceneCaptureComponent2D>();
    if(!TestNotNull(TEXT("Real preview capture"),Capture))return false;
    const FBox Bounds=Preview->GetVisual()->GetLocalVisualBounds();
    const double Horizontal=FMath::Tan(FMath::DegreesToRadians(Capture->FOVAngle*.5));
    const double Vertical=Horizontal*Preview->GetRenderTarget()->SizeY/Preview->GetRenderTarget()->SizeX;
    int32 Outside=0;
    for(int32 Corner=0;Corner<8;++Corner)
    {
        const FVector Local((Corner&1)?Bounds.Max.X:Bounds.Min.X,(Corner&2)?Bounds.Max.Y:Bounds.Min.Y,(Corner&4)?Bounds.Max.Z:Bounds.Min.Z);
        const FVector Camera=Capture->GetComponentTransform().InverseTransformPosition(Preview->GetVisual()->GetComponentTransform().TransformPosition(Local));
        if(Camera.X<=0 || FMath::Abs(Camera.Y/Camera.X/Horizontal)>1. || FMath::Abs(Camera.Z/Camera.X/Vertical)>1.)++Outside;
    }
    TestEqual(TEXT("Default zoom fits the complete real assembly at maximum supported pitch in the actual 1024x640 target"),Outside,0);
    return true;
}
