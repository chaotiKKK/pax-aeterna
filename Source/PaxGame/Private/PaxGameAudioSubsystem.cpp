#include "PaxGameAudioSubsystem.h"

#include "PaxCampaignSubsystem.h"
#include "PaxAppShellWidget.h"
#include "PaxAudioCueTiming.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxGameUserSettings.h"
#include "AudioDeviceHandle.h"
#include "Components/AudioComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Sound/SoundWave.h"
#include "Subsystems/SubsystemCollection.h"

namespace
{
    constexpr int32 PreparedVoiceCount=8;
    constexpr int32 CueCount=static_cast<int32>(EPaxAudioCue::Count);
    struct FDefinition
    {
        const TCHAR* Name;
        EPaxAudioBus Bus;
        float TrimDb;
        float PitchSpan;
        double Duration;
        double RepeatDelay;
        double FamilyDelay;
        int32 Priority;
        // Local mix behaviour: DuckTo multiplies the active bed (title music or ambience)
        // while the cue is audible; DuckSeconds bounds that request, 0 means the cue's
        // own duration. 1 means the cue never pulls the bed down.
        float DuckTo=1.f;
        double DuckSeconds=0.;
    };
    using EBus = EPaxAudioBus;
    constexpr FDefinition Definitions[] = {
        // Duration mirrors durationSeconds of Assets/Audio/Studio/manifest.json. It only
        // leases a logical voice for the cue sink; real playback leases the loaded
        // SoundWave's own length, so these two columns must not drift apart. Duck values
        // are read by RefreshAtmosphere through DecideBedDuck; they never alter a cue's
        // bus, trim, duration or asset path.
        {TEXT("Hover"),         EBus::UI,            -6.f, .022f, .055167, .18, .18, 0},
        {TEXT("Click"),         EBus::UI,             0.f, .028f, .097125, .08, 0.,  2},
        {TEXT("Selection"),     EBus::UI,            -2.f, .022f, .379875, .22, .08, 3},
        {TEXT("OrderAccepted"), EBus::SFX,           -2.f, .016f, .289854, .10, .08, 3},
        {TEXT("OrderRejected"), EBus::SFX,           -1.f, 0.f,   .1045, .20, .15, 5},
        // Focus is deliberately shorter than Hover and never consults the cursor.
        // Its lean repeat windows let a held direction tick across a real grid of
        // controls instead of turning into a machine-gun burst.
        {TEXT("Focus"),         EBus::UI,            -8.f, .014f, .045, .045, .045, 1},
        // A short back tick that lands with the surface, not with the click.
        {TEXT("Close"),         EBus::UI,            -3.f, .018f, .089979, .12, .10, 4},
        {TEXT("Research"),      EBus::Notifications, -1.f, 0.f,     .85, .30, .24, 3, .42f},
        {TEXT("Building"),      EBus::Notifications, -3.f, .015f,     .68, .24, .19, 1, .42f},
        {TEXT("Ship"),          EBus::Notifications, -2.f, 0.f,     .92, .28, .22, 2, .42f},
        {TEXT("Refit"),         EBus::Notifications, -3.f, 0.f,     .66, .24, .19, 1, .42f},
        {TEXT("Colony"),        EBus::Notifications,  0.f, 0.f,    1.18, .28, .22, 4, .42f},
        {TEXT("BattleStart"),   EBus::Notifications,  0.f, 0.f,     .84, .45, .35, 5, .42f},
        {TEXT("BattleEnd"),     EBus::Notifications, -1.f, 0.f,    1.05, .45, .35, 4, .42f},
        {TEXT("FireKinetic"),   EBus::SFX,           -2.f, .046f,    .284, .10, .06, 2},
        {TEXT("FireEnergy"),    EBus::SFX,           -2.f, .038f,     .38, .10, .07, 2},
        {TEXT("FirePlasma"),    EBus::SFX,           -1.f, .037f,    .568, .13, .08, 2},
        {TEXT("FireTorpedo"),   EBus::SFX,           -1.f, .030f,     .66, .16, .12, 2},
        {TEXT("ShieldImpact"),  EBus::SFX,           -2.f, .050f,    .462, .12, .08, 3},
        {TEXT("HullImpact"),    EBus::SFX,           -1.f, .048f,    .428, .12, .08, 3},
        {TEXT("ShipExplosion"), EBus::SFX,            0.f, .028f,    1.84, .32, .24, 6, .45f, .50},
        {TEXT("EnginePulse"),   EBus::SFX,           -4.f, .034f,     .63, .45, .35, 1},
        {TEXT("JumpTransit"),   EBus::SFX,           -1.f, .020f,     1.4, .60, .42, 4, .55f, .70},
        {TEXT("QuietSpace"),    EBus::SFX,            0.f, 0.f,    20.0, 0.,  0.,  0},
        {TEXT("CombatSpace"),   EBus::SFX,           -1.f, 0.f,    20.0, 0.,  0.,  0},
        // Menu loop: 12.215 s seamless track, trimmed so the bed sits under the UI
        // instead of 14 dB above the previous ambience. It plays on its own music group,
        // so regulating music never touches the combat and interface effects.
        {TEXT("TitleSpace"),    EBus::Music,         -8.f, 0.f,  12.215, 0.,  0.,  0},
        {TEXT("TitleDefenseLaser"), EBus::SFX,     -1.5f, .030f,    .44, .075, .060, 4},
        {TEXT("TitleRaiderLaser"),  EBus::SFX,     -2.4f, .045f,    .32, .065, .045, 3},
        {TEXT("TitleHullRupture"),  EBus::SFX,       -1.f, .020f,   1.68, .160, .085, 6, .48f, .46},
        // Tactical signatures live on the interface bus so a busy effects bus cannot
        // steal the acknowledgement, and every stance owns a distinct studio clip.
        {TEXT("TacticHold"),       EBus::UI,          -6.f, .012f,    .42, .20, .16, 2},
        {TEXT("TacticBreakthrough"), EBus::UI,        -5.f, .016f,    .52, .20, .16, 2},
        {TEXT("TacticShield"),     EBus::UI,          -6.f, .012f,    .50, .20, .16, 2},
        {TEXT("TacticKeepRange"),  EBus::UI,          -7.f, .012f,    .48, .20, .16, 2},
        {TEXT("Ability"),          EBus::Notifications,-3.f, .010f,    .72, .30, .24, 3, .46f},
        {TEXT("Victory"),          EBus::Notifications,-1.f, 0.f,      1.25, .40, .30, 6, .42f},
        {TEXT("Defeat"),           EBus::Notifications,-2.f, 0.f,      1.20, .40, .30, 6, .46f},
    };
    static_assert(UE_ARRAY_COUNT(Definitions) == CueCount);
    const FDefinition& Definition(EPaxAudioCue Cue)
    {
        return Definitions[static_cast<int32>(Cue)];
    }
    bool IsOneShot(EPaxAudioCue Cue)
    {
        return Cue < EPaxAudioCue::QuietSpace || (Cue >= EPaxAudioCue::TitleDefenseLaser && Cue < EPaxAudioCue::Count);
    }
    bool CanOutput(const UWorld* World)
    {
        return FApp::CanEverRenderAudio()&&!IsRunningDedicatedServer()&&World
            &&World->bAllowAudioPlayback&&World->GetNetMode()!=NM_DedicatedServer&&World->GetAudioDevice().IsValid();
    }
    int32 VoiceLimit(EPaxAudioBus Bus){return Bus==EPaxAudioBus::Notifications?2:3;}

