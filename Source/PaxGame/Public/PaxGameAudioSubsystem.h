#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "FPaxCampaign.h"
#include "PaxGameAudioSubsystem.generated.h"

class UAudioComponent;
struct FStreamableHandle;
class USoundWave;
class USoundSubmix;
class UPaxCampaignSubsystem;
enum class EPaxSharedCombatKind : uint8;

/**
 * Mix groups. Music is its own group so the bed can be regulated without touching the
 * combat and interface effects that share SFX.
 */
enum class EPaxAudioBus : uint8 { Master, UI, SFX, Notifications, Music, Report, Count };
enum class EPaxAudioCue : uint8
{
    Hover, Click, Selection, OrderAccepted, OrderRejected, Focus, Close,
    Research, Building, Ship, Refit, Colony, BattleStart, BattleEnd,
    FireKinetic, FireEnergy, FirePlasma, FireTorpedo, ShieldImpact, ShieldBreak, HullImpact, ShipExplosion, EnginePulse,
    JumpTransit, QuietSpace, CombatSpace, TitleSpace,
    TitleDefenseLaser, TitleRaiderLaser, TitleHullRupture,
    TacticHold, TacticBreakthrough, TacticShield, TacticKeepRange,
    Ability, Victory, Defeat,
    Confirm, Cancel, Error, Warning, RaceSelect, RoundStart,
    TacticClashCounter, TacticClashBreakthrough, TacticClashStalemate, TacticClashDistance,
    MusicGalaxy, MusicTension,
    IncomingShield, IncomingHull, IncomingCritical,
    ShieldRecharge, DotTick, EmptyMagazine, CrewLoss, MoraleShift,
    BattleVictory, BattleDefeat,
    ReportOpen, ReportPage, ReportReveal, ReportClose,
    Miss, ShieldAdaptation, AmmoLow,
    Count
};

/**
 * The single event-to-cue table for in-combat feedback. Every event named by
 * the combat presentation layer maps to exactly one authored cue here; tests
 * assert the mapping and the delivered package for every row. Keep this table
 * and CueForCombatEvent in sync when a new combat event is added.
 *
 * Event                         Cue
 * WeaponFireKinetic             FireKinetic
 * WeaponFireEnergy              FireEnergy
 * WeaponFirePlasma              FirePlasma
 * WeaponFireTorpedo             FireTorpedo
 * HitShield                     ShieldImpact
 * HitHull                       HullImpact
 * Miss                          Miss
 * ShieldAdaptation              ShieldAdaptation
 * ShieldBreak                   ShieldBreak
 * MoraleThreshold               MoraleShift
 * CrewThreshold                 CrewLoss
 * AmmoLow                       AmmoLow
 * AmmoEmpty                     EmptyMagazine
 * ShipDestroyed                 ShipExplosion
 * BattleVictory                 BattleVictory
 * BattleDefeat                  BattleDefeat
 * CampaignVictory               Victory
 * CampaignDefeat                Defeat
 * IncomingHitShield             IncomingShield
 * IncomingHitHull               IncomingHull
 * IncomingHitCritical           IncomingCritical
 * UiSelection                   Selection
 * UiOrderAccepted               OrderAccepted
 * UiOrderRejected               OrderRejected
 *
 * Miss, ShieldAdaptation and AmmoLow are appended after the established
 * roster so every earlier cue index and delivered package stays stable.
 */
enum class EPaxCombatAudioEvent : uint8
{
    WeaponFireKinetic, WeaponFireEnergy, WeaponFirePlasma, WeaponFireTorpedo,
    HitShield, HitHull, Miss, ShieldAdaptation, ShieldBreak,
    MoraleThreshold, CrewThreshold, AmmoLow, AmmoEmpty,
    ShipDestroyed, BattleVictory, BattleDefeat, CampaignVictory, CampaignDefeat,
    IncomingHitShield, IncomingHitHull, IncomingHitCritical,
    UiSelection, UiOrderAccepted, UiOrderRejected,
    Count
};

/** The four interactions owned by the after-action report surface. */
enum class EPaxReportInteraction : uint8 { Open, Page, Reveal, Close, Count };

/** The four tactical read-outs a clash can produce. */
enum class EPaxTacticClashResult : uint8 { Counter, Breakthrough, Stalemate, Distance, Count };

/** One routed layer of the current scene bed plan. */
struct FPaxAudioBedLayer
{
    EPaxAudioCue Cue=EPaxAudioCue::TitleSpace;
    EPaxAudioBus Bus=EPaxAudioBus::Music;
    float Weight=1.f;
};

