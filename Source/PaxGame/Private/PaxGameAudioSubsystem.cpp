#include "PaxGameAudioSubsystem.h"

#include "PaxCampaignSubsystem.h"
#include "PaxAppShellWidget.h"
#include "PaxAudioCueTiming.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxGameUserSettings.h"
#include "PaxSharedCombatPresentation.h"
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
#include "Sound/SoundSubmix.h"
#include "Subsystems/SubsystemCollection.h"
#include "Algo/StableSort.h"
#include <algorithm>
#include <cmath>

namespace
{
    constexpr int32 PreparedVoiceCount=8;
    constexpr int32 BedVoiceCapacity=6;
    constexpr float DuckAttackSeconds=.06f;
    constexpr float DuckReleaseSeconds=.32f;
    constexpr int32 CriticalVoiceReserve=1;
    constexpr int32 FamilyDensityCaps[]={3,6,8,4,4};
    constexpr int32 GlobalDensityCap=14;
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
        {TEXT("Hover"),         EBus::UI,            -8.f, .022f, .055167, .18, .18, 0},
        {TEXT("Click"),         EBus::UI,             0.f, .028f, .097125, .08, 0.,  2},
        {TEXT("Selection"),     EBus::UI,            -2.f, .022f, .379875, .22, .08, 3},
        {TEXT("OrderAccepted"), EBus::SFX,           -2.f, .016f, .289854, .10, .08, 3},
        {TEXT("OrderRejected"), EBus::SFX,           -1.f, 0.f,   .1045, .20, .15, 5},
        // Focus is deliberately shorter than Hover and never consults the cursor.
        // Its lean repeat windows let a held direction tick across a real grid of
        // controls instead of turning into a machine-gun burst.
        {TEXT("Focus"),         EBus::UI,            -9.5f, .014f, .045, .045, .045, 1},
        // A short back tick that lands with the surface, not with the click.
        {TEXT("Close"),         EBus::UI,            -4.5f, .018f, .089979, .12, .10, 4},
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
        // A shield failure gets its own collapse, not the deflection cue at a lower
        // gain: the barrier hum falls, cracks once and loses its upper band.
        {TEXT("ShieldBreak"),   EBus::SFX,           -1.f, .026f,    .56, .20, .16, 4, .42f},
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
        // Explicit menu semantics: a confirmation is not the same event as the
        // generic pointer click, and a cancelled surface is not a close tick.
        {TEXT("Confirm"),         EBus::UI,            -3.f, .010f,    .22, .10, .08, 4},
        {TEXT("Cancel"),          EBus::UI,            -4.f, .012f,    .18, .10, .08, 3},
        {TEXT("Error"),           EBus::UI,            -1.f, 0.f,      .34, .20, .15, 5},
        {TEXT("Warning"),         EBus::UI,            -3.f, 0.f,      .28, .16, .12, 4},
        {TEXT("RaceSelect"),      EBus::UI,            -5.f, .018f,    .58, .18, .14, 3},
        {TEXT("RoundStart"),      EBus::Notifications, 0.f, 0.f,      .54, .18, .14, 5, .42f},
        {TEXT("TacticClashCounter"),      EBus::SFX, -2.f, .020f,    .64, .15, .12, 4},
        {TEXT("TacticClashBreakthrough"), EBus::SFX, -1.f, .018f,    .62, .15, .12, 5},
        {TEXT("TacticClashStalemate"),    EBus::SFX, -3.f, .012f,    .66, .18, .14, 3},
        {TEXT("TacticClashDistance"),     EBus::SFX, -3.f, .018f,    .60, .15, .12, 3},
        {TEXT("MusicGalaxy"),     EBus::Music,         -8.f, 0.f,    20.0, 0., 0., 0},
        {TEXT("MusicTension"),    EBus::Music,          2.f, 0.f,    20.0, 0., 0., 0},
        // Incoming player fire answers with the material that took the hit. These
        // are separate from the watched-hit ShieldImpact/HullImpact cues so the
        // player can hear their own hull and a foreign exchange as different events.
        {TEXT("IncomingShield"),  EBus::SFX,           -3.f, .035f,    .34, .10, .06, 3},
        {TEXT("IncomingHull"),    EBus::SFX,           -1.f, .030f,    .62, .12, .08, 4},
        // A critical hit owns the longest, lowest layer and briefly pulls the bed
        // down through the same duck table every other cue uses.
        {TEXT("IncomingCritical"),EBus::SFX,            0.f, .018f,    .95, .18, .12, 6, .40f, .42},
        // Combat telemetry transitions are reactive presentation only. Each one
        // owns a distinct file; the two long outcome cues duck the bed deeply, while
        // ticks and report navigation stay out of the music's way.
        {TEXT("ShieldRecharge"), EBus::SFX,           -5.f, .025f,    .72, .20, .14, 3, .70f, .35},
        {TEXT("DotTick"),        EBus::SFX,           -2.f, .030f,    .26, .08, .05, 2},
        {TEXT("EmptyMagazine"),  EBus::SFX,           -1.f, .018f,    .34, .24, .18, 4, .76f, .18},
        {TEXT("CrewLoss"),       EBus::SFX,           -1.f, .020f,    .58, .28, .22, 4, .62f, .36},
        {TEXT("MoraleShift"),    EBus::SFX,           -2.f, .026f,    .48, .24, .18, 3, .68f, .30},
        {TEXT("BattleVictory"),  EBus::SFX,            0.f, .015f,   1.40, .50, .38, 7, .35f, .70},
        {TEXT("BattleDefeat"),   EBus::SFX,            0.f, .015f,   1.35, .50, .38, 7, .40f, .65},
        {TEXT("ReportOpen"),     EBus::Report,        -3.f, .015f,    .52, .14, .10, 4, .72f, .28},
        {TEXT("ReportPage"),     EBus::Report,        -4.f, .020f,    .22, .08, .06, 3},
        {TEXT("ReportReveal"),   EBus::Report,        -3.f, .018f,    .31, .10, .08, 3, .80f, .16},
        {TEXT("ReportClose"),    EBus::Report,        -4.f, .020f,    .26, .10, .08, 3},
        // The three final in-combat answers. Miss is deliberately airy and has
        // no impact body; adaptation rises like a learned response; AmmoLow is
        // the early feed warning, leaving EmptyMagazine as the final dry clack.
        {TEXT("Miss"),           EBus::SFX,           -2.f, .024f,    .24, .10, .07, 2},
        {TEXT("ShieldAdaptation"), EBus::SFX,        -3.f, .020f,    .62, .26, .18, 3, .66f, .30},
        {TEXT("AmmoLow"),        EBus::SFX,           -2.f, .020f,    .36, .22, .16, 4, .72f, .20},
    };
    static_assert(UE_ARRAY_COUNT(Definitions) == CueCount);
    // One documented calibration table for every logical mix group. The runtime
    // applies TrimDb and the two filters at cue dispatch; the same values are
    // exported into the capture report for the offline meter.
    constexpr FPaxAudioBusCalibration BusCalibration[] = {
        {TEXT("Master"),       -20.f, -14.f, -1.f,  0.f,  20.f, 20000.f, -18.f, 2.0f, 10.f, 120.f},
        {TEXT("UI"),           -46.f, -23.f, -6.f,  1.f, 120.f, 12000.f, -20.f, 2.0f, 12.f, 120.f},
        {TEXT("SFX"),          -35.f, -19.5f, -3.f, 1.f,  45.f, 16000.f, -18.f, 2.5f, 12.f, 140.f},
        {TEXT("Notifications"),-29.f, -20.5f, -6.f, 1.f,  70.f, 14000.f, -20.f, 2.0f, 12.f, 120.f},
        {TEXT("Music"),        -37.f, -21.5f, -8.f, 5.f,  35.f,  9000.f, -24.f, 1.8f, 10.f, 200.f},
        {TEXT("Report"),       -34.f, -26.5f, -6.f,  0.f, 120.f, 12000.f, -22.f, 1.8f, 12.f, 140.f},
    };
    static_assert(UE_ARRAY_COUNT(BusCalibration) == static_cast<int32>(EPaxAudioBus::Count));
    const FDefinition& Definition(EPaxAudioCue Cue)
    {
        return Definitions[static_cast<int32>(Cue)];
    }
    bool IsOneShot(EPaxAudioCue Cue)
    {
        // The two added music loops are beds, not one-shots; every other cue from
        // the title-combat block onward owns a finite one-shot lease.
        return Cue < EPaxAudioCue::QuietSpace
            || (Cue >= EPaxAudioCue::TitleDefenseLaser && Cue < EPaxAudioCue::MusicGalaxy)
            || (Cue >= EPaxAudioCue::IncomingShield && Cue < EPaxAudioCue::Count);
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
    AtmosphereComponents.Reserve(BedVoiceCapacity);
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
    EnsureMixRouting();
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
void UPaxGameAudioSubsystem::EnsureMixRouting()
{
    if(MasterMixSubmix){return;}
    MasterMixSubmix=LoadObject<USoundSubmix>(nullptr,TEXT("/Game/Pax/Audio/Mix/SM_PaxMaster.SM_PaxMaster"));
    if(!MasterMixSubmix){return;}
    static const TCHAR* Paths[]={
        TEXT("/Game/Pax/Audio/Mix/SM_PaxUI.SM_PaxUI"),
        TEXT("/Game/Pax/Audio/Mix/SM_PaxSFX.SM_PaxSFX"),
        TEXT("/Game/Pax/Audio/Mix/SM_PaxNotifications.SM_PaxNotifications"),
        TEXT("/Game/Pax/Audio/Mix/SM_PaxMusic.SM_PaxMusic"),
        TEXT("/Game/Pax/Audio/Mix/SM_PaxReport.SM_PaxReport"),
    };
    for(const TCHAR* Path:Paths)
    {
        if(USoundSubmix* Bus=LoadObject<USoundSubmix>(nullptr,Path))
        {
            // Parent links are runtime-only here so the authored bus assets stay
            // independent and the master root can be swapped without resaving them.
            Bus->SetParentSubmix(MasterMixSubmix,false);
            BusMixSubmixes.Add(Bus);
        }
    }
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

void UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue Scene,TArray<FPaxAudioBedLayer>& Out)
{
    GetBedPlan(Scene,Out,0.f);
}

float UPaxGameAudioSubsystem::EvaluateThreatLevel(const FPaxCampaign& Domain,int32 PlayerEmpireId)
{
    const FPaxCampaignState& State=Domain.GetState();
    if (!State.bActive || !Domain.FindEmpire(PlayerEmpireId)) { return 0.f; }
    if (Domain.GetOutcome(PlayerEmpireId)!=EPaxCampaignOutcome::Ongoing) { return 0.f; }

    const auto OwnColonyInSystem=[&](int32 SystemId)
    {
        for (const auto& Planet:State.Planets)
        {
            if (Planet.OwnerEmpireId==PlayerEmpireId && !Planet.bDestroyed && Planet.SystemId==SystemId)
            {
                return true;
            }
        }
        return false;
    };

    float Threat=0.f;

    // An ongoing battle with one of our own ships is the clearest signal. A
    // critically damaged hull or a battle over our own colony raises the urgency.
    for (const auto& Battle:State.Battles)
    {
        if (!Battle.bActive) { continue; }
        bool bOwnShip=false,bCriticalHull=false;
        for (const auto& Ship:State.Ships)
        {
            if (Ship.BattleId!=Battle.Id || Ship.OwnerEmpireId!=PlayerEmpireId || Ship.Hull<=0) { continue; }
            bOwnShip=true;
            if (Ship.MaxHull>0 && static_cast<int64>(Ship.Hull)*100 < static_cast<int64>(Ship.MaxHull)*35)
            {
                bCriticalHull=true;
            }
        }
        if (!bOwnShip) { continue; }
        float Local=0.75f;
        if (bCriticalHull) { Local+=0.10f; }
        if (OwnColonyInSystem(Battle.SystemId)) { Local+=0.10f; }
        Threat=FMath::Max(Threat,FMath::Min(Local,1.f));
    }

    // Hostile living ships sitting in one of our colony systems. One contact is a
    // clear warning; several contacts raise the pressure further.
    int32 HostileContacts=0;
    for (const auto& Other:State.Ships)
    {
        if (Other.Hull<=0 || Other.OwnerEmpireId==PlayerEmpireId || Other.TransitTicks>0) { continue; }
        if (!Domain.IsHostile(PlayerEmpireId,Other.OwnerEmpireId)) { continue; }
        if (!OwnColonyInSystem(Other.SystemId)) { continue; }
        if (!Domain.IsSystemDiscovered(PlayerEmpireId,Other.SystemId)
            && !Domain.CanDetectGalaxyShip(PlayerEmpireId,Other)) { continue; }
        ++HostileContacts;
    }
    if (HostileContacts>0)
    {
        Threat=FMath::Max(Threat,HostileContacts>1?0.65f:0.50f);
    }

    // Short running deadlines use the same tension signal as an attack.
    const FPaxFrontierSector Frontier=Domain.GetFrontierSector();
    if ((Frontier.State==EPaxFrontierSectorState::Open || Frontier.State==EPaxFrontierSectorState::Active)
        && Frontier.DeadlineTick>State.Tick)
    {
        const uint64 Remaining=Frontier.DeadlineTick-State.Tick;
        if (Remaining<=900) { Threat=FMath::Max(Threat,Remaining<=300?0.50f:0.35f); }
    }
    const FPaxCampaignFreePort Port=Domain.GetFreePort();
    if (Port.State==EPaxFreePortState::Contested && Port.RaidDeadlineTick>State.Tick
        && Port.RaidDeadlineTick-State.Tick<=450)
    {
        Threat=FMath::Max(Threat,0.45f);
    }

    return FMath::Clamp(Threat,0.f,1.f);
}

void UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue Scene,TArray<FPaxAudioBedLayer>& Out,float Threat)
{
    Out.Reset();
    const float T=FMath::IsFinite(Threat)?FMath::Clamp(Threat,0.f,1.f):0.f;
    const auto Add=[&](EPaxAudioCue Cue,float Weight)
    {
        Out.Add({Cue,Definition(Cue).Bus,Weight});
    };
    if (Scene==EPaxAudioCue::TitleSpace)
    {
        // The menu owns one music layer; on leaving it the same slot crossfades to
        // quiet ambience while the travel music enters the second slot.
        Add(EPaxAudioCue::TitleSpace,1.f);
    }
    else if (Scene==EPaxAudioCue::CombatSpace)
    {
        Add(EPaxAudioCue::CombatSpace,1.f-.10f*T);
        Add(EPaxAudioCue::MusicGalaxy,.45f-.15f*T);
        Add(EPaxAudioCue::MusicTension,1.f+.30f*T);
    }
    else
    {
        Add(EPaxAudioCue::QuietSpace,.70f-.10f*T);
        Add(EPaxAudioCue::MusicGalaxy,1.f-.20f*T);
        if (T>.35f) { Add(EPaxAudioCue::MusicTension,.25f+.45f*T); }
    }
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
    const float Threat = Campaign && Campaign->HasActiveGame()
        ? EvaluateThreatLevel(*Campaign->GetCampaign(), Campaign->GetPlayerEmpireId()) : 0.f;
    TArray<FPaxAudioBedLayer> Plan;
    GetBedPlan(Scene,Plan,Threat);
    if (Plan.IsEmpty()) { StopAtmosphere(); return; }

    USoundWave* Seed = nullptr;
    for (const auto& Layer : Plan)
    {
        USoundWave* Wave = Sounds.FindRef(static_cast<int32>(Layer.Cue));
        if (IsValid(Wave) && Wave->bLooping) { Seed = Wave; break; }
    }
    if (!Seed) { return; }

    if (!bAtmospherePreparationAttempted)
    {
        // Six bed voices permit three scene layers plus one outgoing voice per slot
        // during a transition, without stealing any of the eight one-shot voices.
        for (int32 Index = 0; Index < BedVoiceCapacity; ++Index)
        {
            auto* Component = UGameplayStatics::CreateSound2D(&World, Seed, 0.f, 1.f, 0.f, nullptr, false, false);
            if (!Component) { break; }
            Component->bCanPlayMultipleInstances = false;
            AtmosphereComponents.Add(Component);
        }
        if (AtmosphereComponents.Num() != BedVoiceCapacity)
        {
            for (const auto& Component : AtmosphereComponents)
            { if (IsValid(Component.Get())) { Component->DestroyComponent(); } }
            AtmosphereComponents.Reset();
            return;
        }
        bAtmospherePreparationAttempted = true;
    }
    if (AtmosphereComponents.Num() != BedVoiceCapacity) { return; }

    const float Frame = FMath::Clamp(DeltaSeconds, 0.f, .1f);
    // Fade every existing layer before allocating an incoming layer, so a component
    // released this frame can be reused by the next scene request.
    for (int32 Index = AtmosphereVoices.Num() - 1; Index >= 0; --Index)
    {
        auto& Voice = AtmosphereVoices[Index];
        auto* Component = Voice.Component.Get();
        if (!Component)
        {
            AtmosphereVoices.RemoveAtSwap(Index);
            continue;
        }
        const bool bWanted = Plan.IsValidIndex(Voice.Slot) && Plan[Voice.Slot].Cue == Voice.Cue
            && Gain(Voice.Bus) > 0.f;
        if (bWanted) { Voice.Weight = Plan[Voice.Slot].Weight; }
        Voice.Blend = FMath::FInterpConstantTo(Voice.Blend, bWanted ? 1.f : 0.f, Frame, .8f);
        if (!bWanted && Voice.Blend <= 0.f)
        {
            Component->Stop();
            AtmosphereVoices.RemoveAtSwap(Index);
        }
    }

    for (int32 Slot = 0; Slot < Plan.Num(); ++Slot)
    {
        const auto& Wanted = Plan[Slot];
        if (Gain(Wanted.Bus) <= 0.f) { continue; }
        USoundWave* Wave = Sounds.FindRef(static_cast<int32>(Wanted.Cue));
        if (!IsValid(Wave) || !Wave->bLooping) { continue; }
        const bool bPresent = AtmosphereVoices.ContainsByPredicate([&](const FAtmosphereVoice& Voice)
        {
            return Voice.Slot == Slot && Voice.Cue == Wanted.Cue;
        });
        if (bPresent) { continue; }

        UAudioComponent* Free = nullptr;
        for (const auto& Component : AtmosphereComponents)
        {
            UAudioComponent* Candidate = Component.Get();
            if (!IsValid(Candidate)) { continue; }
            const bool bUsed = AtmosphereVoices.ContainsByPredicate([&](const FAtmosphereVoice& Voice)
            {
                return Voice.Component.Get() == Candidate;
            });
            if (!bUsed) { Free = Candidate; break; }
        }
        if (!Free) { continue; }

        Free->Stop();
        Free->SetSound(Wave);
        const auto& Cal=GetBusCalibration(Wanted.Bus);
        Free->SetHighPassFilterEnabled(true);
        Free->SetHighPassFilterFrequency(Cal.HighPassHz);
        Free->SetLowPassFilterEnabled(true);
        Free->SetLowPassFilterFrequency(Cal.LowPassHz);
        Free->SetVolumeMultiplier(0.f);
        Free->Play();
        AtmosphereVoices.Add({Wanted.Cue,Wanted.Bus,Slot,Wanted.Weight,0.f,0.f,Free});
        PublishBedCue(Wanted.Cue);
    }

    // The same side-effect-free decision the automation suite exercises: running cue
    // rows in, target and window out. This method only applies smoothing and bus gain.
    GetRunningDuckCues(DuckScratch);
    const FPaxAudioDuckDecision Duck=DecideBedDuck(DuckScratch,Now());
    AtmosphereDuck = AtmosphereDuckEnvelope.Step(Duck.Target, Frame, DuckAttackSeconds(), DuckReleaseSeconds());
    for (auto& Voice : AtmosphereVoices)
    {
        auto* Component = Voice.Component.Get();
        if (!Component) { continue; }
        const float Multiplier = Gain(Voice.Bus) * AtmosphereDuck * Voice.Blend * Voice.Weight
            * DbToLinear(Definition(Voice.Cue).TrimDb);
        // Relative comparison keeps very quiet but unmuted settings audible.
        if (!FMath::IsNearlyEqual(Multiplier, Voice.AppliedVolume, FMath::Max(Multiplier * .004f, 1.e-9f)))
        {
            Component->SetVolumeMultiplier(Multiplier);
            Voice.AppliedVolume = Multiplier;
        }
    }
}