    EPaxAudioCue SceneFor(UWorld& World, const UPaxCampaignSubsystem* Campaign)
    {
        const auto* Controller = Cast<APaxGalaxyPlayerController>(World.GetFirstPlayerController());
        const auto* Shell = Controller ? Controller->GetAppShell() : nullptr;
        if (!Shell || !Campaign || !Campaign->HasActiveGame() || Shell->GetScreen() < EPaxAppScreen::Galaxy)
        {
            return EPaxAudioCue::TitleSpace;
        }
        if (Shell->GetScreen() == EPaxAppScreen::Battle)
        {
            const auto* Battle = Campaign->GetCampaign()->FindBattle(Shell->GetSelectedBattleId());
            if (Battle && Battle->bActive) { return EPaxAudioCue::CombatSpace; }
        }
        return EPaxAudioCue::QuietSpace;
    }
}

UPaxGameAudioSubsystem* UPaxGameAudioSubsystem::Get(const UObject* Context)
{
    UWorld* World=Context?Context->GetWorld():nullptr;
    UGameInstance* Instance=World?World->GetGameInstance():nullptr;
    return Instance&&!IsRunningDedicatedServer()?Instance->GetSubsystem<UPaxGameAudioSubsystem>():nullptr;
}
void UPaxGameAudioSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if(IsRunningDedicatedServer()){return;}
    if(FSlateApplication::IsInitialized()){LastHoverPosition=FSlateApplication::Get().GetCursorPos();bHoverPositionInitialized=true;}
    Collection.InitializeDependency<UPaxCampaignSubsystem>();
    if(auto* Instance=GetGameInstance()){BindCampaign(Instance->GetSubsystem<UPaxCampaignSubsystem>());}
    Voices.Reserve(PreparedVoiceCount);
    PreparedComponents.Reserve(PreparedVoiceCount);
    AtmosphereComponents.Reserve(UE_ARRAY_COUNT(Atmosphere));
    Sounds.Reserve(CueCount);
    LastActionTimes.Reserve(128);
    LastCueTimes.Reserve(CueCount);
    FWorldDelegates::OnWorldCleanup.AddUObject(this,&ThisClass::HandleWorldCleanup);
    PreparationTickHandle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,&ThisClass::TickPrepareAudio));
}
void UPaxGameAudioSubsystem::Deinitialize()
{
    if(PreparationTickHandle.IsValid()){FTSTicker::GetCoreTicker().RemoveTicker(PreparationTickHandle);PreparationTickHandle.Reset();}
    FWorldDelegates::OnWorldCleanup.RemoveAll(this);
    BindCampaign(nullptr);ReleasePreparedAudio();Sounds.Reset();CueSink={};
    Super::Deinitialize();
}
bool UPaxGameAudioSubsystem::TickPrepareAudio(float DeltaSeconds)
{
    // Preparation belongs to world/device binding, never to an accepted cue.
    // The logical sink and unavailable-device paths cannot request any assets.
    if(CueSink){return true;}
    UWorld* World=GetWorld();
    if(!CanOutput(World)||!World->IsGameWorld()||World->bIsTearingDown)
    {
        if(PreparedWorld.IsValid()||SoundPreloadHandle.IsValid()||!PreparedComponents.IsEmpty()){ReleasePreparedAudio();}
        return true;
    }
    const uint32 DeviceId=World->GetAudioDevice().GetDeviceID();
    if(PreparedWorld.Get()!=World||PreparedDeviceId!=DeviceId)
    {
        ReleasePreparedAudio();PreparedWorld=World;PreparedDeviceId=DeviceId;
    }
    if(!bSoundPreloadRequested)
    {
        bSoundPreloadRequested=true;
        TArray<FSoftObjectPath> Paths;Paths.Reserve(CueCount);
        for(int32 Index=0;Index<CueCount;++Index)
        {
            if(IsValid(Sounds.FindRef(Index))){continue;}
            const FSoftObjectPath Path(SoundPath(static_cast<EPaxAudioCue>(Index)));
            if(FPackageName::DoesPackageExist(Path.GetLongPackageName())){Paths.AddUnique(Path);}
        }
        if(!Paths.IsEmpty())
        {
            // Retaining the handle pins completed assets until the map owns them.
            // Polling completion avoids a callback surviving world cleanup.
            SoundPreloadHandle=UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths));
        }
    }
    if(SoundPreloadHandle.IsValid()&&!SoundPreloadHandle->HasLoadCompleted()){return true;}
    if(bVoicePreparationAttempted)
    {
        if (PreparedComponents.Num() == PreparedVoiceCount) { RefreshAtmosphere(*World, DeltaSeconds); }
        return true;
    }
    bVoicePreparationAttempted=true;
    for(int32 Index=0;Index<CueCount;++Index)
    {
        if(IsValid(Sounds.FindRef(Index))){continue;}
        // ResolveObject only observes the completed async request; it never loads.
        if(auto* Wave=Cast<USoundWave>(FSoftObjectPath(SoundPath(static_cast<EPaxAudioCue>(Index))).ResolveObject()))
        {Sounds.Add(Index,Wave);}
    }
    SoundPreloadHandle.Reset();
    USoundWave* Seed=Sounds.FindRef(static_cast<int32>(EPaxAudioCue::Click));
    if(!IsValid(Seed)){return true;}
    for(int32 Index=0;Index<PreparedVoiceCount;++Index)
    {
        // CreateSound2D does not start playback. These eight registered, GC-owned
        // components survive individual cues and are destroyed only on unbinding.
        UAudioComponent* Component=UGameplayStatics::CreateSound2D(World,Seed,1.f,1.f,0.f,nullptr,false,false);
        if(!Component)
        {
            for(auto& Prepared:PreparedComponents){if(IsValid(Prepared.Get())){Prepared->DestroyComponent();}}
            PreparedComponents.Reset();return true;
        }
        Component->bCanPlayMultipleInstances=false;
        PreparedComponents.Add(Component);
    }
    return true;
}
void UPaxGameAudioSubsystem::HandleWorldCleanup(UWorld* World,bool,bool)
{if(PreparedWorld.Get()==World){ReleasePreparedAudio();}}
void UPaxGameAudioSubsystem::ReleasePreparedAudio()
{
    if(SoundPreloadHandle.IsValid()){SoundPreloadHandle->CancelHandle();SoundPreloadHandle.Reset();}
    for(auto& Component:PreparedComponents)
    {if(IsValid(Component.Get())){Component->Stop();Component->DestroyComponent();}}
    StopAtmosphere();
    for (const auto& Component : AtmosphereComponents)
    {
        if (IsValid(Component.Get())) { Component->DestroyComponent(); }
    }
    AtmosphereComponents.Reset();
    PreparedComponents.Reset();Voices.Reset();LastActionTimes.Reset();LastCueTimes.Reset();
    PreparedWorld.Reset();PreparedDeviceId=MAX_uint32;
    bSoundPreloadRequested=false;bVoicePreparationAttempted=false;bAtmospherePreparationAttempted=false;
    // Device rebinding does not consume pending host-command acknowledgements.
}

