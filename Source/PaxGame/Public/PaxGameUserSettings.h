#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "PaxGameUserSettings.generated.h"

enum class EPaxAudioBus : uint8;

/** Presentation preferences never enter campaign serialization or authority. */
UCLASS(Config=GameUserSettings)
class PAXGAME_API UPaxGameUserSettings : public UGameUserSettings
{
    GENERATED_BODY()
public:
    static UPaxGameUserSettings* GetPaxSettings();
    virtual void SetToDefaults() override;
    virtual void ValidateSettings() override;
    int32 GetInterfaceTheme() const { return FMath::Clamp(InterfaceTheme,0,1); }
    void SetInterfaceTheme(int32 Value);
    bool GetReducedMenuMotion() const { return bReducedMenuMotion; }
    void SetReducedMenuMotion(bool Value) { bReducedMenuMotion=Value; }
    bool GetEdgeScrollEnabled() const { return bEdgeScrollEnabled; }
    void SetEdgeScrollEnabled(bool Value) { bEdgeScrollEnabled=Value; }
    bool GetPhysicalScaleView() const { return bPhysicalScaleView; }
    void SetPhysicalScaleView(bool Value) { bPhysicalScaleView=Value; }
    /** Master comfort switch for combat shake, hitstop and pad pulses. */
    bool GetCombatImpactEnabled() const { return bCombatImpactEnabled; }
    void SetCombatImpactEnabled(bool Value) { bCombatImpactEnabled=Value; }
    /** Separate motion switches; numbers and impact audio stay on either way. */
    bool GetCombatShakeEnabled() const { return bCombatShakeEnabled; }
    void SetCombatShakeEnabled(bool Value) { bCombatShakeEnabled=Value; }
    bool GetCombatHitstopEnabled() const { return bCombatHitstopEnabled; }
    void SetCombatHitstopEnabled(bool Value) { bCombatHitstopEnabled=Value; }
    /** Independent pad strength; never scales audio or campaign values. */
    float GetHapticGain() const { return FMath::IsFinite(HapticGain) ? FMath::Clamp(HapticGain,0.f,1.f) : 1.f; }
    void SetHapticGain(float Value) { HapticGain=FMath::IsFinite(Value) ? FMath::Clamp(Value,0.f,1.f) : 1.f; }
    /** Collapse left/right directional feedback into both motors equally. */
    bool GetHapticMono() const { return bHapticMono; }
    void SetHapticMono(bool Value) { bHapticMono=Value; }
    float GetAudioGainDb(EPaxAudioBus Bus) const;
    void SetAudioGainDb(EPaxAudioBus Bus,float Value);
private:
    UPROPERTY(Config) int32 InterfaceTheme=0;
    UPROPERTY(Config) bool bReducedMenuMotion=false;
    UPROPERTY(Config) bool bEdgeScrollEnabled=true;
    UPROPERTY(Config) bool bPhysicalScaleView=false;
    UPROPERTY(Config) bool bCombatImpactEnabled=true;
    UPROPERTY(Config) bool bCombatShakeEnabled=true;
    UPROPERTY(Config) bool bCombatHitstopEnabled=true;
    UPROPERTY(Config) float HapticGain=1.f;
    UPROPERTY(Config) bool bHapticMono=false;
    UPROPERTY(Config) float AudioMasterDb=-6.f;
    UPROPERTY(Config) float AudioUIDb=-12.f;
    UPROPERTY(Config) float AudioSFXDb=-12.f;
    UPROPERTY(Config) float AudioNotificationsDb=-12.f;
    /** The music bed's own group, independent of the effects that share the SFX bus. */
    UPROPERTY(Config) float AudioMusicDb=-12.f;
    /** The after-action report owns its own bed and interaction group. */
    UPROPERTY(Config) float AudioReportDb=-12.f;
};