void UPaxGameAudioSubsystem::StopAtmosphere()
{
    for (const auto& Voice : AtmosphereVoices)
    {
        if (UAudioComponent* Component = Voice.Component.Get()) { Component->Stop(); }
    }
    AtmosphereVoices.Reset();
    AtmosphereDuck = 1.f;
    AtmosphereDuckEnvelope.Reset();
}

float UPaxGameAudioSubsystem::DbToLinear(float Decibels)
{
    if(!FMath::IsFinite(Decibels)||Decibels<=-60.f){return 0.f;}
    return FMath::Pow(10.f,FMath::Min(0.f,Decibels)/20.f);
}
FString UPaxGameAudioSubsystem::CueName(EPaxAudioCue Cue)
{
    if (Cue >= EPaxAudioCue::Count) { return {}; }
    return Definition(Cue).Name;
}
EPaxAudioBus UPaxGameAudioSubsystem::CueBus(EPaxAudioCue Cue)
{
    return Cue < EPaxAudioCue::Count ? Definition(Cue).Bus : EPaxAudioBus::Master;
}
float UPaxGameAudioSubsystem::CueTrimDb(EPaxAudioCue Cue)
{
    return Cue < EPaxAudioCue::Count ? Definition(Cue).TrimDb : 0.f;
}
const FPaxAudioBusCalibration& UPaxGameAudioSubsystem::GetBusCalibration(EPaxAudioBus Bus)
{
    const int32 Index=FMath::Clamp(static_cast<int32>(Bus),0,static_cast<int32>(EPaxAudioBus::Count)-1);
    return BusCalibration[Index];
}
const TCHAR* UPaxGameAudioSubsystem::BusName(EPaxAudioBus Bus)
{
    return GetBusCalibration(Bus).Name;
}
EPaxCombatAudioPriority UPaxGameAudioSubsystem::CombatPriority(EPaxAudioCue Cue)
{
    switch(Cue)
    {
    case EPaxAudioCue::IncomingCritical:
    case EPaxAudioCue::ShieldBreak:
    case EPaxAudioCue::ShipExplosion:
    case EPaxAudioCue::BattleVictory:
    case EPaxAudioCue::BattleDefeat:
        return EPaxCombatAudioPriority::Danger;
    case EPaxAudioCue::IncomingShield:
    case EPaxAudioCue::IncomingHull:
        return EPaxCombatAudioPriority::OwnHit;
    case EPaxAudioCue::FireKinetic:
    case EPaxAudioCue::FireEnergy:
    case EPaxAudioCue::FirePlasma:
    case EPaxAudioCue::FireTorpedo:
    case EPaxAudioCue::ShieldImpact:
    case EPaxAudioCue::HullImpact:
    case EPaxAudioCue::Miss:
        return EPaxCombatAudioPriority::WeaponFire;
    case EPaxAudioCue::ShieldRecharge:
    case EPaxAudioCue::DotTick:
    case EPaxAudioCue::EmptyMagazine:
    case EPaxAudioCue::CrewLoss:
    case EPaxAudioCue::MoraleShift:
    case EPaxAudioCue::ShieldAdaptation:
    case EPaxAudioCue::AmmoLow:
        return EPaxCombatAudioPriority::Telemetry;
    case EPaxAudioCue::ReportOpen:
    case EPaxAudioCue::ReportPage:
    case EPaxAudioCue::ReportReveal:
    case EPaxAudioCue::ReportClose:
        return EPaxCombatAudioPriority::Cosmetic;
    default:
        return EPaxCombatAudioPriority::Cosmetic;
    }
}
EPaxCombatAudioFamily UPaxGameAudioSubsystem::CombatFamily(EPaxAudioCue Cue)
{
    switch(Cue)
    {
    case EPaxAudioCue::FireKinetic:
    case EPaxAudioCue::FireEnergy:
    case EPaxAudioCue::FirePlasma:
    case EPaxAudioCue::FireTorpedo:
        return EPaxCombatAudioFamily::WeaponFire;
    case EPaxAudioCue::ShieldImpact:
    case EPaxAudioCue::HullImpact:
    case EPaxAudioCue::Miss:
    case EPaxAudioCue::IncomingShield:
    case EPaxAudioCue::IncomingHull:
    case EPaxAudioCue::IncomingCritical:
    case EPaxAudioCue::ShieldBreak:
    case EPaxAudioCue::ShipExplosion:
        return EPaxCombatAudioFamily::Impact;
    case EPaxAudioCue::ShieldRecharge:
    case EPaxAudioCue::DotTick:
    case EPaxAudioCue::EmptyMagazine:
    case EPaxAudioCue::CrewLoss:
    case EPaxAudioCue::MoraleShift:
    case EPaxAudioCue::ShieldAdaptation:
    case EPaxAudioCue::AmmoLow:
    case EPaxAudioCue::BattleVictory:
    case EPaxAudioCue::BattleDefeat:
        return EPaxCombatAudioFamily::Telemetry;
    case EPaxAudioCue::ReportOpen:
    case EPaxAudioCue::ReportPage:
    case EPaxAudioCue::ReportReveal:
    case EPaxAudioCue::ReportClose:
        return EPaxCombatAudioFamily::Report;
    default:
        return EPaxCombatAudioFamily::Cosmetic;
    }
}
bool UPaxGameAudioSubsystem::IsCriticalCombatCue(EPaxAudioCue Cue)
{
    return CombatPriority(Cue)>=EPaxCombatAudioPriority::Danger;
}
const TCHAR* UPaxGameAudioSubsystem::PriorityName(EPaxCombatAudioPriority Priority)
{
    static const TCHAR* Names[]={TEXT("Cosmetic"),TEXT("Telemetry"),TEXT("WeaponFire"),TEXT("OwnHit"),TEXT("Danger")};
    return static_cast<int32>(Priority)<UE_ARRAY_COUNT(Names)?Names[static_cast<int32>(Priority)]:TEXT("Unknown");
}
const TCHAR* UPaxGameAudioSubsystem::FamilyName(EPaxCombatAudioFamily Family)
{
    static const TCHAR* Names[]={TEXT("Cosmetic"),TEXT("Impact"),TEXT("WeaponFire"),TEXT("Telemetry"),TEXT("Report")};
    return static_cast<int32>(Family)<UE_ARRAY_COUNT(Names)?Names[static_cast<int32>(Family)]:TEXT("Unknown");
}
float UPaxGameAudioSubsystem::DuckAttackSeconds(){return ::DuckAttackSeconds;}
float UPaxGameAudioSubsystem::DuckReleaseSeconds(){return ::DuckReleaseSeconds;}
int32 UPaxGameAudioSubsystem::FamilyDensityCap(EPaxCombatAudioFamily Family)
{
    const int32 Index=static_cast<int32>(Family);
    return Index>=0&&Index<UE_ARRAY_COUNT(FamilyDensityCaps)?FamilyDensityCaps[Index]:0;
}
int32 UPaxGameAudioSubsystem::GlobalDensityLimit(){return GlobalDensityCap;}
float FPaxAudioDuckEnvelope::Step(float Target,float DeltaSeconds,float AttackSeconds,float ReleaseSeconds)
{
    const float Tau=Target<Current?AttackSeconds:ReleaseSeconds;
    const float Alpha=1.f-FMath::Exp(-FMath::Max(0.f,DeltaSeconds)/FMath::Max(Tau,1.e-4f));
    Current=FMath::Lerp(Current,Target,FMath::Clamp(Alpha,0.f,1.f));
    return Current;
}
FString UPaxGameAudioSubsystem::SoundPath(EPaxAudioCue Cue)
{
    const FString Name = CueName(Cue);
    if (Name.IsEmpty()) { return {}; }
    return FString::Printf(TEXT("/Game/Pax/Audio/Studio/S_%s.S_%s"), *Name, *Name);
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
    CueSink({Cue, Bed.Bus, SoundPath(Cue), Volume, 1.f, Now(), 1.f, 0.});
}
double UPaxGameAudioSubsystem::Now() const{return TestingTime>=0.?TestingTime:FPlatformTime::Seconds();}
float UPaxGameAudioSubsystem::Gain(EPaxAudioBus Bus) const
{
    const auto* Settings=UPaxGameUserSettings::GetPaxSettings();
    // Only a regulator's explicit mute floor is silent. A quiet, unmuted
    // master and bus may legitimately sum below -60dB without becoming mute.
    return DbToLinear(Settings?Settings->GetAudioGainDb(EPaxAudioBus::Master):-6.f)
        *DbToLinear(Settings?Settings->GetAudioGainDb(Bus):-12.f)
        *DbToLinear(GetBusCalibration(Bus).TrimDb);
}
bool UPaxGameAudioSubsystem::PlayCue(EPaxAudioCue Cue,FName Action,int32 ActionId,float VolumeScale,bool bAllowLoopForAudit)
{
    return PlayCueInternal(Cue,Action,ActionId,VolumeScale,false,CombatPriority(Cue),nullptr,nullptr,nullptr,nullptr,bAllowLoopForAudit);
}
bool UPaxGameAudioSubsystem::PlayCueInternal(EPaxAudioCue Cue,FName Action,int32 ActionId,float VolumeScale,
    bool bGuaranteed,EPaxCombatAudioPriority RequestPriority,EPaxAudioCue* OutReplacedCue,
    FString* OutReplacementReason,float* OutGain,float* OutPitch,bool bAllowLoopForAudit)
{
    if(OutReplacedCue){*OutReplacedCue=EPaxAudioCue::Count;}
    if(OutReplacementReason){OutReplacementReason->Reset();}
    if(OutGain){*OutGain=0.f;}
    if(OutPitch){*OutPitch=1.f;}
    // The device audit owns the prepared voices and must observe one cue at a
    // time. Normal gameplay cues are suppressed only while that explicit probe
    // is active; otherwise a late UI cue could steal the SFX budget from a bed.
    static const bool bDeviceAuditActive=[]
    {
        FString Output;
        return FParse::Value(FCommandLine::Get(),TEXT("PaxAudioDeviceAudit="),Output)&&!Output.IsEmpty();
    }();
    if(bDeviceAuditActive&&!bAllowLoopForAudit){return false;}
    // Loops normally belong to the atmosphere path. The device audit may start
    // one explicitly on a prepared voice so it can observe sustained playback;
    // normal callers retain the one-shot-only contract.
    if (!bAllowLoopForAudit && !IsOneShot(Cue)) { return false; }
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
    if(!bGuaranteed)
    {
        if(const double* Last=LastActionTimes.Find(Key);Last&&Time-*Last<Def.RepeatDelay){return false;}
        if(const double* Last=LastCueTimes.Find(Cue);Last&&Time-*Last<Def.FamilyDelay){return false;}
    }
    int32 BusVoices = 0;
    int32 Replace = INDEX_NONE;
    int32 LowestPriority = MAX_int32;
    bool bLowestGuaranteed = true;
    for (int32 Index = 0; Index < Voices.Num(); ++Index)
    {
        const auto& Voice = Voices[Index];
        if (Voice.Bus != Def.Bus) { continue; }
        ++BusVoices;
        const int32 Priority = Definition(Voice.Cue).Priority;
        if (Priority < LowestPriority || (Priority == LowestPriority && !Voice.bGuaranteed && bLowestGuaranteed))
        {
            Replace = Index;
            LowestPriority = Priority;
            bLowestGuaranteed = Voice.bGuaranteed;
        }
    }
    UAudioComponent* Component=nullptr;double Duration=Def.Duration;
    const int32 EffectiveBusLimit=VoiceLimit(Def.Bus)+(bGuaranteed?CriticalVoiceReserve:0);
    const bool bBusFull=BusVoices>=EffectiveBusLimit;
    const bool bVoicePoolFull=Voices.Num()>=PreparedVoiceCount;
    if (bBusFull || bVoicePoolFull)
    {
        // A guaranteed head/critical event may displace a non-guaranteed voice
        // even if that voice has a nominally higher priority. Normal calls keep
        // the original lower-priority replacement policy.
        const bool bCanReplace=bGuaranteed?Replace!=INDEX_NONE
            :(Replace!=INDEX_NONE&&CombatPriority(Voices[Replace].Cue)<RequestPriority);
        if(!bCanReplace){return false;}
        if(OutReplacedCue){*OutReplacedCue=Voices[Replace].Cue;}
        if(OutReplacementReason)
        {
            *OutReplacementReason=FString::Printf(TEXT("voice-budget: displaced %s (priority %s)"),
                *CueName(Voices[Replace].Cue),PriorityName(CombatPriority(Voices[Replace].Cue)));
        }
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
        const auto& Cal=GetBusCalibration(Def.Bus);
        Component->SetHighPassFilterEnabled(true);
        Component->SetHighPassFilterFrequency(Cal.HighPassHz);
        Component->SetLowPassFilterEnabled(true);
        Component->SetLowPassFilterFrequency(Cal.LowPassHz);
        Component->SetPitchMultiplier(Pitch);
        Component->SetVolumeMultiplier(Volume);Component->Play();
        // GetDuration() returns the 10000 s looping sentinel for a bed. Use the
        // authored duration from the SoundWave data for both one-shots and loops.
        const TSharedRef<const FSoundWaveProxy> Proxy=Wave->GetSoundWaveProxy();
        const float AuthoredDuration=Proxy->GetSoundWaveDataRef()->GetDuration();
        Duration=FMath::Clamp(double(AuthoredDuration>0.f?AuthoredDuration:Def.Duration),.05,30.);
    }
    if(LastActionTimes.Num()>=128&&!LastActionTimes.Contains(Key))
    {
        uint64 Oldest=0;double At=TNumericLimits<double>::Max();
        for(const auto& Pair:LastActionTimes){if(Pair.Value<At){At=Pair.Value;Oldest=Pair.Key;}}
        LastActionTimes.Remove(Oldest);
    }
    LastActionTimes.Add(Key,Time);
    LastCueTimes.Add(Cue,Time);
    Voices.Add({Cue,Def.Bus,FMath::Clamp(VolumeScale,0.f,1.f),Time,Time+Duration/Pitch,bGuaranteed,Component});
    if(CueSink){CueSink({Cue,Def.Bus,SoundPath(Cue),Volume,Pitch,Time,Def.DuckTo,Def.DuckSeconds});}
    if(OutGain){*OutGain=Volume;}
    if(OutPitch){*OutPitch=Pitch;}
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
void UPaxGameAudioSubsystem::BeginCombatAudioBatch()
{
    bCombatAudioBatchOpen=true;
}
void UPaxGameAudioSubsystem::EndCombatAudioBatch()
{
    bCombatAudioBatchOpen=false;
    FlushCombatAudioBatch();
    PumpCombatAudioQueue(Now());
}
void UPaxGameAudioSubsystem::SubmitCombatCue(EPaxAudioCue Cue,FName Action,int32 ActionId,float VolumeScale)
{
    if(Cue>=EPaxAudioCue::Count||!IsOneShot(Cue)){return;}
    FCombatRequest Request;
    Request.Cue=Cue;Request.Action=Action;Request.ActionId=ActionId;Request.VolumeScale=VolumeScale;
    Request.Priority=CombatPriority(Cue);Request.Family=CombatFamily(Cue);
    Request.bCritical=IsCriticalCombatCue(Cue);Request.RequestedAt=Now();
    Request.Sequence=CombatRequestSequence++;
    PendingCombatRequests.Add(Request);
    if(!bCombatAudioBatchOpen)
    {
        FlushCombatAudioBatch();
        PumpCombatAudioQueue(Now());
    }
}
void UPaxGameAudioSubsystem::FlushCombatAudioBatch()
{
    if(PendingCombatRequests.IsEmpty()){return;}
    // One frame can observe the same event from more than one presentation
    // path (for example a salvo record and its deferred impact). Collapse only
    // identical cue/action/id requests: two ships firing the same weapon keep
    // distinct action ids and still reach the density regulator.
    TArray<FCombatRequest> Unique;
    Unique.Reserve(PendingCombatRequests.Num());
    for(const FCombatRequest& Request:PendingCombatRequests)
    {
        const bool bDuplicate=Unique.ContainsByPredicate([&Request](const FCombatRequest& Existing)
        {
            return Existing.Cue==Request.Cue&&Existing.Action==Request.Action
                &&Existing.ActionId==Request.ActionId;
        });
        if(bDuplicate){++ConductorMetrics.Deduplicated;continue;}
        Unique.Add(Request);
    }
    PendingCombatRequests=MoveTemp(Unique);
    if(PendingCombatRequests.IsEmpty()){return;}
    Algo::StableSort(PendingCombatRequests,[&](const FCombatRequest& A,const FCombatRequest& B)
    {
        if(A.Priority!=B.Priority){return static_cast<uint8>(A.Priority)>static_cast<uint8>(B.Priority);}
        const int32 AP=Definition(A.Cue).Priority,BP=Definition(B.Cue).Priority;
        if(AP!=BP){return AP>BP;}
        return A.Sequence<B.Sequence;
    });
    const double Time=Now();
    for(int32 Index=0;Index<PendingCombatRequests.Num();++Index)
    {
        FCombatRequest Request=PendingCombatRequests[Index];
        Request.bGuaranteed=Index==0||Request.bCritical;
        const double OffsetMs=Index==0?0.:FMath::Min(120.,40.+20.*(Index-1));
        FPaxCombatAudioDecision Decision;
        Decision.Cue=Request.Cue;Decision.Action=Request.Action;Decision.ActionId=Request.ActionId;
        Decision.Priority=Request.Priority;Decision.Family=Request.Family;Decision.bCritical=Request.bCritical;
        Decision.bGuaranteed=Request.bGuaranteed;Decision.RequestedAt=Request.RequestedAt;
        Decision.ScheduledAt=Time+OffsetMs/1000.;Decision.Reason=TEXT("scheduled");
        Request.DecisionIndex=ConductorDecisions.Add(Decision);
        ++ConductorMetrics.Requested;
        if(Request.bCritical){++ConductorMetrics.CriticalRequested;}
        ScheduledCombatRequests.Add({Request,Decision.ScheduledAt});
    }
    PendingCombatRequests.Reset();
}
void UPaxGameAudioSubsystem::PumpCombatAudioQueueForTesting(double TimeSeconds)
{
    if(FMath::IsFinite(TimeSeconds)){SetTimeForTesting(FMath::Max(0.,TimeSeconds));}
    PumpCombatAudioQueue(Now());
}
void UPaxGameAudioSubsystem::PumpCombatAudioQueue(double TimeSeconds)
{
    if(ScheduledCombatRequests.IsEmpty()){return;}
    Algo::StableSort(ScheduledCombatRequests,[](const FScheduledCombatRequest& A,const FScheduledCombatRequest& B)
    {return A.DueAt<B.DueAt;});
    int32 Index=0;
    while(Index<ScheduledCombatRequests.Num())
    {
        const FScheduledCombatRequest Scheduled=ScheduledCombatRequests[Index];
        if(Scheduled.DueAt>TimeSeconds+.000001){break;}
        ScheduledCombatRequests.RemoveAt(Index);
        if(!ConductorDecisions.IsValidIndex(Scheduled.Request.DecisionIndex)){continue;}
        FPaxCombatAudioDecision& Decision=ConductorDecisions[Scheduled.Request.DecisionIndex];
        auto CountRecent=[](const TArray<double>& Times,double Now)
        {
            int32 Count=0;
            for(const double At:Times){if(At>Now-1.){++Count;}}
            return Count;
        };
        TArray<double>& FamilyTimes=FamilyPlayTimes.FindOrAdd(Scheduled.Request.Family);
        FamilyTimes.RemoveAll([TimeSeconds](double At){return At<=TimeSeconds-1.;});
        GlobalPlayTimes.RemoveAll([TimeSeconds](double At){return At<=TimeSeconds-1.;});
        const int32 FamilyCap=FamilyDensityCaps[static_cast<int32>(Scheduled.Request.Family)];
        const int32 FamilyDensity=CountRecent(FamilyTimes,TimeSeconds);
        const int32 GlobalDensity=CountRecent(GlobalPlayTimes,TimeSeconds);
        if(!Scheduled.Request.bGuaranteed
            &&(FamilyDensity>=FamilyCap||GlobalDensity>=GlobalDensityCap))
        {
            Decision.bPlayed=false;Decision.Reason=TEXT("density-cap");
            ++ConductorMetrics.Dropped;
            continue;
        }
        EPaxAudioCue Replaced=EPaxAudioCue::Count;FString Replacement;
        float Gain=0.f,Pitch=1.f;
        const bool bPlayed=PlayCueInternal(Scheduled.Request.Cue,Scheduled.Request.Action,
            Scheduled.Request.ActionId,Scheduled.Request.VolumeScale,Scheduled.Request.bGuaranteed,
            Scheduled.Request.Priority,&Replaced,&Replacement,&Gain,&Pitch,false);
        Decision.bPlayed=bPlayed;Decision.PlayedAt=TimeSeconds;Decision.LinearGain=Gain;Decision.Pitch=Pitch;
        if(!bPlayed)
        {
            Decision.Reason=TEXT("unavailable-or-voice-budget");
            ++ConductorMetrics.Dropped;
            if(Scheduled.Request.bCritical){++ConductorMetrics.CriticalDropouts;}
            continue;
        }
        Decision.Reason=Replacement.IsEmpty()?TEXT("played"):Replacement;
        if(Replaced<EPaxAudioCue::Count)
        {
            Decision.bDisplacedExisting=true;Decision.ReplacedCue=Replaced;++ConductorMetrics.Displaced;
        }
        ++ConductorMetrics.Played;
        if(Scheduled.Request.bCritical){++ConductorMetrics.CriticalPlayed;}
        FamilyTimes.Add(TimeSeconds);GlobalPlayTimes.Add(TimeSeconds);
        const int32 NewFamilyDensity=CountRecent(FamilyTimes,TimeSeconds);
        const int32 NewGlobalDensity=CountRecent(GlobalPlayTimes,TimeSeconds);
        ConductorMetrics.PeakFamilyDensity[static_cast<int32>(Scheduled.Request.Family)]=
            FMath::Max(ConductorMetrics.PeakFamilyDensity[static_cast<int32>(Scheduled.Request.Family)],NewFamilyDensity);
        ConductorMetrics.PeakGlobalDensity=FMath::Max(ConductorMetrics.PeakGlobalDensity,NewGlobalDensity);
    }
}
void UPaxGameAudioSubsystem::ResetCombatAudioConductor()
{
    PendingCombatRequests.Reset();ScheduledCombatRequests.Reset();ConductorDecisions.Reset();
    FamilyPlayTimes.Reset();GlobalPlayTimes.Reset();ConductorMetrics={};CombatRequestSequence=0;bCombatAudioBatchOpen=false;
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
    if(Action.IsNone()||Action==TEXT("FleetGroup")||Action==TEXT("SelectShip")||Action==TEXT("SelectFleet")||Action==TEXT("AudioVolume")
        ||Action==TEXT("CloseModal")||Action==TEXT("WorkspaceBack")||Action==TEXT("Quit")
        ||Action==TEXT("StartNow")||Action==TEXT("SaveNow")||Action==TEXT("LoadNow")||Action==TEXT("HostNow")
        // Report navigation owns dedicated report cues and must not double with a click.
        ||Action==TEXT("ReportPage")||Action==TEXT("ReportReveal")||Action==TEXT("ReportOverviewReveal")||Action==TEXT("ReportClose")){return;}
    PlayCue(EPaxAudioCue::Click,Action,ActionId);
}
void UPaxGameAudioSubsystem::NotifySelection()
{PlayCue(CueForCombatEvent(EPaxCombatAudioEvent::UiSelection),TEXT("RTSSelection"));}
void UPaxGameAudioSubsystem::NotifyOrderResult(bool bAccepted)
{PlayCue(CueForCombatEvent(bAccepted?EPaxCombatAudioEvent::UiOrderAccepted
    :EPaxCombatAudioEvent::UiOrderRejected),TEXT("CommandResult"));}
void UPaxGameAudioSubsystem::NotifyTactic(EPaxCampaignTactic Tactic)
{
    const EPaxAudioCue Cue = Tactic==EPaxCampaignTactic::Breakthrough ? EPaxAudioCue::TacticBreakthrough
        : Tactic==EPaxCampaignTactic::Shield ? EPaxAudioCue::TacticShield
        : Tactic==EPaxCampaignTactic::KeepRange ? EPaxAudioCue::TacticKeepRange : EPaxAudioCue::TacticHold;
    // The generic order result still owns the acknowledgement. This quieter layer
    // gives each stance its own identity without stealing combat impact voices.
    PlayCue(Cue,TEXT("TacticStance"),static_cast<int32>(Tactic),.45f);
}
void UPaxGameAudioSubsystem::NotifyConfirm(FName Action,int32 ActionId)
{
    if(Action.IsNone()){Action=TEXT("Confirm");}
    PlayCue(EPaxAudioCue::Confirm,Action,ActionId);
}
void UPaxGameAudioSubsystem::NotifyCancel(FName Action,int32 ActionId)
{
    if(Action.IsNone()){Action=TEXT("Cancel");}
    PlayCue(EPaxAudioCue::Cancel,Action,ActionId);
}
void UPaxGameAudioSubsystem::NotifyError(FName Action,int32 ActionId)
{
    if(Action.IsNone()){Action=TEXT("Error");}
    PlayCue(EPaxAudioCue::Error,Action,ActionId);
}
void UPaxGameAudioSubsystem::NotifyWarning(FName Action,int32 ActionId)
{
    if(Action.IsNone()){Action=TEXT("Warning");}
    PlayCue(EPaxAudioCue::Warning,Action,ActionId);
}
void UPaxGameAudioSubsystem::NotifyRaceSelect(int32 RaceId)
{
    PlayCue(EPaxAudioCue::RaceSelect,TEXT("RaceSelect"),RaceId);
}
void UPaxGameAudioSubsystem::NotifyRoundStart(int32 RoundIndex)
{
    PlayCue(EPaxAudioCue::RoundStart,TEXT("RoundStart"),RoundIndex,.78f);
}
EPaxTacticClashResult UPaxGameAudioSubsystem::ClassifyTacticClash(EPaxCampaignTactic PlayerTactic,EPaxCampaignTactic EnemyTactic)
{
    using T=EPaxCampaignTactic;
    if(PlayerTactic<T::Hold||PlayerTactic>T::KeepRange||EnemyTactic<T::Hold||EnemyTactic>T::KeepRange)
    {return EPaxTacticClashResult::Stalemate;}
    // Mirrored stances hold the line. The off-diagonal cells deliberately reuse the
    // same three tactical reads as combat: a punishing counter, a closing breakthrough
    // and a stand-off kept at sensor range. Every one of the sixteen cells is mapped.
    if(PlayerTactic==EnemyTactic){return EPaxTacticClashResult::Stalemate;}
    switch(PlayerTactic)
    {
    case T::Hold:
        return EnemyTactic==T::Shield?EPaxTacticClashResult::Counter
            :EnemyTactic==T::Breakthrough?EPaxTacticClashResult::Breakthrough
            :EPaxTacticClashResult::Distance;
    case T::Breakthrough:
        return EnemyTactic==T::Hold?EPaxTacticClashResult::Breakthrough
            :EnemyTactic==T::Shield?EPaxTacticClashResult::Counter
            :EPaxTacticClashResult::Distance;
    case T::Shield:
        return EnemyTactic==T::KeepRange?EPaxTacticClashResult::Distance
            :EPaxTacticClashResult::Counter;
    case T::KeepRange:
        return EPaxTacticClashResult::Distance;
    }
    return EPaxTacticClashResult::Stalemate;
}
EPaxAudioCue UPaxGameAudioSubsystem::CueForCombatEvent(EPaxCombatAudioEvent Event)
{
    // This switch is the executable form of the table documented in the header.
    // Presentation code asks for the event, never for a loose cue name.
    switch(Event)
    {
    case EPaxCombatAudioEvent::WeaponFireKinetic:return EPaxAudioCue::FireKinetic;
    case EPaxCombatAudioEvent::WeaponFireEnergy:return EPaxAudioCue::FireEnergy;
    case EPaxCombatAudioEvent::WeaponFirePlasma:return EPaxAudioCue::FirePlasma;
    case EPaxCombatAudioEvent::WeaponFireTorpedo:return EPaxAudioCue::FireTorpedo;
    case EPaxCombatAudioEvent::HitShield:return EPaxAudioCue::ShieldImpact;
    case EPaxCombatAudioEvent::HitHull:return EPaxAudioCue::HullImpact;
    case EPaxCombatAudioEvent::Miss:return EPaxAudioCue::Miss;
    case EPaxCombatAudioEvent::ShieldAdaptation:return EPaxAudioCue::ShieldAdaptation;
    case EPaxCombatAudioEvent::ShieldBreak:return EPaxAudioCue::ShieldBreak;
    case EPaxCombatAudioEvent::MoraleThreshold:return EPaxAudioCue::MoraleShift;
    case EPaxCombatAudioEvent::CrewThreshold:return EPaxAudioCue::CrewLoss;
    case EPaxCombatAudioEvent::AmmoLow:return EPaxAudioCue::AmmoLow;
    case EPaxCombatAudioEvent::AmmoEmpty:return EPaxAudioCue::EmptyMagazine;
    case EPaxCombatAudioEvent::ShipDestroyed:return EPaxAudioCue::ShipExplosion;
    case EPaxCombatAudioEvent::BattleVictory:return EPaxAudioCue::BattleVictory;
    case EPaxCombatAudioEvent::BattleDefeat:return EPaxAudioCue::BattleDefeat;
    case EPaxCombatAudioEvent::CampaignVictory:return EPaxAudioCue::Victory;
    case EPaxCombatAudioEvent::CampaignDefeat:return EPaxAudioCue::Defeat;
    case EPaxCombatAudioEvent::IncomingHitShield:return EPaxAudioCue::IncomingShield;
    case EPaxCombatAudioEvent::IncomingHitHull:return EPaxAudioCue::IncomingHull;
    case EPaxCombatAudioEvent::IncomingHitCritical:return EPaxAudioCue::IncomingCritical;
    case EPaxCombatAudioEvent::UiSelection:return EPaxAudioCue::Selection;
    case EPaxCombatAudioEvent::UiOrderAccepted:return EPaxAudioCue::OrderAccepted;
    case EPaxCombatAudioEvent::UiOrderRejected:return EPaxAudioCue::OrderRejected;
    default:return EPaxAudioCue::Count;
    }
}
const TCHAR* UPaxGameAudioSubsystem::CombatEventName(EPaxCombatAudioEvent Event)
{
    switch(Event)
    {
    case EPaxCombatAudioEvent::WeaponFireKinetic:return TEXT("WeaponFireKinetic");
    case EPaxCombatAudioEvent::WeaponFireEnergy:return TEXT("WeaponFireEnergy");
    case EPaxCombatAudioEvent::WeaponFirePlasma:return TEXT("WeaponFirePlasma");
    case EPaxCombatAudioEvent::WeaponFireTorpedo:return TEXT("WeaponFireTorpedo");
    case EPaxCombatAudioEvent::HitShield:return TEXT("HitShield");
    case EPaxCombatAudioEvent::HitHull:return TEXT("HitHull");
    case EPaxCombatAudioEvent::Miss:return TEXT("Miss");
    case EPaxCombatAudioEvent::ShieldAdaptation:return TEXT("ShieldAdaptation");
    case EPaxCombatAudioEvent::ShieldBreak:return TEXT("ShieldBreak");
    case EPaxCombatAudioEvent::MoraleThreshold:return TEXT("MoraleThreshold");
    case EPaxCombatAudioEvent::CrewThreshold:return TEXT("CrewThreshold");
    case EPaxCombatAudioEvent::AmmoLow:return TEXT("AmmoLow");
    case EPaxCombatAudioEvent::AmmoEmpty:return TEXT("AmmoEmpty");
    case EPaxCombatAudioEvent::ShipDestroyed:return TEXT("ShipDestroyed");
    case EPaxCombatAudioEvent::BattleVictory:return TEXT("BattleVictory");
    case EPaxCombatAudioEvent::BattleDefeat:return TEXT("BattleDefeat");
    case EPaxCombatAudioEvent::CampaignVictory:return TEXT("CampaignVictory");
    case EPaxCombatAudioEvent::CampaignDefeat:return TEXT("CampaignDefeat");
    case EPaxCombatAudioEvent::IncomingHitShield:return TEXT("IncomingHitShield");
    case EPaxCombatAudioEvent::IncomingHitHull:return TEXT("IncomingHitHull");
    case EPaxCombatAudioEvent::IncomingHitCritical:return TEXT("IncomingHitCritical");
    case EPaxCombatAudioEvent::UiSelection:return TEXT("UiSelection");
    case EPaxCombatAudioEvent::UiOrderAccepted:return TEXT("UiOrderAccepted");
    case EPaxCombatAudioEvent::UiOrderRejected:return TEXT("UiOrderRejected");
    default:return TEXT("Unknown");
    }
}
EPaxCombatAudioEvent UPaxGameAudioSubsystem::WeaponFireEvent(EPaxSharedCombatKind Kind)
{
    switch(Kind)
    {
    case EPaxSharedCombatKind::Kinetic:return EPaxCombatAudioEvent::WeaponFireKinetic;
    case EPaxSharedCombatKind::Plasma:return EPaxCombatAudioEvent::WeaponFirePlasma;
    case EPaxSharedCombatKind::Torpedo:return EPaxCombatAudioEvent::WeaponFireTorpedo;
    case EPaxSharedCombatKind::Energy:
    default:return EPaxCombatAudioEvent::WeaponFireEnergy;
    }
}
EPaxAudioCue UPaxGameAudioSubsystem::IncomingImpactCue(bool bShieldOnly,bool bCritical)
{
    if (bCritical) { return CueForCombatEvent(EPaxCombatAudioEvent::IncomingHitCritical); }
    return CueForCombatEvent(bShieldOnly?EPaxCombatAudioEvent::IncomingHitShield
        :EPaxCombatAudioEvent::IncomingHitHull);
}
EPaxAudioCue UPaxGameAudioSubsystem::ClashCue(EPaxTacticClashResult Result)
{
    switch(Result)
    {
    case EPaxTacticClashResult::Counter:return EPaxAudioCue::TacticClashCounter;
    case EPaxTacticClashResult::Breakthrough:return EPaxAudioCue::TacticClashBreakthrough;
    case EPaxTacticClashResult::Stalemate:return EPaxAudioCue::TacticClashStalemate;
    case EPaxTacticClashResult::Distance:return EPaxAudioCue::TacticClashDistance;
    default:return EPaxAudioCue::TacticClashStalemate;
    }
}
void UPaxGameAudioSubsystem::NotifyTacticClash(EPaxCampaignTactic PlayerTactic,EPaxCampaignTactic EnemyTactic)
{
    const EPaxTacticClashResult Result=ClassifyTacticClash(PlayerTactic,EnemyTactic);
    PlayCue(ClashCue(Result),TEXT("TacticClash"),static_cast<int32>(PlayerTactic)*4+static_cast<int32>(EnemyTactic));
}
void UPaxGameAudioSubsystem::NotifyOutcome(EPaxCampaignOutcome Outcome)
{
    if(Outcome==EPaxCampaignOutcome::Victory){PlayCue(CueForCombatEvent(EPaxCombatAudioEvent::CampaignVictory),TEXT("CampaignOutcome"));}
    else if(Outcome==EPaxCampaignOutcome::Defeat){PlayCue(CueForCombatEvent(EPaxCombatAudioEvent::CampaignDefeat),TEXT("CampaignOutcome"));}
}
EPaxAudioCue UPaxGameAudioSubsystem::BattleOutcomeCue(bool bVictory)
{
    return CueForCombatEvent(bVictory?EPaxCombatAudioEvent::BattleVictory
        :EPaxCombatAudioEvent::BattleDefeat);
}
void UPaxGameAudioSubsystem::NotifyBattleOutcome(bool bVictory,int32 BattleId)
{
    PlayCue(BattleOutcomeCue(bVictory),TEXT("BattleOutcome"),BattleId);
}
EPaxAudioCue UPaxGameAudioSubsystem::ReportCue(EPaxReportInteraction Interaction)
{
    switch(Interaction)
    {
    case EPaxReportInteraction::Open:return EPaxAudioCue::ReportOpen;
    case EPaxReportInteraction::Page:return EPaxAudioCue::ReportPage;
    case EPaxReportInteraction::Reveal:return EPaxAudioCue::ReportReveal;
    case EPaxReportInteraction::Close:return EPaxAudioCue::ReportClose;
    default:return EPaxAudioCue::Count;
    }
}
void UPaxGameAudioSubsystem::NotifyReportInteraction(EPaxReportInteraction Interaction,int32 Context)
{
    const EPaxAudioCue Cue=ReportCue(Interaction);
    if(Cue>=EPaxAudioCue::Count){return;}
    PlayCue(Cue,TEXT("AfterActionReport"),Context);
}
void UPaxGameAudioSubsystem::PublishBedForTesting(EPaxAudioCue BedCue)
{
    if(BedCue<EPaxAudioCue::Count){PublishBedCue(BedCue);}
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
        case EPaxCampaignEventKind::BattleEnded:
        {
            // The battle result has its own SFX signature. A mutual-destruction
            // draw keeps the neutral report chime because neither side won.
            const FPaxCampaignBattle* Battle=nullptr;
            for(const auto& Candidate:State.Battles){if(Candidate.Id==Event.EntityId){Battle=&Candidate;break;}}
            const bool bPlayerParticipant=Battle&&std::any_of(Battle->ShipIds.begin(),Battle->ShipIds.end(),
                [&State,PlayerEmpireId](int32 ShipId)
                {
                    return std::any_of(State.Ships.begin(),State.Ships.end(),
                        [ShipId,PlayerEmpireId](const FPaxCampaignShip& Candidate)
                        {return Candidate.Id==ShipId&&Candidate.OwnerEmpireId==PlayerEmpireId;});
                });
            Cue=!bPlayerParticipant||Battle->WinnerEmpireId<0?EPaxAudioCue::BattleEnd
                :BattleOutcomeCue(Battle->WinnerEmpireId==PlayerEmpireId);
            break;
        }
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
        case EPaxCampaignEventKind::CampaignGoalWarning:Cue=EPaxAudioCue::Warning;break;
        case EPaxCampaignEventKind::DecisionEventOpened:Cue=EPaxAudioCue::Warning;break;
        case EPaxCampaignEventKind::DecisionEventResolved:Cue=EPaxAudioCue::Confirm;break;
        case EPaxCampaignEventKind::DiscoverySiteFound:Cue=EPaxAudioCue::Warning;break;
        case EPaxCampaignEventKind::DiscoveryResolved:Cue=EPaxAudioCue::Confirm;break;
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
            Voice.Component->SetVolumeMultiplier(Gain(Voice.Bus) * DbToLinear(Definition(Voice.Cue).TrimDb) * Voice.Scale);
        }
    }
    // Atmosphere beds follow their own group: muting music leaves combat ambience alone
    // and muting the effects group stops only the beds that live there. A muted layer
    // is released here; the next tick re-enters it at its own slot when unmuted.
    for (int32 Index = AtmosphereVoices.Num() - 1; Index >= 0; --Index)
    {
        auto& Voice = AtmosphereVoices[Index];
        if (Gain(Voice.Bus) > 0.f)
        {
            Voice.AppliedVolume = Gain(Voice.Bus) * AtmosphereDuck * Voice.Blend * Voice.Weight
                * DbToLinear(Definition(Voice.Cue).TrimDb);
            if (auto* Component = Voice.Component.Get())
            { Component->SetVolumeMultiplier(Voice.AppliedVolume); }
        }
        else
        {
            if (auto* Component = Voice.Component.Get()) { Component->Stop(); }
            AtmosphereVoices.RemoveAtSwap(Index);
        }
    }
}
void UPaxGameAudioSubsystem::StopAll()
{
    for(const auto& Voice:Voices){if(Voice.Component.IsValid()){Voice.Component->Stop();}}
    StopAtmosphere();
    Voices.Reset();LastActionTimes.Reset();LastCueTimes.Reset();PendingRemoteCommands=0;
    ResetCombatAudioConductor();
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
        if(USoundWave* Wave=Pair.Value.Get())
        {
            const TSharedRef<const FSoundWaveProxy> Proxy=Wave->GetSoundWaveProxy();
            const TSharedRef<const FSoundWaveData> Data=Proxy->GetSoundWaveDataRef();
            Result.Sounds.Add({Wave->GetPathName(),Data->GetDuration(),
                Wave->GetSampleRateForCurrentPlatform(),Wave->NumChannels,Data->IsLooping()});
        }
    }
    Result.Sounds.Sort([](const FPaxAudioSoundDiagnostics& A,const FPaxAudioSoundDiagnostics& B){return A.Path<B.Path;});
    for(const auto& Voice:Voices)
    {
        if(const UAudioComponent* Component=Voice.Component.Get())
        {
            const USoundBase* Sound=Component->Sound;
            Result.Voices.Add({Sound?Sound->GetPathName():FString(),Voice.Bus,Component->IsActive(),Component->IsPlaying(),static_cast<int32>(Component->GetPlayState()),Component->GetUniqueID()});
        }
    }
    return Result;
}
