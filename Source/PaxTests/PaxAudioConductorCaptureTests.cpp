#include "Misc/AutomationTest.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxUiTestSettings.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/PrettyJsonPrintPolicy.h"

namespace
{
    struct FCaptureEnvironment
    {
        TStrongObjectPtr<UGameUserSettings> Previous;
        TStrongObjectPtr<UPaxUiTestSettings> Settings;
        TStrongObjectPtr<UGameInstance> Instance;
        TStrongObjectPtr<UPaxGameAudioSubsystem> Audio;
        TArray<FPaxAudioEmission> Emissions;

        FCaptureEnvironment()
            :Previous(GEngine?UGameUserSettings::GetGameUserSettings():nullptr)
            ,Settings(NewObject<UPaxUiTestSettings>())
            ,Instance(NewObject<UGameInstance>(GetTransientPackage()))
            ,Audio(NewObject<UPaxGameAudioSubsystem>(Instance.Get()))
        {
            Settings->SetToDefaults();
            Settings->IsolatedFile=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("QualityUpgrade")/
                (TEXT("audio-capture-")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".ini")));
            if(GEngine){GEngine->GameUserSettings=Settings.Get();}
            for(int32 Bus=0;Bus<static_cast<int32>(EPaxAudioBus::Count);++Bus)
            {
                Settings->SetAudioGainDb(static_cast<EPaxAudioBus>(Bus),0.f);
            }
            Audio->SetCueSinkForTesting([this](const FPaxAudioEmission& Cue){Emissions.Add(Cue);});
        }
        ~FCaptureEnvironment()
        {
            Audio->SetCueSinkForTesting({});
            if(GEngine){GEngine->GameUserSettings=Previous.Get();}
            IFileManager::Get().Delete(*Settings->IsolatedFile,false,true);
        }
    };

    struct FScriptEvent
    {
        int32 Millisecond=0;
        EPaxAudioCue Cue=EPaxAudioCue::Click;
        FName Action=NAME_None;
        int32 ActionId=0;
        float Volume=1.f;
    };

    TSharedPtr<FJsonObject> BusJson(const FPaxAudioBusCalibration& Calibration)
    {
        TSharedPtr<FJsonObject> Out=MakeShared<FJsonObject>();
        Out->SetStringField(TEXT("name"),Calibration.Name);
        Out->SetNumberField(TEXT("loudnessMinDb"),Calibration.LoudnessMinDb);
        Out->SetNumberField(TEXT("loudnessMaxDb"),Calibration.LoudnessMaxDb);
        Out->SetNumberField(TEXT("peakCeilingDb"),Calibration.PeakCeilingDb);
        Out->SetNumberField(TEXT("trimDb"),Calibration.TrimDb);
        Out->SetNumberField(TEXT("highPassHz"),Calibration.HighPassHz);
        Out->SetNumberField(TEXT("lowPassHz"),Calibration.LowPassHz);
        Out->SetNumberField(TEXT("compressorThresholdDb"),Calibration.CompressorThresholdDb);
        Out->SetNumberField(TEXT("compressorRatio"),Calibration.CompressorRatio);
        Out->SetNumberField(TEXT("compressorAttackMs"),Calibration.CompressorAttackMs);
        Out->SetNumberField(TEXT("compressorReleaseMs"),Calibration.CompressorReleaseMs);
        return Out;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAudioConductorCaptureTest,
    "Pax.Campaign.Feedback.Audio.ConductorCapture",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxAudioConductorCaptureTest::RunTest(const FString&)
{
    FCaptureEnvironment Environment;
    auto* Audio=Environment.Audio.Get();
    Audio->SetTimeForTesting(0.);
    // A real authored bed runs through the same duck windows as gameplay. It is
    // published through PublishBedCue, the same sink used by RefreshAtmosphere.
    Audio->PublishBedForTesting(EPaxAudioCue::MusicTension);

    TMap<int32,TArray<FScriptEvent>> EventsByMs;
    auto Add=[&](int32 Ms,EPaxAudioCue Cue,const TCHAR* Action,int32 Id,float Volume=1.f)
    {
        EventsByMs.FindOrAdd(Ms).Add({Ms,Cue,FName(Action),Id,Volume});
    };

    const EPaxAudioCue Fire[]={EPaxAudioCue::FireKinetic,EPaxAudioCue::FireEnergy,
        EPaxAudioCue::FirePlasma,EPaxAudioCue::FireTorpedo};
    for(int32 Index=0;Index<240;++Index)
    {
        const int32 Ms=Index*250;
        Add(Ms,Fire[Index%4],TEXT("BattleFire"),Index);
        if(Index%4==0)
        {
            for(int32 Extra=1;Extra<=4;++Extra)
            {
                Add(Ms,Fire[(Index+Extra)%4],TEXT("BattleSalvo"),10000+Index*10+Extra);
            }
        }
    }
    for(int32 Index=0;Index<120;++Index)
    {
        Add(Index*500,Index%3==0?EPaxAudioCue::IncomingHull:EPaxAudioCue::IncomingShield,
            TEXT("BattleImpact"),20000+Index);
    }
    Add(8000,EPaxAudioCue::IncomingCritical,TEXT("BattleCritical"),30001);
    Add(12000,EPaxAudioCue::ShieldBreak,TEXT("BattleCritical"),30002);
    Add(23000,EPaxAudioCue::IncomingCritical,TEXT("BattleCritical"),30003);
    Add(32000,EPaxAudioCue::IncomingCritical,TEXT("BattleCritical"),30004);
    Add(41000,EPaxAudioCue::ShieldBreak,TEXT("BattleCritical"),30005);
    Add(48000,EPaxAudioCue::BattleVictory,TEXT("BattleCritical"),30006);
    Add(55000,EPaxAudioCue::IncomingCritical,TEXT("BattleCritical"),30007);
    Add(24000,EPaxAudioCue::CrewLoss,TEXT("BattleTelemetry"),40001);
    Add(24020,EPaxAudioCue::MoraleShift,TEXT("BattleTelemetry"),40002);
    Add(30500,EPaxAudioCue::EmptyMagazine,TEXT("BattleTelemetry"),40003);
    Add(31000,EPaxAudioCue::ShieldRecharge,TEXT("BattleTelemetry"),40004);
    Add(31200,EPaxAudioCue::DotTick,TEXT("BattleTelemetry"),40005);
    Add(50000,EPaxAudioCue::IncomingCritical,TEXT("BattleCritical"),30008);
    const EPaxAudioCue Ui[]={EPaxAudioCue::Click,EPaxAudioCue::Selection,EPaxAudioCue::Confirm,
        EPaxAudioCue::Close,EPaxAudioCue::Focus,EPaxAudioCue::Error};
    for(int32 Index=0;Index<30;++Index)
    {
        Add(1000+Index*2000,Ui[Index%UE_ARRAY_COUNT(Ui)],TEXT("BattleUI"),50000+Index);
    }
    Add(3000,EPaxAudioCue::Research,TEXT("BattleNotify"),60001);
    Add(18000,EPaxAudioCue::Building,TEXT("BattleNotify"),60002);
    Add(33000,EPaxAudioCue::Ship,TEXT("BattleNotify"),60003);

    for(int32 Step=0;Step<=6000;++Step)
    {
        const int32 Ms=Step*10;
        Audio->SetTimeForTesting(Ms/1000.);
        if(const TArray<FScriptEvent>* Events=EventsByMs.Find(Ms))
        {
            Audio->BeginCombatAudioBatch();
            for(const FScriptEvent& Event:*Events)
            {
                Audio->SubmitCombatCue(Event.Cue,Event.Action,Event.ActionId,Event.Volume);
            }
            Audio->EndCombatAudioBatch();
        }
        if(Ms==52000){Audio->NotifyReportInteraction(EPaxReportInteraction::Open,1);}
        else if(Ms==52500){Audio->NotifyReportInteraction(EPaxReportInteraction::Page,2);}
        else if(Ms==53000){Audio->NotifyReportInteraction(EPaxReportInteraction::Reveal,3);}
        else if(Ms==53500){Audio->NotifyReportInteraction(EPaxReportInteraction::Close,4);}
        Audio->PumpCombatAudioQueueForTesting(Ms/1000.);
    }

    TArray<FPaxCombatAudioDecision> Decisions;
    Audio->GetConductorDecisions(Decisions);
    const FPaxAudioConductorMetrics& Metrics=Audio->GetConductorMetrics();
    if(!TestTrue(TEXT("The dense battle produced a substantial cue stream"),Environment.Emissions.Num()>150)){return false;}
    if(!TestTrue(TEXT("The conductor scheduled a substantial request stream"),Decisions.Num()>150)){return false;}
    TestEqual(TEXT("No critical event was left without a cue"),Metrics.CriticalDropouts,0);
    TestTrue(TEXT("The global density limit held"),Metrics.PeakGlobalDensity<=UPaxGameAudioSubsystem::GlobalDensityLimit());
    for(int32 Family=0;Family<static_cast<int32>(EPaxCombatAudioFamily::Count);++Family)
    {
        TestTrue(TEXT("The per-family density limit held"),
            Metrics.PeakFamilyDensity[Family]<=UPaxGameAudioSubsystem::FamilyDensityCap(static_cast<EPaxCombatAudioFamily>(Family)));
    }
    for(const FPaxCombatAudioDecision& Decision:Decisions)
    {
        if(Decision.bCritical){TestTrue(TEXT("Every critical decision names a played cue"),Decision.bPlayed);}
        if(Decision.bPlayed)
        {
            const double Offset=Decision.ScheduledAt-Decision.RequestedAt;
            TestTrue(TEXT("No cue waits longer than the authored 120 ms stagger"),Offset<=.1201);
        }
    }
    TArray<FString> Missing;
    for(const FPaxAudioEmission& Emission:Environment.Emissions)
    {
        if(!FPackageName::DoesPackageExist(Emission.AssetPath.Left(Emission.AssetPath.Find(TEXT(".")))))
        {
            Missing.Add(Emission.AssetPath);
        }
    }
    TestEqual(TEXT("Every emitted cue names a delivered package"),Missing.Num(),0);

    TSharedPtr<FJsonObject> Root=MakeShared<FJsonObject>();
    Root->SetStringField(TEXT("schema"),TEXT("pax-audio-conductor-capture-v1"));
    Root->SetStringField(TEXT("description"),TEXT("Dense 60 s synthetic battle through the real conductor and cue-sink path."));
    Root->SetNumberField(TEXT("durationSeconds"),60.);
    Root->SetNumberField(TEXT("sampleRate"),48000.);
    Root->SetNumberField(TEXT("duckAttackSeconds"),UPaxGameAudioSubsystem::DuckAttackSeconds());
    Root->SetNumberField(TEXT("duckReleaseSeconds"),UPaxGameAudioSubsystem::DuckReleaseSeconds());
    Root->SetNumberField(TEXT("globalDensityLimit"),UPaxGameAudioSubsystem::GlobalDensityLimit());

    TArray<TSharedPtr<FJsonValue>> Buses;
    for(int32 Bus=0;Bus<static_cast<int32>(EPaxAudioBus::Count);++Bus)
    {
        Buses.Add(MakeShared<FJsonValueObject>(BusJson(
            UPaxGameAudioSubsystem::GetBusCalibration(static_cast<EPaxAudioBus>(Bus)))));
    }
    Root->SetArrayField(TEXT("buses"),Buses);

    TArray<TSharedPtr<FJsonValue>> FamilyCaps;
    for(int32 Family=0;Family<static_cast<int32>(EPaxCombatAudioFamily::Count);++Family)
    {
        TSharedPtr<FJsonObject> Cap=MakeShared<FJsonObject>();
        Cap->SetStringField(TEXT("family"),UPaxGameAudioSubsystem::FamilyName(
            static_cast<EPaxCombatAudioFamily>(Family)));
        Cap->SetNumberField(TEXT("capPerSecond"),UPaxGameAudioSubsystem::FamilyDensityCap(
            static_cast<EPaxCombatAudioFamily>(Family)));
        FamilyCaps.Add(MakeShared<FJsonValueObject>(Cap));
    }
    Root->SetArrayField(TEXT("familyDensityCaps"),FamilyCaps);

    TArray<TSharedPtr<FJsonValue>> CueJson;
    for(const FPaxCombatAudioDecision& Decision:Decisions)
    {
        TSharedPtr<FJsonObject> Cue=MakeShared<FJsonObject>();
        Cue->SetStringField(TEXT("cue"),UPaxGameAudioSubsystem::CueName(Decision.Cue));
        Cue->SetStringField(TEXT("bus"),UPaxGameAudioSubsystem::BusName(
            UPaxGameAudioSubsystem::CueBus(Decision.Cue)));
        Cue->SetStringField(TEXT("family"),UPaxGameAudioSubsystem::FamilyName(Decision.Family));
        Cue->SetStringField(TEXT("priority"),UPaxGameAudioSubsystem::PriorityName(Decision.Priority));
        Cue->SetBoolField(TEXT("critical"),Decision.bCritical);
        Cue->SetBoolField(TEXT("guaranteed"),Decision.bGuaranteed);
        Cue->SetBoolField(TEXT("played"),Decision.bPlayed);
        Cue->SetBoolField(TEXT("displacedExisting"),Decision.bDisplacedExisting);
        Cue->SetStringField(TEXT("replacedCue"),Decision.bDisplacedExisting
            ?UPaxGameAudioSubsystem::CueName(Decision.ReplacedCue):FString());
        Cue->SetStringField(TEXT("reason"),Decision.Reason);
        Cue->SetNumberField(TEXT("requestedAt"),Decision.RequestedAt);
        Cue->SetNumberField(TEXT("scheduledAt"),Decision.ScheduledAt);
        Cue->SetNumberField(TEXT("playedAt"),Decision.PlayedAt);
        Cue->SetNumberField(TEXT("linearGain"),Decision.LinearGain);
        Cue->SetNumberField(TEXT("pitch"),Decision.Pitch);
        CueJson.Add(MakeShared<FJsonValueObject>(Cue));
    }
    Root->SetArrayField(TEXT("cues"),CueJson);

    TArray<TSharedPtr<FJsonValue>> EmissionJson;
    for(const FPaxAudioEmission& Emission:Environment.Emissions)
    {
        TSharedPtr<FJsonObject> Cue=MakeShared<FJsonObject>();
        Cue->SetStringField(TEXT("cue"),UPaxGameAudioSubsystem::CueName(Emission.Cue));
        Cue->SetStringField(TEXT("bus"),UPaxGameAudioSubsystem::BusName(Emission.Bus));
        Cue->SetStringField(TEXT("family"),UPaxGameAudioSubsystem::FamilyName(
            UPaxGameAudioSubsystem::CombatFamily(Emission.Cue)));
        Cue->SetStringField(TEXT("assetPath"),Emission.AssetPath);
        Cue->SetNumberField(TEXT("time"),Emission.TimeSeconds);
        Cue->SetNumberField(TEXT("gain"),Emission.LinearGain);
        Cue->SetNumberField(TEXT("pitch"),Emission.Pitch);
        Cue->SetNumberField(TEXT("duckTo"),Emission.DuckTo);
        Cue->SetNumberField(TEXT("duckSeconds"),Emission.DuckSeconds);
        EmissionJson.Add(MakeShared<FJsonValueObject>(Cue));
    }
    Root->SetArrayField(TEXT("emissions"),EmissionJson);

    TSharedPtr<FJsonObject> Summary=MakeShared<FJsonObject>();
    Summary->SetNumberField(TEXT("requested"),Metrics.Requested);
    Summary->SetNumberField(TEXT("played"),Metrics.Played);
    Summary->SetNumberField(TEXT("dropped"),Metrics.Dropped);
    Summary->SetNumberField(TEXT("deduplicated"),Metrics.Deduplicated);
    Summary->SetNumberField(TEXT("displaced"),Metrics.Displaced);
    Summary->SetNumberField(TEXT("criticalRequested"),Metrics.CriticalRequested);
    Summary->SetNumberField(TEXT("criticalPlayed"),Metrics.CriticalPlayed);
    Summary->SetNumberField(TEXT("criticalDropouts"),Metrics.CriticalDropouts);
    Summary->SetNumberField(TEXT("peakGlobalDensity"),Metrics.PeakGlobalDensity);
    TSharedPtr<FJsonObject> PeakFamilies=MakeShared<FJsonObject>();
    for(int32 Family=0;Family<static_cast<int32>(EPaxCombatAudioFamily::Count);++Family)
    {
        PeakFamilies->SetNumberField(UPaxGameAudioSubsystem::FamilyName(
            static_cast<EPaxCombatAudioFamily>(Family)),Metrics.PeakFamilyDensity[Family]);
    }
    Summary->SetObjectField(TEXT("peakFamilyDensity"),PeakFamilies);
    Root->SetObjectField(TEXT("summary"),Summary);

    FString Output;
    const TSharedRef<TJsonWriter<TCHAR,TPrettyJsonPrintPolicy<TCHAR>>> Writer=
        TJsonWriterFactory<TCHAR,TPrettyJsonPrintPolicy<TCHAR>>::Create(&Output);
    if(!TestTrue(TEXT("Capture JSON serializes"),FJsonSerializer::Serialize(Root.ToSharedRef(),Writer))){return false;}
    const FString Directory=FPaths::ProjectSavedDir()/TEXT("Automation/AudioConductorCapture");
    IFileManager::Get().MakeDirectory(*Directory,true);
    const FString Path=Directory/TEXT("conductor-capture.json");
    if(!TestTrue(TEXT("Capture JSON is written to Saved/Automation"),FFileHelper::SaveStringToFile(Output,*Path))){return false;}
    AddInfo(FString::Printf(TEXT("AUDIO_CAPTURE_WRITTEN %s cues=%d emissions=%d criticalDropouts=%d"),
        *Path,Decisions.Num(),Environment.Emissions.Num(),Metrics.CriticalDropouts));
    return true;
}