void UPaxGameAudioSubsystem::RefreshAtmosphere(UWorld& World, float DeltaSeconds)
{
    static const bool bDeviceProbe = []
    {
        FString Output;
        return FParse::Value(FCommandLine::Get(), TEXT("PaxAudioDeviceAudit="), Output);
    }();
    if (bDeviceProbe) { return; }

    const EPaxAudioCue Scene = SceneFor(World, Campaign);
    // Every bed is mixed on the group its cue declares: the menu loop is music, the quiet
    // and combat beds stay with the effects. A muted group silences only its own beds.
    if (Gain(Definition(Scene).Bus) <= 0.f)
    {
        if (ActiveAtmosphere != INDEX_NONE) { StopAtmosphere(); }
        return;
    }
    USoundWave* Wave = Sounds.FindRef(static_cast<int32>(Scene));
    if (!IsValid(Wave) || !Wave->bLooping) { return; }

    if (!bAtmospherePreparationAttempted)
    {
        bAtmospherePreparationAttempted = true;
        // A separate two-component pool permits crossfades without stealing
        // a command or an impact from the eight prepared one-shot voices.
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Atmosphere); ++Index)
        {
            auto* Component = UGameplayStatics::CreateSound2D(&World, Wave, 0.f, 1.f, 0.f, nullptr, false, false);
            if (!Component) { break; }
            Component->bCanPlayMultipleInstances = false;
            AtmosphereComponents.Add(Component);
        }
    }
    if (AtmosphereComponents.Num() != UE_ARRAY_COUNT(Atmosphere)) { return; }

    if (ActiveAtmosphere == INDEX_NONE || Atmosphere[ActiveAtmosphere].Cue != Scene)
    {
        const int32 Next = ActiveAtmosphere == 0 ? 1 : 0;
        auto& Incoming = Atmosphere[Next];
        UAudioComponent* Component = AtmosphereComponents[Next];
        if (Incoming.Cue == Scene && Component->IsPlaying())
        {
            ActiveAtmosphere = Next;
        }
        else if (Incoming.Blend <= .035f)
        {
            Component->Stop();
            Incoming = {Scene, 0.f, 0.f};
            Component->SetSound(Wave);
            Component->SetVolumeMultiplier(0.f);
            Component->Play();
            ActiveAtmosphere = Next;
            PublishBedCue(Scene);
        }
    }

    // The same side-effect-free decision the automation suite exercises: running cue
    // rows in, target and window out. This method only applies smoothing and bus gain.
    GetRunningDuckCues(DuckScratch);
    const FPaxAudioDuckDecision Duck=DecideBedDuck(DuckScratch,Now());
    const float Frame = FMath::Clamp(DeltaSeconds, 0.f, .1f);
    AtmosphereDuck = FMath::FInterpTo(AtmosphereDuck, Duck.Target, Frame, Duck.Target < 1.f ? 12.f : 2.f);
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Atmosphere); ++Index)
    {
        auto& Layer = Atmosphere[Index];
        if (Layer.Cue == EPaxAudioCue::Count) { continue; }
        auto* Component = AtmosphereComponents[Index].Get();
        const bool bActive = Index == ActiveAtmosphere;
        Layer.Blend = FMath::FInterpConstantTo(Layer.Blend, bActive ? 1.f : 0.f, Frame, .8f);
        if (!bActive && Layer.Blend <= 0.f)
        {
            Component->Stop();
            Layer = {};
            continue;
        }
        const float Multiplier = Gain(Definition(Layer.Cue).Bus) * AtmosphereDuck * Layer.Blend
            * DbToLinear(Definition(Layer.Cue).TrimDb);
        // Relative comparison keeps very quiet but unmuted settings audible.
        if (!FMath::IsNearlyEqual(Multiplier, Layer.AppliedVolume, FMath::Max(Multiplier * .004f, 1.e-9f)))
        {
            Component->SetVolumeMultiplier(Multiplier);
            Layer.AppliedVolume = Multiplier;
        }
    }
}

