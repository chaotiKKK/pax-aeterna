#include "Misc/AutomationTest.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxUiTestSettings.h"
#include "Sound/SoundWave.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
struct FAudioLayerEnvironment
{
    TStrongObjectPtr<UGameUserSettings> Previous;
    TStrongObjectPtr<UPaxUiTestSettings> Settings;
    TStrongObjectPtr<UGameInstance> Instance;
    TStrongObjectPtr<UPaxGameAudioSubsystem> Audio;
    TArray<FPaxAudioEmission> Emissions;

    FAudioLayerEnvironment()
        :Previous(GEngine?UGameUserSettings::GetGameUserSettings():nullptr)
        ,Settings(NewObject<UPaxUiTestSettings>())
        ,Instance(NewObject<UGameInstance>(GetTransientPackage()))
        ,Audio(NewObject<UPaxGameAudioSubsystem>(Instance.Get()))
    {
        Settings->SetToDefaults();
        Settings->IsolatedFile=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("QualityUpgrade")/
            (TEXT("audio-layer-")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".ini")));
        if(GEngine){GEngine->GameUserSettings=Settings.Get();}
        Audio->SetCueSinkForTesting([this](const FPaxAudioEmission& Cue){Emissions.Add(Cue);});
        Audio->SetTimeForTesting(10.);
    }
    ~FAudioLayerEnvironment()
    {
        Audio->SetCueSinkForTesting({});
        if(GEngine){GEngine->GameUserSettings=Previous.Get();}
        IFileManager::Get().Delete(*Settings->IsolatedFile,false,true);
    }
    void Reset(double Time){Audio->StopAll();Emissions.Reset();Audio->SetTimeForTesting(Time);}
};
}