struct FPaxAudioEmission
{
    EPaxAudioCue Cue=EPaxAudioCue::Click;
    EPaxAudioBus Bus=EPaxAudioBus::UI;
    FString AssetPath;
    float LinearGain=0.f;
    float Pitch=1.f;
    /** Logical playback time; zero for authored bed publication. */
    double TimeSeconds=0.;
    float DuckTo=1.f;
    double DuckSeconds=0.;
};

struct FPaxAudioSoundDiagnostics
{
    FString Path;
    /** Authored duration in seconds. Never the INDEFINITELY_LOOPING_DURATION sentinel. */
    float DurationSeconds=0.f,SampleRateHz=0.f;
    int32 Channels=0;
    bool bLooping=false;
};
struct FPaxAudioVoiceDiagnostics
{
    FString SoundPath;
    EPaxAudioBus Bus=EPaxAudioBus::UI;
    bool bActive=false,bPlaying=false;
    int32 PlayState=0;
    uint32 ComponentId=0;
};
struct FPaxAudioRuntimeDiagnostics
{
    bool bRecordingSink=false;
    int32 PreparedVoiceCapacity=0;
    TArray<FPaxAudioSoundDiagnostics> Sounds;
    TArray<FPaxAudioVoiceDiagnostics> Voices;
};

/** One running one-shot as the shared bed-duck decision sees it. */
struct FPaxAudioDuckCue
{
    EPaxAudioCue Cue=EPaxAudioCue::Click;
    double Start=0.;
    double Until=0.;
    float DuckTo=1.f;
    double DuckSeconds=0.;
};
struct FPaxAudioDuckDecision
{
    /** Bed gain multiplier: below 1 ducks, exactly 1 leaves the bed untouched. */
    float Target=1.f;
    /** End of the window that owns Target; equals the queried time when nothing ducks. */
    double Until=0.;
};

/**
 * Conductor order from the least to the most important event. A guaranteed
 * event owns the head of its tick and may use the reserved critical voice.
 */
enum class EPaxCombatAudioPriority : uint8 { Cosmetic, Telemetry, WeaponFire, OwnHit, Danger, Count };
enum class EPaxCombatAudioFamily : uint8 { Cosmetic, Impact, WeaponFire, Telemetry, Report, Count };

struct FPaxCombatAudioDecision
{
    EPaxAudioCue Cue=EPaxAudioCue::Click;
    FName Action=NAME_None;
    int32 ActionId=0;
    EPaxCombatAudioPriority Priority=EPaxCombatAudioPriority::Cosmetic;
    EPaxCombatAudioFamily Family=EPaxCombatAudioFamily::Cosmetic;
    bool bCritical=false;
    bool bGuaranteed=false;
    bool bPlayed=false;
    bool bDisplacedExisting=false;
    EPaxAudioCue ReplacedCue=EPaxAudioCue::Count;
    FString Reason;
    double RequestedAt=0.;
    double ScheduledAt=0.;
    double PlayedAt=0.;
    float LinearGain=0.f;
    float Pitch=1.f;
};

struct FPaxAudioConductorMetrics
{
    int32 Requested=0;
    int32 Played=0;
    int32 Dropped=0;
    /** Requests collapsed because the same cue/action/id was already in this batch. */
    int32 Deduplicated=0;
    int32 Displaced=0;
    int32 CriticalRequested=0;
    int32 CriticalPlayed=0;
    int32 CriticalDropouts=0;
    int32 PeakGlobalDensity=0;
    int32 PeakFamilyDensity[static_cast<int32>(EPaxCombatAudioFamily::Count)]={};
};

/** Authored loudness/headroom and broad filter plan for one logical mix group. */
struct FPaxAudioBusCalibration
{
    const TCHAR* Name=TEXT("");
    float LoudnessMinDb=-60.f;
    float LoudnessMaxDb=0.f;
    float PeakCeilingDb=-1.f;
    float TrimDb=0.f;
    float HighPassHz=20.f;
    float LowPassHz=20000.f;
    float CompressorThresholdDb=0.f;
    float CompressorRatio=1.f;
    float CompressorAttackMs=10.f;
    float CompressorReleaseMs=100.f;
};

/** Smooth attack/release stage shared by runtime beds and the capture meter. */
struct PAXGAME_API FPaxAudioDuckEnvelope
{
    float Current=1.f;
    void Reset() {Current=1.f;}
    float Step(float Target,float DeltaSeconds,float AttackSeconds,float ReleaseSeconds);
};

