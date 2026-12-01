#include "PaxAudioDeviceAudit.h"

#include "PaxGameAudioSubsystem.h"
#include "PaxGameUserSettings.h"
#include "AudioDevice.h"
#include "AudioDeviceHandle.h"
#include "AudioDeviceManager.h"
#include "AudioThread.h"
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

namespace
{
constexpr EPaxAudioCue ProbeCues[]={EPaxAudioCue::Research,EPaxAudioCue::Click,EPaxAudioCue::OrderAccepted,
    EPaxAudioCue::Building,EPaxAudioCue::Ship,EPaxAudioCue::Colony,EPaxAudioCue::BattleStart,EPaxAudioCue::OrderRejected,
    EPaxAudioCue::FireKinetic,EPaxAudioCue::FireEnergy,EPaxAudioCue::FirePlasma,EPaxAudioCue::FireTorpedo,
    EPaxAudioCue::ShieldImpact,EPaxAudioCue::HullImpact,EPaxAudioCue::ShipExplosion,EPaxAudioCue::EnginePulse,
    // Fourteen combat/report cues. Ten are SFX answers; the four report
    // interactions deliberately stay on the dedicated Report bus.
    EPaxAudioCue::ShieldRecharge,EPaxAudioCue::DotTick,EPaxAudioCue::EmptyMagazine,
    EPaxAudioCue::CrewLoss,EPaxAudioCue::MoraleShift,EPaxAudioCue::BattleVictory,EPaxAudioCue::BattleDefeat,
    EPaxAudioCue::Miss,EPaxAudioCue::ShieldAdaptation,EPaxAudioCue::AmmoLow,
    EPaxAudioCue::ReportOpen,EPaxAudioCue::ReportPage,EPaxAudioCue::ReportReveal,EPaxAudioCue::ReportClose};
constexpr EPaxAudioCue TitleCombatCues[]={EPaxAudioCue::TitleDefenseLaser,EPaxAudioCue::TitleRaiderLaser,EPaxAudioCue::TitleHullRupture};
struct FProbe
{
    FString Output,UserDir,Backend=TEXT("unavailable");
    TConstArrayView<EPaxAudioCue> Cues=MakeArrayView(ProbeCues);
    double Started=0.,WorldReady=0.,Requested=0.,NextCueAt=0.;
    uint64 RequestedFrame=0,WorldReadyFrame=0;
    int32 Index=0,DeviceId=-1,PlayingSamples=0;
    float DeviceRate=0.f,SavedDb[4]={},UsedDb[4]={};
    bool bFinished=false,bPrepared=false,bPending=false,bSettingsLowered=false,bRecordingSinkObserved=false,bGainOverrideApplied=false;
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<UPaxGameAudioSubsystem> Audio;
    TWeakObjectPtr<UPaxGameUserSettings> Settings;
    FAudioCommandFence Fence;
    TArray<FString> Rows,LoadedRows;
    TSet<uint32> VoiceComponents;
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
    const bool Valid=Failure.IsEmpty()&&State.Index==State.Cues.Num()&&State.PlayingSamples>0&&State.DeviceId>=0
        &&State.PreparedVoiceCapacity==8&&State.VoiceComponents.Num()>0&&State.VoiceComponents.Num()<=8;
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
    FString Json=FString::Printf(TEXT("{\n\"schema\":1,\"kind\":\"PaxRealAudioDeviceAudit\",\"valid\":%s,\"shipping\":%s,\"requiresCookedData\":%s,\n\"%s\":\"%s\",\"engine\":\"%s\",\"isolatedUserDir\":\"%s\",\n\"fakeSinkObserved\":%s,\"humanHearingVerified\":false,\"operatingSystemDeviceChanged\":false,\"probeSettingsSaved\":false,\n\"deviceId\":%d,\"backend\":\"%s\",\"deviceSampleRateHz\":%s,\"requestedCues\":%d,\"completedCues\":%d,\"playingObservationsAfterFenceAndFrames\":%d,\n\"gainOverrideApplied\":%s,\"gainBusOrder\":[\"Master\",\"UI\",\"SFX\",\"Notifications\"],\"usedGainDb\":[%.3f,%.3f,%.3f,%.3f],\"elapsedSeconds\":%.6f,\"failure\":\"%s\",\n\"boundary\":\"Real engine audio device, owned AudioComponents and metadata observed after two engine frames and an audio-command fence; no microphone, OS-loopback or human-hearing measurement. Internal probe deadlines do not bound engine shutdown if its audio thread stalls; an external process deadline is required.\",\n\"loadedSoundWaves\":[%s],\n\"cues\":[%s]\n}\n"),
        Boolean(Valid),Boolean(Shipping),Boolean(FPlatformProperties::RequiresCookedData()),IdentityField,*Escape(Identity),*Escape(FEngineVersion::Current().ToString()),*Escape(State.UserDir),
        Boolean(State.bRecordingSinkObserved),State.DeviceId,*Escape(State.Backend),*Number(State.DeviceRate),State.Cues.Num(),State.Index,State.PlayingSamples,
        Boolean(State.bGainOverrideApplied),State.UsedDb[0],State.UsedDb[1],State.UsedDb[2],State.UsedDb[3],Elapsed,*Escape(Failure),*FString::Join(State.LoadedRows,TEXT(",")),*FString::Join(State.Rows,TEXT(",")));
    Json=Json.TrimEnd().LeftChop(1)+FString::Printf(TEXT(",\n\"preparedVoiceCapacity\":%d,\"uniqueVoiceComponents\":%d,\"voicePoolReused\":%s\n}\n"),
        State.PreparedVoiceCapacity,State.VoiceComponents.Num(),Boolean(State.PreparedVoiceCapacity==8&&State.Index==State.Cues.Num()&&State.VoiceComponents.Num()<=8));
    const FString Temporary=State.Output+TEXT(".tmp");
    const bool Saved=!IFileManager::Get().FileExists(*State.Output)
        &&IFileManager::Get().MakeDirectory(*FPaths::GetPath(State.Output),true)
        &&FFileHelper::SaveStringToFile(Json,*Temporary,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
        &&IFileManager::Get().Move(*State.Output,*Temporary,false,false);
    UE_LOG(LogTemp,Display,TEXT("PaxAudioDeviceAudit %s cues=%d playing=%d reason=%s"),Valid&&Saved?TEXT("PASS"):TEXT("FAIL"),State.Index,State.PlayingSamples,*Failure);
    FPlatformMisc::RequestExitWithStatus(false,Valid&&Saved?0:2);return false;
}
bool Tick(float)
{
    if(!Probe||Probe->bFinished){return false;}
    auto& State=*Probe;const double Time=FPlatformTime::Seconds();
    // Cold editor asset discovery can happen before the first engine tick.
    if(State.Started==0.){State.Started=Time;}
    if(Time-State.Started>60.){return Finish(TEXT("No completed real-device probe within sixty seconds of first tick"));}
    if(State.WorldReady>0.&&Time-State.WorldReady>30.){return Finish(TEXT("Real-device probe exceeded thirty seconds after world readiness"));}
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
        // Preparation is asynchronous and belongs to the subsystem readiness
        // path. Never force a load or allocate a voice from this playback probe.
        if(State.PreparedVoiceCapacity!=8)
        {return Time-State.WorldReady<25.?true:Finish(TEXT("Eight reusable audio voices were not prepared before playback"));}
        // The probe JSON keeps its four cue-bearing groups (Master, UI, SFX,
        // Notifications). Musik is deliberately not attenuated here: the schema stays at
        // four entries, and the music bed is covered by the logical MusicBus test.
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
        TArray<FString> Components;int32 Playing=0;const FString ExpectedPath=UPaxGameAudioSubsystem::SoundPath(State.Cues[State.Index]);
        const EPaxAudioBus ExpectedBus=UPaxGameAudioSubsystem::CueBus(State.Cues[State.Index]);
        for(const auto& Voice:Snapshot.Voices)
        {
            if(Voice.SoundPath==ExpectedPath&&Voice.Bus==ExpectedBus&&Voice.bActive&&Voice.bPlaying){++Playing;}
            if(Voice.ComponentId){State.VoiceComponents.Add(Voice.ComponentId);}
            Components.Add(FString::Printf(TEXT("{\"soundPath\":\"%s\",\"bus\":\"%s\",\"active\":%s,\"playing\":%s,\"playState\":%d,\"componentId\":%u}"),*Escape(Voice.SoundPath),UPaxGameAudioSubsystem::BusName(Voice.Bus),Boolean(Voice.bActive),Boolean(Voice.bPlaying),Voice.PlayState,Voice.ComponentId));
        }
        bool WaveFound=false;State.LoadedRows.Reset();
        for(const auto& Sound:Snapshot.Sounds)
        {
            const bool ValidWave=FMath::IsFinite(Sound.DurationSeconds)&&Sound.DurationSeconds>0.f&&Sound.DurationSeconds<=30.f
                &&(Sound.Channels==1||Sound.Channels==2)&&FMath::IsFinite(Sound.SampleRateHz)&&FMath::IsNearlyEqual(Sound.SampleRateHz,48000.f,.01f);
            State.LoadedRows.Add(FString::Printf(TEXT("{\"path\":\"%s\",\"durationSeconds\":%s,\"channels\":%d,\"sampleRateHz\":%s,\"valid\":%s}"),*Escape(Sound.Path),*Number(Sound.DurationSeconds),Sound.Channels,*Number(Sound.SampleRateHz),Boolean(ValidWave)));
            if(Sound.Path==ExpectedPath){WaveFound=ValidWave;}
        }
        if(!WaveFound){return Finish(TEXT("The requested real SoundWave is absent or has invalid runtime metadata"));}
        if(Playing<=0){return Finish(TEXT("The requested cue has no matching active playing component after its audio fence and frames"));}
        State.PlayingSamples+=Playing;
        State.Rows.Add(FString::Printf(TEXT("{\"cue\":%d,\"cueName\":\"%s\",\"path\":\"%s\",\"expectedBus\":\"%s\",\"busMatches\":%s,\"spawnAccepted\":true,\"engineFramesAfterRequest\":%llu,\"audioFenceComplete\":true,\"matchingActivePlayingVoices\":%d,\"components\":[%s]}"),
            int32(State.Cues[State.Index]),*Escape(UPaxGameAudioSubsystem::CueName(State.Cues[State.Index])),*Escape(ExpectedPath),UPaxGameAudioSubsystem::BusName(ExpectedBus),Boolean(Playing>0),GFrameCounter-State.RequestedFrame,Playing,*FString::Join(Components,TEXT(","))));
        ++State.Index;State.bPending=false;State.Audio->StopAll();State.NextCueAt=Time+.2;
        return State.Index==State.Cues.Num()?Finish():true;
    }
    if(Time<State.NextCueAt){return true;}
    State.Audio->StopAll();
    if(!State.Audio->PlayCue(State.Cues[State.Index],TEXT("RealDeviceAudit"),State.Index))
    {return Finish(TEXT("A real cue could not start; device, muted user gain or admitted SoundWave may be unavailable"));}
    State.Requested=Time;State.RequestedFrame=GFrameCounter;State.bPending=true;State.Fence.BeginFence();return true;
}
}

void StartPaxAudioDeviceAudit()
{
    FString Output;
    if(!FParse::Value(FCommandLine::Get(),TEXT("PaxAudioDeviceAudit="),Output)||Handle.IsValid()){return;}
    // No allocation, ticker, I/O or playback happens before this opt-in gate.
    if(Output.IsEmpty()||FPaths::IsRelative(Output)||FPaths::GetExtension(Output).ToLower()!=TEXT("json")||IFileManager::Get().FileExists(*Output))
    {UE_LOG(LogTemp,Error,TEXT("PaxAudioDeviceAudit requires a new absolute JSON output path"));FPlatformMisc::RequestExitWithStatus(false,2);return;}
    Probe=MakeUnique<FProbe>();Probe->Output=Output;
    if(FParse::Param(FCommandLine::Get(),TEXT("PaxTitleCombatAudioAudit"))){Probe->Cues=MakeArrayView(TitleCombatCues);}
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
