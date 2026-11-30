#include "PaxGameUserSettings.h"
#include "PaxGameAudioSubsystem.h"

namespace
{
    float AudioDb(float Value){return FMath::IsFinite(Value)?FMath::Clamp(Value,-60.f,0.f):-60.f;}
}
UPaxGameUserSettings* UPaxGameUserSettings::GetPaxSettings()
{
    return Cast<UPaxGameUserSettings>(UGameUserSettings::GetGameUserSettings());
}
void UPaxGameUserSettings::SetToDefaults()
{
    Super::SetToDefaults();InterfaceTheme=0;bReducedMenuMotion=false;bPhysicalScaleView=false;
    AudioMasterDb=-6.f;AudioUIDb=AudioSFXDb=AudioNotificationsDb=AudioMusicDb=-12.f;
}
void UPaxGameUserSettings::ValidateSettings()
{
    Super::ValidateSettings();InterfaceTheme=FMath::Clamp(InterfaceTheme,0,1);
    AudioMasterDb=AudioDb(AudioMasterDb);AudioUIDb=AudioDb(AudioUIDb);
    AudioSFXDb=AudioDb(AudioSFXDb);AudioNotificationsDb=AudioDb(AudioNotificationsDb);
    AudioMusicDb=AudioDb(AudioMusicDb);
}
void UPaxGameUserSettings::SetInterfaceTheme(int32 Value){InterfaceTheme=FMath::Clamp(Value,0,1);}
float UPaxGameUserSettings::GetAudioGainDb(EPaxAudioBus Bus) const
{
    switch(Bus)
    {
    case EPaxAudioBus::Master:return AudioDb(AudioMasterDb);
    case EPaxAudioBus::UI:return AudioDb(AudioUIDb);
    case EPaxAudioBus::SFX:return AudioDb(AudioSFXDb);
    case EPaxAudioBus::Notifications:return AudioDb(AudioNotificationsDb);
    case EPaxAudioBus::Music:return AudioDb(AudioMusicDb);
    }
    return -60.f;
}
void UPaxGameUserSettings::SetAudioGainDb(EPaxAudioBus Bus,float Value)
{
    Value=AudioDb(Value);
    switch(Bus)
    {
    case EPaxAudioBus::Master:AudioMasterDb=Value;break;
    case EPaxAudioBus::UI:AudioUIDb=Value;break;
    case EPaxAudioBus::SFX:AudioSFXDb=Value;break;
    case EPaxAudioBus::Notifications:AudioNotificationsDb=Value;break;
    case EPaxAudioBus::Music:AudioMusicDb=Value;break;
    }
}
