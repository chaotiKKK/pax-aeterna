#include "PaxGameUserSettings.h"
#include "PaxGameAudioSubsystem.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
    float AudioDb(float Value){return FMath::IsFinite(Value)?FMath::Clamp(Value,-60.f,0.f):-60.f;}
}
UPaxGameUserSettings* UPaxGameUserSettings::GetPaxSettings()
{
    return Cast<UPaxGameUserSettings>(UGameUserSettings::GetGameUserSettings());
}
void UPaxGameUserSettings::ApplySafeGraphicsMode()
{
    SetFullscreenMode(EWindowMode::Windowed);
    SetScreenResolution(FIntPoint(1280, 720));
    SetOverallScalabilityLevel(0);
    SetVSyncEnabled(true);
    SetFrameRateLimit(60.f);
    // Keep command-line overrides from an explicit safe-start shortcut effective.
    ApplySettings(true);
}
void UPaxGameUserSettings::SetToDefaults()
{
    Super::SetToDefaults();InterfaceTheme=0;bReducedMenuMotion=false;bEdgeScrollEnabled=true;bPhysicalScaleView=false;
    Language=0;TextScaleIndex=0;AiAggression=1;CampaignGoal=DefaultCampaignGoal;
    bCombatImpactEnabled=bCombatShakeEnabled=bCombatHitstopEnabled=true;
    HapticGain=1.f;bHapticMono=false;
    AudioMasterDb=-6.f;AudioUIDb=AudioSFXDb=AudioNotificationsDb=AudioMusicDb=AudioReportDb=-12.f;
    // VSync with a 60 FPS limit keeps the title scene from saturating a laptop GPU.
    SetVSyncEnabled(true);SetFrameRateLimit(60.f);
}
void UPaxGameUserSettings::ValidateSettings()
{
    Super::ValidateSettings();InterfaceTheme=FMath::Clamp(InterfaceTheme,0,1);
    HapticGain=FMath::IsFinite(HapticGain)?FMath::Clamp(HapticGain,0.f,1.f):1.f;
    AudioMasterDb=AudioDb(AudioMasterDb);AudioUIDb=AudioDb(AudioUIDb);
    AudioSFXDb=AudioDb(AudioSFXDb);AudioNotificationsDb=AudioDb(AudioNotificationsDb);
    AudioMusicDb=AudioDb(AudioMusicDb);AudioReportDb=AudioDb(AudioReportDb);
    Language=GetLanguage();TextScaleIndex=GetTextScaleIndex();AiAggression=GetAiAggression();
    // Old installs stored the former Free default (0) without a migration marker. Validation can run
    // before LoadConfig on startup, so also read the raw ini value before the version is bumped.
    const TCHAR* const GoalSection=TEXT("/Script/PaxGame.PaxGameUserSettings");
    int32 SavedGoal=0,SavedVersion=0;
    const bool bOldConfigFile=GConfig&&GConfig->GetInt(GoalSection,TEXT("CampaignGoal"),SavedGoal,GGameUserSettingsIni)
        &&SavedGoal==0&&(!GConfig->GetInt(GoalSection,TEXT("CampaignGoalDefaultVersion"),SavedVersion,GGameUserSettingsIni)||SavedVersion<1);
    if(CampaignGoalDefaultVersion<1||bOldConfigFile)
    {
        if(CampaignGoal==0)CampaignGoal=DefaultCampaignGoal;
        CampaignGoalDefaultVersion=1;
        if(bOldConfigFile&&GConfig)
        {
            GConfig->SetInt(GoalSection,TEXT("CampaignGoal"),CampaignGoal,GGameUserSettingsIni);
            GConfig->SetInt(GoalSection,TEXT("CampaignGoalDefaultVersion"),1,GGameUserSettingsIni);
            GConfig->Flush(false,GGameUserSettingsIni);
        }
    }
    CampaignGoal=GetCampaignGoal();
    // Older settings files can still store VSync off, no limit or an uncapped value.
    // VSync stays on; only the four explicit caps are allowed, everything else falls back to 60.
    SetVSyncEnabled(true);
    if(!IsAllowedFrameRateLimit(GetFrameRateLimit()))SetFrameRateLimit(60.f);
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
    case EPaxAudioBus::Report:return AudioDb(AudioReportDb);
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
    case EPaxAudioBus::Report:AudioReportDb=Value;break;
    }
}
