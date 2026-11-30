#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"
#include "UObject/StrongObjectPtr.h"
#include "Engine/World.h"
#include "Engine/EngineTypes.h"
#include "Engine/UserInterfaceSettings.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "PaxGameUserSettings.h"
#include "PaxShipVisualCatalog.h"
#include "PaxTitleSceneActor.h"
#include "Kismet/GameplayStatics.h"
#include "SceneView.h"
#include "Materials/Material.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDesktopDpiTest,"Pax.Campaign.FrontEnd.DesktopDpi",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxDesktopDpiTest::RunTest(const FString&)
{
    const UUserInterfaceSettings* Settings=GetDefault<UUserInterfaceSettings>();
    TestTrue(TEXT("720p uses real compact layout without 66-percent text shrinking"),FMath::IsNearlyEqual(Settings->GetDPIScaleBasedOnSize(FIntPoint(1280,720)),1.f,.001f));
    TestTrue(TEXT("1080p retains the authored compact geometry"),FMath::IsNearlyEqual(Settings->GetDPIScaleBasedOnSize(FIntPoint(1920,1080)),1.f,.001f));
    TestTrue(TEXT("4K scales desktop text for readability"),FMath::IsNearlyEqual(Settings->GetDPIScaleBasedOnSize(FIntPoint(3840,2160)),2.f,.001f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPresentationPreferencesTest,"Pax.Campaign.FrontEnd.Preferences",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPresentationPreferencesTest::RunTest(const FString&)
{
    TStrongObjectPtr<UPaxGameUserSettings> Settings(NewObject<UPaxGameUserSettings>());
    Settings->SetToDefaults();
    TestEqual(TEXT("Default compact console theme"),Settings->GetInterfaceTheme(),0);
    Settings->SetInterfaceTheme(-14);
    TestEqual(TEXT("Negative themes cannot select an undefined palette"),Settings->GetInterfaceTheme(),0);
    Settings->SetInterfaceTheme(77);
    TestEqual(TEXT("Out-of-range themes are bounded"),Settings->GetInterfaceTheme(),1);
    Settings->SetReducedMenuMotion(true);Settings->SetPhysicalScaleView(true);
    const FString Folder=FPaths::ProjectSavedDir()/TEXT("QualityUpgrade/preferences-tests");
    IFileManager::Get().MakeDirectory(*Folder,true);
    const FString Filename=Folder/(FGuid::NewGuid().ToString()+TEXT(".ini"));
    Settings->SaveConfig(CPF_Config,*Filename);
    TStrongObjectPtr<UPaxGameUserSettings> Reloaded(NewObject<UPaxGameUserSettings>());
    Reloaded->SetToDefaults();Reloaded->LoadConfig(nullptr,*Filename);
    TestEqual(TEXT("Theme survives actual isolated config roundtrip"),Reloaded->GetInterfaceTheme(),1);
    TestTrue(TEXT("Reduced motion survives restart config"),Reloaded->GetReducedMenuMotion());
    TestTrue(TEXT("Physical view survives restart config"),Reloaded->GetPhysicalScaleView());
    Reloaded->SetToDefaults();
    TestFalse(TEXT("Default reset restores menu animation"),Reloaded->GetReducedMenuMotion());
    TestFalse(TEXT("The tactical view is the default for a fresh profile"),Reloaded->GetPhysicalScaleView());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTitleSceneLifecycleTest,"Pax.Campaign.FrontEnd.SceneLifecycle",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxTitleSceneLifecycleTest::RunTest(const FString&)
{
    const UWorld::InitializationValues Init=UWorld::InitializationValues()
        .AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
    TStrongObjectPtr<UWorld> World(UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,false,ERHIFeatureLevel::Num,&Init));
    if (!TestNotNull(TEXT("Independent presentation test world"),World.Get())) {return false;}
    APaxTitleSceneActor* Scene=World->SpawnActor<APaxTitleSceneActor>();
    if (!TestNotNull(TEXT("Actual title scene actor"),Scene)) {World->DestroyWorld(false);return false;}
    TestTrue(TEXT("Scene starts hidden"),Scene->IsHidden());
    TestFalse(TEXT("Idle scene has no tick cost"),Scene->IsActorTickEnabled());
    Scene->SetPresentationActive(true);
    TestFalse(TEXT("Front end reveals real 3D scene"),Scene->IsHidden());
    TestTrue(TEXT("Front end enables its presentation tick"),Scene->IsActorTickEnabled());
    TestNotNull(TEXT("Own planet mesh loaded"),Scene->GetPlanet()->GetStaticMesh().Get());
    TestNotNull(TEXT("Own station mesh loaded"),Scene->GetStation()->GetStaticMesh().Get());
    TestNotNull(TEXT("Cloud layer exists"),Scene->GetClouds()->GetStaticMesh().Get());
    TestNotNull(TEXT("Atmosphere layer exists"),Scene->GetAtmosphere()->GetStaticMesh().Get());
    TestFalse(TEXT("Camera covers arbitrary viewport aspect without letterbox"),Scene->GetPresentationCamera()->bConstrainAspectRatio);
    const FQuat PlanetBefore=Scene->GetPlanet()->GetRelativeRotation().Quaternion();
    const FQuat CloudBefore=Scene->GetClouds()->GetRelativeRotation().Quaternion();
    const FTransform StationBefore=Scene->GetStation()->GetComponentTransform().GetRelativeTransform(Scene->GetPresentationCamera()->GetComponentTransform());
    Scene->Tick(2.f);
    TestTrue(TEXT("Presentation has its own advancing clock"),Scene->GetPresentationSeconds()>1.99);
    TestFalse(TEXT("Actual planet rotates"),PlanetBefore.Equals(Scene->GetPlanet()->GetRelativeRotation().Quaternion()));
    TestFalse(TEXT("Actual cloud layer rotates"),CloudBefore.Equals(Scene->GetClouds()->GetRelativeRotation().Quaternion()));
    TestTrue(TEXT("The station stays fixed in the station-mounted camera while Earth rotates"),
        StationBefore.Equals(Scene->GetStation()->GetComponentTransform().GetRelativeTransform(Scene->GetPresentationCamera()->GetComponentTransform()),.001));
    TestFalse(TEXT("Clouds move relative to the surface"),Scene->GetPlanet()->GetRelativeRotation().Equals(Scene->GetClouds()->GetRelativeRotation()));

    auto* Transport = Scene->GetTransport();
    auto* Raider = Scene->GetRaider();
    if (!TestTrue(TEXT("Ambient traffic loads both the transport and raider models"),
        Transport && Transport->GetStaticMesh() && Raider && Raider->GetStaticMesh()))
    { World->DestroyWorld(false); return false; }
    const FString CutlassPath=TEXT("/Game/Pax/Meshy/CruisersAndRaid/SM_MeshyRaidCutlass.SM_MeshyRaidCutlass");
    const FString RaiderPath=FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(CutlassPath))
        ?CutlassPath:FPaxShipVisualCatalog::OptionalHullAssetPath(3009);
    if (FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(RaiderPath)))
    {
        TestEqual(TEXT("The title lead raider uses the installed cinematic or Terran hull"),
            Raider->GetStaticMesh()->GetPathName(), RaiderPath);
        TestEqual(TEXT("The title raider retains the native corvette material"),
            Raider->GetMaterial(0), Raider->GetStaticMesh()->GetMaterial(0));
    }
    const auto AdvanceTo = [Scene](double Seconds)
    {
        while (Scene->GetPresentationSeconds() < Seconds - .0001)
        {
            Scene->Tick(static_cast<float>(FMath::Min(2., Seconds - Scene->GetPresentationSeconds())));
        }
    };
    TestTrue(TEXT("The title opens with a quiet view of the station"),
        Scene->GetAmbientPhase() == APaxTitleSceneActor::EAmbientPhase::Quiet && !Transport->IsVisible() && !Raider->IsVisible());
    AdvanceTo(7.);
    const FVector Approach = Transport->GetRelativeLocation();
    TestTrue(TEXT("An actual transport flies into view before docking"),
        Scene->GetTrafficPhase() == APaxTitleSceneActor::EAmbientPhase::TransportApproach && Transport->IsVisible());
    AdvanceTo(17.);
    const FVector Docked = Transport->GetRelativeLocation();
    TestTrue(TEXT("The transport docks visibly against the station"),
        Scene->GetTrafficPhase() == APaxTitleSceneActor::EAmbientPhase::TransportDocked && Transport->IsVisible()
        && !Approach.Equals(Docked, 1.));
    AdvanceTo(25.);
    TestTrue(TEXT("The transport holds its dock throughout the dwell"),
        Transport->IsVisible() && Transport->GetRelativeLocation().Equals(Docked, .001));
    AdvanceTo(33.);
    TestTrue(TEXT("The same transport leaves the dock along its departure path"),
        Scene->GetTrafficPhase() == APaxTitleSceneActor::EAmbientPhase::TransportDeparture
        && Scene->GetTransport() == Transport && !Transport->GetRelativeLocation().Equals(Docked, 1.));
    constexpr double RepeatRaid = 40.0;
    AdvanceTo(RepeatRaid+4.7);
    TestTrue(TEXT("The recurring raid still has its own approach when traffic has left"),
        Scene->GetAmbientPhase() == APaxTitleSceneActor::EAmbientPhase::RaiderApproach && Raider->IsVisible() && !Transport->IsVisible());
    const auto FindMesh=[Scene](FName Name)->UStaticMeshComponent*
    {
        for (auto* Component:TInlineComponentArray<UStaticMeshComponent*>(Scene))
            if (Component->GetFName()==Name) {return Component;}
        return nullptr;
    };
    const auto CountFactionDebris=[&FindMesh](int32 Faction)
    {
        int32 Count=0;
        for (int32 Variant=0;Variant<3;++Variant)
        {
            const FName Name=Variant==0
                ? FName(*FString::Printf(TEXT("CombatDebrisFaction%d"),Faction))
                : FName(*FString::Printf(TEXT("CombatDebrisFaction%dVariant%d"),Faction,Variant));
            if (const auto* Debris=Cast<UInstancedStaticMeshComponent>(FindMesh(Name))) {Count+=Debris->GetInstanceCount();}
        }
        return Count;
    };
    auto* Wing=FindMesh(TEXT("TitleWingRaider"));
    auto* LeadExhaust=FindMesh(TEXT("TitleRaiderExhaust"));
    auto* WingExhaust=FindMesh(TEXT("TitleWingExhaust"));
    auto* Muzzle=FindMesh(TEXT("TitleDefenseMuzzle"));
    auto* Ring=FindMesh(TEXT("TitleImpactRing"));
    auto* TerranFragments=Cast<UInstancedStaticMeshComponent>(FindMesh(TEXT("CombatDebrisFaction0")));
    auto* CrystalFragments=Cast<UInstancedStaticMeshComponent>(FindMesh(TEXT("CombatDebrisFaction2")));
    if (!TestTrue(TEXT("The actual second raider, title flashes and both faction fragment batches exist"),
        Wing&&Wing->GetStaticMesh()&&LeadExhaust&&WingExhaust&&Muzzle&&Ring&&TerranFragments&&CrystalFragments))
    {World->DestroyWorld(false);return false;}
    TestTrue(TEXT("Both raiders approach along individually separated tracks"),
        Wing->IsVisible() && !Raider->GetRelativeLocation().Equals(Wing->GetRelativeLocation(),25.));
    const FVector FirstExhaust=LeadExhaust->GetRelativeLocation();
    TestTrue(TEXT("Each raider has its own visible exhaust behind the moving hull"),
        LeadExhaust->IsVisible()&&WingExhaust->IsVisible()
        &&FVector::DotProduct(FirstExhaust-Raider->GetRelativeLocation(),Raider->GetRelativeRotation().Vector())<0.);
    AdvanceTo(RepeatRaid+5.25);
    TestTrue(TEXT("The battery muzzle flashes before the first target impact"),Muzzle->IsVisible()&&!Ring->IsVisible());
    TestTrue(TEXT("The exhaust follows the changing raid pose"),!LeadExhaust->GetRelativeLocation().Equals(FirstExhaust,1.));
    AdvanceTo(RepeatRaid+5.42);
    TestTrue(TEXT("The station fires a visible pulse while under attack"),
        Scene->GetAmbientPhase() == APaxTitleSceneActor::EAmbientPhase::Defense && Scene->GetDefensePulse()->IsVisible());
    AdvanceTo(RepeatRaid+5.66);
    TestTrue(TEXT("The first energy hit blooms at the target without killing it"),
        Ring->IsVisible()&&Raider->IsVisible()&&Wing->IsVisible()&&!Scene->GetDefensePulse()->IsVisible()
        &&FVector::Dist(Ring->GetRelativeLocation(),Raider->GetRelativeLocation())<65.);
    AdvanceTo(RepeatRaid+7.82);
    TestTrue(TEXT("The first hull separates into its own visible fragments while the wingman lives"),
        !Raider->IsVisible()&&!LeadExhaust->IsVisible()&&Wing->IsVisible()&&WingExhaust->IsVisible()
        &&TerranFragments->GetInstanceCount()>0&&CrystalFragments->GetInstanceCount()==0);
    TestTrue(TEXT("The first hull break expands a visible shockwave"),Ring->IsVisible());
    FTransform BreakPose, DriftPose;
    if (TestTrue(TEXT("The first hull break creates a real instanced piece"),TerranFragments->GetInstanceTransform(0,BreakPose,true)))
    {
        AdvanceTo(RepeatRaid+8.02);
        TestTrue(TEXT("The debris drifts and tumbles on the title clock"),
            TerranFragments->GetInstanceTransform(0,DriftPose,true)
            && !BreakPose.GetLocation().Equals(DriftPose.GetLocation(),.01)
            && !BreakPose.GetRotation().Equals(DriftPose.GetRotation(),.01));
    }
    AdvanceTo(RepeatRaid+8.85);
    TestEqual(TEXT("Title debris naturally decays while the second raider continues its pass"),CountFactionDebris(0),0);
    const FVector WingAttack=Wing->GetRelativeLocation();
    AdvanceTo(RepeatRaid+10.53);
    TestTrue(TEXT("The surviving raider starts its own retreat"),
        Scene->GetAmbientPhase()==APaxTitleSceneActor::EAmbientPhase::RaiderRetreat&&Wing->IsVisible()&&!Raider->IsVisible()
        &&!WingAttack.Equals(Wing->GetRelativeLocation(),1.));
    AdvanceTo(RepeatRaid+11.78);
    TestTrue(TEXT("The last energy hit breaks the wingman's hull into its own faction batch"),
        !Raider->IsVisible()&&!Wing->IsVisible()&&!WingExhaust->IsVisible()
        &&CountFactionDebris(0)==0&&CountFactionDebris(2)>0
        &&Ring->IsVisible());
    for (auto* Debris:{TerranFragments,CrystalFragments})
    {
        const TCHAR* Faction=Debris==TerranFragments?TEXT("Terran"):TEXT("Crystalline");
        const FString Leaf=FString::Printf(TEXT("SM_MeshyFragment_%s"),Faction);
        const FString Path=TEXT("/Game/Pax/Generated/Meshy/VisualOverhaul_20261127/Meshes/")+Leaf;
        if (FPackageName::DoesPackageExist(Path))
        {TestEqual(TEXT("The faction batch uses its installed rigid debris mesh"),Debris->GetStaticMesh()->GetPathName(),Path+TEXT(".")+Leaf);}
    }
    Scene->SetPresentationActive(true,true);
    TestTrue(TEXT("Reduced motion immediately clears live title debris and flashes"),
        CountFactionDebris(2)==0&&!Ring->IsVisible()&&!Muzzle->IsVisible());
    Scene->SetPresentationActive(true);
    TestEqual(TEXT("Resuming the same title frame does not spawn the old hull break again"),CountFactionDebris(2),0);
    AdvanceTo(RepeatRaid+13.9);
    TestTrue(TEXT("The encounter returns to quiet after all effects decay"),
        Scene->GetAmbientPhase()==APaxTitleSceneActor::EAmbientPhase::Quiet
        && !Raider->IsVisible() && !Wing->IsVisible() && !Scene->GetDefensePulse()->IsVisible() && !Ring->IsVisible());
    AdvanceTo(70.);
    TestTrue(TEXT("The recurring approach reuses the same transport component"),
        Scene->GetTrafficPhase() == APaxTitleSceneActor::EAmbientPhase::TransportApproach
        && Scene->GetTransport() == Transport && Transport->IsVisible());
    AdvanceTo(114.);
    TestTrue(TEXT("The time between raids has no attacker"),
        Scene->GetAmbientPhase() == APaxTitleSceneActor::EAmbientPhase::Quiet && !Raider->IsVisible());
    AdvanceTo(135.);
    TestTrue(TEXT("Traffic is active when reduced motion is requested"), Transport->IsVisible());
    Scene->SetPresentationActive(true,true);
    TestFalse(TEXT("Reduced motion hides ambient traffic"), Transport->IsVisible());
    const double ReducedTime=Scene->GetPresentationSeconds();Scene->Tick(2.f);
    TestEqual(TEXT("Reduced menu motion freezes presentation"),Scene->GetPresentationSeconds(),ReducedTime);
    Scene->SetPresentationActive(false);
    TestTrue(TEXT("Scene hidden after entering game"),Scene->IsHidden());
    TestFalse(TEXT("Hidden title does not keep ticking"),Scene->IsActorTickEnabled());
    Scene->Tick(2.f);
    TestEqual(TEXT("Campaign view cannot advance the title clock"),Scene->GetPresentationSeconds(),ReducedTime);
    World->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTitleOpeningRaidTest,"Pax.Campaign.FrontEnd.OpeningRaid",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxTitleOpeningRaidTest::RunTest(const FString&)
{
    const auto Init=UWorld::InitializationValues().AllowAudioPlayback(false)
        .CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
    TStrongObjectPtr<UWorld> World(UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,false,ERHIFeatureLevel::Num,&Init));
    if (!TestNotNull(TEXT("Title raid world"),World.Get())) {return false;}
    ON_SCOPE_EXIT {World->DestroyWorld(false);};
    auto* Scene=World->SpawnActor<APaxTitleSceneActor>();
    if (!TestNotNull(TEXT("Actual title scene"),Scene)) {return false;}
    Scene->SetPresentationActive(true);
    const TInlineComponentArray<UStaticMeshComponent*> Parts(Scene);
    const auto FindPart=[&Parts](FName Name)
    {
        const auto* Found=Parts.FindByPredicate([Name](const UStaticMeshComponent* Part) {return Part->GetFName()==Name;});
        return Found?*Found:nullptr;
    };
    const auto CountFactionDebris=[&FindPart](int32 Faction)
    {
        int32 Count=0;
        for (int32 Variant=0;Variant<3;++Variant)
        {
            const FName Name=Variant==0
                ? FName(*FString::Printf(TEXT("CombatDebrisFaction%d"),Faction))
                : FName(*FString::Printf(TEXT("CombatDebrisFaction%dVariant%d"),Faction,Variant));
            if (const auto* Debris=Cast<UInstancedStaticMeshComponent>(FindPart(Name))) {Count+=Debris->GetInstanceCount();}
        }
        return Count;
    };
    const auto* Lead=Scene->GetRaider();
    const auto* Wing=FindPart(TEXT("TitleWingRaider"));
    const auto* RaiderPulse=FindPart(TEXT("TitleRaiderPulse"));
    const auto* DefenseTurret=FindPart(TEXT("TitleDefenseTurret"));
    const auto* SecondDefenseTurret=FindPart(TEXT("TitleSecondDefenseTurret"));
    const auto* DefenseMuzzle=FindPart(TEXT("TitleDefenseMuzzle"));
    const auto* SecondDefenseMuzzle=FindPart(TEXT("TitleSecondDefenseMuzzle"));
    const auto* DefenseCore=FindPart(TEXT("TitleDefensePulseCore"));
    const auto* SecondDefenseCore=FindPart(TEXT("TitleSecondDefensePulseCore"));
    const auto* RaiderCore=FindPart(TEXT("TitleRaiderPulseCore"));
    const FString DefenseTurretPath=TEXT("/Game/Pax/TitleAssets/Meshy20261128/SM_ISSPointDefenseTurret.SM_ISSPointDefenseTurret");
    const auto* SecondDefensePulse=FindPart(TEXT("TitleSecondDefensePulse"));
    const auto* LeadDebris=Cast<UInstancedStaticMeshComponent>(FindPart(TEXT("CombatDebrisFaction0")));
    const auto* WingDebris=Cast<UInstancedStaticMeshComponent>(FindPart(TEXT("CombatDebrisFaction2")));
    if (!TestTrue(TEXT("The title scene exposes both raider hulls and debris batches"),Lead&&Wing&&RaiderPulse&&LeadDebris&&WingDebris))
    {return false;}
    if (!TestTrue(TEXT("Two mounted Meshy point-defense turrets are present on the ISS"),
        DefenseTurret&&SecondDefenseTurret&&DefenseMuzzle&&SecondDefenseMuzzle
        &&DefenseTurret->GetStaticMesh()&&SecondDefenseTurret->GetStaticMesh()
        &&DefenseTurret->GetStaticMesh()->GetPathName()==DefenseTurretPath
        &&SecondDefenseTurret->GetStaticMesh()->GetPathName()==DefenseTurretPath
        &&DefenseTurret->IsVisible()&&SecondDefenseTurret->IsVisible()))
    {return false;}
    TestTrue(TEXT("The first point-defense turret is mounted outboard on the ISS truss"),
        DefenseTurret->GetRelativeLocation().Size()>=190.f);
    TestTrue(TEXT("The second point-defense turret is mounted outboard on the ISS truss"),
        SecondDefenseTurret->GetRelativeLocation().Size()>=190.f);
    TestTrue(TEXT("The three title weapons have visible emissive cylinder cores in the foreground depth group"),
        DefenseCore&&SecondDefenseCore&&RaiderCore&&DefenseCore->GetStaticMesh()
        &&SecondDefenseCore->GetStaticMesh()&&RaiderCore->GetStaticMesh()
        &&DefenseCore->DepthPriorityGroup.GetValue()==SDPG_Foreground
        &&SecondDefenseCore->DepthPriorityGroup.GetValue()==SDPG_Foreground
        &&RaiderCore->DepthPriorityGroup.GetValue()==SDPG_Foreground);

    double FirstRaider=-1.,FirstReturnFire=-1.,LeadBreak=-1.,WingBreak=-1.,NextRaid=-1.;
    bool bObservedCrossfire=false,bObservedTwinSalvo=false,bFoundCleanGap=false;
    bool bFirstTurretTracksItsBeam=false,bSecondTurretTracksItsBeam=false;
    bool bCrossfireBeamThicknessPasses=false,bCrossfireSegmentLengthsPass=false;
    bool bFirstMuzzleStartsAheadOfItsTurret=false,bSecondMuzzleStartsAheadOfItsTurret=false;
    bool bLaserCoresTrackTheirTrails=false;
    double MaxFirstCrossfireBeamCm=0.,MaxSecondCrossfireBeamCm=0.,MaxRaiderCrossfireBeamCm=0.;
    double MaxFirstCrossfireDiameterCm=0.,MaxSecondCrossfireDiameterCm=0.,MaxRaiderCrossfireDiameterCm=0.;
    for (int32 Frame=0;Frame<1800;++Frame)
    {
        Scene->Tick(1.f/30.f);
        const double Now=Scene->GetPresentationSeconds();
        const bool bLeadVisible=Lead->IsVisible();
        const bool bDefending=Scene->GetDefensePulse()->IsVisible();
        if (bLeadVisible && FirstRaider<0.) {FirstRaider=Now;}
        if (bDefending && FirstReturnFire<0.) {FirstReturnFire=Now;}
        if (LeadBreak<0. && !bLeadVisible && Wing->IsVisible() && CountFactionDebris(0)==12) {LeadBreak=Now;}
        if (WingBreak<0. && !bLeadVisible && !Wing->IsVisible() && CountFactionDebris(2)==12) {WingBreak=Now;}
        if (WingBreak>0. && !bLeadVisible && !Wing->IsVisible() && CountFactionDebris(0)==0
            && CountFactionDebris(2)==0 && !bDefending && !RaiderPulse->IsVisible()) {bFoundCleanGap=true;}
        if (bFoundCleanGap && bLeadVisible && NextRaid<0.) {NextRaid=Now;}
        bObservedCrossfire|=bDefending&&RaiderPulse->IsVisible();
        bObservedTwinSalvo|=bDefending&&SecondDefensePulse&&SecondDefensePulse->IsVisible()
            && !SecondDefensePulse->GetRelativeLocation().Equals(Scene->GetDefensePulse()->GetRelativeLocation(),2.);
        if (Scene->GetDefensePulse()->IsVisible())
        {
            bFirstTurretTracksItsBeam|=FVector::DotProduct(DefenseTurret->GetForwardVector(),Scene->GetDefensePulse()->GetForwardVector())>.94;
            const FVector MuzzleOffset=DefenseMuzzle->GetRelativeLocation()-DefenseTurret->GetRelativeLocation();
            bFirstMuzzleStartsAheadOfItsTurret|=MuzzleOffset.Size()>17.&&FVector::DotProduct(MuzzleOffset.GetSafeNormal(),Scene->GetDefensePulse()->GetForwardVector())>.85;
        }
        if (SecondDefensePulse&&SecondDefensePulse->IsVisible())
        {
            bSecondTurretTracksItsBeam|=FVector::DotProduct(SecondDefenseTurret->GetForwardVector(),SecondDefensePulse->GetForwardVector())>.94;
            const FVector MuzzleOffset=SecondDefenseMuzzle->GetRelativeLocation()-SecondDefenseTurret->GetRelativeLocation();
            bSecondMuzzleStartsAheadOfItsTurret|=MuzzleOffset.Size()>17.&&FVector::DotProduct(MuzzleOffset.GetSafeNormal(),SecondDefensePulse->GetForwardVector())>.85;
        }
        if (Scene->GetDefensePulse()->IsVisible()&&SecondDefensePulse&&SecondDefensePulse->IsVisible()&&RaiderPulse->IsVisible())
        {
            bLaserCoresTrackTheirTrails|=DefenseCore&&SecondDefenseCore&&RaiderCore
                &&DefenseCore->IsVisible()&&SecondDefenseCore->IsVisible()&&RaiderCore->IsVisible()
                &&FVector::DotProduct(DefenseCore->GetUpVector(),Scene->GetDefensePulse()->GetForwardVector())>.98
                &&FVector::DotProduct(SecondDefenseCore->GetUpVector(),SecondDefensePulse->GetForwardVector())>.98
                &&FVector::DotProduct(RaiderCore->GetUpVector(),RaiderPulse->GetForwardVector())>.98;
            const auto Diameter=[](const UStaticMeshComponent* Beam)
            {
                if (!Beam->GetStaticMesh()) {return 0.;}
                const FVector Extent=Beam->GetStaticMesh()->GetBounds().BoxExtent;
                const FVector Scale=Beam->GetComponentScale();
                return 2.*FMath::Min(Extent.X*FMath::Abs(Scale.X),Extent.Y*FMath::Abs(Scale.Y));
            };
            const auto SegmentLength=[](const UStaticMeshComponent* Beam)
            {return Beam->GetStaticMesh()?2.f*Beam->GetStaticMesh()->GetBounds().BoxExtent.X*Beam->GetComponentScale().X:0.f;};
            const double FirstDiameter=Diameter(DefenseCore);
            const double SecondDiameter=Diameter(SecondDefenseCore);
            const double RaiderDiameter=Diameter(RaiderCore);
            MaxFirstCrossfireDiameterCm=FMath::Max(MaxFirstCrossfireDiameterCm,FirstDiameter);
            MaxSecondCrossfireDiameterCm=FMath::Max(MaxSecondCrossfireDiameterCm,SecondDiameter);
            MaxRaiderCrossfireDiameterCm=FMath::Max(MaxRaiderCrossfireDiameterCm,RaiderDiameter);
            bCrossfireBeamThicknessPasses|=FirstDiameter>=12.f&&SecondDiameter>=12.f&&RaiderDiameter>=10.f;
            const double FirstLength=SegmentLength(Scene->GetDefensePulse());
            const double SecondLength=SegmentLength(SecondDefensePulse);
            const double RaiderLength=SegmentLength(RaiderPulse);
            MaxFirstCrossfireBeamCm=FMath::Max(MaxFirstCrossfireBeamCm,FirstLength);
            MaxSecondCrossfireBeamCm=FMath::Max(MaxSecondCrossfireBeamCm,SecondLength);
            MaxRaiderCrossfireBeamCm=FMath::Max(MaxRaiderCrossfireBeamCm,RaiderLength);
            bCrossfireSegmentLengthsPass|=FirstLength>=95.f&&SecondLength>=55.f&&RaiderLength>=110.f;
        }
    }
    TestTrue(TEXT("The opening attacker appears between two and four seconds"),FirstRaider>=2.&&FirstRaider<=4.);
    TestTrue(TEXT("The ISS responds before six seconds"),FirstReturnFire>FirstRaider&&FirstReturnFire<6.);
    TestTrue(TEXT("Incoming and defending fire coexist"),bObservedCrossfire);
    TestTrue(TEXT("A physically separated second ISS pulse appears in the same frame"),bObservedTwinSalvo);
    TestTrue(TEXT("The first ISS turret aims along its own active laser beam"),bFirstTurretTracksItsBeam);
    TestTrue(TEXT("The second ISS turret aims along its own active laser beam"),bSecondTurretTracksItsBeam);
    TestTrue(FString::Printf(TEXT("Both ISS lasers and the raider laser remain thick enough to read during crossfire (max %.1f/%.1f/%.1f cm)"),
        MaxFirstCrossfireDiameterCm,MaxSecondCrossfireDiameterCm,MaxRaiderCrossfireDiameterCm),bCrossfireBeamThicknessPasses);
    TestTrue(FString::Printf(TEXT("Both ISS lasers and the raider laser build readable lengths in the same crossfire window (max %.1f/%.1f/%.1f cm)"),
        MaxFirstCrossfireBeamCm,MaxSecondCrossfireBeamCm,MaxRaiderCrossfireBeamCm),bCrossfireSegmentLengthsPass);
    TestTrue(TEXT("The first laser starts in front of its turret"),bFirstMuzzleStartsAheadOfItsTurret);
    TestTrue(TEXT("The second laser starts in front of its turret"),bSecondMuzzleStartsAheadOfItsTurret);
    TestTrue(TEXT("The bright cylinder cores stay visible and follow all three laser trails"),bLaserCoresTrackTheirTrails);
    TestTrue(TEXT("The first attacker breaks into twelve animated pieces in the opening eight seconds"),LeadBreak>FirstReturnFire&&LeadBreak<8.);
    TestTrue(TEXT("The wingman breaks separately before twelve seconds"),LeadBreak>0.&&WingBreak>LeadBreak+2.&&WingBreak<12.);
    TestTrue(TEXT("The next raid follows a clean breathing gap and returns within twenty-six seconds"),
        bFoundCleanGap&&NextRaid>WingBreak+10.&&NextRaid<26.);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTitleImpactCameraKickTest,
    "Pax.Campaign.FrontEnd.ImpactCameraKick",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTitleRaidEvasionMotionTest,
    "Pax.Campaign.FrontEnd.RaidEvasionMotion",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxTitleRaidEvasionMotionTest::RunTest(const FString&)
{
    const auto Init=UWorld::InitializationValues().AllowAudioPlayback(false)
        .CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
    TStrongObjectPtr<UWorld> World(UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,false,ERHIFeatureLevel::Num,&Init));
    if(!TestNotNull(TEXT("Independent title raid motion world"),World.Get()))return false;
    ON_SCOPE_EXIT {World->DestroyWorld(false);};
    auto* Scene=World->SpawnActor<APaxTitleSceneActor>();
    if(!TestNotNull(TEXT("Actual title scene"),Scene))return false;
    Scene->SetPresentationActive(true);
    const auto Parts=TInlineComponentArray<UStaticMeshComponent*>(Scene);
    const auto* WingFound=Parts.FindByPredicate([](const UStaticMeshComponent* Part)
        {return Part->GetFName()==TEXT("TitleWingRaider");});
    auto* Lead=Scene->GetRaider();
    auto* Wing=WingFound?*WingFound:nullptr;
    if(!TestTrue(TEXT("Both attacking hulls exist"),Lead&&Wing&&Lead->GetStaticMesh()&&Wing->GetStaticMesh()))return false;

    const double Bound=TNumericLimits<double>::Max();
    FVector LeadMin(Bound,Bound,Bound),LeadMax(-Bound,-Bound,-Bound);
    FVector WingMin(Bound,Bound,Bound),WingMax(-Bound,-Bound,-Bound);
    for(int32 Frame=0;Frame<330;++Frame)
    {
        Scene->Tick(1.f/30.f);
        const double Time=Scene->GetPresentationSeconds();
        if(Time<5.4||Time>9.8)continue;
        if(Lead->IsVisible())
        {
            LeadMin=LeadMin.ComponentMin(Lead->GetRelativeLocation());
            LeadMax=LeadMax.ComponentMax(Lead->GetRelativeLocation());
        }
        if(Wing->IsVisible())
        {
            WingMin=WingMin.ComponentMin(Wing->GetRelativeLocation());
            WingMax=WingMax.ComponentMax(Wing->GetRelativeLocation());
        }
    }
    TestTrue(TEXT("The lead attacker uses a broad, readable evasive lane during the exchange"),(LeadMax-LeadMin).Size()>110.);
    TestTrue(TEXT("The wingman uses its own broad evasive lane during the exchange"),(WingMax-WingMin).Size()>110.);
    return true;
}

bool FPaxTitleImpactCameraKickTest::RunTest(const FString&)
{
    const auto Init=UWorld::InitializationValues().AllowAudioPlayback(false)
        .CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
    TStrongObjectPtr<UWorld> World(UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,false,ERHIFeatureLevel::Num,&Init));
    if(!TestNotNull(TEXT("Independent cinematic impact world"),World.Get()))return false;
    ON_SCOPE_EXIT {World->DestroyWorld(false);};
    auto* Scene=World->SpawnActor<APaxTitleSceneActor>();
    if(!TestNotNull(TEXT("Actual title scene"),Scene))return false;
    Scene->SetPresentationActive(true);
    auto* Camera=Scene->GetPresentationCamera();
    const FVector RestLocation=Camera->GetRelativeLocation();
    const FRotator RestRotation=Camera->GetRelativeRotation();
    const auto AdvanceTo=[Scene](double Target)
    {
        while(Scene->GetPresentationSeconds()+.001<Target)
        {
            Scene->Tick(static_cast<float>(FMath::Min(.05,Target-Scene->GetPresentationSeconds())));
        }
    };
    AdvanceTo(7.72);
    const bool bHitKick=FVector::Distance(Camera->GetRelativeLocation(),RestLocation)>.05
        ||Camera->GetRelativeRotation().Quaternion().AngularDistance(RestRotation.Quaternion())>FMath::DegreesToRadians(.02);
    TestTrue(TEXT("A hull rupture gives the locked ISS camera a small cinematic impact response"),bHitKick);
    TestTrue(TEXT("The camera impulse stays within a restrained framing envelope"),
        FVector::Distance(Camera->GetRelativeLocation(),RestLocation)<8.
        &&Camera->GetRelativeRotation().Quaternion().AngularDistance(RestRotation.Quaternion())<FMath::DegreesToRadians(1.));
    AdvanceTo(7.83);
    TestTrue(TEXT("The rupture impact remains visibly weighted two tenths of a second after contact"),
        Camera->GetRelativeRotation().Quaternion().AngularDistance(RestRotation.Quaternion())>FMath::DegreesToRadians(.15));
    AdvanceTo(8.42);
    TestTrue(TEXT("The impact impulse settles back to the exact station framing"),
        FVector::Distance(Camera->GetRelativeLocation(),RestLocation)<.1
        &&Camera->GetRelativeRotation().Quaternion().AngularDistance(RestRotation.Quaternion())<FMath::DegreesToRadians(.02));
    AdvanceTo(11.68);
    Scene->SetPresentationActive(true,true);
    TestTrue(TEXT("Reduced motion cancels a live impact kick immediately"),
        Camera->GetRelativeLocation().Equals(RestLocation,.001)
        &&Camera->GetRelativeRotation().Equals(RestRotation,.001));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTitleCargoDockingTest,"Pax.Campaign.FrontEnd.CargoDocksAtIssPort",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxTitleCargoDockingTest::RunTest(const FString&)
{
    const auto Init=UWorld::InitializationValues().AllowAudioPlayback(false)
        .CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
    TStrongObjectPtr<UWorld> World(UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,false,ERHIFeatureLevel::Num,&Init));
    if (!TestNotNull(TEXT("Independent title dock world"),World.Get())) { return false; }
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* Scene=World->SpawnActor<APaxTitleSceneActor>();
    if (!TestNotNull(TEXT("Actual title scene"),Scene)) { return false; }
    Scene->SetPresentationActive(true);
    const auto* Transport=Scene->GetTransport();
    const auto* Cargo=Transport->GetStaticMesh().Get();
    const auto* Station=Scene->GetStation();
    const auto* StationMesh=Station->GetStaticMesh().Get();
    const FString CargoPath=TEXT("/Game/Pax/Meshy/TrafficAndArks/SM_MeshyTraffic_ISSCargoShuttle.SM_MeshyTraffic_ISSCargoShuttle");
    if (!TestTrue(TEXT("The station is the actual NASA asset"),StationMesh && StationMesh->GetName()==TEXT("SM_Title_ISS"))) { return false; }

    // The PMA-2 ring center was measured on the NASA glTF and converted through
    // the station's existing FBX import. Prove the same ring exists in native LOD0.
    const FVector PortMesh(.008816857,44.058625261,-10.851058463);
    const FVector PortAxisMesh(0.,1.,0.);
    const auto* Data=StationMesh->GetRenderData();
    if (!TestTrue(TEXT("Native station ring geometry is readable"),Data && !Data->LODResources.IsEmpty()
        && Data->LODResources[0].VertexBuffers.PositionVertexBuffer.GetVertexData()!=nullptr)) { return false; }
    const auto& Vertices=Data->LODResources[0].VertexBuffers.PositionVertexBuffer;
    int32 RingVertices=0;
    for (uint32 Index=0;Index<Vertices.GetNumVertices();++Index)
    {
        const FVector Offset=FVector(Vertices.VertexPosition(Index))-PortMesh;
        const double PrismaticDistance=FVector::DotProduct(Offset,PortAxisMesh);
        const double Radius=(Offset-PortAxisMesh*PrismaticDistance).Length();
        if (FMath::Abs(PrismaticDistance)<.16 && Radius>1.15 && Radius<1.40) { ++RingVertices; }
    }
    TestTrue(FString::Printf(TEXT("Native PMA-2 ring has measured vertices (observed %d)"),RingVertices),RingVertices>=12);
    if (!TestTrue(TEXT("The title uses the authored cargo shuttle"),Cargo && Cargo->GetPathName()==CargoPath)
        || !TestTrue(TEXT("The cargo mesh contains its author-supplied docking collar"),Cargo->FindSocket(TEXT("DockingCollar"))!=nullptr)) { return false; }
    TestEqual(TEXT("The shuttle retains its authored material"),Transport->GetMaterial(0),Cargo->GetMaterial(0));
    TestEqual(TEXT("The shuttle has all three imported LODs"),Cargo->GetNumLODs(),3);

    const FTransform StationWorld=Station->GetComponentTransform();
    const FVector PortWorld=StationWorld.TransformPosition(PortMesh);
    const FVector Outward=StationWorld.TransformVectorNoScale(PortAxisMesh).GetSafeNormal();
    const FVector TowardCamera=(Scene->GetPresentationCamera()->GetComponentLocation()-PortWorld).GetSafeNormal();
    const double CameraFacing=FVector::DotProduct(Outward,TowardCamera);
    AddInfo(FString::Printf(TEXT("ISS_DOCK_CAMERA_FACING=%.4f"),CameraFacing));
    TestTrue(TEXT("The docking approach uses the station side facing the fixed title camera"),CameraFacing>.4);
    const auto AdvanceTo=[Scene](double Target)
    {
        while (Scene->GetPresentationSeconds()<Target-.0001)
        { Scene->Tick(static_cast<float>(FMath::Min(2.,Target-Scene->GetPresentationSeconds()))); }
    };
    const auto Collar=[Transport]() { return Transport->GetSocketTransform(TEXT("DockingCollar")); };
    const auto AxialDistance=[&]() { return FVector::DotProduct(Collar().GetLocation()-PortWorld,Outward); };

    AdvanceTo(13.);
    const double Far=AxialDistance();
    AdvanceTo(15.5);
    const double Near=AxialDistance();
    TestTrue(TEXT("The tail approaches the actual port from outside the station"),Far>Near && Near>0.);
    AdvanceTo(17.);
    const FTransform Docked=Collar();
    TestTrue(TEXT("The cargo dock collar reaches the PMA-2 ring"),Docked.GetLocation().Equals(PortWorld,1.6));
    TestTrue(TEXT("The station and cargo mating axes point toward each other"),
        FVector::DotProduct(Docked.GetUnitAxis(EAxis::X),Outward)<-.999);
    AdvanceTo(25.);
    TestTrue(TEXT("The dock remains aligned throughout the hold"),Collar().Equals(Docked,.001));
    AdvanceTo(30.);
    TestTrue(TEXT("Departure gains safe clearance along the port normal"),AxialDistance()>30.);
    return true;
}

