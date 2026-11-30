#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "FPaxCampaign.h"
#include "PaxGameAudioSubsystem.generated.h"

class UAudioComponent;
struct FStreamableHandle;
class USoundWave;
class UPaxCampaignSubsystem;

/**
 * Mix groups. Music is its own group so the bed can be regulated without touching the
 * combat and interface effects that share SFX.
 */
enum class EPaxAudioBus : uint8 { Master, UI, SFX, Notifications, Music, Count };
enum class EPaxAudioCue : uint8
{
    Hover, Click, Selection, OrderAccepted, OrderRejected, Focus, Close,
    Research, Building, Ship, Refit, Colony, BattleStart, BattleEnd,
    FireKinetic, FireEnergy, FirePlasma, FireTorpedo, ShieldImpact, HullImpact, ShipExplosion, EnginePulse,
    JumpTransit, QuietSpace, CombatSpace, TitleSpace,
    TitleDefenseLaser, TitleRaiderLaser, TitleHullRupture,
    TacticHold, TacticBreakthrough, TacticShield, TacticKeepRange,
    Ability, Victory, Defeat, Count
};

struct FPaxAudioEmission
{
    EPaxAudioCue Cue=EPaxAudioCue::Click;
    EPaxAudioBus Bus=EPaxAudioBus::UI;
    FString AssetPath;
    float LinearGain=0.f;
    float Pitch=1.f;
};

struct FPaxAudioSoundDiagnostics
{
    FString Path;
    float DurationSeconds=0.f,SampleRateHz=0.f;
    int32 Channels=0;
};
struct FPaxAudioVoiceDiagnostics
{
    FString SoundPath;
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
    bool PlayCue(EPaxAudioCue Cue,FName Action=NAME_None,int32 ActionId=0,float VolumeScale=1.f);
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
    /** A quieter, stance-specific layer on top of the generic accepted-order cue. */
    void NotifyTactic(EPaxCampaignTactic Tactic);
    /** Victory/defeat is a campaign transition, not a repeating UI acknowledgement. */
    void NotifyOutcome(EPaxCampaignOutcome Outcome);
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
    TWeakObjectPtr<UWorld> PreparedWorld;
    uint32 PreparedDeviceId=MAX_uint32;
    FTSTicker::FDelegateHandle PreparationTickHandle;
    TSharedPtr<FStreamableHandle> SoundPreloadHandle;
    bool bSoundPreloadRequested=false,bVoicePreparationAttempted=false,bAtmospherePreparationAttempted=false;
    struct FVoice
    {
        EPaxAudioCue Cue=EPaxAudioCue::Click;
        EPaxAudioBus Bus=EPaxAudioBus::UI;
        double Start=0.;
        double Until=0.;
        TWeakObjectPtr<UAudioComponent> Component;
    };
    struct FAtmosphereVoice
    {
        EPaxAudioCue Cue=EPaxAudioCue::Count;
        float Blend=0.f;
        float AppliedVolume=0.f;
    };
    FAtmosphereVoice Atmosphere[2];
    int32 ActiveAtmosphere=INDEX_NONE;
    float AtmosphereDuck=1.f;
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
    void HandleCampaignChanged();
    void HandleCampaignReplaced();
    bool TickPrepareAudio(float DeltaSeconds);
    void HandleWorldCleanup(UWorld* World,bool bSessionEnded,bool bCleanupResources);
    void ReleasePreparedAudio();
    void RefreshAtmosphere(UWorld& World,float DeltaSeconds);
    void StopAtmosphere();
    void RememberShipSystems(const FPaxCampaignState& State,int32 PlayerEmpireId);
    double Now() const;
    float Gain(EPaxAudioBus Bus) const;
};
