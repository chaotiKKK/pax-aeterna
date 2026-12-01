#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxSharedCombatPresentation.h"
#include "PaxUiTestSettings.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundSubmix.h"

namespace
{
    struct FCombatAudioEnvironment
    {
        TStrongObjectPtr<UGameUserSettings> Previous;
        TStrongObjectPtr<UPaxUiTestSettings> Settings;
        TStrongObjectPtr<UGameInstance> Instance;
        TStrongObjectPtr<UPaxGameAudioSubsystem> Audio;
        TArray<FPaxAudioEmission> Emissions;

        FCombatAudioEnvironment()
            :Previous(GEngine?UGameUserSettings::GetGameUserSettings():nullptr)
            ,Settings(NewObject<UPaxUiTestSettings>())
            ,Instance(NewObject<UGameInstance>(GetTransientPackage()))
            ,Audio(NewObject<UPaxGameAudioSubsystem>(Instance.Get()))
        {
            Settings->SetToDefaults();
            Settings->IsolatedFile=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("QualityUpgrade")/
                (TEXT("combat-audio-")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".ini")));
            if(GEngine){GEngine->GameUserSettings=Settings.Get();}
            Audio->SetCueSinkForTesting([this](const FPaxAudioEmission& Cue){Emissions.Add(Cue);});
            Audio->SetTimeForTesting(10.);
        }
        ~FCombatAudioEnvironment()
        {
            Audio->SetCueSinkForTesting({});
            if(GEngine){GEngine->GameUserSettings=Previous.Get();}
            IFileManager::Get().Delete(*Settings->IsolatedFile,false,true);
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioFamiliesTest,"Pax.Campaign.Feedback.Audio.Families",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioFamiliesTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    const EPaxAudioCue Cues[]={EPaxAudioCue::FireKinetic,EPaxAudioCue::FireEnergy,EPaxAudioCue::FirePlasma,
        EPaxAudioCue::FireTorpedo,EPaxAudioCue::ShieldImpact,EPaxAudioCue::HullImpact,EPaxAudioCue::ShipExplosion,EPaxAudioCue::EnginePulse};
    TSet<FString> Paths,FirePaths;
    for(int32 Index=0;Index<UE_ARRAY_COUNT(Cues);++Index)
    {
        Environment.Audio->StopAll();Environment.Emissions.Reset();
        Environment.Audio->SetTimeForTesting(10.+Index);
        if(!TestTrue(TEXT("A real logical combat cue is accepted"),Environment.Audio->PlayCue(Cues[Index],TEXT("CombatFeedback"),Index))){continue;}
        if(TestEqual(TEXT("The actual audio boundary emits once"),Environment.Emissions.Num(),1))
        {
            const auto& Emission=Environment.Emissions[0];
            TestTrue(TEXT("Weapon, impact and engine cues use the effects bus"),Emission.Bus==EPaxAudioBus::SFX);
            TestTrue(TEXT("Combat cues select the original studio sound package"),Emission.AssetPath.Contains(TEXT("/Audio/Studio/")));
            const FString Package=Emission.AssetPath.Left(Emission.AssetPath.Find(TEXT(".")));
            TestTrue(TEXT("Every mapped combat cue names an actual available package"),FPackageName::DoesPackageExist(Package));
            Paths.Add(Emission.AssetPath);
            if(Index<4){FirePaths.Add(Emission.AssetPath);}
        }
    }
    TestTrue(TEXT("Combat families and impact kinds have distinct audible identities"),Paths.Num()>=6);
    TestEqual(TEXT("Kinetic, energy, plasma and torpedo firing each have their own sound"),FirePaths.Num(),4);
    TestEqual(TEXT("Logical verification never pretends to load or play SoundWaves"),Environment.Audio->GetLoadedSoundCount(),0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioTacticIdentityTest,"Pax.Campaign.Feedback.Audio.TacticIdentity",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioTacticIdentityTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    const EPaxAudioCue Expected[]={EPaxAudioCue::TacticHold,EPaxAudioCue::TacticBreakthrough,
        EPaxAudioCue::TacticShield,EPaxAudioCue::TacticKeepRange};
    const EPaxAudioBus ExpectedBus[]={EPaxAudioBus::UI,EPaxAudioBus::UI,
        EPaxAudioBus::UI,EPaxAudioBus::UI};
    TSet<FString> TacticPaths;
    for(int32 Tactic=0;Tactic<4;++Tactic)
    {
        Environment.Audio->StopAll();Environment.Emissions.Reset();
        Environment.Audio->SetTimeForTesting(30.+Tactic);
        Environment.Audio->NotifyTactic(static_cast<EPaxCampaignTactic>(Tactic));
        if(!TestEqual(TEXT("Every stance emits one tactical layer"),Environment.Emissions.Num(),1)){continue;}
        const auto& Emission=Environment.Emissions[0];
        TestTrue(TEXT("The tactical layer uses the intended stance cue"),Emission.Cue==Expected[Tactic]);
        TestTrue(TEXT("The tactical layer uses its cue's declared mix bus"),Emission.Bus==ExpectedBus[Tactic]);
        TestTrue(TEXT("The tactical layer names a delivered studio asset"),Emission.AssetPath.Contains(TEXT("/Audio/Studio/")));
        TacticPaths.Add(Emission.AssetPath);
        const FString Package=Emission.AssetPath.Left(Emission.AssetPath.Find(TEXT(".")));
        TestTrue(TEXT("Every stance signature has its own available package"),FPackageName::DoesPackageExist(Package));
    }
    TestEqual(TEXT("All four stances use four distinct delivered signatures"),TacticPaths.Num(),4);
    TestFalse(TEXT("Shield activation is not the shield-impact cue"),
        UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::TacticShield)==UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::ShieldImpact));
    TestFalse(TEXT("Shield activation is not a hull impact"),
        UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::TacticShield)==UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::HullImpact));
    Environment.Audio->StopAll();Environment.Emissions.Reset();
    Environment.Audio->SetTimeForTesting(40.);
    Environment.Audio->PlayCue(EPaxAudioCue::Selection,TEXT("SelectionReference"));
    const float FullGain=Environment.Emissions.Num()==1?Environment.Emissions[0].LinearGain:0.f;
    Environment.Audio->StopAll();Environment.Emissions.Reset();
    Environment.Audio->SetTimeForTesting(41.);
    Environment.Audio->NotifyTactic(EPaxCampaignTactic::Hold);
    if(TestEqual(TEXT("The scaled stance layer emits"),Environment.Emissions.Num(),1))
    {
        TestTrue(TEXT("The stance layer sits below the generic selection cue"),
            Environment.Emissions[0].LinearGain < FullGain*.6f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioOutcomeAbilityTest,"Pax.Campaign.Feedback.Audio.OutcomeAbility",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioOutcomeAbilityTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    const auto Check=[this,&Environment](const TCHAR* Label,EPaxAudioCue ExpectedCue)
    {
        if(!TestEqual(Label,Environment.Emissions.Num(),1)){return false;}
        const auto& Emission=Environment.Emissions[0];
        TestTrue(TEXT("The event uses its dedicated cue"),Emission.Cue==ExpectedCue);
        TestTrue(TEXT("The event names a delivered studio asset"),Emission.AssetPath.Contains(TEXT("/Audio/Studio/")));
        const FString Package=Emission.AssetPath.Left(Emission.AssetPath.Find(TEXT(".")));
        return TestTrue(TEXT("The event package exists"),FPackageName::DoesPackageExist(Package));
    };
    Environment.Audio->NotifyOutcome(EPaxCampaignOutcome::Victory);
    Check(TEXT("Victory has one dedicated outcome cue"),EPaxAudioCue::Victory);
    Environment.Audio->StopAll();Environment.Emissions.Reset();Environment.Audio->SetTimeForTesting(50.);
    Environment.Audio->NotifyOutcome(EPaxCampaignOutcome::Defeat);
    Check(TEXT("Defeat has its own dedicated outcome cue"),EPaxAudioCue::Defeat);

    FPaxCampaignState State;
    FPaxCampaignEvent Executed;Executed.Sequence=1;Executed.EmpireId=0;Executed.Kind=EPaxCampaignEventKind::AbilityExecuted;
    State.Events.push_back(Executed);
    Environment.Audio->StopAll();Environment.Emissions.Reset();Environment.Audio->SetTimeForTesting(60.);
    Environment.Audio->ObserveEvents(State,0);
    Check(TEXT("A real ability-executed event reaches the ability cue"),EPaxAudioCue::Ability);

    Environment.Audio->StopAll();Environment.Emissions.Reset();Environment.Audio->SetTimeForTesting(61.);
    State.Events.clear();
    FPaxCampaignEvent Failed=Executed;Failed.Sequence=2;Failed.Kind=EPaxCampaignEventKind::AbilityFailed;
    State.Events.push_back(Failed);
    Environment.Audio->ObserveEvents(State,0);
    Check(TEXT("A failed ability event uses the rejection cue"),EPaxAudioCue::OrderRejected);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioControlCoverageTest,"Pax.Campaign.Feedback.Audio.ControlCoverage",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioControlCoverageTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    const struct { const TCHAR* Name; EPaxAudioCue Cue; EPaxAudioBus Bus; } Cases[]={
        {TEXT("UI confirm"),EPaxAudioCue::Click,EPaxAudioBus::UI},
        {TEXT("UI back"),EPaxAudioCue::Close,EPaxAudioBus::UI},
        {TEXT("Map/ship selection"),EPaxAudioCue::Selection,EPaxAudioBus::UI},
        {TEXT("Accepted command"),EPaxAudioCue::OrderAccepted,EPaxAudioBus::SFX},
        {TEXT("Rejected command"),EPaxAudioCue::OrderRejected,EPaxAudioBus::SFX},
    };
    for(int32 Index=0;Index<UE_ARRAY_COUNT(Cases);++Index)
    {
        Environment.Audio->StopAll();Environment.Emissions.Reset();Environment.Audio->SetTimeForTesting(70.+Index);
        if(Index==0){Environment.Audio->NotifyClick(TEXT("UIConfirm"));}
        else if(Index==1){Environment.Audio->NotifyClose(TEXT("UIBack"));}
        else if(Index==2){Environment.Audio->NotifySelection();}
        else {Environment.Audio->NotifyOrderResult(Index==3);}
        if(!TestEqual(Cases[Index].Name,Environment.Emissions.Num(),1)){continue;}
        const auto& Emission=Environment.Emissions[0];
        TestTrue(TEXT("The control event uses its dedicated cue"),Emission.Cue==Cases[Index].Cue);
        TestTrue(TEXT("The control event uses the intended mix bus"),Emission.Bus==Cases[Index].Bus);
        const FString Package=Emission.AssetPath.Left(Emission.AssetPath.Find(TEXT(".")));
        TestTrue(TEXT("The control cue is actually delivered"),FPackageName::DoesPackageExist(Package));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioEffectsMuteTest,"Pax.Campaign.Feedback.Audio.EffectsMute",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioEffectsMuteTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::SFX,-60.f);
    Environment.Audio->PlayCue(EPaxAudioCue::FireEnergy,TEXT("CombatShot"),1);
    Environment.Audio->PlayCue(EPaxAudioCue::ShieldImpact,TEXT("CombatImpact"),2);
    TestEqual(TEXT("Muting effects silences both firing and impacts without muting UI"),Environment.Emissions.Num(),0);
    TestTrue(TEXT("The separate interface bus remains available"),Environment.Audio->PlayCue(EPaxAudioCue::Selection,TEXT("Selection")));
    TestEqual(TEXT("The independent selection remains the only emitted cue"),Environment.Emissions.Num(),1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioShieldBreakTest,"Pax.Campaign.Feedback.Audio.ShieldBreak",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioShieldBreakTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    // A failed barrier is a result, not another deflection. It must not borrow the
    // shield-impact package that already answers every live shield hit.
    const FString ImpactPath=UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::ShieldImpact);
    const FString BreakPath=UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::ShieldBreak);
    TestFalse(TEXT("Shield failure is not the shield-impact cue"),BreakPath==ImpactPath);
    TestTrue(TEXT("Shield failure is not a hull impact"),
        BreakPath!=UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::HullImpact));
    if(!TestTrue(TEXT("The dedicated break cue is accepted"),
        Environment.Audio->PlayCue(EPaxAudioCue::ShieldBreak,TEXT("CombatShieldBreak"),7))) {return false;}
    if(!TestEqual(TEXT("One real break emits exactly one cue"),Environment.Emissions.Num(),1)) {return false;}
    const auto& Emission=Environment.Emissions[0];
    TestTrue(TEXT("The break uses its dedicated cue"),Emission.Cue==EPaxAudioCue::ShieldBreak);
    TestTrue(TEXT("The break lives on the combat effects bus"),Emission.Bus==EPaxAudioBus::SFX);
    TestEqual(TEXT("The break names its own studio package"),Emission.AssetPath,BreakPath);
    const FString Package=Emission.AssetPath.Left(Emission.AssetPath.Find(TEXT(".")));
    return TestTrue(TEXT("The break package is delivered"),FPackageName::DoesPackageExist(Package));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioBurstTest,"Pax.Campaign.Feedback.Audio.BoundedBurst",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioBurstTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    for(int32 Index=0;Index<512;++Index){Environment.Audio->PlayCue(EPaxAudioCue::FireEnergy,TEXT("Salvo"),Index);}
    TestTrue(TEXT("A large combat burst retains the existing bounded voice budget"),Environment.Emissions.Num()<=3);
    TestTrue(TEXT("At least one genuine cue survives the budget"),Environment.Emissions.Num()>0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioMixTest,"Pax.Campaign.Feedback.Audio.MixPriority",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioMixTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    auto* Audio = Environment.Audio.Get();
    Audio->SetTimeForTesting(10.);
    Audio->PlayCue(EPaxAudioCue::FireKinetic, TEXT("Shot"), 1);
    Audio->PlayCue(EPaxAudioCue::FireEnergy, TEXT("Shot"), 2);
    Audio->PlayCue(EPaxAudioCue::FirePlasma, TEXT("Shot"), 3);
    TestFalse(TEXT("A fourth equally urgent firing cue stays within the bus budget"),
        Audio->PlayCue(EPaxAudioCue::FireTorpedo, TEXT("Shot"), 4));
    TestTrue(TEXT("The important ship loss displaces one ordinary firing cue"),
        Audio->PlayCue(EPaxAudioCue::ShipExplosion, TEXT("ShipLoss"), 2));
    TestFalse(TEXT("The scene loops cannot take a one-shot dispatch slot"),
        Audio->PlayCue(EPaxAudioCue::CombatSpace));

    Audio->StopAll();
    Environment.Emissions.Reset();
    Audio->SetTimeForTesting(20.);
    Audio->PlayCue(EPaxAudioCue::FireKinetic, TEXT("Shot"), 1);
    Audio->SetTimeForTesting(20.3);
    Audio->PlayCue(EPaxAudioCue::FireKinetic, TEXT("Shot"), 1);
    if (TestEqual(TEXT("Separated repeated fire emits twice"), Environment.Emissions.Num(), 2))
    {
        const float First = Environment.Emissions[0].Pitch;
        const float Second = Environment.Emissions[1].Pitch;
        TestTrue(TEXT("Repeat variations remain intentionally subtle"),
            FMath::Abs(First - 1.f) < .05f && FMath::Abs(Second - 1.f) < .05f && First != Second);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioRequestedCoverageTest,
    "Pax.Campaign.Feedback.Audio.RequestedCoverage",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioRequestedCoverageTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    for (int32 Bus = 0; Bus < static_cast<int32>(EPaxAudioBus::Count); ++Bus)
    {
        Environment.Settings->SetAudioGainDb(static_cast<EPaxAudioBus>(Bus), 0.f);
    }
    const struct { const TCHAR* Label; EPaxAudioCue Cue; EPaxAudioBus Bus; } Cases[] = {
        {TEXT("Incoming shield hit"), EPaxAudioCue::IncomingShield, EPaxAudioBus::SFX},
        {TEXT("Incoming hull hit"), EPaxAudioCue::IncomingHull, EPaxAudioBus::SFX},
        {TEXT("Incoming critical hit"), EPaxAudioCue::IncomingCritical, EPaxAudioBus::SFX},
        {TEXT("Ship destruction"), EPaxAudioCue::ShipExplosion, EPaxAudioBus::SFX},
        {TEXT("Shield collapse"), EPaxAudioCue::ShieldBreak, EPaxAudioBus::SFX},
        {TEXT("Kinetic fire"), EPaxAudioCue::FireKinetic, EPaxAudioBus::SFX},
        {TEXT("Energy fire"), EPaxAudioCue::FireEnergy, EPaxAudioBus::SFX},
        {TEXT("Plasma fire"), EPaxAudioCue::FirePlasma, EPaxAudioBus::SFX},
        {TEXT("Torpedo fire"), EPaxAudioCue::FireTorpedo, EPaxAudioBus::SFX},
        {TEXT("Foreign shield hit"), EPaxAudioCue::ShieldImpact, EPaxAudioBus::SFX},
        {TEXT("Foreign hull hit"), EPaxAudioCue::HullImpact, EPaxAudioBus::SFX},
        {TEXT("Campaign victory"), EPaxAudioCue::Victory, EPaxAudioBus::Notifications},
        {TEXT("Campaign defeat"), EPaxAudioCue::Defeat, EPaxAudioBus::Notifications},
        {TEXT("Mission start"), EPaxAudioCue::BattleStart, EPaxAudioBus::Notifications},
        {TEXT("Round change"), EPaxAudioCue::RoundStart, EPaxAudioBus::Notifications},
        {TEXT("Menu hover"), EPaxAudioCue::Hover, EPaxAudioBus::UI},
        {TEXT("Menu confirm"), EPaxAudioCue::Confirm, EPaxAudioBus::UI},
        {TEXT("Menu back"), EPaxAudioCue::Close, EPaxAudioBus::UI},
    };
    TSet<FString> Paths;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Cases); ++Index)
    {
        const auto& Case = Cases[Index];
        Environment.Audio->StopAll();
        Environment.Emissions.Reset();
        Environment.Audio->SetTimeForTesting(200. + Index * 2.);
        if (!TestTrue(*FString::Printf(TEXT("%s is accepted by the real cue path"), Case.Label),
            Environment.Audio->PlayCue(Case.Cue, TEXT("RequestedCoverage"), Index))) { continue; }
        if (!TestEqual(*FString::Printf(TEXT("%s emits exactly one cue"), Case.Label),
            Environment.Emissions.Num(), 1)) { continue; }
        const auto& Emission = Environment.Emissions[0];
        TestTrue(*FString::Printf(TEXT("%s keeps its dedicated cue"), Case.Label),
            Emission.Cue == Case.Cue);
        TestTrue(*FString::Printf(TEXT("%s uses its declared bus"), Case.Label),
            Emission.Bus == Case.Bus);
        TestEqual(*FString::Printf(TEXT("%s names its authored asset"), Case.Label),
            Emission.AssetPath, UPaxGameAudioSubsystem::SoundPath(Case.Cue));
        const FString Package = Emission.AssetPath.Left(Emission.AssetPath.Find(TEXT(".")));
        TestTrue(*FString::Printf(TEXT("%s has a delivered package"), Case.Label),
            FPackageName::DoesPackageExist(Package));
        const float ExpectedGain = UPaxGameAudioSubsystem::DbToLinear(
            UPaxGameAudioSubsystem::CueTrimDb(Case.Cue))
            * UPaxGameAudioSubsystem::DbToLinear(
                UPaxGameAudioSubsystem::GetBusCalibration(Case.Bus).TrimDb);
        TestTrue(*FString::Printf(TEXT("%s uses its authored trim"), Case.Label),
            FMath::IsNearlyEqual(Emission.LinearGain, ExpectedGain, .000001f));
        TestTrue(*FString::Printf(TEXT("%s stays inside the linear headroom"), Case.Label),
            Emission.LinearGain > 0.f && Emission.LinearGain <= 1.f);
        TestTrue(*FString::Printf(TEXT("%s uses the declared mix group"), Case.Label),
            UPaxGameAudioSubsystem::CueBus(Case.Cue) == Case.Bus);
        Paths.Add(Emission.AssetPath);
    }
    TestEqual(TEXT("Every requested event owns a distinct delivered file"),
        Paths.Num(), static_cast<int32>(UE_ARRAY_COUNT(Cases)));
    TestTrue(TEXT("Incoming shield is not the watched shield-impact cue"),
        UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::IncomingShield)
        != UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::ShieldImpact));
    TestTrue(TEXT("Incoming hull is not the watched hull-impact cue"),
        UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::IncomingHull)
        != UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::HullImpact));
    TestTrue(TEXT("Incoming critical is not a remapped shield or hull cue"),
        UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::IncomingCritical)
        != UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::IncomingShield)
        && UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::IncomingCritical)
        != UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::IncomingHull));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioCombatAndReportCoverageTest,
    "Pax.Campaign.Feedback.Audio.CombatAndReportCoverage",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioCombatAndReportCoverageTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    const struct { const TCHAR* Label; EPaxAudioCue Cue; } Telemetry[] = {
        {TEXT("Shield recharge"), EPaxAudioCue::ShieldRecharge},
        {TEXT("Damage-over-time tick"), EPaxAudioCue::DotTick},
        {TEXT("Empty magazine"), EPaxAudioCue::EmptyMagazine},
        {TEXT("Crew loss"), EPaxAudioCue::CrewLoss},
        {TEXT("Morale swing"), EPaxAudioCue::MoraleShift},
        {TEXT("Clean miss"), EPaxAudioCue::Miss},
        {TEXT("Shield adaptation"), EPaxAudioCue::ShieldAdaptation},
        {TEXT("Low ammunition"), EPaxAudioCue::AmmoLow},
    };
    TSet<FString> Paths;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Telemetry); ++Index)
    {
        Environment.Audio->StopAll();
        Environment.Emissions.Reset();
        Environment.Audio->SetTimeForTesting(300. + Index * 2.);
        if (!TestTrue(*FString::Printf(TEXT("%s is accepted by the real cue path"), Telemetry[Index].Label),
            Environment.Audio->PlayCue(Telemetry[Index].Cue, TEXT("CombatTelemetry"), Index))) { continue; }
        if (!TestEqual(*FString::Printf(TEXT("%s emits exactly one cue"), Telemetry[Index].Label),
            Environment.Emissions.Num(), 1)) { continue; }
        const auto& Emission = Environment.Emissions[0];
        TestTrue(*FString::Printf(TEXT("%s keeps its dedicated cue"), Telemetry[Index].Label),
            Emission.Cue == Telemetry[Index].Cue);
        TestTrue(*FString::Printf(TEXT("%s uses the SFX bus"), Telemetry[Index].Label),
            Emission.Bus == EPaxAudioBus::SFX);
        const FString Package = Emission.AssetPath.Left(Emission.AssetPath.Find(TEXT(".")));
        TestTrue(*FString::Printf(TEXT("%s has a delivered package"), Telemetry[Index].Label),
            FPackageName::DoesPackageExist(Package));
        Paths.Add(Emission.AssetPath);
    }
    TestEqual(TEXT("Every combat telemetry transition owns a distinct delivered file"),
        Paths.Num(), static_cast<int32>(UE_ARRAY_COUNT(Telemetry)));

    Environment.Audio->StopAll();
    Environment.Emissions.Reset();
    Environment.Audio->SetTimeForTesting(330.);
    Environment.Audio->NotifyBattleOutcome(true, 7);
    if (TestEqual(TEXT("A real battle victory emits one outcome cue"), Environment.Emissions.Num(), 1))
    {
        TestTrue(TEXT("A battle victory uses its own SFX cue"),
            Environment.Emissions[0].Cue == EPaxAudioCue::BattleVictory
            && Environment.Emissions[0].Bus == EPaxAudioBus::SFX);
        Paths.Add(Environment.Emissions[0].AssetPath);
    }
    Environment.Audio->StopAll();
    Environment.Emissions.Reset();
    Environment.Audio->SetTimeForTesting(332.);
    Environment.Audio->NotifyBattleOutcome(false, 8);
    if (TestEqual(TEXT("A real battle defeat emits one outcome cue"), Environment.Emissions.Num(), 1))
    {
        TestTrue(TEXT("A battle defeat uses its own SFX cue"),
            Environment.Emissions[0].Cue == EPaxAudioCue::BattleDefeat
            && Environment.Emissions[0].Bus == EPaxAudioBus::SFX);
        Paths.Add(Environment.Emissions[0].AssetPath);
    }
    TestTrue(TEXT("Battle victory and defeat resolve to different files"),
        UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::BattleVictory)
        != UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::BattleDefeat));

    const EPaxReportInteraction Interactions[] = {EPaxReportInteraction::Open, EPaxReportInteraction::Page,
        EPaxReportInteraction::Reveal, EPaxReportInteraction::Close};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Interactions); ++Index)
    {
        Environment.Audio->StopAll();
        Environment.Emissions.Reset();
        Environment.Audio->SetTimeForTesting(340. + Index);
        Environment.Audio->NotifyReportInteraction(Interactions[Index], Index);
        if (!TestEqual(TEXT("Each report interaction emits one cue"), Environment.Emissions.Num(), 1)) { continue; }
        const auto& Emission = Environment.Emissions[0];
        TestTrue(TEXT("The report interaction uses its dedicated report cue"),
            Emission.Cue == UPaxGameAudioSubsystem::ReportCue(Interactions[Index]));
        TestTrue(TEXT("Every report interaction lives on the report bus"), Emission.Bus == EPaxAudioBus::Report);
        const FString Package = Emission.AssetPath.Left(Emission.AssetPath.Find(TEXT(".")));
        TestTrue(TEXT("The report interaction package is delivered"), FPackageName::DoesPackageExist(Package));
        Paths.Add(Emission.AssetPath);
    }
    TestEqual(TEXT("All fourteen combat and report cues deliver distinct files"),
        Paths.Num(), 14);
    TestFalse(TEXT("A report page cue is not a generic click"),
        UPaxGameAudioSubsystem::ReportCue(EPaxReportInteraction::Page) == EPaxAudioCue::Click);
    Environment.Audio->StopAll();
    Environment.Emissions.Reset();
    Environment.Audio->SetTimeForTesting(350.);
    Environment.Audio->NotifyClick(TEXT("ReportPage"));
    TestEqual(TEXT("Report actions do not double with the generic click"), Environment.Emissions.Num(), 0);

    Environment.Audio->StopAll();
    Environment.Emissions.Reset();
    Environment.Audio->SetTimeForTesting(360.);
    Environment.Audio->NotifyBattleOutcome(true, 9);
    if (TestEqual(TEXT("Victory outcome cue is accepted"), Environment.Emissions.Num(), 1))
    {
        TArray<FPaxAudioDuckCue> Running;
        Environment.Audio->GetRunningDuckCues(Running);
        if (TestEqual(TEXT("Victory owns one duck row"), Running.Num(), 1))
        {
            TestEqual(TEXT("Victory ducks the music bed deeply"), Running[0].DuckTo, .35f);
            TestEqual(TEXT("Victory carries its long authored duck window"), Running[0].DuckSeconds, .70);
        }
    }
    Environment.Audio->StopAll();
    Environment.Emissions.Reset();
    Environment.Audio->SetTimeForTesting(362.);
    Environment.Audio->NotifyReportInteraction(EPaxReportInteraction::Open, 1);
    TArray<FPaxAudioDuckCue> ReportRunning;
    Environment.Audio->GetRunningDuckCues(ReportRunning);
    if (TestEqual(TEXT("Report open owns one duck row"), ReportRunning.Num(), 1))
    {
        TestEqual(TEXT("Report open leaves most of the bed intact"), ReportRunning[0].DuckTo, .72f);
        TestEqual(TEXT("Report open carries its short duck window"), ReportRunning[0].DuckSeconds, .28);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioMasterMuteTest,
    "Pax.Campaign.Feedback.Audio.MasterMute",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioMasterMuteTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::Master, -60.f);
    for (int32 Bus = 0; Bus < static_cast<int32>(EPaxAudioBus::Count); ++Bus)
    {
        if (static_cast<EPaxAudioBus>(Bus) != EPaxAudioBus::Master)
        { Environment.Settings->SetAudioGainDb(static_cast<EPaxAudioBus>(Bus), 0.f); }
    }
    for (int32 Index = 0; Index < static_cast<int32>(EPaxAudioCue::Count); ++Index)
    {
        const auto Cue = static_cast<EPaxAudioCue>(Index);
        Environment.Audio->StopAll();
        Environment.Emissions.Reset();
        Environment.Audio->SetTimeForTesting(400. + Index * 2.);
        TestFalse(*FString::Printf(TEXT("Master mute rejects %s"), *UPaxGameAudioSubsystem::CueName(Cue)),
            Environment.Audio->PlayCue(Cue, TEXT("MasterMute"), Index));
        TestEqual(*FString::Printf(TEXT("Master mute emits no %s"), *UPaxGameAudioSubsystem::CueName(Cue)),
            Environment.Emissions.Num(), 0);
    }
    Environment.Audio->StopAll();
    Environment.Emissions.Reset();
    TestFalse(TEXT("An invalid sentinel cue is rejected without an asset request"),
        Environment.Audio->PlayCue(EPaxAudioCue::Count, TEXT("InvalidCue"), 1));
    TestEqual(TEXT("An invalid cue emits nothing"), Environment.Emissions.Num(), 0);
    TestTrue(TEXT("An invalid cue has no authored name or path"),
        UPaxGameAudioSubsystem::CueName(EPaxAudioCue::Count).IsEmpty()
        && UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::Count).IsEmpty());
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::Master, 0.f);
    Environment.Audio->SetTimeForTesting(500.);
    TestTrue(TEXT("Restoring master unmutes the incoming shield cue"),
        Environment.Audio->PlayCue(EPaxAudioCue::IncomingShield, TEXT("Restored"), 1));
    TestEqual(TEXT("Restored master emits exactly the requested cue"), Environment.Emissions.Num(), 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioBattleStartRoutingTest,
    "Pax.Campaign.Feedback.Audio.BattleStartRouting",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioBattleStartRoutingTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    FPaxCampaignState State;
    State.PlayerEmpireId = 0;
    FPaxCampaignBattle Battle;
    Battle.Id = 7;
    Battle.ShipIds = {11};
    State.Battles.push_back(Battle);
    FPaxCampaignShip Ship;
    Ship.Id = 11;
    Ship.OwnerEmpireId = 0;
    State.Ships.push_back(Ship);
    FPaxCampaignEvent Event;
    Event.Sequence = 1;
    Event.Kind = EPaxCampaignEventKind::BattleStarted;
    Event.EmpireId = 1;
    Event.EntityId = 7;
    State.Events.push_back(Event);
    Environment.Audio->ObserveEvents(State, 0);
    if (TestEqual(TEXT("A foreign battle containing the player emits one mission-start cue"),
        Environment.Emissions.Num(), 1))
    {
        TestTrue(TEXT("The runtime event selects the mission-start cue"),
            Environment.Emissions[0].Cue == EPaxAudioCue::BattleStart);
        TestTrue(TEXT("The mission-start cue uses the notification bus"),
            Environment.Emissions[0].Bus == EPaxAudioBus::Notifications);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioIncomingDuckTest,
    "Pax.Campaign.Feedback.Audio.IncomingCriticalDuck",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioIncomingDuckTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::Master, 0.f);
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::SFX, 0.f);
    Environment.Audio->SetTimeForTesting(600.);
    if (!TestTrue(TEXT("The critical incoming cue is accepted"),
        Environment.Audio->PlayCue(EPaxAudioCue::IncomingCritical, TEXT("CombatImpact"), 77))) { return false; }
    TArray<FPaxAudioDuckCue> Running;
    Environment.Audio->GetRunningDuckCues(Running);
    if (TestEqual(TEXT("The critical impact owns one running cue row"), Running.Num(), 1))
    {
        TestTrue(TEXT("The running row is the critical incoming cue"),
            Running[0].Cue == EPaxAudioCue::IncomingCritical);
        TestEqual(TEXT("The critical row carries its authored duck target"), Running[0].DuckTo, .40f);
        TestEqual(TEXT("The critical row carries its authored duck window"), Running[0].DuckSeconds, .42);
    }
    const auto Duck = UPaxGameAudioSubsystem::DecideBedDuck(Running, 600.);
    TestEqual(TEXT("The critical incoming hit ducks the bed"), Duck.Target, .40f);
    TestTrue(TEXT("The critical duck window ends after 0.42 seconds"),
        FMath::IsNearlyEqual(Duck.Until, 600.42, 1.e-6));
    const auto Restored = UPaxGameAudioSubsystem::DecideBedDuck(Running, 600.43);
    TestEqual(TEXT("The bed returns to unity after the critical window"), Restored.Target, 1.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioConductorOrderTest,
    "Pax.Campaign.Feedback.Audio.ConductorOrder",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioConductorOrderTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    for(int32 Bus=0;Bus<static_cast<int32>(EPaxAudioBus::Count);++Bus)
    {
        Environment.Settings->SetAudioGainDb(static_cast<EPaxAudioBus>(Bus),0.f);
    }
    auto* Audio=Environment.Audio.Get();
    Audio->SetTimeForTesting(100.);
    Audio->BeginCombatAudioBatch();
    Audio->SubmitCombatCue(EPaxAudioCue::ShieldRecharge,TEXT("BatchTelemetry"),1);
    Audio->SubmitCombatCue(EPaxAudioCue::FireKinetic,TEXT("BatchFire"),2);
    Audio->SubmitCombatCue(EPaxAudioCue::IncomingCritical,TEXT("BatchDanger"),3);
    Audio->SubmitCombatCue(EPaxAudioCue::ShipExplosion,TEXT("BatchDanger"),4);
    Audio->SubmitCombatCue(EPaxAudioCue::DotTick,TEXT("BatchTelemetry"),5);
    Audio->EndCombatAudioBatch();

    TArray<FPaxCombatAudioDecision> Decisions;
    Audio->GetConductorDecisions(Decisions);
    if(!TestEqual(TEXT("Every batched request gets one visible conductor decision"),Decisions.Num(),5)){return false;}
    TestTrue(TEXT("The head event is guaranteed"),Decisions[0].bGuaranteed);
    TestTrue(TEXT("The guaranteed head is already playing at the tick"),Decisions[0].bPlayed);
    for(int32 Index=0;Index<Decisions.Num();++Index)
    {
        if(Index>0)
        {
            TestTrue(TEXT("Decisions are ordered by descending event priority"),
                static_cast<uint8>(Decisions[Index-1].Priority)>=static_cast<uint8>(Decisions[Index].Priority));
            const double Offset=Decisions[Index].ScheduledAt-Decisions[Index].RequestedAt;
            TestTrue(TEXT("Subordinate cues are staggered by at least 40 ms"),Offset>=.0399);
            TestTrue(TEXT("Subordinate cues never wait more than 120 ms"),Offset<=.1201);
        }
    }
    Audio->PumpCombatAudioQueueForTesting(100.04);
    Audio->PumpCombatAudioQueueForTesting(100.06);
    Audio->PumpCombatAudioQueueForTesting(100.08);
    Audio->PumpCombatAudioQueueForTesting(100.10);
    Audio->GetConductorDecisions(Decisions);
    int32 CriticalPlayed=0;
    for(const FPaxCombatAudioDecision& Decision:Decisions)
    {
        if(Decision.bCritical)
        {
            TestTrue(TEXT("A critical event is never left without a cue"),Decision.bPlayed);
            ++CriticalPlayed;
        }
    }
    TestEqual(TEXT("Both critical dangers received their cue"),CriticalPlayed,2);
    TestEqual(TEXT("No critical dropout is counted"),Audio->GetConductorMetrics().CriticalDropouts,0);
    TestTrue(TEXT("The global density cap was respected"),Audio->GetConductorMetrics().PeakGlobalDensity<=14);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioConductorDensityTest,
    "Pax.Campaign.Feedback.Audio.ConductorDensity",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioConductorDensityTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    for(int32 Bus=0;Bus<static_cast<int32>(EPaxAudioBus::Count);++Bus)
    {
        Environment.Settings->SetAudioGainDb(static_cast<EPaxAudioBus>(Bus),0.f);
    }
    auto* Audio=Environment.Audio.Get();
    Audio->SetTimeForTesting(200.);
    Audio->BeginCombatAudioBatch();
    for(int32 Index=0;Index<20;++Index)
    {
        Audio->SubmitCombatCue(EPaxAudioCue::FireKinetic,TEXT("DensitySalvo"),Index);
    }
    Audio->EndCombatAudioBatch();
    for(int32 Step=0;Step<=150;++Step){Audio->PumpCombatAudioQueueForTesting(200.+Step*.01);}
    const FPaxAudioConductorMetrics& Metrics=Audio->GetConductorMetrics();
    TestTrue(TEXT("A salvo cannot exceed the per-family density cap"),
        Metrics.PeakFamilyDensity[static_cast<int32>(EPaxCombatAudioFamily::WeaponFire)]<=8);
    TestTrue(TEXT("A salvo cannot exceed the global density cap"),Metrics.PeakGlobalDensity<=14);
    TestTrue(TEXT("Overflow is reported instead of silently disappearing"),Metrics.Dropped>0);
    TestEqual(TEXT("Dropping ordinary salvo overflow never creates a critical dropout"),Metrics.CriticalDropouts,0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioCriticalReserveTest,
    "Pax.Campaign.Feedback.Audio.CriticalReserveAndDisplacement",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioCriticalReserveTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    for(int32 Bus=0;Bus<static_cast<int32>(EPaxAudioBus::Count);++Bus)
    {
        Environment.Settings->SetAudioGainDb(static_cast<EPaxAudioBus>(Bus),0.f);
    }
    auto* Audio=Environment.Audio.Get();
    Audio->SetTimeForTesting(300.);
    for(int32 Index=0;Index<3;++Index){Audio->PlayCue(EPaxAudioCue::FireKinetic,TEXT("ReserveFill"),Index);}
    Audio->SubmitCombatCue(EPaxAudioCue::IncomingCritical,TEXT("ReserveCritical"),99);
    TArray<FPaxCombatAudioDecision> Decisions;
    Audio->GetConductorDecisions(Decisions);
    if(!TestTrue(TEXT("The critical event produced a conductor decision"),Decisions.Num()>0)){return false;}
    TestTrue(TEXT("A guaranteed critical cue gets the reserved voice instead of being dropped"),Decisions.Last().bPlayed);
    TestEqual(TEXT("A reserved critical cue does not count as a dropout"),Audio->GetConductorMetrics().CriticalDropouts,0);

    FCombatAudioEnvironment Saturated;
    for(int32 Bus=0;Bus<static_cast<int32>(EPaxAudioBus::Count);++Bus)
    {
        Saturated.Settings->SetAudioGainDb(static_cast<EPaxAudioBus>(Bus),0.f);
    }
    Saturated.Audio->SetTimeForTesting(400.);
    const EPaxAudioCue Fill[]={EPaxAudioCue::FireKinetic,EPaxAudioCue::FireEnergy,EPaxAudioCue::FirePlasma};
    for(int32 Index=0;Index<UE_ARRAY_COUNT(Fill);++Index){Saturated.Audio->PlayCue(Fill[Index],TEXT("DisplaceFill"),Index);}
    Saturated.Audio->BeginCombatAudioBatch();
    Saturated.Audio->SubmitCombatCue(EPaxAudioCue::IncomingCritical,TEXT("DisplaceHead"),998);
    Saturated.Audio->SubmitCombatCue(EPaxAudioCue::IncomingShield,TEXT("DisplaceOwnHit"),999);
    Saturated.Audio->EndCombatAudioBatch();
    Saturated.Audio->PumpCombatAudioQueueForTesting(400.04);
    Saturated.Audio->GetConductorDecisions(Decisions);
    if(!TestTrue(TEXT("The own hit produced a conductor decision"),Decisions.Num()>0)){return false;}
    const FPaxCombatAudioDecision& Last=Decisions.Last();
    TestTrue(TEXT("An own hit is allowed to displace a less important weapon voice"),Last.bPlayed);
    TestTrue(TEXT("The displacement names the sacrificed cue"),Last.bDisplacedExisting);
    TestTrue(TEXT("The replacement is a lower-priority weapon cue"),
        Last.ReplacedCue==EPaxAudioCue::FireKinetic);
    TestTrue(TEXT("The replacement reason is exposed for diagnostics"),!Last.Reason.IsEmpty());
    TestEqual(TEXT("Displacement never creates a critical dropout"),Saturated.Audio->GetConductorMetrics().CriticalDropouts,0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioCalibrationTest,
    "Pax.Campaign.Feedback.Audio.BusCalibrationAndDucking",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioCalibrationTest::RunTest(const FString&)
{
    for(int32 Bus=0;Bus<static_cast<int32>(EPaxAudioBus::Count);++Bus)
    {
        const auto& Calibration=UPaxGameAudioSubsystem::GetBusCalibration(static_cast<EPaxAudioBus>(Bus));
        TestTrue(TEXT("Every bus has a loudness window"),Calibration.LoudnessMinDb<Calibration.LoudnessMaxDb);
        TestTrue(TEXT("Every bus leaves true-peak headroom"),Calibration.PeakCeilingDb<0.f);
        TestTrue(TEXT("Every bus carries an authored name"),FCString::Strlen(Calibration.Name)>0);
        TestTrue(TEXT("Every bus carries a documented trim"),FMath::IsFinite(Calibration.TrimDb));
    }
    const auto& Report=UPaxGameAudioSubsystem::GetBusCalibration(EPaxAudioBus::Report);
    TestEqual(TEXT("Report is its own calibrated bus"),FString(Report.Name),FString(TEXT("Report")));
    TestTrue(TEXT("Report stays below the SFX and master ceilings"),Report.PeakCeilingDb<=-3.f);

    FPaxAudioDuckEnvelope Envelope;
    const float Attack=Envelope.Step(.35f,.01f,.06f,.32f);
    const float Later=Envelope.Step(.35f,.01f,.06f,.32f);
    const float Recovered=Envelope.Step(1.f,.01f,.06f,.32f);
    TestTrue(TEXT("Ducking starts moving immediately on attack"),Attack>.35f&&Attack<1.f);
    TestTrue(TEXT("Attack is a curve, not an instant target"),Later<Attack&&Later>.35f);
    TestTrue(TEXT("Release moves back toward unity"),Recovered>Later&&Recovered<=1.f);

    const TCHAR* Paths[]={
        TEXT("/Game/Pax/Audio/Mix/SM_PaxMaster.SM_PaxMaster"),
        TEXT("/Game/Pax/Audio/Mix/SM_PaxUI.SM_PaxUI"),
        TEXT("/Game/Pax/Audio/Mix/SM_PaxSFX.SM_PaxSFX"),
        TEXT("/Game/Pax/Audio/Mix/SM_PaxReport.SM_PaxReport"),
    };
    for(const TCHAR* Path:Paths)
    {
        USoundSubmix* Submix=LoadObject<USoundSubmix>(nullptr,Path);
        if(TestNotNull(FString::Printf(TEXT("Authored submix exists: %s"),Path),Submix))
        {
            TestTrue(TEXT("Authored submix carries at least one DSP effect"),Submix->SubmixEffectChain.Num()>0);
        }
    }
    USoundWave* Click=LoadObject<USoundWave>(nullptr,TEXT("/Game/Pax/Audio/Studio/S_Click.S_Click"));
    if(TestNotNull(TEXT("Click package is loadable"),Click))
    {
        TestNotNull(TEXT("Authored cue is routed to a bus submix"),Click->SoundSubmixObject.Get());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioEventCueTableTest,
    "Pax.Campaign.Feedback.Audio.EventCueTable",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioEventCueTableTest::RunTest(const FString&)
{
    const struct { EPaxCombatAudioEvent Event; EPaxAudioCue Cue; } Cases[] = {
        {EPaxCombatAudioEvent::WeaponFireKinetic, EPaxAudioCue::FireKinetic},
        {EPaxCombatAudioEvent::WeaponFireEnergy, EPaxAudioCue::FireEnergy},
        {EPaxCombatAudioEvent::WeaponFirePlasma, EPaxAudioCue::FirePlasma},
        {EPaxCombatAudioEvent::WeaponFireTorpedo, EPaxAudioCue::FireTorpedo},
        {EPaxCombatAudioEvent::HitShield, EPaxAudioCue::ShieldImpact},
        {EPaxCombatAudioEvent::HitHull, EPaxAudioCue::HullImpact},
        {EPaxCombatAudioEvent::Miss, EPaxAudioCue::Miss},
        {EPaxCombatAudioEvent::ShieldAdaptation, EPaxAudioCue::ShieldAdaptation},
        {EPaxCombatAudioEvent::ShieldBreak, EPaxAudioCue::ShieldBreak},
        {EPaxCombatAudioEvent::MoraleThreshold, EPaxAudioCue::MoraleShift},
        {EPaxCombatAudioEvent::CrewThreshold, EPaxAudioCue::CrewLoss},
        {EPaxCombatAudioEvent::AmmoLow, EPaxAudioCue::AmmoLow},
        {EPaxCombatAudioEvent::AmmoEmpty, EPaxAudioCue::EmptyMagazine},
        {EPaxCombatAudioEvent::ShipDestroyed, EPaxAudioCue::ShipExplosion},
        {EPaxCombatAudioEvent::BattleVictory, EPaxAudioCue::BattleVictory},
        {EPaxCombatAudioEvent::BattleDefeat, EPaxAudioCue::BattleDefeat},
        {EPaxCombatAudioEvent::CampaignVictory, EPaxAudioCue::Victory},
        {EPaxCombatAudioEvent::CampaignDefeat, EPaxAudioCue::Defeat},
        {EPaxCombatAudioEvent::IncomingHitShield, EPaxAudioCue::IncomingShield},
        {EPaxCombatAudioEvent::IncomingHitHull, EPaxAudioCue::IncomingHull},
        {EPaxCombatAudioEvent::IncomingHitCritical, EPaxAudioCue::IncomingCritical},
        {EPaxCombatAudioEvent::UiSelection, EPaxAudioCue::Selection},
        {EPaxCombatAudioEvent::UiOrderAccepted, EPaxAudioCue::OrderAccepted},
        {EPaxCombatAudioEvent::UiOrderRejected, EPaxAudioCue::OrderRejected},
    };
    TSet<EPaxAudioCue> Distinct;
    for (const auto& Case : Cases)
    {
        TestTrue(*FString::Printf(TEXT("%s maps to its declared cue"),
            UPaxGameAudioSubsystem::CombatEventName(Case.Event)),
            UPaxGameAudioSubsystem::CueForCombatEvent(Case.Event) == Case.Cue);
        TestTrue(*FString::Printf(TEXT("%s has a readable event name"),
            UPaxGameAudioSubsystem::CombatEventName(Case.Event)),
            FCString::Strlen(UPaxGameAudioSubsystem::CombatEventName(Case.Event)) > 0
            && FCString::Strcmp(UPaxGameAudioSubsystem::CombatEventName(Case.Event), TEXT("Unknown")) != 0);
        const FString Path = UPaxGameAudioSubsystem::SoundPath(Case.Cue);
        TestTrue(*FString::Printf(TEXT("%s names a delivered studio asset"),
            UPaxGameAudioSubsystem::CombatEventName(Case.Event)), Path.Contains(TEXT("/Audio/Studio/")));
        TestTrue(*FString::Printf(TEXT("%s has a package"),
            UPaxGameAudioSubsystem::CombatEventName(Case.Event)),
            FPackageName::DoesPackageExist(Path.Left(Path.Find(TEXT(".")))));
        Distinct.Add(Case.Cue);
    }
    TestEqual(TEXT("Every requested combat/UI event owns a distinct cue"), Distinct.Num(),
        static_cast<int32>(UE_ARRAY_COUNT(Cases)));
    TestEqual(TEXT("An invalid event has no cue"),
        UPaxGameAudioSubsystem::CueForCombatEvent(EPaxCombatAudioEvent::Count), EPaxAudioCue::Count);
    TestTrue(TEXT("The weapon-family selector uses the kinetic cue"),
        UPaxGameAudioSubsystem::CueForCombatEvent(UPaxGameAudioSubsystem::WeaponFireEvent(
            EPaxSharedCombatKind::Kinetic)) == EPaxAudioCue::FireKinetic);
    TestTrue(TEXT("The weapon-family selector uses the torpedo cue"),
        UPaxGameAudioSubsystem::CueForCombatEvent(UPaxGameAudioSubsystem::WeaponFireEvent(
            EPaxSharedCombatKind::Torpedo)) == EPaxAudioCue::FireTorpedo);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatAudioBatchDedupeTest,
    "Pax.Campaign.Feedback.Audio.ConductorDedupe",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatAudioBatchDedupeTest::RunTest(const FString&)
{
    FCombatAudioEnvironment Environment;
    for (int32 Bus = 0; Bus < static_cast<int32>(EPaxAudioBus::Count); ++Bus)
    {
        Environment.Settings->SetAudioGainDb(static_cast<EPaxAudioBus>(Bus), 0.f);
    }
    auto* Audio = Environment.Audio.Get();
    Audio->SetTimeForTesting(700.);
    Audio->BeginCombatAudioBatch();
    Audio->SubmitCombatCue(EPaxAudioCue::FireKinetic, TEXT("CombatFire"), 11);
    Audio->SubmitCombatCue(EPaxAudioCue::FireKinetic, TEXT("CombatFire"), 11);
    Audio->SubmitCombatCue(EPaxAudioCue::FireKinetic, TEXT("CombatFire"), 12);
    Audio->SubmitCombatCue(EPaxAudioCue::ShieldImpact, TEXT("CombatImpact"), 21);
    Audio->SubmitCombatCue(EPaxAudioCue::ShieldImpact, TEXT("CombatImpact"), 21);
    Audio->EndCombatAudioBatch();

    TArray<FPaxCombatAudioDecision> Decisions;
    Audio->GetConductorDecisions(Decisions);
    const FPaxAudioConductorMetrics& Metrics = Audio->GetConductorMetrics();
    TestEqual(TEXT("Only distinct cue/action/ship requests reach the conductor"), Decisions.Num(), 3);
    TestEqual(TEXT("The duplicate requests are reported, not silently lost"), Metrics.Deduplicated, 2);
    TestEqual(TEXT("Different ships keep their own request"), Metrics.Requested, 3);
    TestTrue(TEXT("The first request still owns the guaranteed head"), Decisions[0].bGuaranteed);
    return true;
}
