#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxGameUserSettings.h"
#include "PaxCampaignSubsystem.h"
#include "FPaxCampaign.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Layout/Geometry.h"
#include "UObject/StrongObjectPtr.h"
#include "Engine/Engine.h"
#include "PaxUiTestSettings.h"
#include "PaxAppShellWidget.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxShellActionButton.h"
#include "Sound/SoundWave.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/Guid.h"
#include <limits>

namespace
{
    struct FScopedAudioTestSettings
    {
        TStrongObjectPtr<UGameUserSettings> Previous;
        TStrongObjectPtr<UPaxUiTestSettings> Settings;
        FScopedAudioTestSettings():Previous(GEngine?UGameUserSettings::GetGameUserSettings():nullptr),Settings(NewObject<UPaxUiTestSettings>())
        {
            Settings->SetToDefaults();Settings->IsolatedFile=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("QualityUpgrade")/(TEXT("audio-settings-")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".ini")));
            if(GEngine){GEngine->GameUserSettings=Settings.Get();}
        }
        ~FScopedAudioTestSettings()
        {
            if(GEngine){GEngine->GameUserSettings=Previous.Get();}
            IFileManager::Get().Delete(*Settings->IsolatedFile,false,true);
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAudioBudgetTest,"Pax.Campaign.Audio.Budget",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxAudioBudgetTest::RunTest(const FString&)
{
    FScopedAudioTestSettings Environment;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxGameAudioSubsystem> Audio(NewObject<UPaxGameAudioSubsystem>(Instance.Get()));
    TArray<FPaxAudioEmission> Cues;Audio->SetCueSinkForTesting([&](const FPaxAudioEmission& Cue){Cues.Add(Cue);});Audio->SetTimeForTesting(10.);
    Audio->NotifyHover(TEXT("Route"),1);Audio->NotifyHover(TEXT("Route"),1);
    TestEqual(TEXT("Repeated hover on one actual action is debounced"),Cues.Num(),1);
    Audio->SetTimeForTesting(10.179);Audio->NotifyHover(TEXT("Route"),2);TestEqual(TEXT("Moving across a new control cannot bypass the hover rate limit"),Cues.Num(),1);
    Audio->SetTimeForTesting(10.181);Audio->NotifyHover(TEXT("Route"),2);TestEqual(TEXT("Hover becomes eligible after 180 milliseconds"),Cues.Num(),2);
    Audio->StopAll();Cues.Reset();Audio->SetTimeForTesting(20.);
    for(int32 Index=0;Index<100;++Index){Audio->NotifyClick(TEXT("Quality"),Index);}
    TestEqual(TEXT("One burst cannot allocate more than three UI voices"),Cues.Num(),3);
    Audio->StopAll();Cues.Reset();Audio->SetTimeForTesting(30.);Audio->NotifySelection();Audio->NotifySelection();
    TestEqual(TEXT("One RTS action cannot trigger a tone per selected ship"),Cues.Num(),1);
    const auto LogicalDiagnostics=Audio->GetRuntimeDiagnostics();
    TestTrue(TEXT("Runtime diagnostics explicitly identify a logical recording sink"),LogicalDiagnostics.bRecordingSink);
    TestEqual(TEXT("A recording sink cannot fabricate real playing AudioComponents"),LogicalDiagnostics.Voices.Num(),0);
    TestEqual(TEXT("A recording sink cannot fabricate loaded SoundWave metadata"),LogicalDiagnostics.Sounds.Num(),0);
    TestEqual(TEXT("Logical cue tests never load SoundWave assets"),Audio->GetLoadedSoundCount(),0);
    Audio->SetCueSinkForTesting({});Audio->StopAll();Audio->SetTimeForTesting(40.);
    TestFalse(TEXT("No world/audio device fails softly"),Audio->PlayCue(EPaxAudioCue::Click));
    TestEqual(TEXT("An unavailable device does not cause asset loads"),Audio->GetLoadedSoundCount(),0);
    TestFalse(TEXT("Clearing the recording sink is visible to Shipping-compatible diagnostics"),Audio->GetRuntimeDiagnostics().bRecordingSink);
    TestTrue(TEXT("Negative-six decibels is about half linear amplitude"),FMath::IsNearlyEqual(UPaxGameAudioSubsystem::DbToLinear(-6.f),.5011872f,.00001f));
    TestEqual(TEXT("Mute floor is exact silence"),UPaxGameAudioSubsystem::DbToLinear(-60.f),0.f);
    TestEqual(TEXT("Research uses the original studio cue"),UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::Research),FString(TEXT("/Game/Pax/Audio/Studio/S_Research.S_Research")));
    Audio->SetCueSinkForTesting([&](const FPaxAudioEmission& Cue){Cues.Add(Cue);});Cues.Reset();Audio->SetTimeForTesting(50.);
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::Master,-36.f);Environment.Settings->SetAudioGainDb(EPaxAudioBus::UI,-24.f);Audio->NotifyClick(TEXT("GainTest"));
    if(TestEqual(TEXT("Two quiet unmuted regulators still emit a cue"),Cues.Num(),1))
    {TestTrue(TEXT("Master and bus multiply linear gain without an accidental combined mute"),FMath::IsNearlyEqual(Cues[0].LinearGain,.001f,.0000001f));}
    Audio->StopAll();Cues.Reset();Audio->SetTimeForTesting(52.);Environment.Settings->SetAudioGainDb(EPaxAudioBus::UI,-60.f);Audio->NotifyClick(TEXT("GainTest"));
    TestEqual(TEXT("An individual regulator's mute floor remains exactly silent"),Cues.Num(),0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTitleCombatSoundAssetsTest,"Pax.Campaign.Audio.TitleCombatAssets",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxTitleCombatSoundAssetsTest::RunTest(const FString&)
{
    const TPair<EPaxAudioCue,float> Cues[]={
        {EPaxAudioCue::TitleDefenseLaser,.40f},
        {EPaxAudioCue::TitleRaiderLaser,.28f},
        {EPaxAudioCue::TitleHullRupture,1.50f},
    };
    for(const auto& CueInfo:Cues)
    {
        const FString Path=UPaxGameAudioSubsystem::SoundPath(CueInfo.Key);
        const auto* Sound=LoadObject<USoundWave>(nullptr,*Path);
        if(!TestNotNull(FString::Printf(TEXT("Title combat cue %s resolves to an imported SoundWave"),*Path),Sound))continue;
        TestTrue(FString::Printf(TEXT("Title combat cue %s has authored playback length"),*Path),Sound->GetDuration()>=CueInfo.Value);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiFocusCloseCueTest,"Pax.Campaign.Audio.UiFocusCloseCues",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxUiFocusCloseCueTest::RunTest(const FString&)
{
    FScopedAudioTestSettings Environment;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxGameAudioSubsystem> Audio(NewObject<UPaxGameAudioSubsystem>(Instance.Get()));
    TArray<FPaxAudioEmission> Cues;
    Audio->SetCueSinkForTesting([&](const FPaxAudioEmission& Cue){Cues.Add(Cue);});

    Audio->SetTimeForTesting(10.);
    Audio->NotifyHover(TEXT("Route"),1);
    Audio->NotifyHover(TEXT("Route"),1);
    TestEqual(TEXT("The hover rule still debounces the second hover"),Cues.Num(),1);
    // Focus is its own path: the same action and frame still produce the short tick
    // even though the hover rule above has just closed its 180 ms window.
    Audio->NotifyFocus(TEXT("Route"),1);
    if(TestEqual(TEXT("Focus is not blocked by the hover cursor rule"),Cues.Num(),2))
    {
        TestTrue(TEXT("Focus is delivered as its own cue"),Cues[1].Cue==EPaxAudioCue::Focus);
        TestEqual(TEXT("Focus resolves to its own short SoundWave"),Cues[1].AssetPath,
            UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::Focus));
    }
    TestTrue(TEXT("Focus has a dedicated asset"),
        UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::Focus).Contains(TEXT("S_Focus")));

    Cues.Reset();Audio->SetTimeForTesting(20.);
    Audio->NotifyClose(TEXT("Surface"),1);
    if(TestEqual(TEXT("A closing surface emits the close cue"),Cues.Num(),1))
    {
        TestTrue(TEXT("Close is delivered as its own cue"),Cues[0].Cue==EPaxAudioCue::Close);
        TestEqual(TEXT("Close resolves to its own back SoundWave"),Cues[0].AssetPath,
            UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::Close));
    }
    TestTrue(TEXT("Close has a dedicated asset"),
        UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::Close).Contains(TEXT("S_Close")));
    TestNotEqual(TEXT("Focus and close are not the same delivered file"),
        UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::Focus),
        UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::Close));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAudioEventCursorTest,"Pax.Campaign.Audio.SequenceReload",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxAudioEventCursorTest::RunTest(const FString&)
{
    FScopedAudioTestSettings Environment;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxGameAudioSubsystem> Audio(NewObject<UPaxGameAudioSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TArray<FPaxAudioEmission> Cues;Audio->SetCueSinkForTesting([&](const FPaxAudioEmission& Cue){Cues.Add(Cue);});Audio->SetTimeForTesting(10.);
    FPaxCampaignState State;State.bActive=true;State.NextEventSequence=2;
    State.Events.push_back({1,0,EPaxCampaignEventKind::ResearchCompleted,0,1,1});
    Audio->ObserveEvents(State,0);Audio->ObserveEvents(State,0);
    TestEqual(TEXT("A real event sequence produces one local notification"),Cues.Num(),1);
    TestEqual(TEXT("Audio owns an independent consumed-event cursor"),Audio->GetEventCursor(),uint64(1));
    Audio->StopAll();Audio->SetTimeForTesting(12.);State.NextEventSequence=4;
    State.Events.push_back({2,0,EPaxCampaignEventKind::BuildingCompleted,1,2,2});
    State.Events.push_back({3,0,EPaxCampaignEventKind::ShipCompleted,0,3,1});Audio->ObserveEvents(State,0);
    TestEqual(TEXT("Foreign completions are silent while local ship completion is audible"),Cues.Num(),2);
    Audio->ResetEventCursor(State);Audio->ObserveEvents(State,0);TestEqual(TEXT("Load/replacement does not replay historical notifications"),Cues.Num(),2);
    Audio->SetTimeForTesting(14.);Audio->ObserveEvents(State,0);TestEqual(TEXT("Old events stay silent after cooldown expiration"),Cues.Num(),2);
    Audio->MarkRemoteCommandPending();TestTrue(TEXT("First actual host result consumes its pending command"),Audio->ConfirmRemoteCommandResult(true));
    const int32 AfterAck=Cues.Num();Audio->SetTimeForTesting(16.);TestFalse(TEXT("A duplicate acknowledgement cannot play twice"),Audio->ConfirmRemoteCommandResult(true));
    TestEqual(TEXT("Duplicate host result emits no extra cue"),Cues.Num(),AfterAck);
    Audio->MarkRemoteCommandPending();Audio->SetTimeForTesting(18.);
    Session->ReceiveCommandResult(false,TEXT("Lokaler Wire-Fehler"));Audio->NotifyOrderResult(false);
    TestEqual(TEXT("The local facade rejection preserves its exact feedback"),Session->GetLastError(),FString(TEXT("Lokaler Wire-Fehler")));
    const int32 AfterLocalReject=Cues.Num();Audio->SetTimeForTesting(20.);
    TestTrue(TEXT("A local rejected action does not consume another command's pending host acknowledgement"),Audio->ConfirmRemoteCommandResult(true));
    TestEqual(TEXT("The later real host acknowledgement still produces its one result cue"),Cues.Num(),AfterLocalReject+1);
    TestFalse(TEXT("The consumed host acknowledgement cannot repeat"),Audio->ConfirmRemoteCommandResult(false));
    Audio->BindCampaign(Session.Get());Audio->NotifySelection();const int32 BeforeReplacement=Cues.Num();
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
    TestTrue(TEXT("Actual facade replacement starts a campaign"),Session->NewCampaign(Setup));
    TestEqual(TEXT("A real replacement starts audio at the end of its existing history"),Audio->GetEventCursor(),Session->GetCampaign()->GetState().NextEventSequence-1);
    TestEqual(TEXT("Replacement callbacks do not replay historical cues"),Cues.Num(),BeforeReplacement);
    Audio->NotifySelection();TestEqual(TEXT("Replacement also clears prior voice/debounce leases"),Cues.Num(),BeforeReplacement+1);
    Audio->BindCampaign(nullptr);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAudioArrivalTest,"Pax.Campaign.Audio.ArrivalCues",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxAudioArrivalTest::RunTest(const FString&)
{
    FScopedAudioTestSettings Environment;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxGameAudioSubsystem> Audio(NewObject<UPaxGameAudioSubsystem>(Instance.Get()));
    TArray<FPaxAudioEmission> Cues;
    Audio->SetCueSinkForTesting([&Cues](const FPaxAudioEmission& Cue) { Cues.Add(Cue); });
    Audio->SetTimeForTesting(1.);

    FPaxCampaignState State;
    auto& Ship = State.Ships.emplace_back();
    Ship.Id = 7;
    Ship.OwnerEmpireId = 0;
    Ship.Hull = 10;
    Ship.SystemId = 1;
    Audio->ObserveEvents(State, 0);
    State.Events.push_back({1, 1, EPaxCampaignEventKind::Arrived, 0, Ship.Id, Ship.SystemId});
    Audio->ObserveEvents(State, 0);

    Audio->SetTimeForTesting(10.);
    Ship.SystemId = 2;
    State.Events.push_back({2, 2, EPaxCampaignEventKind::Arrived, 0, Ship.Id, Ship.SystemId});
    Audio->ObserveEvents(State, 0);
    Audio->ObserveEvents(State, 0);
    if (TestEqual(TEXT("Local navigation and a system jump each emit one cue"), Cues.Num(), 2))
    {
        TestTrue(TEXT("Local arrival uses the quiet engine pulse"), Cues[0].Cue == EPaxAudioCue::EnginePulse);
        TestTrue(TEXT("Arrival in a different system uses the jump cue"), Cues[1].Cue == EPaxAudioCue::JumpTransit);
    }
    return true;
}

/**
 * The music bed is its own mix group: it is regulated independently of the combat and
 * interface effects, and the routing is visible on the same recording sink every cue
 * uses. Cue lengths and asset paths stay exactly as delivered.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAudioMusicBusTest,"Pax.Campaign.Audio.MusicBus",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxAudioMusicBusTest::RunTest(const FString&)
{
    FScopedAudioTestSettings Environment;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxGameAudioSubsystem> Audio(NewObject<UPaxGameAudioSubsystem>(Instance.Get()));
    TArray<FPaxAudioEmission> Cues;
    Audio->SetCueSinkForTesting([&Cues](const FPaxAudioEmission& Cue){Cues.Add(Cue);});
    Audio->SetTimeForTesting(1.);
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::Master,0.f);
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::Music,0.f);
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::SFX,0.f);

    // Beds report on the group their cue declares, through the existing cue sink.
    Audio->PublishBedCue(EPaxAudioCue::TitleSpace);
    Audio->PublishBedCue(EPaxAudioCue::QuietSpace);
    Audio->PublishBedCue(EPaxAudioCue::CombatSpace);
    if(TestEqual(TEXT("Every bed reports one logical mix entry"),Cues.Num(),3))
    {
        TestTrue(TEXT("The menu loop plays on its own music group"),Cues[0].Bus==EPaxAudioBus::Music);
        TestTrue(TEXT("Quiet ambience stays with the effects"),Cues[1].Bus==EPaxAudioBus::SFX);
        TestTrue(TEXT("Combat ambience stays with the effects"),Cues[2].Bus==EPaxAudioBus::SFX);
        TestEqual(TEXT("The music bed keeps its delivered asset path"),
            Cues[0].AssetPath,FString(TEXT("/Game/Pax/Audio/Studio/S_TitleSpace.S_TitleSpace")));
        TestTrue(TEXT("The music bed runs at its group's gain"),Cues[0].LinearGain>0.f);
        TestEqual(TEXT("The music bed still uses the delivered trim"),
            Cues[0].LinearGain,UPaxGameAudioSubsystem::DbToLinear(-8.f));
    }

    // Muting music may not touch the combat effects that share their own group.
    Cues.Reset();Audio->StopAll();Audio->SetTimeForTesting(10.);
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::Music,-60.f);
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::SFX,-12.f);
    Audio->PublishBedCue(EPaxAudioCue::TitleSpace);
    Audio->PlayCue(EPaxAudioCue::ShipExplosion,TEXT("Combat"),1);
    if(TestEqual(TEXT("A muted music group still reports its bed"),Cues.Num(),2))
    {
        TestEqual(TEXT("Muted music reports exact silence"),Cues[0].LinearGain,0.f);
        TestTrue(TEXT("Combat effects keep playing while music is muted"),
            Cues[1].Bus==EPaxAudioBus::SFX&&Cues[1].LinearGain>0.f);
    }

    // Muting the effects group may not touch the music bed.
    Cues.Reset();Audio->StopAll();Audio->SetTimeForTesting(20.);
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::Music,0.f);
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::SFX,-60.f);
    Audio->PublishBedCue(EPaxAudioCue::TitleSpace);
    const bool bCombatHeard=Audio->PlayCue(EPaxAudioCue::ShipExplosion,TEXT("CombatMuted"),2);
    if(TestEqual(TEXT("The music bed still reports while effects are muted"),Cues.Num(),1))
    {
        TestTrue(TEXT("Music survives a muted effects group"),
            Cues[0].Bus==EPaxAudioBus::Music&&Cues[0].LinearGain>0.f);
    }
    TestFalse(TEXT("A muted effects group silences only its own cues"),bCombatHeard);
    // The rerouting is a mix-table change only: nothing asked the asset layer for work.
    TestEqual(TEXT("Rerouting the bed loads no additional assets"),Audio->GetLoadedSoundCount(),0);
    return true;
}

/**
 * The bed duck is one side-effect-free decision over the running cue rows. The test
 * feeds the same snapshot and the same function RefreshAtmosphere uses, so the
 * asserted values and the runtime mix cannot drift into two implementations.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAudioMusicDuckTest,"Pax.Campaign.Audio.MusicDuck",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxAudioMusicDuckTest::RunTest(const FString&)
{
    FScopedAudioTestSettings Environment;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxGameAudioSubsystem> Audio(NewObject<UPaxGameAudioSubsystem>(Instance.Get()));
    TArray<FPaxAudioEmission> Cues;
    Audio->SetCueSinkForTesting([&Cues](const FPaxAudioEmission& Cue){Cues.Add(Cue);});
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::Master,0.f);
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::UI,0.f);
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::SFX,0.f);
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::Notifications,0.f);

    TArray<FPaxAudioDuckCue> Running;
    auto Snapshot=[&](double Time)
    {
        Audio->GetRunningDuckCues(Running);
        return UPaxGameAudioSubsystem::DecideBedDuck(Running,Time);
    };
    auto SameTime=[](double A,double B){return FMath::IsNearlyEqual(A,B,1.e-6);};

    Audio->SetTimeForTesting(1.);
    FPaxAudioDuckDecision Decision=Snapshot(1.);
    TestEqual(TEXT("No running cue leaves the bed at unity"),Decision.Target,1.f);
    TestEqual(TEXT("An idle decision carries the queried time as its inert window"),Decision.Until,1.);

    TestTrue(TEXT("ShipExplosion is accepted by the real cue path"),
        Audio->PlayCue(EPaxAudioCue::ShipExplosion,TEXT("Combat"),1));
    Audio->GetRunningDuckCues(Running);
    if(TestEqual(TEXT("The explosion is the one running cue row"),Running.Num(),1))
    {
        TestEqual(TEXT("The running explosion row carries the table duck target"),Running[0].DuckTo,.45f);
        TestEqual(TEXT("The running explosion row carries the short table window"),Running[0].DuckSeconds,.50);
    }
    Decision=Snapshot(1.);
    TestEqual(TEXT("ShipExplosion alone ducks the bed"),Decision.Target,.45f);
    TestTrue(TEXT("ShipExplosion alone reports its 0.50 s window"),SameTime(Decision.Until,1.5));
    Decision=Snapshot(1.49);
    TestEqual(TEXT("The explosion duck holds inside its window"),Decision.Target,.45f);
    TestTrue(TEXT("The explosion window does not move while it holds"),SameTime(Decision.Until,1.5));
    Decision=Snapshot(1.51);
    TestEqual(TEXT("The explosion window expires back to normal"),Decision.Target,1.f);
    TestEqual(TEXT("An expired decision is inert at the queried time"),Decision.Until,1.51);

    Audio->StopAll();Cues.Reset();Audio->SetTimeForTesting(10.);
    TestTrue(TEXT("JumpTransit is accepted by the real cue path"),
        Audio->PlayCue(EPaxAudioCue::JumpTransit,TEXT("Travel"),1));
    TestTrue(TEXT("The jump cue still reports the effects group"),Cues.Num()==1&&Cues[0].Bus==EPaxAudioBus::SFX);
    Audio->GetRunningDuckCues(Running);
    if(TestEqual(TEXT("The transit is the one running cue row"),Running.Num(),1))
    {
        TestEqual(TEXT("The running transit row carries the table duck target"),Running[0].DuckTo,.55f);
        TestEqual(TEXT("The running transit row carries the short table window"),Running[0].DuckSeconds,.70);
    }
    Decision=Snapshot(10.);
    TestEqual(TEXT("JumpTransit alone ducks the bed"),Decision.Target,.55f);
    TestTrue(TEXT("JumpTransit reports its 0.70 s window"),SameTime(Decision.Until,10.7));
    Decision=Snapshot(10.71);
    TestEqual(TEXT("The jump window expires back to normal"),Decision.Target,1.f);

    Audio->StopAll();Cues.Reset();Audio->SetTimeForTesting(20.);
    Audio->PlayCue(EPaxAudioCue::ShipExplosion,TEXT("Combat"),1);
    Audio->SetTimeForTesting(20.1);
    Audio->PlayCue(EPaxAudioCue::JumpTransit,TEXT("Travel"),2);
    Decision=Snapshot(20.2);
    TestEqual(TEXT("Overlapping impacts use the deepest duck"),Decision.Target,.45f);
    TestTrue(TEXT("The deeper explosion owns the winning window"),SameTime(Decision.Until,20.5));
    Decision=Snapshot(20.6);
    TestEqual(TEXT("The shallower transit takes over when the explosion window ends"),Decision.Target,.55f);
    TestTrue(TEXT("The remaining transit window ends at 20.80"),SameTime(Decision.Until,20.8));
    Decision=Snapshot(20.81);
    TestEqual(TEXT("The bed returns to normal when both overlap windows end"),Decision.Target,1.f);
    TestEqual(TEXT("The overlap decision is inert at the queried time"),Decision.Until,20.81);

    Audio->StopAll();Cues.Reset();Audio->SetTimeForTesting(30.);
    Audio->PlayCue(EPaxAudioCue::ShipExplosion,TEXT("Combat"),1);
    Audio->SetTimeForTesting(30.2);
    Audio->PlayCue(EPaxAudioCue::Research,TEXT("Research"),2);
    Decision=Snapshot(30.3);
    TestEqual(TEXT("A notification parallel to an explosion takes the deepest duck"),Decision.Target,.42f);
    TestTrue(TEXT("The notification owns the winning window"),SameTime(Decision.Until,31.05));
    Decision=Snapshot(30.6);
    TestEqual(TEXT("The notification keeps ducking after the explosion window"),Decision.Target,.42f);
    TestTrue(TEXT("The notification window survives the explosion window"),SameTime(Decision.Until,31.05));
    Decision=Snapshot(31.06);
    TestEqual(TEXT("The bed returns to normal after the notification window"),Decision.Target,1.f);
    TestEqual(TEXT("The notification decision is inert at the queried time"),Decision.Until,31.06);

    auto CheckNoDuck=[&](const TCHAR* Label,EPaxAudioCue Expected,double Time,auto&& Play)
    {
        Audio->StopAll();Cues.Reset();Audio->SetTimeForTesting(Time);
        Play();
        Audio->GetRunningDuckCues(Running);
        if(TestEqual(*FString::Printf(TEXT("%s reaches the shared running-cue snapshot"),Label),Running.Num(),1))
        {
            TestTrue(*FString::Printf(TEXT("%s is the row the test started"),Label),Running[0].Cue==Expected);
            TestEqual(*FString::Printf(TEXT("%s carries no duck row"),Label),Running[0].DuckTo,1.f);
        }
        const FPaxAudioDuckDecision NoDuck=Snapshot(Time+.1);
        TestEqual(*FString::Printf(TEXT("%s leaves the bed at unity"),Label),NoDuck.Target,1.f);
        TestEqual(*FString::Printf(TEXT("%s leaves an inert window"),Label),NoDuck.Until,Time+.1);
    };
    CheckNoDuck(TEXT("Hover"),EPaxAudioCue::Hover,40.,[&]{Audio->NotifyHover(TEXT("Route"),1);});
    CheckNoDuck(TEXT("Click"),EPaxAudioCue::Click,42.,[&]{Audio->NotifyClick(TEXT("Quality"));});
    CheckNoDuck(TEXT("FireKinetic"),EPaxAudioCue::FireKinetic,44.,[&]{Audio->PlayCue(EPaxAudioCue::FireKinetic,TEXT("Weapon"),1);});
    CheckNoDuck(TEXT("ShieldImpact"),EPaxAudioCue::ShieldImpact,46.,[&]{Audio->PlayCue(EPaxAudioCue::ShieldImpact,TEXT("Impact"),1);});
    CheckNoDuck(TEXT("HullImpact"),EPaxAudioCue::HullImpact,48.,[&]{Audio->PlayCue(EPaxAudioCue::HullImpact,TEXT("Impact"),2);});
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAudioSettingsTest,"Pax.Campaign.Audio.SettingsBounds",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxAudioSettingsTest::RunTest(const FString&)
{
    FScopedAudioTestSettings Environment;
    TStrongObjectPtr<UPaxGameUserSettings> Settings(NewObject<UPaxGameUserSettings>());Settings->SetToDefaults();
    for(int32 Index=0;Index<static_cast<int32>(EPaxAudioBus::Count);++Index)
    {
        const auto Bus=static_cast<EPaxAudioBus>(Index);
        Settings->SetAudioGainDb(Bus,8.f);TestEqual(TEXT("Positive gain is clamped to zero decibels"),Settings->GetAudioGainDb(Bus),0.f);
        Settings->SetAudioGainDb(Bus,-100.f);TestEqual(TEXT("Very low gain is clamped to the mute floor"),Settings->GetAudioGainDb(Bus),-60.f);
        Settings->SetAudioGainDb(Bus,-24.f);TestEqual(TEXT("Each logical bus retains its own configured decibel gain"),Settings->GetAudioGainDb(Bus),-24.f);
    }
    Settings->SetToDefaults();TestEqual(TEXT("Master leaves default headroom"),Settings->GetAudioGainDb(EPaxAudioBus::Master),-6.f);
    TestEqual(TEXT("UI defaults are quiet"),Settings->GetAudioGainDb(EPaxAudioBus::UI),-12.f);
    TestEqual(TEXT("Music defaults to the delivered bed level"),Settings->GetAudioGainDb(EPaxAudioBus::Music),-12.f);
    for(int32 Index=0;Index<static_cast<int32>(EPaxAudioBus::Count);++Index)
    {const auto Bus=static_cast<EPaxAudioBus>(Index);Settings->SetAudioGainDb(Bus,std::numeric_limits<float>::quiet_NaN());TestEqual(TEXT("Nonfinite user configuration is safely muted"),Settings->GetAudioGainDb(Bus),-60.f);}
    const float Saved[]={-6.f,-12.f,-18.f,-24.f,-30.f};
    for(int32 Bus=0;Bus<static_cast<int32>(EPaxAudioBus::Count);++Bus){Environment.Settings->SetAudioGainDb(static_cast<EPaxAudioBus>(Bus),Saved[Bus]);}
    Environment.Settings->SaveConfig(CPF_Config,*Environment.Settings->IsolatedFile);
    TStrongObjectPtr<UPaxUiTestSettings> Reloaded(NewObject<UPaxUiTestSettings>());Reloaded->SetToDefaults();Reloaded->LoadConfig(nullptr,*Environment.Settings->IsolatedFile);
    for(int32 Bus=0;Bus<static_cast<int32>(EPaxAudioBus::Count);++Bus){TestEqual(TEXT("Every audio bus level survives a real isolated config roundtrip"),Reloaded->GetAudioGainDb(static_cast<EPaxAudioBus>(Bus)),Saved[Bus]);}
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if(!TestNotNull(TEXT("Actual options for audio controls"),Shell.Get())){return false;}
    Shell->BindCampaign(Session.Get());Shell->ShowScreen(EPaxAppScreen::Options);
    for(int32 Bus=0;Bus<static_cast<int32>(EPaxAudioBus::Count);++Bus)
    {
        UPaxShellActionButton* Control=nullptr;TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for(UWidget* Widget:Widgets){auto* Button=Cast<UPaxShellActionButton>(Widget);if(Button&&Button->Action==TEXT("AudioVolume")&&Button->Id==Bus){Control=Button;break;}}
        if(!TestNotNull(TEXT("Each logical audio bus has a real options action"),Control)){return false;}
        const float Before=Environment.Settings->GetAudioGainDb(static_cast<EPaxAudioBus>(Bus));Control->OnClicked.Broadcast();
        TestTrue(TEXT("A real user action changes only its selected bus level"),Before!=Environment.Settings->GetAudioGainDb(static_cast<EPaxAudioBus>(Bus)));
    }
    TestEqual(TEXT("Every explicit volume action requested preference saving"),Environment.Settings->SaveCount,static_cast<int32>(EPaxAudioBus::Count));
    TestFalse(TEXT("Local audio options cannot create or mutate a campaign"),Session->HasActiveGame());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDecisionEventAudioTest,"Pax.Campaign.Audio.DecisionEvents",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxDecisionEventAudioTest::RunTest(const FString&)
{
    FScopedAudioTestSettings Environment;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxGameAudioSubsystem> Audio(NewObject<UPaxGameAudioSubsystem>(Instance.Get()));
    TArray<FPaxAudioEmission> Cues;
    Audio->SetCueSinkForTesting([&](const FPaxAudioEmission& Cue){Cues.Add(Cue);});
    Audio->SetTimeForTesting(10.);

    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    if (const auto* Race = FPaxCampaignCatalog::RacePreset(2)) { Setup.PlayerRace = *Race; }
    Setup.PhysicalWorldVersion = 1;
    Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1;
    Setup.SalvageVersion = 1;
    Setup.AstronomicalDaysPerSimSecondMillionths = FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths;
    Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = 1;
    Setup.EscortVersion = 1;
    Setup.CombatBalanceVersion = 1;
    Setup.FreePortVersion = 1;
    Setup.DecisionEventsVersion = 1;
    Setup.GalaxyFogOfWarVersion = 1;
    Setup.Seed = 7;
    Setup.SystemCount = 8;
    Setup.CampaignGoal = 0;
    Setup.AiDifficulty = 1;
    FPaxCampaign Game;
    if (!TestTrue(TEXT("The audio campaign starts"),Game.NewGame(Setup).Ok())) { return false; }
    if (!TestTrue(TEXT("The rival pauses for the audio sequence"),Game.SetEmpireAI(1,false).Ok())) { return false; }
    Game.AdvanceTicks(FPaxCampaign::FirstDecisionEventTickFor(7));
    const auto* Open = Game.FindOpenDecisionEvent();
    if (!TestNotNull(TEXT("The decision event opens for the audio check"),Open)) { return false; }

    Audio->ObserveEvents(Game.GetState(),0);
    if (TestEqual(TEXT("Opening a decision event emits exactly one cue"),Cues.Num(),1))
    {
        TestTrue(TEXT("DecisionEventOpened maps to the warning cue"),Cues[0].Cue==EPaxAudioCue::Warning);
        TestEqual(TEXT("The opened hint plays the warning asset"),Cues[0].AssetPath,UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::Warning));
    }

    Audio->SetTimeForTesting(20.);
    FPaxCampaignCommand Choice;
    Choice.Kind = EPaxCampaignCommandKind::DecisionEvent;
    Choice.EmpireId = 0;
    Choice.DefinitionId = Open->EventId;
    Choice.Revision = 1;
    if (!TestTrue(TEXT("The decision answer applies"),Game.ApplyCommand(Choice).Ok())) { return false; }
    TestNull(TEXT("The answer closes the open event"),Game.FindOpenDecisionEvent());
    Audio->ObserveEvents(Game.GetState(),0);
    if (TestEqual(TEXT("Answering a decision event emits exactly one cue"),Cues.Num(),2))
    {
        TestTrue(TEXT("DecisionEventResolved maps to the confirm cue"),Cues[1].Cue==EPaxAudioCue::Confirm);
        TestEqual(TEXT("The answered hint plays the confirm asset"),Cues[1].AssetPath,UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::Confirm));
    }
    const int32 CueCount = Cues.Num();
    Audio->SetTimeForTesting(30.);
    Audio->ObserveEvents(Game.GetState(),0);
    TestEqual(TEXT("Repeating the observation without new events emits no extra decision cue"),Cues.Num(),CueCount);

    const auto CountCue = [](const TArray<FPaxAudioEmission>& Emissions, EPaxAudioCue Cue)
    {
        int32 Count = 0;
        for (const FPaxAudioEmission& Emission : Emissions) { if (Emission.Cue == Cue) { ++Count; } }
        return Count;
    };
    const auto FindCue = [](const TArray<FPaxAudioEmission>& Emissions, EPaxAudioCue Cue) -> const FPaxAudioEmission*
    {
        for (const FPaxAudioEmission& Emission : Emissions) { if (Emission.Cue == Cue) { return &Emission; } }
        return nullptr;
    };

    // Real shell path: standalone game instance with the real campaign and audio subsystems,
    // the real empire panel and card. The warning from event opening must survive without
    // the removed direct UI call, opening the card must not repeat it, and the answer button
    // must emit the confirm cue exactly once.
    if (!TestNotNull(TEXT("Engine exists for the real shell audio path"), GEngine)) { return false; }
    {
        TStrongObjectPtr<UGameInstance> ShellInstance(NewObject<UGameInstance>(GEngine));
        UWorld* PreviousWorld = GWorld;
        ShellInstance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass(), TEXT("PaxDecisionEventAudioShell")));
        UWorld* World = ShellInstance->GetWorld();
        ON_SCOPE_EXIT
        {
            if (ShellInstance.IsValid()) { ShellInstance->Shutdown(); }
            if (World && GEngine) { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); }
            GWorld = PreviousWorld;
        };
        if (!TestNotNull(TEXT("The real shell path has a standalone world"), World)) { return false; }
        auto* Session = ShellInstance->GetSubsystem<UPaxCampaignSubsystem>();
        auto* ShellAudio = ShellInstance->GetSubsystem<UPaxGameAudioSubsystem>();
        if (!TestNotNull(TEXT("The shell path has the real campaign subsystem"), Session)
            || !TestNotNull(TEXT("The shell path has the real audio subsystem"), ShellAudio)) { return false; }
        TArray<FPaxAudioEmission> ShellCues;
        ShellAudio->SetCueSinkForTesting([&ShellCues](const FPaxAudioEmission& Cue) { ShellCues.Add(Cue); });
        ShellAudio->SetTimeForTesting(10.);
        ON_SCOPE_EXIT { ShellAudio->SetCueSinkForTesting({}); };
        TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(ShellInstance.Get(), UPaxAppShellWidget::StaticClass()));
        if (!TestNotNull(TEXT("The real campaign shell exists"), Shell.Get())) { return false; }
        Shell->BindCampaign(Session);
        const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
        SlateRoot->SlatePrepass(1.f);
        const FGeometry Layout = FGeometry::MakeRoot(FVector2D(1920, 1080), FSlateLayoutTransform());
        if (!TestTrue(TEXT("The real shell campaign starts"), Session->NewCampaign(Setup))) { return false; }
        Session->SetAutoPauseMaskForTesting(0);
        Session->SetSpeed(1);
        Shell->ShowScreen(EPaxAppScreen::Empire);
        Shell->Refresh();
        Shell->NativeTick(Layout, 0.f);
        TestTrue(TEXT("The shell resolves the real game-instance audio subsystem"),
            UPaxGameAudioSubsystem::Get(Shell.Get()) == ShellAudio);
        ShellCues.Reset();
        const uint64 ShellFirstTick = Session->GetCampaign()->GetState().NextDecisionEventTick;
        Session->AdvanceForTesting(static_cast<double>(ShellFirstTick) / 10.0 + 0.15);
        Shell->Refresh();
        Shell->NativeTick(Layout, 0.06f);
        auto* OpenButton = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("DecisionEventOpen")));
        if (!TestNotNull(TEXT("The empire panel shows its open-event button in the real shell"), OpenButton)
            || !TestTrue(TEXT("The real shell open-event button is enabled"), OpenButton->GetIsEnabled())) { return false; }
        TestEqual(TEXT("A new decision event emits exactly one warning cue before the card opens"),
            CountCue(ShellCues, EPaxAudioCue::Warning), 1);
        const FPaxAudioEmission* PanelWarning = FindCue(ShellCues, EPaxAudioCue::Warning);
        TestTrue(TEXT("The warning cue uses the warning asset with audible gain"),
            PanelWarning && PanelWarning->AssetPath == UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::Warning) && PanelWarning->LinearGain > 0.f);
        ShellAudio->SetTimeForTesting(10.5);
        OpenButton->OnClicked.Broadcast();
        ShellAudio->SetTimeForTesting(10.7);
        Shell->NativeTick(Layout, 0.06f);
        Shell->NativeTick(Layout, 0.06f);
        auto* ShellAnswer = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("DecisionEventOption1")));
        if (!TestNotNull(TEXT("The panel button opens the real decision card"), ShellAnswer)
            || !TestTrue(TEXT("The real shell answer button is enabled"), ShellAnswer->GetIsEnabled())) { return false; }
        TestEqual(TEXT("Opening the real shell card adds no second warning cue"),
            CountCue(ShellCues, EPaxAudioCue::Warning), 1);
        ShellAudio->SetTimeForTesting(20.);
        ShellAnswer->OnClicked.Broadcast();
        for (int32 Frame = 0; Frame < 12; ++Frame) { Shell->NativeTick(Layout, 0.06f); }
        TestNull(TEXT("The real shell answer closes the event"), Session->GetCampaign()->FindOpenDecisionEvent());
        TestEqual(TEXT("Answering in the real shell emits exactly one confirm cue"),
            CountCue(ShellCues, EPaxAudioCue::Confirm), 1);
        const FPaxAudioEmission* ShellConfirm = FindCue(ShellCues, EPaxAudioCue::Confirm);
        TestTrue(TEXT("The confirm cue uses the confirm asset with audible gain"),
            ShellConfirm && ShellConfirm->AssetPath == UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::Confirm) && ShellConfirm->LinearGain > 0.f);
        ShellAudio->SetTimeForTesting(22.);
        Shell->NativeTick(Layout, 0.06f);
        TestEqual(TEXT("Further shell ticks add no duplicate decision cue"),
            CountCue(ShellCues, EPaxAudioCue::Confirm), 1);
    }

    // Real LAN path: a standalone client world receives real host snapshots. The client
    // shell card opens from the snapshot and the resolved snapshot later closes it. The
    // client audio subsystem must emit the warning and confirm once each from ObserveEvents
    // even though the answer is applied on the host and observed after a delay.
    {
        TStrongObjectPtr<UGameInstance> ClientInstance(NewObject<UGameInstance>(GEngine));
        UWorld* PreviousWorld = GWorld;
        ClientInstance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass(), TEXT("PaxDecisionEventAudioLan")));
        UWorld* ClientWorld = ClientInstance->GetWorld();
        ON_SCOPE_EXIT
        {
            if (ClientInstance.IsValid()) { ClientInstance->Shutdown(); }
            if (ClientWorld && GEngine) { ClientWorld->DestroyWorld(false); GEngine->DestroyWorldContext(ClientWorld); }
            GWorld = PreviousWorld;
        };
        if (!TestNotNull(TEXT("The LAN audio path has a standalone client world"), ClientWorld)) { return false; }
        ClientWorld->WorldType = EWorldType::PIE;
        ClientWorld->SetPlayInEditorInitialNetMode(NM_Client);
        auto* Client = ClientInstance->GetSubsystem<UPaxCampaignSubsystem>();
        auto* ClientAudio = ClientInstance->GetSubsystem<UPaxGameAudioSubsystem>();
        if (!TestNotNull(TEXT("The LAN audio path has the real client campaign subsystem"), Client)
            || !TestNotNull(TEXT("The LAN audio path has the real client audio subsystem"), ClientAudio)
            || !TestTrue(TEXT("The LAN audio path is a network client"), Client->IsNetworkClient())) { return false; }
        TStrongObjectPtr<UGameInstance> HostInstance(NewObject<UGameInstance>(GetTransientPackage()));
        TStrongObjectPtr<UPaxCampaignSubsystem> Host(NewObject<UPaxCampaignSubsystem>(HostInstance.Get()));
        if (!TestTrue(TEXT("The LAN audio host campaign starts"), Host->NewCampaign(Setup))) { return false; }
        Host->SetAutoPauseMaskForTesting(0);
        Host->SetEmpireAIForTesting(1, false);
        const TArray<uint8> InitialSnapshot = Host->BuildNetworkSnapshot();
        if (!TestTrue(TEXT("The LAN host produces an initial snapshot"), !InitialSnapshot.IsEmpty())
            || !TestTrue(TEXT("The LAN client accepts the initial snapshot"), Client->ApplyNetworkSnapshot(InitialSnapshot))) { return false; }
        TArray<FPaxAudioEmission> ClientCues;
        ClientAudio->SetCueSinkForTesting([&ClientCues](const FPaxAudioEmission& Cue) { ClientCues.Add(Cue); });
        ClientAudio->SetTimeForTesting(10.);
        ON_SCOPE_EXIT { ClientAudio->SetCueSinkForTesting({}); };
        auto* ClientController = ClientWorld->SpawnActor<APaxGalaxyPlayerController>();
        if (!TestNotNull(TEXT("The LAN client has a real player controller"), ClientController)) { return false; }
        if (ClientWorld->GetFirstPlayerController() != ClientController) { ClientWorld->AddController(ClientController); }
        if (!TestTrue(TEXT("The LAN client world exposes its player controller"),
            ClientWorld->GetFirstPlayerController() == ClientController)) { return false; }
        TStrongObjectPtr<UPaxAppShellWidget> ClientShell(CreateWidget<UPaxAppShellWidget>(ClientInstance.Get(), UPaxAppShellWidget::StaticClass()));
        if (!TestNotNull(TEXT("The LAN client shell exists"), ClientShell.Get())) { return false; }
        ClientShell->BindCampaign(Client);
        const TSharedRef<SWidget> ClientSlate = ClientShell->TakeWidget();
        ClientSlate->SlatePrepass(1.f);
        const FGeometry ClientLayout = FGeometry::MakeRoot(FVector2D(1920, 1080), FSlateLayoutTransform());
        ClientShell->ShowScreen(EPaxAppScreen::Galaxy);
        ClientShell->Refresh();
        ClientShell->NativeTick(ClientLayout, 0.f);
        TestTrue(TEXT("The LAN client shell resolves the real audio subsystem"),
            UPaxGameAudioSubsystem::Get(ClientShell.Get()) == ClientAudio);
        ClientCues.Reset();
        const uint64 HostFirstTick = Host->GetCampaign()->GetState().NextDecisionEventTick;
        Host->AdvanceForTesting(static_cast<double>(HostFirstTick) / 10.0 + 0.15);
        if (!TestNotNull(TEXT("The host decision event opens for the LAN audio check"), Host->GetCampaign()->FindOpenDecisionEvent())) { return false; }
        const TArray<uint8> OpenSnapshot = Host->BuildNetworkSnapshot();
        if (!TestTrue(TEXT("The LAN host snapshot delivers the open event"), Client->ApplyNetworkSnapshot(OpenSnapshot))) { return false; }
        ClientAudio->SetTimeForTesting(10.5);
        for (int32 Frame = 0; Frame < 4; ++Frame) { ClientShell->NativeTick(ClientLayout, 0.06f); }
        auto* ClientAnswer = Cast<UPaxShellActionButton>(ClientShell->WidgetTree->FindWidget(TEXT("DecisionEventOption1")));
        if (!TestNotNull(TEXT("The LAN client shell opens the decision card from the snapshot"), ClientAnswer)
            || !TestTrue(TEXT("The LAN client answer button is enabled"), ClientAnswer->GetIsEnabled())) { return false; }
        TestEqual(TEXT("The LAN snapshot with the open event emits exactly one warning cue"),
            CountCue(ClientCues, EPaxAudioCue::Warning), 1);
        const FPaxAudioEmission* LanWarning = FindCue(ClientCues, EPaxAudioCue::Warning);
        TestTrue(TEXT("The LAN warning uses the warning asset with audible gain"),
            LanWarning && LanWarning->AssetPath == UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::Warning) && LanWarning->LinearGain > 0.f);
        // The client clicks its real answer button first. The command is only sent to the host;
        // the client must stay silent until the resolved host snapshot arrives after the confirm
        // family delay. An old direct UI confirm would now be audible as a second cue.
        ClientAudio->SetTimeForTesting(20.);
        ClientAnswer->OnClicked.Broadcast();
        ClientShell->NativeTick(ClientLayout, 0.06f);
        TestTrue(TEXT("The LAN client answer is pending at the host"), Client->IsCommandPending());
        if (!TestNotNull(TEXT("The LAN client event stays open until the host snapshot arrives"),
            Client->GetCampaign()->FindOpenDecisionEvent())) { return false; }
        TestEqual(TEXT("The LAN client answer click emits no confirm cue before the host snapshot"),
            CountCue(ClientCues, EPaxAudioCue::Confirm), 0);
        FPaxCampaignCommand HostChoice;
        HostChoice.Kind = EPaxCampaignCommandKind::DecisionEvent;
        HostChoice.EmpireId = 0;
        HostChoice.DefinitionId = 1;
        HostChoice.Revision = 1;
        if (!TestTrue(TEXT("The host applies the LAN client's decision answer"), Host->ApplyAuthorityCommand(HostChoice, 0).Ok())) { return false; }
        ClientAudio->SetTimeForTesting(20.5);
        const TArray<uint8> ResolvedSnapshot = Host->BuildNetworkSnapshot();
        if (!TestTrue(TEXT("The LAN client accepts the delayed resolved snapshot"), Client->ApplyNetworkSnapshot(ResolvedSnapshot))) { return false; }
        for (int32 Frame = 0; Frame < 12; ++Frame) { ClientShell->NativeTick(ClientLayout, 0.06f); }
        TestNull(TEXT("The resolved LAN snapshot closes the client event"), Client->GetCampaign()->FindOpenDecisionEvent());
        TestFalse(TEXT("The resolved LAN snapshot clears the pending client command"), Client->IsCommandPending());
        TestEqual(TEXT("The delayed LAN snapshot emits exactly one confirm cue"),
            CountCue(ClientCues, EPaxAudioCue::Confirm), 1);
        const FPaxAudioEmission* LanConfirm = FindCue(ClientCues, EPaxAudioCue::Confirm);
        TestTrue(TEXT("The LAN confirm uses the confirm asset with audible gain"),
            LanConfirm && LanConfirm->AssetPath == UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue::Confirm) && LanConfirm->LinearGain > 0.f);
        ClientAudio->SetTimeForTesting(22.);
        ClientShell->NativeTick(ClientLayout, 0.06f);
        TestEqual(TEXT("Further LAN shell ticks add no duplicate decision cue"),
            CountCue(ClientCues, EPaxAudioCue::Confirm), 1);
    }
    return true;
}