/**
 * Every runtime cue must resolve to an actually loadable SoundWave package. This is
 * the engine-load half of the audio audit; Tools/ci/audio_audit.py independently
 * proves that the delivered source waveform is non-silent.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAudioCueRosterTest,"Pax.Campaign.Audio.CueRoster",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxAudioCueRosterTest::RunTest(const FString&)
{
    const int32 Count=static_cast<int32>(EPaxAudioCue::Count);
    if(!TestTrue(TEXT("The runtime exposes a complete cue roster"),Count>=49)){return false;}
    TSet<FString> Paths;
    for(int32 Index=0;Index<Count;++Index)
    {
        const auto Cue=static_cast<EPaxAudioCue>(Index);
        const FString Path=UPaxGameAudioSubsystem::SoundPath(Cue);
        const FString Package=Path.Left(Path.Find(TEXT(".")));
        if(!TestTrue(*FString::Printf(TEXT("%s has an authored package"),*Path),FPackageName::DoesPackageExist(Package))){continue;}
        USoundWave* Wave=LoadObject<USoundWave>(nullptr,*Path);
        if(!TestNotNull(*FString::Printf(TEXT("%s loads as a SoundWave"),*Path),Wave)){continue;}
        const float Duration=Wave->GetDuration();
        // Looping SoundWaves use the engine's indefinite-loop sentinel; their source
        // length is checked by Tools/ci/audio_audit.py against the authored manifest.
        const bool bValidDuration=FMath::IsFinite(Duration)&&Duration>0.f
            &&(Duration<=30.f||(Wave->bLooping&&FMath::IsNearlyEqual(Duration,10000.f,.01f)));
        TestTrue(*FString::Printf(TEXT("%s has a valid delivered duration (%.6f)"),*Path,Duration),bValidDuration);
        TestTrue(*FString::Printf(TEXT("%s is mono or stereo (%d)"),*Path,Wave->NumChannels),
            Wave->NumChannels==1||Wave->NumChannels==2);
        TestTrue(*FString::Printf(TEXT("%s runs at 48 kHz (%.1f)"),*Path,Wave->GetSampleRateForCurrentPlatform()),
            FMath::IsNearlyEqual(Wave->GetSampleRateForCurrentPlatform(),48000.f,.01f));
        Paths.Add(Path);
    }
    TestEqual(TEXT("Every cue index owns a distinct engine asset"),Paths.Num(),Count);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAudioInteractionCoverageTest,"Pax.Campaign.Audio.InteractionCoverage",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxAudioInteractionCoverageTest::RunTest(const FString&)
{
    FAudioLayerEnvironment Environment;
    const struct { const TCHAR* Label; EPaxAudioCue Cue; EPaxAudioBus Bus; } Cases[]={
        {TEXT("Confirm"),EPaxAudioCue::Confirm,EPaxAudioBus::UI},
        {TEXT("Cancel"),EPaxAudioCue::Cancel,EPaxAudioBus::UI},
        {TEXT("Error"),EPaxAudioCue::Error,EPaxAudioBus::UI},
        {TEXT("Warning"),EPaxAudioCue::Warning,EPaxAudioBus::UI},
        {TEXT("RaceSelect"),EPaxAudioCue::RaceSelect,EPaxAudioBus::UI},
        {TEXT("RoundStart"),EPaxAudioCue::RoundStart,EPaxAudioBus::Notifications},
    };
    for(int32 Index=0;Index<UE_ARRAY_COUNT(Cases);++Index)
    {
        Environment.Reset(20.+Index*2.);
        if(Index==0){Environment.Audio->NotifyConfirm(TEXT("Confirm"));}
        else if(Index==1){Environment.Audio->NotifyCancel(TEXT("Cancel"));}
        else if(Index==2){Environment.Audio->NotifyError(TEXT("Error"));}
        else if(Index==3){Environment.Audio->NotifyWarning(TEXT("Warning"));}
        else if(Index==4){Environment.Audio->NotifyRaceSelect(2);}
        else{Environment.Audio->NotifyRoundStart(0);}
        if(!TestEqual(*FString::Printf(TEXT("%s emits exactly one cue"),Cases[Index].Label),Environment.Emissions.Num(),1)){continue;}
        const auto& Emission=Environment.Emissions[0];
        TestTrue(TEXT("The interaction uses its dedicated cue"),Emission.Cue==Cases[Index].Cue);
        TestTrue(TEXT("The interaction uses the declared bus"),Emission.Bus==Cases[Index].Bus);
        const FString Package=Emission.AssetPath.Left(Emission.AssetPath.Find(TEXT(".")));
        TestTrue(TEXT("The interaction cue is delivered"),FPackageName::DoesPackageExist(Package));
    }

    // All sixteen tactic pairings are classified and every result owns a distinct
    // physical signature on the effects bus.
    bool Seen[static_cast<int32>(EPaxTacticClashResult::Count)]={};
    TSet<FString> ClashPaths;
    int32 Pairing=0;
    for(int32 Player=0;Player<4;++Player)
    {
        for(int32 Enemy=0;Enemy<4;++Enemy,++Pairing)
        {
            Environment.Reset(100.+Pairing);
            const auto Class=UPaxGameAudioSubsystem::ClassifyTacticClash(
                static_cast<EPaxCampaignTactic>(Player),static_cast<EPaxCampaignTactic>(Enemy));
            Seen[static_cast<int32>(Class)]=true;
            Environment.Audio->NotifyTacticClash(static_cast<EPaxCampaignTactic>(Player),
                static_cast<EPaxCampaignTactic>(Enemy));
            if(!TestEqual(TEXT("Each tactic pairing emits one resolution cue"),Environment.Emissions.Num(),1)){continue;}
            const auto& Emission=Environment.Emissions[0];
            TestTrue(TEXT("The clash uses the classifier's cue"),Emission.Cue==UPaxGameAudioSubsystem::ClashCue(Class));
            TestTrue(TEXT("The clash lives on the effects bus"),Emission.Bus==EPaxAudioBus::SFX);
            ClashPaths.Add(Emission.AssetPath);
        }
    }
    for(int32 Index=0;Index<static_cast<int32>(EPaxTacticClashResult::Count);++Index)
    {TestTrue(TEXT("Every tactical read-out is reachable"),Seen[Index]);}
    TestEqual(TEXT("The four tactical characters use four distinct delivered files"),ClashPaths.Num(),4);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAudioBedLayerTest,"Pax.Campaign.Audio.BedLayers",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxAudioBedLayerTest::RunTest(const FString&)
{
    TArray<FPaxAudioBedLayer> Title,Galaxy,Battle;
    UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue::TitleSpace,Title);
    UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue::QuietSpace,Galaxy);
    UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue::CombatSpace,Battle);
    TestEqual(TEXT("Title scene owns the menu music bed"),Title.Num(),1);
    TestEqual(TEXT("Galaxy scene owns ambience plus one music layer"),Galaxy.Num(),2);
    TestEqual(TEXT("Battle scene owns ambience plus two music layers"),Battle.Num(),3);
    auto MusicCount=[](const TArray<FPaxAudioBedLayer>& Plan)
    {
        int32 Count=0;
        for(const auto& Layer:Plan){if(Layer.Bus==EPaxAudioBus::Music){++Count;}}
        return Count;
    };
    TestEqual(TEXT("Title has one music layer"),MusicCount(Title),1);
    TestEqual(TEXT("Galaxy has one music layer"),MusicCount(Galaxy),1);
    TestEqual(TEXT("Battle has two simultaneously scheduled music layers"),MusicCount(Battle),2);
    if(Battle.Num()==3)
    {
        TestTrue(TEXT("Battle base music is the galaxy layer"),Battle[1].Cue==EPaxAudioCue::MusicGalaxy);
        TestTrue(TEXT("Battle adds the tension layer"),Battle[2].Cue==EPaxAudioCue::MusicTension);
        TestTrue(TEXT("Both music layers stay on the music bus"),
            Battle[1].Bus==EPaxAudioBus::Music&&Battle[2].Bus==EPaxAudioBus::Music);
        TestTrue(TEXT("The tension layer is audible at a positive mix weight"),Battle[2].Weight>0.f);
    }
    for(const auto& Plan:{Title,Galaxy,Battle})
    {
        for(const auto& Layer:Plan)
        {
            const FString Package=UPaxGameAudioSubsystem::SoundPath(Layer.Cue);
            TestTrue(TEXT("Every bed layer names a delivered asset"),
                FPackageName::DoesPackageExist(Package.Left(Package.Find(TEXT(".")))));
        }
    }
    return true;
}