/** Local presentation only: no audio state enters campaign saves or network authority. */
UCLASS()
class PAXGAME_API UPaxGameAudioSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    static UPaxGameAudioSubsystem* Get(const UObject* Context);
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    static float DbToLinear(float Decibels);
    static FString SoundPath(EPaxAudioCue Cue);
    static FString CueName(EPaxAudioCue Cue);
    /** Declared mix group and authored trim used by the runtime cue path. */
    static EPaxAudioBus CueBus(EPaxAudioCue Cue);
    static float CueTrimDb(EPaxAudioCue Cue);
    static const FPaxAudioBusCalibration& GetBusCalibration(EPaxAudioBus Bus);
    static const TCHAR* BusName(EPaxAudioBus Bus);
    static EPaxCombatAudioPriority CombatPriority(EPaxAudioCue Cue);
    static EPaxCombatAudioFamily CombatFamily(EPaxAudioCue Cue);
    static bool IsCriticalCombatCue(EPaxAudioCue Cue);
    static const TCHAR* PriorityName(EPaxCombatAudioPriority Priority);
    static const TCHAR* FamilyName(EPaxCombatAudioFamily Family);
    static float DuckAttackSeconds();
    static float DuckReleaseSeconds();
    static int32 FamilyDensityCap(EPaxCombatAudioFamily Family);
    static int32 GlobalDensityLimit();
    /** The one event-to-cue mapping used by combat presentation and tests. */
    static EPaxAudioCue CueForCombatEvent(EPaxCombatAudioEvent Event);
    static const TCHAR* CombatEventName(EPaxCombatAudioEvent Event);
    /** Weapon-family selector that feeds CueForCombatEvent. */
    static EPaxCombatAudioEvent WeaponFireEvent(EPaxSharedCombatKind Kind);
    /** One source of truth for the material of an incoming player hit. */
    static EPaxAudioCue IncomingImpactCue(bool bShieldOnly,bool bCritical);
    /**
     * Scene bed plan in slot order. Title uses the menu music, the galaxy adds quiet
     * ambience and a travel layer, and battle adds combat ambience plus the tension
     * music layer. The runtime crossfades each slot independently.
     */
    static void GetBedPlan(EPaxAudioCue Scene,TArray<FPaxAudioBedLayer>& Out);
    /**
     * Pure, read-only threat estimate for adaptive music (0 = calm, 1 = maximum).
     * Derived only from real campaign state: active own battles, hostile ships at
     * own colonies and running frontier/free-port deadlines. Never mutates the domain.
     */
    static float EvaluateThreatLevel(const FPaxCampaign& Domain,int32 PlayerEmpireId);
    /**
     * Adaptive version of the bed plan using only the existing looping cues. Threat
     * is clamped to 0..1; zero produces exactly the static plan above. Battle raises
     * the tension layer and lowers the travel layer. A galaxy at high threat adds a
     * quiet tension layer without changing the two-layer calm plan.
     */
    static void GetBedPlan(EPaxAudioCue Scene,TArray<FPaxAudioBedLayer>& Out,float Threat);
    bool PlayCue(EPaxAudioCue Cue,FName Action=NAME_None,int32 ActionId=0,float VolumeScale=1.f,
        bool bAllowLoopForAudit=false);
    /**
     * Combat-only ingress. Requests are collected during a presentation batch,
     * then ordered and staggered by the conductor. A call outside an open batch
     * is flushed immediately, preserving direct presentation paths.
     */
    void SubmitCombatCue(EPaxAudioCue Cue,FName Action=NAME_None,int32 ActionId=0,float VolumeScale=1.f);
    void BeginCombatAudioBatch();
    void EndCombatAudioBatch();
    void PumpCombatAudioQueueForTesting(double TimeSeconds);
    void ResetCombatAudioConductor();
    void GetConductorDecisions(TArray<FPaxCombatAudioDecision>& Out) const {Out=ConductorDecisions;}
    const FPaxAudioConductorMetrics& GetConductorMetrics() const {return ConductorMetrics;}
    /**
     * Reports one bed (music or ambience) on its own mix group through the recording
     * sink. The atmosphere layer calls it whenever a bed starts, so the logical mix and
     * real playback describe the same routing without needing an audio device.
     */
    void PublishBedCue(EPaxAudioCue Cue);
    /**
     * Copies every running one-shot with the duck row it carries. The runtime mix and
     * the automation suite feed the same snapshot into DecideBedDuck.
     */
    void GetRunningDuckCues(TArray<FPaxAudioDuckCue>& Out) const;
    /**
     * Side-effect-free bed-duck decision: the deepest DuckTo among still-open cue
     * windows wins and Until is that window's end. With no open duck it returns the
     * normal level (1) and an inert window at Time. RefreshAtmosphere calls exactly
     * this function, so the asserted values and the runtime mix share one code path.
     */
    static FPaxAudioDuckDecision DecideBedDuck(TConstArrayView<FPaxAudioDuckCue> Cues,double Time);
    void NotifyHover(FName Action,int32 ActionId=0);
    /** Cursor-independent focus tick for gamepad and keyboard navigation. */
    void NotifyFocus(FName Action,int32 ActionId=0);
    /** Back/close cue fired by the shell at the exact collapse of a surface. */
    void NotifyClose(FName Action,int32 ActionId=0);
    void NotifyClick(FName Action,int32 ActionId=0);
    void NotifySelection();
    void NotifyOrderResult(bool bAccepted);
    /** Explicit positive/negative/attention acknowledgements for menus and dialogs. */
    void NotifyConfirm(FName Action,int32 ActionId=0);
    void NotifyCancel(FName Action,int32 ActionId=0);
    void NotifyError(FName Action,int32 ActionId=0);
    void NotifyWarning(FName Action,int32 ActionId=0);
    /** Race choice in the setup flow, independent from a generic button click. */
    void NotifyRaceSelect(int32 RaceId);
    /** A round's first presented beat, after the battle-start notification. */
    void NotifyRoundStart(int32 RoundIndex);
    /**
     * Audible resolution for all sixteen stance pairings. The classifier is the one
     * source of truth used by runtime and automation, so every pairing reaches one of
     * counter, breakthrough, stalemate or distance.
     */
    void NotifyTacticClash(EPaxCampaignTactic PlayerTactic,EPaxCampaignTactic EnemyTactic);
    static EPaxTacticClashResult ClassifyTacticClash(EPaxCampaignTactic PlayerTactic,EPaxCampaignTactic EnemyTactic);
    static EPaxAudioCue ClashCue(EPaxTacticClashResult Result);
    /** A quieter, stance-specific layer on top of the generic accepted-order cue. */
    void NotifyTactic(EPaxCampaignTactic Tactic);
    /** Victory/defeat is a campaign transition, not a repeating UI acknowledgement. */
    void NotifyOutcome(EPaxCampaignOutcome Outcome);
    /** A concluded battle's own result, separate from the campaign outcome. */
    static EPaxAudioCue BattleOutcomeCue(bool bVictory);
    void NotifyBattleOutcome(bool bVictory,int32 BattleId);
    /** One semantic cue for each after-action-report interaction. */
    static EPaxAudioCue ReportCue(EPaxReportInteraction Interaction);
    void NotifyReportInteraction(EPaxReportInteraction Interaction,int32 Context=0);
    /** Capture-only publication of one authored bed through the real bed sink. */
    void PublishBedForTesting(EPaxAudioCue BedCue);
    void MarkRemoteCommandPending();
    bool ConfirmRemoteCommandResult(bool bAccepted);
    void BindCampaign(UPaxCampaignSubsystem* Session);
    void ObserveEvents(const FPaxCampaignState& State,int32 PlayerEmpireId);
    void ResetEventCursor(const FPaxCampaignState& State);
    void RefreshVolumes();
    void StopAll();
    uint64 GetEventCursor() const {return LastEventSequence;}
    int32 GetLoadedSoundCount() const {return Sounds.Num();}
    /** Observes owned runtime objects; available in Shipping, without changing playback. */
    FPaxAudioRuntimeDiagnostics GetRuntimeDiagnostics() const;

    /** A logical recording boundary: never loads assets or creates audio devices. */
    void SetCueSinkForTesting(TFunction<void(const FPaxAudioEmission&)> Sink);
    void SetTimeForTesting(double Seconds);
