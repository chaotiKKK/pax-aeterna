#include "PaxAudioDeviceAudit.h"

#include "PaxGameAudioSubsystem.h"
#include "PaxGameUserSettings.h"
#include "AudioDevice.h"
#include "AudioDeviceHandle.h"
#include "AudioDeviceManager.h"
#include "AudioThread.h"
#include "Components/AudioComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformProperties.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sound/SoundWave.h"

namespace
{
constexpr double SustainSeconds=2.5;
constexpr double SustainMinimumSeconds=2.0;
constexpr int32 OneShotCueCount=61;
constexpr int32 LoopCueCount=5;
constexpr int32 LoadedSoundWaveCount=66;
const TCHAR* ExpectedLoopNames[]={
    TEXT("QuietSpace"),TEXT("CombatSpace"),TEXT("TitleSpace"),TEXT("MusicGalaxy"),TEXT("MusicTension")};
constexpr EPaxAudioCue TitleCombatCues[]={
    EPaxAudioCue::TitleDefenseLaser,EPaxAudioCue::TitleRaiderLaser,EPaxAudioCue::TitleHullRupture};

struct FProbe
{
    FString Output,UserDir,Backend=TEXT("unavailable");
    TArray<EPaxAudioCue> Cues;
    double Started=0.,WorldReady=0.,Requested=0.,NextCueAt=0.,LastSampleAt=0.,CurrentLastObserved=0.;
    uint64 RequestedFrame=0,WorldReadyFrame=0;
    int32 Index=0,DeviceId=-1,PlayingSamples=0,OneShotCues=0,LoopCues=0,CurrentMaxPlaying=0;
    int32 CurrentChannels=0,InvalidLoadedWaves=0;
    float DeviceRate=0.f,SavedDb[4]={},UsedDb[4]={},CurrentDuration=0.f,CurrentRate=0.f;
    bool bFinished=false,bPrepared=false,bPending=false,bSettingsLowered=false,bRecordingSinkObserved=false,bGainOverrideApplied=false;
    bool bTitleCombat=false,CurrentLoop=false,bCurrentObserved=false,CurrentSustained=false,bFenceSampled=false;
    bool bAllObserved=true,bAllSustained=true,bSentinelDetected=false;
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<UPaxGameAudioSubsystem> Audio;
    TWeakObjectPtr<UPaxGameUserSettings> Settings;
    FAudioCommandFence Fence;
    TArray<FString> Rows,LoadedRows,CurrentSamples;
    TSet<uint32> VoiceComponents;
    TSet<FString> SeenCues,LoopNames;
    uint32 CurrentComponentId=0;
    FString CurrentPath,CurrentComponents;
    int32 PreparedVoiceCapacity=0;
};
TUniquePtr<FProbe> Probe;
FTSTicker::FDelegateHandle Handle;
FString Escape(FString Value)
{
    Value.ReplaceInline(TEXT("\\"),TEXT("\\\\"));Value.ReplaceInline(TEXT("\""),TEXT("\\\""));
    Value.ReplaceInline(TEXT("\r"),TEXT("\\r"));Value.ReplaceInline(TEXT("\n"),TEXT("\\n"));Value.ReplaceInline(TEXT("\t"),TEXT("\\t"));return Value;
}
FString Number(double Value){return FMath::IsFinite(Value)?FString::Printf(TEXT("%.9f"),Value):TEXT("null");}
const TCHAR* Boolean(bool Value){return Value?TEXT("true"):TEXT("false");}
bool FindSound(const FPaxAudioRuntimeDiagnostics& Snapshot,const FString& Path,FPaxAudioSoundDiagnostics& Out)
{
    for(const auto& Sound:Snapshot.Sounds)
    {
        if(Sound.Path==Path){Out=Sound;return true;}
    }
    return false;
}
void BuildLoadedRows(FProbe& State,const FPaxAudioRuntimeDiagnostics& Snapshot)
{
    State.LoadedRows.Reset();State.InvalidLoadedWaves=0;
    for(const auto& Sound:Snapshot.Sounds)
    {
        const bool ValidWave=FMath::IsFinite(Sound.DurationSeconds)&&Sound.DurationSeconds>0.f&&Sound.DurationSeconds<=30.f
            &&(Sound.Channels==1||Sound.Channels==2)&&FMath::IsFinite(Sound.SampleRateHz)&&FMath::IsNearlyEqual(Sound.SampleRateHz,48000.f,.01f);
        if(!ValidWave){++State.InvalidLoadedWaves;}
        State.LoadedRows.Add(FString::Printf(TEXT("{\"path\":\"%s\",\"durationSeconds\":%s,\"channels\":%d,\"sampleRateHz\":%s,\"looping\":%s,\"valid\":%s}"),
            *Escape(Sound.Path),*Number(Sound.DurationSeconds),Sound.Channels,*Number(Sound.SampleRateHz),Boolean(Sound.bLooping),Boolean(ValidWave)));
    }
}
void AddSample(FProbe& State,const FPaxAudioRuntimeDiagnostics& Snapshot,double Time,const TCHAR* Phase)
{
    const EPaxAudioCue Cue=State.Cues[State.Index];
    const EPaxAudioBus ExpectedBus=UPaxGameAudioSubsystem::CueBus(Cue);
    TArray<FString> Components;
    int32 Playing=0;
    uint32 FirstComponent=0;
    for(const auto& Voice:Snapshot.Voices)
    {
        if(Voice.SoundPath!=State.CurrentPath||Voice.Bus!=ExpectedBus){continue;}
        if(Voice.ComponentId){State.VoiceComponents.Add(Voice.ComponentId);}
        if(Voice.bActive&&Voice.bPlaying)
        {
            ++Playing;
            if(!FirstComponent){FirstComponent=Voice.ComponentId;}
        }
        Components.Add(FString::Printf(TEXT("{\"soundPath\":\"%s\",\"bus\":\"%s\",\"active\":%s,\"playing\":%s,\"playState\":%d,\"componentId\":%u}"),
            *Escape(Voice.SoundPath),UPaxGameAudioSubsystem::BusName(Voice.Bus),Boolean(Voice.bActive),Boolean(Voice.bPlaying),
            Voice.PlayState,Voice.ComponentId));
    }
    if(Playing>0)
    {
        State.bCurrentObserved=true;
        State.CurrentMaxPlaying=FMath::Max(State.CurrentMaxPlaying,Playing);
        State.CurrentLastObserved=Time;
        State.CurrentComponents=FString::Join(Components,TEXT(","));
        if(FirstComponent){State.CurrentComponentId=FirstComponent;}
    }
    State.CurrentSamples.Add(FString::Printf(TEXT("{\"phase\":\"%s\",\"atSeconds\":%s,\"activePlaying\":%d}"),
        *Escape(Phase),*Number(Time-State.Requested),Playing));
}
void Restore(FProbe& State)
{
    if(State.Audio.IsValid()){State.Audio->StopAll();}
    if(State.bSettingsLowered&&State.Settings.IsValid())
    {
        for(int32 Bus=0;Bus<4;++Bus){State.Settings->SetAudioGainDb(static_cast<EPaxAudioBus>(Bus),State.SavedDb[Bus]);}
        if(State.Audio.IsValid()){State.Audio->RefreshVolumes();}
    }
    State.bSettingsLowered=false;
}
bool Finish(const FString& Failure=FString())
{
    auto& State=*Probe;State.bFinished=true;
    const int32 ExpectedOneShots=State.bTitleCombat?UE_ARRAY_COUNT(TitleCombatCues):OneShotCueCount;
    const int32 ExpectedLoops=State.bTitleCombat?0:LoopCueCount;
    const bool CountsMatch=State.Index==State.Cues.Num()&&State.OneShotCues==ExpectedOneShots&&State.LoopCues==ExpectedLoops;
    const bool Valid=Failure.IsEmpty()&&CountsMatch&&State.Rows.Num()==State.Cues.Num()
        &&State.PlayingSamples>=State.Cues.Num()&&State.DeviceId>=0
        &&State.PreparedVoiceCapacity==8&&State.VoiceComponents.Num()>0&&State.VoiceComponents.Num()<=8
        &&State.bAllObserved&&State.bAllSustained&&!State.bSentinelDetected
        &&State.SeenCues.Num()==State.Cues.Num()
        &&State.LoadedRows.Num()==LoadedSoundWaveCount&&State.InvalidLoadedWaves==0;
    Restore(State);
#if UE_BUILD_SHIPPING
    constexpr bool Shipping=true;
#else
    constexpr bool Shipping=false;
#endif
    const double Elapsed=State.Started?FPlatformTime::Seconds()-State.Started:0.;
#if PLATFORM_ANDROID
    constexpr const TCHAR* IdentityField=TEXT("androidPackage");
    const FString Identity=FPlatformProcess::GetGameBundleId();
#else
    constexpr const TCHAR* IdentityField=TEXT("executable");
    const FString Identity=FPlatformProcess::ExecutablePath();
#endif
    FString Json=FString::Printf(TEXT("{\n\"schema\":1,\"kind\":\"PaxRealAudioDeviceAudit\",\"valid\":%s,\"shipping\":%s,\"requiresCookedData\":%s,\n\"%s\":\"%s\",\"engine\":\"%s\",\"isolatedUserDir\":\"%s\",\n\"fakeSinkObserved\":%s,\"humanHearingVerified\":false,\"operatingSystemDeviceChanged\":false,\"probeSettingsSaved\":false,\n\"deviceId\":%d,\"backend\":\"%s\",\"deviceSampleRateHz\":%s,\"requestedCues\":%d,\"completedCues\":%d,\"playingObservationsAfterFenceAndFrames\":%d,\n\"oneShotCueCount\":%d,\"loopCueCount\":%d,\"sustainedLoopCues\":%d,\"allOneShotsObserved\":%s,\"allLoopsSustained\":%s,\"durationSentinelDetected\":%s,\n\"gainOverrideApplied\":%s,\"gainBusOrder\":[\"Master\",\"UI\",\"SFX\",\"Notifications\"],\"usedGainDb\":[%.3f,%.3f,%.3f,%.3f],\"elapsedSeconds\":%.6f,\"failure\":\"%s\",\n\"boundary\":\"Every cue was individually started on a prepared UAudioComponent bound to the real device and observed after an engine-frame and audio-command fence. One-shots are observed active/playing; the five loops are held active for at least 2.5 seconds and marked sustained. No microphone, OS-loopback or human-hearing measurement. Editor runtime is not a Shipping/Cooked proof. Internal probe deadlines do not bound engine shutdown if its audio thread stalls; an external process deadline is required.\",\n\"loadedSoundWaves\":[%s],\n\"cues\":[%s]\n}\n"),
        Boolean(Valid),Boolean(Shipping),Boolean(FPlatformProperties::RequiresCookedData()),IdentityField,*Escape(Identity),*Escape(FEngineVersion::Current().ToString()),*Escape(State.UserDir),
        Boolean(State.bRecordingSinkObserved),State.DeviceId,*Escape(State.Backend),*Number(State.DeviceRate),State.Cues.Num(),State.Index,State.PlayingSamples,
        State.OneShotCues,State.LoopCues,State.LoopNames.Num(),Boolean(State.bAllObserved),Boolean(State.bAllSustained),Boolean(State.bSentinelDetected),
        Boolean(State.bGainOverrideApplied),State.UsedDb[0],State.UsedDb[1],State.UsedDb[2],State.UsedDb[3],Elapsed,*Escape(Failure),
        *FString::Join(State.LoadedRows,TEXT(",")),*FString::Join(State.Rows,TEXT(",")));
    Json=Json.TrimEnd().LeftChop(1)+FString::Printf(TEXT(",\n\"preparedVoiceCapacity\":%d,\"uniqueVoiceComponents\":%d,\"voicePoolReused\":%s\n}\n"),
        State.PreparedVoiceCapacity,State.VoiceComponents.Num(),
        Boolean(State.PreparedVoiceCapacity==8&&State.Index==State.Cues.Num()&&State.VoiceComponents.Num()<=8));
    const FString Temporary=State.Output+TEXT(".tmp");
    const bool Saved=!IFileManager::Get().FileExists(*State.Output)
        &&IFileManager::Get().MakeDirectory(*FPaths::GetPath(State.Output),true)
        &&FFileHelper::SaveStringToFile(Json,*Temporary,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
        &&IFileManager::Get().Move(*State.Output,*Temporary,false,false);
    UE_LOG(LogTemp,Display,TEXT("PaxAudioDeviceAudit %s cues=%d oneShots=%d loops=%d playing=%d reason=%s"),
        Valid&&Saved?TEXT("PASS"):TEXT("FAIL"),State.Index,State.OneShotCues,State.LoopCues,State.PlayingSamples,*Failure);
    FPlatformMisc::RequestExitWithStatus(false,Valid&&Saved?0:2);return false;
}
void RecordCue(FProbe& State,double Time)
{
    const EPaxAudioCue Cue=State.Cues[State.Index];
    const EPaxAudioBus Bus=UPaxGameAudioSubsystem::CueBus(Cue);
    const FString Name=UPaxGameAudioSubsystem::CueName(Cue);
    State.SeenCues.Add(Name);
    if(State.CurrentLoop)
    {
        ++State.LoopCues;
        State.LoopNames.Add(Name);
        if(!State.CurrentSustained){State.bAllSustained=false;}
    }
    else
    {
        ++State.OneShotCues;
        if(!State.bCurrentObserved){State.bAllObserved=false;}
    }
    if(!State.bCurrentObserved){State.bAllObserved=false;}
    State.PlayingSamples+=State.CurrentMaxPlaying;
    const double ObservedSeconds=State.bCurrentObserved?FMath::Max(0.,State.CurrentLastObserved-State.Requested):0.;
    const double SustainedSeconds=State.CurrentLoop?ObservedSeconds:0.;
    const FString Row=FString::Printf(TEXT("{\"cue\":%d,\"cueName\":\"%s\",\"path\":\"%s\",\"expectedBus\":\"%s\",\"busMatches\":%s,\"spawnAccepted\":true,\"engineFramesAfterRequest\":%llu,\"audioFenceComplete\":true,\"matchingActivePlayingVoices\":%d,\"componentId\":%u,\"deviceId\":%d,\"channels\":%d,\"sampleRateHz\":%s,\"durationSeconds\":%s,\"looping\":%s,\"playbackKind\":\"%s\",\"observedPlaying\":%s,\"observedPlayingSeconds\":%s,\"sustainedPlaybackSeconds\":%s,\"sustainedPlaybackVerified\":%s,\"components\":[%s],\"samples\":[%s]}"),
        int32(Cue),*Escape(Name),*Escape(State.CurrentPath),UPaxGameAudioSubsystem::BusName(Bus),Boolean(State.CurrentMaxPlaying>0),
        GFrameCounter-State.RequestedFrame,State.CurrentMaxPlaying,State.CurrentComponentId,State.DeviceId,State.CurrentChannels,*Number(State.CurrentRate),
        *Number(State.CurrentDuration),Boolean(State.CurrentLoop),State.CurrentLoop?TEXT("loop-sustained"):TEXT("one-shot"),
        Boolean(State.bCurrentObserved),*Number(ObservedSeconds),*Number(SustainedSeconds),Boolean(State.CurrentSustained),
        *State.CurrentComponents,*FString::Join(State.CurrentSamples,TEXT(",")));
    State.Rows.Add(Row);
    ++State.Index;
    State.bPending=false;
    State.Audio->StopAll();
    State.NextCueAt=Time+.15;
}
bool Tick(float)
{
    if(!Probe||Probe->bFinished){return false;}
    auto& State=*Probe;const double Time=FPlatformTime::Seconds();
    if(State.Started==0.){State.Started=Time;}
    if(Time-State.Started>120.){return Finish(TEXT("No completed real-device probe within one hundred twenty seconds after first tick"));}
    if(State.WorldReady>0.&&Time-State.WorldReady>100.){return Finish(TEXT("Real-device probe exceeded one hundred seconds after world readiness"));}
    if(!State.bPrepared)
    {
        UWorld* World=nullptr;
        if(GEngine){for(const auto& Context:GEngine->GetWorldContexts())
        {if(Context.WorldType==EWorldType::Game&&Context.World()&&Context.World()->HasBegunPlay()){World=Context.World();break;}}}
        if(!World){return true;}
        if(State.WorldReady==0.){State.World=World;State.WorldReady=Time;State.WorldReadyFrame=GFrameCounter;return true;}
        if(GFrameCounter-State.WorldReadyFrame<2){return true;}
        if(!FApp::CanEverRenderAudio()||IsRunningDedicatedServer()||World->GetNetMode()==NM_DedicatedServer)
        {return Finish(TEXT("Audio is disabled by application, -nosound or dedicated-server mode"));}
        if(World->GetNetMode()!=NM_Standalone){return Finish(TEXT("Real-device audit requires a separate standalone world"));}
        const FAudioDeviceHandle Device=World->GetAudioDevice();
        auto* Audio=UPaxGameAudioSubsystem::Get(World);
        if(!Device.IsValid()||!Audio)
        {return Time-State.WorldReady<3.?true:Finish(TEXT("No actual audio device or audio subsystem is available"));}
        if(Audio->GetRuntimeDiagnostics().bRecordingSink){State.bRecordingSinkObserved=true;return Finish(TEXT("A recording test sink is not a real audio device probe"));}
        auto* Settings=UPaxGameUserSettings::GetPaxSettings();if(!Settings){return Finish(TEXT("Required local audio settings are unavailable"));}
        State.Audio=Audio;State.Settings=Settings;State.DeviceId=static_cast<int32>(Device.GetDeviceID());
        State.DeviceRate=Device.GetAudioDevice()->GetSampleRate();
        State.Backend=FAudioDeviceManager::GetAudioMixerDeviceFromWorldContext(World)?TEXT("AudioMixer (platform backend not queried)"):TEXT("FAudioDevice (platform backend not exposed)");
        State.PreparedVoiceCapacity=Audio->GetRuntimeDiagnostics().PreparedVoiceCapacity;
        if(State.PreparedVoiceCapacity!=8)
        {return Time-State.WorldReady<25.?true:Finish(TEXT("Eight reusable audio voices were not prepared before playback"));}
        for(int32 Bus=0;Bus<4;++Bus)
        {
            const auto Group=static_cast<EPaxAudioBus>(Bus);State.SavedDb[Bus]=Settings->GetAudioGainDb(Group);
            State.UsedDb[Bus]=FMath::Min(State.SavedDb[Bus],Bus==0?-12.f:-18.f);Settings->SetAudioGainDb(Group,State.UsedDb[Bus]);
            if(!FMath::IsFinite(State.UsedDb[Bus])||State.UsedDb[Bus]>State.SavedDb[Bus]){return Finish(TEXT("Probe gain override must only attenuate"));}
        }
        State.bSettingsLowered=State.bGainOverrideApplied=true;Audio->StopAll();Audio->RefreshVolumes();State.bPrepared=true;State.NextCueAt=Time+.2;return true;
    }
    if(!State.World.IsValid()||!State.Audio.IsValid()||!State.World->GetAudioDevice().IsValid())
    {return Finish(TEXT("World or audio device disappeared during the probe"));}
    if(State.Audio->GetRuntimeDiagnostics().bRecordingSink){State.bRecordingSinkObserved=true;return Finish(TEXT("A test sink replaced the real playback path"));}
    if(State.bPending)
    {
        if(GFrameCounter-State.RequestedFrame<2||Time-State.Requested<.025){return true;}
        if(!State.Fence.IsFenceComplete())
        {return Time-State.Requested<3.?true:Finish(TEXT("Audio-command fence did not complete"));}
        const auto Snapshot=State.Audio->GetRuntimeDiagnostics();
        if(!State.bFenceSampled)
        {
            AddSample(State,Snapshot,Time,TEXT("fence"));
            State.bFenceSampled=true;
        }
        if(!State.CurrentLoop)
        {
            State.CurrentSustained=false;
        }
        else
        {
            if(Time-State.LastSampleAt>=.5)
            {
                AddSample(State,Snapshot,Time,TEXT("sustain"));
                State.LastSampleAt=Time;
            }
            if(Time-State.Requested<SustainSeconds){return true;}
            AddSample(State,Snapshot,Time,TEXT("sustained"));
            State.CurrentSustained=State.CurrentMaxPlaying>0
                &&State.CurrentLastObserved-State.Requested>=SustainMinimumSeconds;
            if(!State.CurrentSustained){return Finish(TEXT("A looping cue did not sustain real-device playback for two seconds"));}
        }
        if(State.CurrentDuration<=0.f||!FMath::IsFinite(State.CurrentDuration)||State.CurrentDuration>=1000.f)
        {
            State.bSentinelDetected=State.CurrentDuration>=1000.f;
            return Finish(TEXT("A cue exposed the looping duration sentinel or no authored duration"));
        }
        if(State.CurrentChannels!=1&&State.CurrentChannels!=2)
        {return Finish(TEXT("A cue has an unsupported channel count"));}
        if(!FMath::IsNearlyEqual(State.CurrentRate,48000.f,.01f))
        {return Finish(TEXT("A cue did not report the authored 48 kHz sample rate"));}
        if(State.CurrentComponentId==0)
        {return Finish(TEXT("A cue has no real component identity"));}
        RecordCue(State,Time);
        return State.Index==State.Cues.Num()?Finish():true;
    }
    if(Time<State.NextCueAt){return true;}
    State.Audio->StopAll();
    State.CurrentSamples.Reset();State.CurrentComponents.Reset();State.CurrentPath=UPaxGameAudioSubsystem::SoundPath(State.Cues[State.Index]);
    State.CurrentMaxPlaying=0;State.CurrentComponentId=0;State.CurrentDuration=0.f;State.CurrentChannels=0;State.CurrentRate=0.f;
    State.bCurrentObserved=false;State.CurrentSustained=false;State.bFenceSampled=false;State.CurrentLastObserved=0.;
    const auto Before=State.Audio->GetRuntimeDiagnostics();
    FPaxAudioSoundDiagnostics Sound;
    if(!FindSound(Before,State.CurrentPath,Sound))
    {return Finish(TEXT("The requested real SoundWave is absent from runtime diagnostics"));}
    State.CurrentDuration=Sound.DurationSeconds;State.CurrentChannels=Sound.Channels;
    State.CurrentRate=Sound.SampleRateHz;State.CurrentLoop=Sound.bLooping;
    if(State.CurrentLoop)
    {
        bool Expected=false;for(const TCHAR* Name:ExpectedLoopNames){if(UPaxGameAudioSubsystem::CueName(State.Cues[State.Index])==Name){Expected=true;break;}}
        if(!Expected){return Finish(TEXT("An unexpected cue is marked as a loop"));}
    }
    if(!State.Audio->PlayCue(State.Cues[State.Index],TEXT("RealDeviceAudit"),State.Index,1.f,true))
    {return Finish(TEXT("A real cue could not start; device, muted user gain or admitted SoundWave may be unavailable"));}
    State.Requested=Time;State.RequestedFrame=GFrameCounter;State.bPending=true;State.Fence.BeginFence();State.LastSampleAt=Time;
    const auto Snapshot=State.Audio->GetRuntimeDiagnostics();
    BuildLoadedRows(State,Snapshot);
    AddSample(State,Snapshot,Time,TEXT("request"));
    return true;
}
}

void StartPaxAudioDeviceAudit()
{
    FString Output;
    if(!FParse::Value(FCommandLine::Get(),TEXT("PaxAudioDeviceAudit="),Output)||Handle.IsValid()){return;}
    if(Output.IsEmpty()||FPaths::IsRelative(Output)||FPaths::GetExtension(Output).ToLower()!=TEXT("json")||IFileManager::Get().FileExists(*Output))
    {UE_LOG(LogTemp,Error,TEXT("PaxAudioDeviceAudit requires a new absolute JSON output path"));FPlatformMisc::RequestExitWithStatus(false,2);return;}
    Probe=MakeUnique<FProbe>();Probe->Output=Output;
    if(FParse::Param(FCommandLine::Get(),TEXT("PaxTitleCombatAudioAudit")))
    {
        Probe->bTitleCombat=true;
        Probe->Cues.Append(TitleCombatCues,UE_ARRAY_COUNT(TitleCombatCues));
    }
    else
    {
        for(int32 Cue=0;Cue<static_cast<int32>(EPaxAudioCue::Count);++Cue)
        {Probe->Cues.Add(static_cast<EPaxAudioCue>(Cue));}
    }
    if(!FParse::Value(FCommandLine::Get(),TEXT("UserDir="),Probe->UserDir)||Probe->UserDir.IsEmpty()||FPaths::IsRelative(Probe->UserDir)
        ||FPaths::IsSamePath(Probe->UserDir,FPlatformProcess::UserSettingsDir())||FPaths::IsSamePath(Probe->UserDir,FPaths::ProjectDir()))
    {Finish(TEXT("A separate explicit absolute isolated -UserDir is required"));return;}
    FString Other;
    if(FParse::Param(FCommandLine::Get(),TEXT("PaxBenchmark"))||FParse::Param(FCommandLine::Get(),TEXT("PaxCampaignBenchmark"))
        ||FParse::Param(FCommandLine::Get(),TEXT("PaxCampaignResearchHome"))||FParse::Param(FCommandLine::Get(),TEXT("PaxCampaignPhysicalHome"))
        ||FParse::Value(FCommandLine::Get(),TEXT("PaxLanTest="),Other)||FParse::Value(FCommandLine::Get(),TEXT("PaxPresentationCapture="),Other)
        ||FParse::Value(FCommandLine::Get(),TEXT("PaxRuntimeAssetAudit="),Other))
    {Finish(TEXT("Real audio-device audit must run separately from other probes"));return;}
    Handle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
}
void StopPaxAudioDeviceAudit()
{
    if(Handle.IsValid()){FTSTicker::GetCoreTicker().RemoveTicker(Handle);Handle.Reset();}
    if(Probe){Restore(*Probe);Probe.Reset();}
}