void UPaxGameAudioSubsystem::StopAtmosphere()
{
    for (const auto& Component : AtmosphereComponents)
    {
        if (IsValid(Component.Get())) { Component->Stop(); }
    }
    for (auto& Layer : Atmosphere) { Layer = {}; }
    ActiveAtmosphere = INDEX_NONE;
    AtmosphereDuck = 1.f;
}

float UPaxGameAudioSubsystem::DbToLinear(float Decibels)
{
    if(!FMath::IsFinite(Decibels)||Decibels<=-60.f){return 0.f;}
    return FMath::Pow(10.f,FMath::Min(0.f,Decibels)/20.f);
}
FString UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue Cue)
{
    if (Cue >= EPaxAudioCue::Count) { return {}; }
    const TCHAR* Name = Definition(Cue).Name;
    return FString::Printf(TEXT("/Game/Pax/Audio/Studio/S_%s.S_%s"), Name, Name);
}
// The one place a cue length leaves the table. Anything that must end together with
// a cue (the order-result flash) reads it through PaxAudioCueTiming instead of
// keeping its own copy of the number.
float PaxAudioCueTiming::OrderAcceptedSeconds()
{
    return float(Definition(EPaxAudioCue::OrderAccepted).Duration);
}
float PaxAudioCueTiming::OrderRejectedSeconds()
{
    return float(Definition(EPaxAudioCue::OrderRejected).Duration);
}
void UPaxGameAudioSubsystem::PublishBedCue(EPaxAudioCue Cue)
{
    if (!CueSink || Cue >= EPaxAudioCue::Count) { return; }
    const auto& Bed = Definition(Cue);
    const float Volume = Gain(Bed.Bus) * DbToLinear(Bed.TrimDb);
    CueSink({Cue, Bed.Bus, SoundPath(Cue), Volume, 1.f});
}
double UPaxGameAudioSubsystem::Now() const{return TestingTime>=0.?TestingTime:FPlatformTime::Seconds();}
float UPaxGameAudioSubsystem::Gain(EPaxAudioBus Bus) const
{
    const auto* Settings=UPaxGameUserSettings::GetPaxSettings();
    // Only a regulator's explicit mute floor is silent. A quiet, unmuted
    // master and bus may legitimately sum below -60dB without becoming mute.
    return DbToLinear(Settings?Settings->GetAudioGainDb(EPaxAudioBus::Master):-6.f)
        *DbToLinear(Settings?Settings->GetAudioGainDb(Bus):-12.f);
}
bool UPaxGameAudioSubsystem::PlayCue(EPaxAudioCue Cue,FName Action,int32 ActionId,float VolumeScale)
{
    if (!IsOneShot(Cue)) { return false; }
    // The recording sink is an explicit logical test boundary. Normal playback
    // must have a real device BEFORE any package or SoundWave is requested.
    if(!CueSink)
    {
        UWorld* World=GetWorld();
        if(!CanOutput(World)||World->bIsTearingDown||PreparedWorld.Get()!=World
            ||PreparedDeviceId!=World->GetAudioDevice().GetDeviceID()||PreparedComponents.Num()!=PreparedVoiceCount){return false;}
    }
    const auto& Def = Definition(Cue);
    const float Volume = Gain(Def.Bus) * DbToLinear(Def.TrimDb) * FMath::Clamp(VolumeScale,0.f,1.f);
    if (Volume<=0.f) { return false; }
    USoundWave* Wave = CueSink ? nullptr : Sounds.FindRef(static_cast<int32>(Cue));
    if (!CueSink && !IsValid(Wave)) { return false; }
    const double Time=Now();
    Voices.RemoveAll([&](const FVoice& Voice){return CueSink?Voice.Until<=Time:!Voice.Component.IsValid()||!Voice.Component->IsPlaying();});
    const uint64 Key=((uint64(GetTypeHash(Action))<<32)|uint32(ActionId))^((uint64(Cue)+1)*0x9e3779b97f4a7c15ULL);
    if(const double* Last=LastActionTimes.Find(Key);Last&&Time-*Last<Def.RepeatDelay){return false;}
    if(const double* Last=LastCueTimes.Find(Cue);Last&&Time-*Last<Def.FamilyDelay){return false;}
    int32 BusVoices = 0;
    int32 Replace = INDEX_NONE;
    int32 LowestPriority = Def.Priority;
    for (int32 Index = 0; Index < Voices.Num(); ++Index)
    {
        const auto& Voice = Voices[Index];
        if (Voice.Bus != Def.Bus) { continue; }
        ++BusVoices;
        const int32 Priority = Definition(Voice.Cue).Priority;
        if (Priority < LowestPriority)
        {
            Replace = Index;
            LowestPriority = Priority;
        }
    }
    UAudioComponent* Component=nullptr;double Duration=Def.Duration;
    if (Voices.Num() >= PreparedVoiceCount || BusVoices >= VoiceLimit(Def.Bus))
    {
        if (Replace == INDEX_NONE) { return false; }
        Component = Voices[Replace].Component.Get();
        if (Component) { Component->Stop(); }
        Voices.RemoveAtSwap(Replace);
    }
    // Variation stays local and is derived from emitted cues, never simulation RNG.
    const uint32 Step = (EmissionSequence++ * 53u + static_cast<uint32>(Cue) * 37u) % 101u;
    const float Pitch = 1.f + (float(Step) / 50.f - 1.f) * Def.PitchSpan;
    if(!CueSink)
    {
        if (!Component)
        {
            for (const auto& Prepared : PreparedComponents)
            {
                if (IsValid(Prepared.Get()) && !Prepared->IsPlaying()) { Component = Prepared.Get(); break; }
            }
        }
        if(!Component){return false;}
        if(Component->Sound!=Wave){Component->SetSound(Wave);}
        Component->SetPitchMultiplier(Pitch);
        Component->SetVolumeMultiplier(Volume);Component->Play();
        Duration=FMath::Clamp(double(Wave->GetDuration()),.05,30.);
    }
    if(LastActionTimes.Num()>=128&&!LastActionTimes.Contains(Key))
    {
        uint64 Oldest=0;double At=TNumericLimits<double>::Max();
        for(const auto& Pair:LastActionTimes){if(Pair.Value<At){At=Pair.Value;Oldest=Pair.Key;}}
        LastActionTimes.Remove(Oldest);
    }
    LastActionTimes.Add(Key,Time);
    LastCueTimes.Add(Cue,Time);
    Voices.Add({Cue,Def.Bus,Time,Time+Duration/Pitch,Component});
    if(CueSink){CueSink({Cue,Def.Bus,SoundPath(Cue),Volume,Pitch});}
    return true;
}
void UPaxGameAudioSubsystem::GetRunningDuckCues(TArray<FPaxAudioDuckCue>& Out) const
{
    Out.Reset();
    Out.Reserve(Voices.Num());
    for(const FVoice& Voice:Voices)
    {
        const FDefinition& Def=Definition(Voice.Cue);
        Out.Add({Voice.Cue,Voice.Start,Voice.Until,Def.DuckTo,Def.DuckSeconds});
    }
}
FPaxAudioDuckDecision UPaxGameAudioSubsystem::DecideBedDuck(TConstArrayView<FPaxAudioDuckCue> Cues,double Time)
{
    FPaxAudioDuckDecision Result;Result.Until=Time;
    for(const FPaxAudioDuckCue& Cue:Cues)
    {
        if(Cue.DuckTo>=1.f){continue;}
        // Notifications carry DuckSeconds=0 and therefore duck for their whole delivered
        // clip; impacts use a short explicit window so a long tail does not pump the bed.
        const double Window=Cue.DuckSeconds>0. ? Cue.DuckSeconds : FMath::Max(0.,Cue.Until-Cue.Start);
        const double End=Cue.Start+Window;
        if(Time>=End){continue;}
        if(Cue.DuckTo<Result.Target||(Cue.DuckTo==Result.Target&&End>Result.Until))
        {Result.Target=Cue.DuckTo;Result.Until=End;}
    }
    return Result;
}
void UPaxGameAudioSubsystem::NotifyHover(FName Action,int32 ActionId)
{
    if(Action.IsNone()){return;}
    // A rebuilt widget under a stationary cursor is not a new hover action.
    if(!CueSink)
    {
        if(!FSlateApplication::IsInitialized()){return;}
        const FVector2D Position=FSlateApplication::Get().GetCursorPos();
        if(bHoverPositionInitialized&&Position.Equals(LastHoverPosition,.5)){return;}
        LastHoverPosition=Position;bHoverPositionInitialized=true;
    }
    PlayCue(EPaxAudioCue::Hover,Action,ActionId);
}
void UPaxGameAudioSubsystem::NotifyFocus(FName Action,int32 ActionId)
{
    // No cursor test here: gamepad and keyboard focus must be audible even when the
    // mouse is parked elsewhere. Hover keeps its own 180 ms cursor-aware rule.
    if(Action.IsNone()){return;}
    PlayCue(EPaxAudioCue::Focus,Action,ActionId);
}
void UPaxGameAudioSubsystem::NotifyClose(FName Action,int32 ActionId)
{
    if(Action.IsNone()){return;}
    PlayCue(EPaxAudioCue::Close,Action,ActionId);
}
void UPaxGameAudioSubsystem::NotifyClick(FName Action,int32 ActionId)
{
    // These already produce one contextual RTS selection or a post-change
    // volume preview. UI refreshes never call this method.
    if(Action.IsNone()||Action==TEXT("FleetGroup")||Action==TEXT("SelectShip")||Action==TEXT("SelectFleet")||Action==TEXT("AudioVolume")){return;}
    PlayCue(EPaxAudioCue::Click,Action,ActionId);
}
void UPaxGameAudioSubsystem::NotifySelection(){PlayCue(EPaxAudioCue::Selection,TEXT("RTSSelection"));}
void UPaxGameAudioSubsystem::NotifyOrderResult(bool bAccepted)
{PlayCue(bAccepted?EPaxAudioCue::OrderAccepted:EPaxAudioCue::OrderRejected,TEXT("CommandResult"));}
void UPaxGameAudioSubsystem::NotifyTactic(EPaxCampaignTactic Tactic)
{
    const EPaxAudioCue Cue = Tactic==EPaxCampaignTactic::Breakthrough ? EPaxAudioCue::TacticBreakthrough
        : Tactic==EPaxCampaignTactic::Shield ? EPaxAudioCue::TacticShield
        : Tactic==EPaxCampaignTactic::KeepRange ? EPaxAudioCue::TacticKeepRange : EPaxAudioCue::TacticHold;
    // The generic order result still owns the acknowledgement. This quieter layer
    // gives each stance its own identity without stealing combat impact voices.
    PlayCue(Cue,TEXT("TacticStance"),static_cast<int32>(Tactic),.45f);
}
void UPaxGameAudioSubsystem::NotifyOutcome(EPaxCampaignOutcome Outcome)
{
    if(Outcome==EPaxCampaignOutcome::Victory){PlayCue(EPaxAudioCue::Victory,TEXT("CampaignOutcome"));}
    else if(Outcome==EPaxCampaignOutcome::Defeat){PlayCue(EPaxAudioCue::Defeat,TEXT("CampaignOutcome"));}
}
void UPaxGameAudioSubsystem::MarkRemoteCommandPending(){PendingRemoteCommands=FMath::Min(32,PendingRemoteCommands+1);}
bool UPaxGameAudioSubsystem::ConfirmRemoteCommandResult(bool bAccepted)
{
    if(PendingRemoteCommands<=0){return false;}
    --PendingRemoteCommands;NotifyOrderResult(bAccepted);return true;
}
void UPaxGameAudioSubsystem::BindCampaign(UPaxCampaignSubsystem* Session)
{
    if(Campaign){Campaign->OnCampaignChanged.RemoveAll(this);Campaign->OnCampaignReplaced.RemoveAll(this);}
    Campaign=Session;
    if(Campaign)
    {
        Campaign->OnCampaignChanged.AddUObject(this,&ThisClass::HandleCampaignChanged);
        Campaign->OnCampaignReplaced.AddUObject(this,&ThisClass::HandleCampaignReplaced);
        LastOutcome=Campaign->GetOutcome();
        ResetEventCursor(Campaign->GetCampaign()->GetState());
    }
    else{StopAll();LastOwnedShipSystems.Reset();LastEventSequence=0;LastOutcome=EPaxCampaignOutcome::Ongoing;}
}
void UPaxGameAudioSubsystem::ObserveEvents(const FPaxCampaignState& State,int32 PlayerEmpireId)
{
    for(const auto& Event:State.Events)
    {
        if(Event.Sequence<=LastEventSequence){continue;}
        LastEventSequence=Event.Sequence;
        bool Relevant=Event.EmpireId==PlayerEmpireId;
        if(!Relevant&&(Event.Kind==EPaxCampaignEventKind::BattleStarted||Event.Kind==EPaxCampaignEventKind::BattleEnded))
        {
            for(const auto& Battle:State.Battles)
            {
                if(Battle.Id!=Event.EntityId){continue;}
                TSet<int32> Participants;Participants.Reserve(static_cast<int32>(Battle.ShipIds.size()));
                for(int32 ShipId:Battle.ShipIds){Participants.Add(ShipId);}
                for(const auto& Ship:State.Ships){if(Ship.OwnerEmpireId==PlayerEmpireId&&Participants.Contains(Ship.Id)){Relevant=true;break;}}
                break;
            }
        }
        if(!Relevant){continue;}
        EPaxAudioCue Cue;
        switch(Event.Kind)
        {
        case EPaxCampaignEventKind::ResearchCompleted:Cue=EPaxAudioCue::Research;break;
        case EPaxCampaignEventKind::BuildingCompleted:Cue=EPaxAudioCue::Building;break;
        case EPaxCampaignEventKind::ShipCompleted:Cue=EPaxAudioCue::Ship;break;
        case EPaxCampaignEventKind::RefitCompleted:Cue=EPaxAudioCue::Refit;break;
        case EPaxCampaignEventKind::Colonized:Cue=EPaxAudioCue::Colony;break;
        case EPaxCampaignEventKind::BattleStarted:Cue=EPaxAudioCue::BattleStart;break;
        case EPaxCampaignEventKind::BattleEnded:Cue=EPaxAudioCue::BattleEnd;break;
        case EPaxCampaignEventKind::AbilityExecuted:Cue=EPaxAudioCue::Ability;break;
        case EPaxCampaignEventKind::AbilityFailed:Cue=EPaxAudioCue::OrderRejected;break;
        case EPaxCampaignEventKind::Arrived:
        {
            const int32* Previous = LastOwnedShipSystems.Find(Event.EntityId);
            Cue = Previous && *Previous != Event.SystemId ? EPaxAudioCue::JumpTransit : EPaxAudioCue::EnginePulse;
            LastOwnedShipSystems.Add(Event.EntityId, Event.SystemId);
            break;
        }
        case EPaxCampaignEventKind::JumpDetected:Cue=EPaxAudioCue::JumpTransit;break;
        default:continue;
        }
        PlayCue(Cue,TEXT("CampaignEvent"),static_cast<int32>(Event.Sequence&0x7fffffff));
    }
    RememberShipSystems(State, PlayerEmpireId);
}
void UPaxGameAudioSubsystem::RememberShipSystems(const FPaxCampaignState& State, int32 PlayerEmpireId)
{
    LastOwnedShipSystems.Reset();
    for (const auto& Ship : State.Ships)
    {
        if (Ship.OwnerEmpireId == PlayerEmpireId && Ship.Hull > 0) { LastOwnedShipSystems.Add(Ship.Id, Ship.SystemId); }
    }
}
void UPaxGameAudioSubsystem::ResetEventCursor(const FPaxCampaignState& State)
{
    StopAll();
    LastEventSequence=State.NextEventSequence?State.NextEventSequence-1:0;
    RememberShipSystems(State, Campaign ? Campaign->GetPlayerEmpireId() : INDEX_NONE);
}
void UPaxGameAudioSubsystem::HandleCampaignChanged()
{
    if(!Campaign){return;}
    const auto& State=Campaign->GetCampaign()->GetState();
    const EPaxCampaignOutcome Outcome=Campaign->GetOutcome();
    const bool bOutcomeChanged=Outcome!=LastOutcome;
    LastOutcome=Outcome;
    if (!CueSink && !CanOutput(GetWorld()))
    {
        LastEventSequence=State.NextEventSequence?State.NextEventSequence-1:0;
        RememberShipSystems(State, Campaign->GetPlayerEmpireId());
        return;
    }
    ObserveEvents(State,Campaign->GetPlayerEmpireId());
    if(bOutcomeChanged){NotifyOutcome(Outcome);}
}
void UPaxGameAudioSubsystem::HandleCampaignReplaced()
{
    if(Campaign)
    {
        LastOutcome=Campaign->GetOutcome();
        ResetEventCursor(Campaign->GetCampaign()->GetState());
    }
}
void UPaxGameAudioSubsystem::RefreshVolumes()
{
    for (const auto& Voice : Voices)
    {
        if (Voice.Component.IsValid())
        {
            Voice.Component->SetVolumeMultiplier(Gain(Voice.Bus) * DbToLinear(Definition(Voice.Cue).TrimDb));
        }
    }
    // Atmosphere beds follow their own group: muting music leaves combat ambience alone
    // and muting the effects group stops only the beds that live there.
    if (ActiveAtmosphere != INDEX_NONE && Atmosphere[ActiveAtmosphere].Cue < EPaxAudioCue::Count
        && Gain(Definition(Atmosphere[ActiveAtmosphere].Cue).Bus) <= 0.f) { StopAtmosphere(); }
}
void UPaxGameAudioSubsystem::StopAll()
{
    for(const auto& Voice:Voices){if(Voice.Component.IsValid()){Voice.Component->Stop();}}
    StopAtmosphere();
    Voices.Reset();LastActionTimes.Reset();LastCueTimes.Reset();PendingRemoteCommands=0;
}
void UPaxGameAudioSubsystem::SetCueSinkForTesting(TFunction<void(const FPaxAudioEmission&)> Sink)
{StopAll();ReleasePreparedAudio();CueSink=MoveTemp(Sink);}
void UPaxGameAudioSubsystem::SetTimeForTesting(double Seconds)
{TestingTime=FMath::IsFinite(Seconds)?FMath::Max(0.,Seconds):-1.;}

FPaxAudioRuntimeDiagnostics UPaxGameAudioSubsystem::GetRuntimeDiagnostics() const
{
    FPaxAudioRuntimeDiagnostics Result;Result.bRecordingSink=bool(CueSink);
    for(const auto& Component:PreparedComponents){if(IsValid(Component.Get())){++Result.PreparedVoiceCapacity;}}
    for(const auto& Pair:Sounds)
    {
        if(const USoundWave* Wave=Pair.Value.Get())
        {Result.Sounds.Add({Wave->GetPathName(),Wave->GetDuration(),Wave->GetSampleRateForCurrentPlatform(),Wave->NumChannels});}
    }
    Result.Sounds.Sort([](const FPaxAudioSoundDiagnostics& A,const FPaxAudioSoundDiagnostics& B){return A.Path<B.Path;});
    for(const auto& Voice:Voices)
    {
        if(const UAudioComponent* Component=Voice.Component.Get())
        {
            const USoundBase* Sound=Component->Sound;
            Result.Voices.Add({Sound?Sound->GetPathName():FString(),Component->IsActive(),Component->IsPlaying(),static_cast<int32>(Component->GetPlayState()),Component->GetUniqueID()});
        }
    }
    return Result;
}
