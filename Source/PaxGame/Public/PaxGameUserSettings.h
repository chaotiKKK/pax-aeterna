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
    /** Applies a low-risk windowed graphics mode for the current run without saving it. */
    virtual void ApplySafeGraphicsMode();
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
    /** 0 = Deutsch, 1 = English. Presentation only; never enters campaign state. */
    int32 GetLanguage() const { return Language==1?1:0; }
    void SetLanguage(int32 Value) { Language=Value==1?1:0; }
    /** 0 = 100 %, 1 = 125 %, 2 = 150 %. Applied to all UI fonts. */
    int32 GetTextScaleIndex() const { return FMath::Clamp(TextScaleIndex,0,2); }
    void SetTextScaleIndex(int32 Value) { TextScaleIndex=FMath::Clamp(Value,0,2); }
    float GetTextScale() const { return GetTextScaleIndex()==2?1.5f:GetTextScaleIndex()==1?1.25f:1.f; }
    /** 0 = defensive, 1 = balanced, 2 = aggressive. */
    int32 GetAiAggression() const { return FMath::Clamp(AiAggression,0,2); }
    void SetAiAggression(int32 Value) { AiAggression=FMath::Clamp(Value,0,2); }
    /** New-campaign default: research. 0 = endless free play, 1 = supremacy, 2 = research, 3 = economy. */
    static constexpr int32 DefaultCampaignGoal = 2;
    int32 GetCampaignGoal() const { return FMath::Clamp(CampaignGoal,0,3); }
    void SetCampaignGoal(int32 Value) { CampaignGoal=FMath::Clamp(Value,0,3); }
    static bool IsAllowedFrameRateLimit(float Limit) { return Limit==30.f||Limit==60.f||Limit==120.f||Limit==144.f; }
    static float NextFrameRateLimit(float Current)
    {
        if (Current<45.f) { return 60.f; }
        if (Current<90.f) { return 120.f; }
        if (Current<132.f) { return 144.f; }
        return 30.f;
    }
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
    UPROPERTY(Config) int32 Language=0;
    UPROPERTY(Config) int32 TextScaleIndex=0;
    UPROPERTY(Config) int32 AiAggression=1;
    UPROPERTY(Config) int32 CampaignGoal=2;
    /** Version 1 moves old installs that still stored the former Free default (0) to research once. */
    UPROPERTY(Config) int32 CampaignGoalDefaultVersion=0;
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