namespace
{
    struct FTitleLayerRadialGeometry
    {
        double MinimumFaceRadius=TNumericLimits<double>::Max();
        double MaximumVertexRadius=0.;
        int32 LodIndex=0;
        int32 Triangles=0;
    };

    // Read the actual renderer's indexed triangles, never bounding-sphere radii.
    // This editor fixture uses LOD0 for an automatic component and respects an
    // explicit forced LOD. It does not mutate assets or assume CPU storage exists.
    bool ReadTitleLayerRadialGeometry(UStaticMeshComponent* Component,const FVector& Center,
        FTitleLayerRadialGeometry& Out,FString& Error)
    {
        UStaticMesh* Mesh=Component?Component->GetStaticMesh():nullptr;
        if(!Mesh){Error=TEXT("Actual scene component has no mesh");return false;}
        const FStaticMeshRenderData* Data=Mesh->GetRenderData();
        Out.LodIndex=Component->GetForcedLodModel()>0?Component->GetForcedLodModel()-1:0;
        if(!Data||!Data->LODResources.IsValidIndex(Out.LodIndex))
        {Error=TEXT("Actual title mesh render LOD is unavailable");return false;}
        const FStaticMeshLODResources& Lod=Data->LODResources[Out.LodIndex];
        const FPositionVertexBuffer& Positions=Lod.VertexBuffers.PositionVertexBuffer;
        if(!Positions.GetVertexData()||Positions.GetNumVertices()==0||Lod.IndexBuffer.GetIndexDataSize()==0)
        {Error=TEXT("Editor renderer CPU positions/indices are unavailable; no geometry was read");return false;}
        TArray<uint32> Indices;
        Lod.IndexBuffer.GetCopy(Indices);
        if(Indices.Num()!=Lod.IndexBuffer.GetNumIndices())
        {Error=TEXT("CPU index storage does not match actual render index count");return false;}
        const FTransform Transform=Component->GetComponentTransform();
        for(const FStaticMeshSection& Section:Lod.Sections)
        {
            const uint64 Last=uint64(Section.FirstIndex)+uint64(Section.NumTriangles)*3;
            if(Last>uint64(Indices.Num()))
            {Error=TEXT("Actual render section exceeds available CPU index storage");return false;}
            for(uint32 Triangle=0;Triangle<Section.NumTriangles;++Triangle)
            {
                FVector Corners[3];
                for(uint32 Corner=0;Corner<3;++Corner)
                {
                    const uint32 Index=Indices[Section.FirstIndex+Triangle*3+Corner];
                    if(Index>=Positions.GetNumVertices())
                    {Error=TEXT("Actual render triangle references an unavailable vertex");return false;}
                    Corners[Corner]=Transform.TransformPosition(FVector(Positions.VertexPosition(Index)))-Center;
                    if(Corners[Corner].ContainsNaN())
                    {Error=TEXT("Actual scaled render vertex is nonfinite");return false;}
                    Out.MaximumVertexRadius=FMath::Max(Out.MaximumVertexRadius,Corners[Corner].Length());
                }
                const FVector Closest=FMath::ClosestPointOnTriangleToPoint(FVector::ZeroVector,
                    Corners[0],Corners[1],Corners[2]);
                if(Closest.ContainsNaN())
                {Error=TEXT("Actual render triangle has no finite nearest surface point");return false;}
                Out.MinimumFaceRadius=FMath::Min(Out.MinimumFaceRadius,Closest.Length());
                ++Out.Triangles;
            }
        }
        if(Out.Triangles<=0||Out.Triangles!=Lod.GetNumTriangles())
        {Error=TEXT("No complete actual renderer triangle roster was measured");return false;}
        return true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTitleLayerGeometryClearanceTest,
    "Pax.Campaign.FrontEnd.LayerGeometryClearance",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxTitleLayerGeometryClearanceTest::RunTest(const FString&)
{
    const UWorld::InitializationValues Init=UWorld::InitializationValues()
        .AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
    TStrongObjectPtr<UWorld> World(UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,false,ERHIFeatureLevel::Num,&Init));
    if(!TestNotNull(TEXT("Independent title geometry world"),World.Get()))return false;
    APaxTitleSceneActor* Scene=World->SpawnActor<APaxTitleSceneActor>();
    if(!TestNotNull(TEXT("Actual title presentation actor for layer clearance"),Scene))
    {World->DestroyWorld(false);return false;}
    Scene->SetPresentationActive(true,true);
    const FVector Center=Scene->GetPlanet()->GetComponentLocation();
    FTitleLayerRadialGeometry Core;
    FString Error;
    if(!ReadTitleLayerRadialGeometry(Scene->GetPlanet(),Center,Core,Error))
    {AddError(TEXT("Core geometry fixture: ")+Error);World->DestroyWorld(false);return false;}
    bool Measured=true;
    for(UStaticMeshComponent* Layer:{Scene->GetClouds(),Scene->GetAtmosphere()})
    {
        FTitleLayerRadialGeometry Shell;
        Error.Reset();
        if(!ReadTitleLayerRadialGeometry(Layer,Center,Shell,Error))
        {AddError(Layer->GetName()+TEXT(" geometry fixture: ")+Error);Measured=false;continue;}
        const double Clearance=Shell.MinimumFaceRadius-Core.MaximumVertexRadius;
        AddInfo(FString::Printf(TEXT("%s mesh=%s LOD=%d triangles=%d minFaceRadius=%.9f cm; coreMesh=%s LOD=%d maxVertexRadius=%.9f cm; minimumRadialClearance=%.9f cm"),
            *Layer->GetName(),*Layer->GetStaticMesh()->GetPathName(),Shell.LodIndex,Shell.Triangles,Shell.MinimumFaceRadius,
            *Scene->GetPlanet()->GetStaticMesh()->GetPathName(),Core.LodIndex,Core.MaximumVertexRadius,Clearance));
        TestTrue(*FString::Printf(TEXT("%s actual scaled triangle surface fully encloses the core at every presentation rotation (clearance %.9f cm)"),
            *Layer->GetName(),Clearance),Clearance>.01);
    }
    World->DestroyWorld(false);
    return Measured;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxStationMountedTitleCameraTest,
    "Pax.Campaign.FrontEnd.StationMountedCamera",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxStationMountedTitleCameraTest::RunTest(const FString&)
{
    const UWorld::InitializationValues Init=UWorld::InitializationValues()
        .AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
    TStrongObjectPtr<UWorld> World(UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,false,ERHIFeatureLevel::Num,&Init));
    if(!TestNotNull(TEXT("Independent station-mounted title camera world"),World.Get()))return false;
    auto* Scene=World->SpawnActor<APaxTitleSceneActor>();
    if(!TestNotNull(TEXT("Real title scene"),Scene)){World->DestroyWorld(false);return false;}
    Scene->SetPresentationActive(true);
    auto* Station=Scene->GetStation();auto* Camera=Scene->GetPresentationCamera();
    const FTransform Relative=Station->GetComponentTransform().GetRelativeTransform(Camera->GetComponentTransform());
    const FQuat EarthBefore=Scene->GetPlanet()->GetComponentQuat(),CloudsBefore=Scene->GetClouds()->GetComponentQuat();
    for(int32 Step=0;Step<20;++Step)Scene->Tick(2.f);
    TestTrue(TEXT("Forty seconds cannot drift the visible ISS relative to its fixed camera mount"),
        Relative.Equals(Station->GetComponentTransform().GetRelativeTransform(Camera->GetComponentTransform()),.001));
    TestFalse(TEXT("The background Earth still rotates behind the fixed station"),EarthBefore.Equals(Scene->GetPlanet()->GetComponentQuat(),.001));
    TestFalse(TEXT("Clouds still animate behind the fixed station"),CloudsBefore.Equals(Scene->GetClouds()->GetComponentQuat(),.001));
    TestTrue(TEXT("The public title loads the admitted NASA ISS instead of a ring fallback or local-only asset"),
        Station->GetStaticMesh()&&Station->GetStaticMesh()->GetPathName().StartsWith(TEXT("/Game/Pax/TitleAssets/NASA20261125/Meshes/SM_Title_ISS.")));
    TestTrue(TEXT("The public title loads its NASA-textured Earth sphere"),Scene->GetPlanet()->GetStaticMesh()
        &&Scene->GetPlanet()->GetStaticMesh()->GetPathName().StartsWith(TEXT("/Game/Pax/TitleAssets/NASA20261125/Meshes/SM_Title_Earth.")));
    UMaterialInterface* CloudMaterial=Scene->GetClouds()->GetMaterial(0);
    UMaterial* CloudBase=CloudMaterial?CloudMaterial->GetMaterial():nullptr;
    TestTrue(TEXT("Title clouds use the dedicated emissive unlit public material, independent of translucent light channels"),
        CloudBase&&CloudBase->GetPathName()==TEXT("/Game/Pax/TitleAssets/NASA20261125/Materials/M_Title_Clouds.M_Title_Clouds")
        &&CloudBase->GetShadingModels().HasShadingModel(MSM_Unlit));
    const auto* Data=Station->GetStaticMesh()?Station->GetStaticMesh()->GetRenderData():nullptr;
    if(!TestTrue(TEXT("Actual station render geometry is available for the foreground test"),
        Data&&Data->LODResources.Num()>0&&Data->LODResources[0].VertexBuffers.PositionVertexBuffer.GetVertexData()))
    {World->DestroyWorld(false);return false;}
    const auto& Vertices=Data->LODResources[0].VertexBuffers.PositionVertexBuffer;
    for(const FIntPoint Size:{FIntPoint(1024,768),FIntPoint(1280,720),FIntPoint(1552,720),FIntPoint(1920,1080),FIntPoint(2560,1080)})
    {
        Scene->UpdateFraming(static_cast<double>(Size.X) / Size.Y);
        FMinimalViewInfo View;Camera->GetCameraView(0.f,View);
        FMatrix V,P,VP;UGameplayStatics::CalculateViewProjectionMatricesFromMinimalView(View,TOptional<FMatrix>(),V,P,VP);
        int32 Inside=0,Outside=0;FBox2D Visible(ForceInit);
        const uint32 Stride=FMath::Max(1u,Vertices.GetNumVertices()/4096u);
        for(uint32 Index=0;Index<Vertices.GetNumVertices();Index+=Stride)
        {
            const FVector Point=Station->GetComponentTransform().TransformPosition(FVector(Vertices.VertexPosition(Index)));
            FVector2D Pixel;
            if(FSceneView::ProjectWorldToScreen(Point,FIntRect(0,0,Size.X,Size.Y),VP,Pixel)
                &&Pixel.X>=0&&Pixel.X<=Size.X&&Pixel.Y>=0&&Pixel.Y<=Size.Y){++Inside;Visible+=Pixel;}
            else{++Outside;}
        }
        AddInfo(FString::Printf(TEXT("Station foreground %dx%d: actual sampled vertices inside=%d outside=%d visible=%s"),Size.X,Size.Y,Inside,Outside,*Visible.GetSize().ToString()));
        TestTrue(TEXT("Every sampled ISS vertex is on screen and the silhouette remains substantial"),
            Inside>=16&&Outside==0&&Visible.bIsValid&&Visible.GetSize().X>=Size.X*.15&&Visible.GetSize().Y>=Size.Y*.13);
        const FBoxSphereBounds Bounds = Station->GetStaticMesh()->GetBounds();
        const FIntRect Rect(0, 0, Size.X, Size.Y);
        bool bHullFits = true;
        bool bStationInFront = true;
        const FVector Eye = Camera->GetComponentLocation();
        const FVector Forward = Camera->GetForwardVector();
        const FBoxSphereBounds EarthBounds = Scene->GetAtmosphere()->Bounds;
        const double EarthFrontDepth = FVector::DotProduct(EarthBounds.Origin - Eye, Forward) - EarthBounds.SphereRadius;
        for (int32 Corner = 0; Corner < 8; ++Corner)
        {
            const FVector Point = Bounds.Origin + FVector((Corner & 1) ? Bounds.BoxExtent.X : -Bounds.BoxExtent.X,
                (Corner & 2) ? Bounds.BoxExtent.Y : -Bounds.BoxExtent.Y, (Corner & 4) ? Bounds.BoxExtent.Z : -Bounds.BoxExtent.Z);
            const FVector WorldPoint = Station->GetComponentTransform().TransformPosition(Point);
            FVector2D Pixel;
            bHullFits &= FSceneView::ProjectWorldToScreen(WorldPoint, Rect, VP, Pixel)
                && Pixel.X >= Size.X * .50 && Pixel.X <= Size.X * .96 && Pixel.Y >= Size.Y * .37 && Pixel.Y <= Size.Y * .90;
            bStationInFront &= FVector::DotProduct(WorldPoint - Eye, Forward) < EarthFrontDepth;
        }
        TestTrue(TEXT("The complete station bounds fit the right artwork clear of the left menu"), bHullFits);
        TestTrue(TEXT("The Earth cannot obscure any part of the foreground station"), bStationInFront);
    }
    World->DestroyWorld(false);return true;
}
