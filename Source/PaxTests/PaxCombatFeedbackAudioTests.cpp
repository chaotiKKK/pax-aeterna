#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxUiTestSettings.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"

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