private:
    UPROPERTY() TObjectPtr<UPaxCampaignSubsystem> Campaign;
    UPROPERTY() TMap<int32,TObjectPtr<USoundWave>> Sounds;
    UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> PreparedComponents;
    UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> AtmosphereComponents;
    UPROPERTY(Transient) TObjectPtr<USoundSubmix> MasterMixSubmix;
    UPROPERTY(Transient) TArray<TObjectPtr<USoundSubmix>> BusMixSubmixes;
    TWeakObjectPtr<UWorld> PreparedWorld;
    uint32 PreparedDeviceId=MAX_uint32;
    FTSTicker::FDelegateHandle PreparationTickHandle;
    TSharedPtr<FStreamableHandle> SoundPreloadHandle;
    bool bSoundPreloadRequested=false,bVoicePreparationAttempted=false,bAtmospherePreparationAttempted=false;
    struct FVoice
    {
        EPaxAudioCue Cue=EPaxAudioCue::Click;
        EPaxAudioBus Bus=EPaxAudioBus::UI;
        /** Per-call accent (stance layer, round announcement) preserved across live volume changes. */
        float Scale=1.f;
        double Start=0.;
        double Until=0.;
        bool bGuaranteed=false;
        TWeakObjectPtr<UAudioComponent> Component;
    };
    struct FAtmosphereVoice
    {
        EPaxAudioCue Cue=EPaxAudioCue::Count;
        EPaxAudioBus Bus=EPaxAudioBus::Music;
        int32 Slot=INDEX_NONE;
        float Weight=1.f;
        float Blend=0.f;
        float AppliedVolume=0.f;
        TWeakObjectPtr<UAudioComponent> Component;
    };
    TArray<FAtmosphereVoice> AtmosphereVoices;
    float AtmosphereDuck=1.f;
    FPaxAudioDuckEnvelope AtmosphereDuckEnvelope;
    TArray<FPaxAudioDuckCue> DuckScratch;
    TArray<FVoice> Voices;
    TMap<uint64,double> LastActionTimes;
    TMap<EPaxAudioCue,double> LastCueTimes;
    TMap<int32,int32> LastOwnedShipSystems;
    uint32 EmissionSequence=0;
    TFunction<void(const FPaxAudioEmission&)> CueSink;
    double TestingTime=-1.;
    FVector2D LastHoverPosition=FVector2D::ZeroVector;
    bool bHoverPositionInitialized=false;
    uint64 LastEventSequence=0;
    EPaxCampaignOutcome LastOutcome=EPaxCampaignOutcome::Ongoing;
    int32 PendingRemoteCommands=0;
    struct FCombatRequest
    {
        EPaxAudioCue Cue=EPaxAudioCue::Click;
        FName Action=NAME_None;
        int32 ActionId=0;
        float VolumeScale=1.f;
        EPaxCombatAudioPriority Priority=EPaxCombatAudioPriority::Cosmetic;
        EPaxCombatAudioFamily Family=EPaxCombatAudioFamily::Cosmetic;
        bool bCritical=false;
        bool bGuaranteed=false;
        double RequestedAt=0.;
        int32 Sequence=0;
        int32 DecisionIndex=INDEX_NONE;
    };
    struct FScheduledCombatRequest
    {
        FCombatRequest Request;
        double DueAt=0.;
    };
    TArray<FCombatRequest> PendingCombatRequests;
    TArray<FScheduledCombatRequest> ScheduledCombatRequests;
    TArray<FPaxCombatAudioDecision> ConductorDecisions;
    TMap<EPaxCombatAudioFamily,TArray<double>> FamilyPlayTimes;
    TArray<double> GlobalPlayTimes;
    FPaxAudioConductorMetrics ConductorMetrics;
    bool bCombatAudioBatchOpen=false;
    int32 CombatRequestSequence=0;
    void FlushCombatAudioBatch();
    void PumpCombatAudioQueue(double TimeSeconds);
    bool PlayCueInternal(EPaxAudioCue Cue,FName Action,int32 ActionId,float VolumeScale,bool bGuaranteed,
        EPaxCombatAudioPriority RequestPriority,EPaxAudioCue* OutReplacedCue,FString* OutReplacementReason,
        float* OutGain,float* OutPitch,bool bAllowLoopForAudit=false);
    void HandleCampaignChanged();
    void HandleCampaignReplaced();
    bool TickPrepareAudio(float DeltaSeconds);
    void HandleWorldCleanup(UWorld* World,bool bSessionEnded,bool bCleanupResources);
    void ReleasePreparedAudio();
    void EnsureMixRouting();
    void RefreshAtmosphere(UWorld& World,float DeltaSeconds);
    void StopAtmosphere();
    void RememberShipSystems(const FPaxCampaignState& State,int32 PlayerEmpireId);
    double Now() const;
    float Gain(EPaxAudioBus Bus) const;
};

/** Closes a conductor batch even if a presentation branch returns early. */
struct PAXGAME_API FPaxCombatAudioBatchScope
{
    explicit FPaxCombatAudioBatchScope(UPaxGameAudioSubsystem* InAudio) :Audio(InAudio)
    {if(Audio){Audio->BeginCombatAudioBatch();}}
    ~FPaxCombatAudioBatchScope() {if(Audio){Audio->EndCombatAudioBatch();}}
    UPaxGameAudioSubsystem* Audio=nullptr;
};
