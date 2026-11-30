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
    bool GetPhysicalScaleView() const { return bPhysicalScaleView; }
    void SetPhysicalScaleView(bool Value) { bPhysicalScaleView=Value; }
    float GetAudioGainDb(EPaxAudioBus Bus) const;
    void SetAudioGainDb(EPaxAudioBus Bus,float Value);
private:
    UPROPERTY(Config) int32 InterfaceTheme=0;
    UPROPERTY(Config) bool bReducedMenuMotion=false;
    UPROPERTY(Config) bool bPhysicalScaleView=false;
    UPROPERTY(Config) float AudioMasterDb=-6.f;
    UPROPERTY(Config) float AudioUIDb=-12.f;
    UPROPERTY(Config) float AudioSFXDb=-12.f;
    UPROPERTY(Config) float AudioNotificationsDb=-12.f;
    /** The music bed's own group, independent of the effects that share the SFX bus. */
    UPROPERTY(Config) float AudioMusicDb=-12.f;
};
