#include "PaxPlayerProfileSubsystem.h"
#include "PaxCampaignSubsystem.h"
#include "Subsystems/SubsystemCollection.h"
#include "HAL/FileManager.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#elif PLATFORM_ANDROID
#include "Android/AndroidPlatformFile.h"
#else
#include <cstdio>
#endif

namespace
{
constexpr uint32 Magic=0x31585050;
void Put(TArray<uint8>& Out,uint32 Value)
{
    for(int32 I=0;I<4;++I) Out.Add(static_cast<uint8>(Value>>(8*I)));
}
bool Read(const TArray<uint8>& Bytes,int32& Offset,uint32& Value)
{
    if(Offset<0||Offset+4>Bytes.Num()) return false;
    Value=0;
    for(int32 I=0;I<4;++I) Value|=static_cast<uint32>(Bytes[Offset++])<<(8*I);
    return true;
}
bool ReplaceProfile(const FString& Source,const FString& Destination)
{
#if PLATFORM_WINDOWS
    const FString SourcePath=FPaths::ConvertRelativePathToFull(Source);
    const FString DestinationPath=FPaths::ConvertRelativePathToFull(Destination);
    return ::MoveFileExW(*SourcePath,*DestinationPath,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#elif PLATFORM_ANDROID
    return IAndroidPlatformFile::GetPlatformPhysical().MoveFile(*Destination,*Source);
#else
    return std::rename(TCHAR_TO_UTF8(*Source),TCHAR_TO_UTF8(*Destination))==0;
#endif
}
}

void UPaxPlayerProfileSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    ProfilePath=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Profiles/pax-profile-v1.bin"));
    LoadProfile();
    Campaign=Collection.InitializeDependency<UPaxCampaignSubsystem>();
    if(Campaign)
    {
        ChangedHandle=Campaign->OnCampaignChanged.AddUObject(this,&ThisClass::ObserveCampaign);
        ReplacedHandle=Campaign->OnCampaignReplaced.AddUObject(this,&ThisClass::ObserveCampaign);
        ObserveCampaign();
    }
}
void UPaxPlayerProfileSubsystem::Deinitialize()
{
    if(Campaign)
    {
        Campaign->OnCampaignChanged.Remove(ChangedHandle);
        Campaign->OnCampaignReplaced.Remove(ReplacedHandle);
    }
    Super::Deinitialize();
}
void UPaxPlayerProfileSubsystem::SetProfilePathForTesting(const FString& Path) { ProfilePath=Path; }
bool UPaxPlayerProfileSubsystem::SetSelectedArchetype(int32 Id)
{
    if(!UnlockedArchetypes.Contains(Id)) return false;
    if(SelectedArchetype==Id) return true;
    const int32 Previous=SelectedArchetype;
    SelectedArchetype=Id;
    if(SaveProfile())return true;
    SelectedArchetype=Previous;
    return false;
}
void UPaxPlayerProfileSubsystem::ObserveCampaign()
{
    if(!Campaign||!Campaign->HasActiveGame()) return;
    bool bChanged=false;
    for(const auto& Empire:Campaign->GetCampaign()->GetState().Empires)
    {
        if(Empire.Id!=Campaign->GetPlayerEmpireId()) continue;
        for(int32 Tech:Empire.CompletedTechIds)
            if(Tech>0&&!KnownTechIds.Contains(Tech)) {KnownTechIds.Add(Tech);bChanged=true;}
    }
    if(!bChanged) return;
    KnownTechIds.Sort();
    const int32 Roles=FMath::Min(9,KnownTechIds.Num()/5);
    for(int32 RaceBase:{1,11,21})
        for(int32 Role=1;Role<=Roles;++Role) UnlockedArchetypes.AddUnique(RaceBase+Role);
    UnlockedArchetypes.Sort();
    SaveProfile();
}
void UPaxPlayerProfileSubsystem::RecordSurvivalResult(const TArray<int32>& Earned,int32 Waves,bool bVictory)
{
    if(Waves<0||Waves>24) return;
    for(int32 Id:Earned) if(Id>=1&&Id<=30) UnlockedArchetypes.AddUnique(Id);
    UnlockedArchetypes.Sort();
    BestCompletedWave=FMath::Max(BestCompletedWave,Waves);
    CompletedRuns=FMath::Min(1000000,CompletedRuns+1);
    if(bVictory&&Waves==24) Victories=FMath::Min(1000000,Victories+1);
    SaveProfile();
}
TArray<uint8> UPaxPlayerProfileSubsystem::EncodeProfile() const
{
    TArray<uint8> Bytes;
    Put(Bytes,Magic);Put(Bytes,1);Put(Bytes,SelectedArchetype);Put(Bytes,BestCompletedWave);
    Put(Bytes,CompletedRuns);Put(Bytes,Victories);Put(Bytes,UnlockedArchetypes.Num());
    for(int32 Id:UnlockedArchetypes) Put(Bytes,Id);
    Put(Bytes,KnownTechIds.Num());
    for(int32 Id:KnownTechIds) Put(Bytes,Id);
    Put(Bytes,FCrc::MemCrc32(Bytes.GetData(),Bytes.Num()));
    return Bytes;
}
bool UPaxPlayerProfileSubsystem::DecodeProfile(const TArray<uint8>& Bytes)
{
    if(Bytes.Num()<48||Bytes.Num()>17000||Bytes.Num()%4) return false;
    int32 CrcOffset=Bytes.Num()-4;
    uint32 Expected=0;
    if(!Read(Bytes,CrcOffset,Expected)||Expected!=FCrc::MemCrc32(Bytes.GetData(),Bytes.Num()-4)) return false;
    int32 Offset=0;
    uint32 Header=0,Version=0,Selected=0,Best=0,Runs=0,Wins=0,Count=0;
    if(!Read(Bytes,Offset,Header)||Header!=Magic||!Read(Bytes,Offset,Version)||Version!=1||
        !Read(Bytes,Offset,Selected)||!Read(Bytes,Offset,Best)||!Read(Bytes,Offset,Runs)||
        !Read(Bytes,Offset,Wins)||!Read(Bytes,Offset,Count)||Count<3||Count>30||Best>24||
        Runs>1000000||Wins>Runs) return false;
    TArray<int32> Unlocked,Techs;
    for(uint32 I=0;I<Count;++I)
    {
        uint32 Id=0;
        if(!Read(Bytes,Offset,Id)||Id<1||Id>30||Unlocked.Contains(Id)) return false;
        Unlocked.Add(Id);
    }
    if(!Unlocked.Contains(1)||!Unlocked.Contains(11)||!Unlocked.Contains(21)||!Unlocked.Contains(Selected)) return false;
    if(!Read(Bytes,Offset,Count)||Count>4096) return false;
    for(uint32 I=0;I<Count;++I)
    {
        uint32 Id=0;
        if(!Read(Bytes,Offset,Id)||Id<1||Id>1000000||Techs.Contains(Id)) return false;
        Techs.Add(Id);
    }
    if(Offset!=Bytes.Num()-4) return false;
    Unlocked.Sort();Techs.Sort();
    SelectedArchetype=Selected;BestCompletedWave=Best;CompletedRuns=Runs;Victories=Wins;
    UnlockedArchetypes=MoveTemp(Unlocked);KnownTechIds=MoveTemp(Techs);
    return true;
}
bool UPaxPlayerProfileSubsystem::SaveProfile()
{
    if(bWriteBlocked)return false;
    IFileManager& Files=IFileManager::Get();
    if(ProfilePath.IsEmpty()||!Files.MakeDirectory(*FPaths::GetPath(ProfilePath),true)) return false;
    const FString Temporary=ProfilePath+TEXT(".pending-")+FGuid::NewGuid().ToString(EGuidFormats::Digits);
    const TArray<uint8> Bytes=EncodeProfile();
    if(!FFileHelper::SaveArrayToFile(Bytes,*Temporary)||!ReplaceProfile(Temporary,ProfilePath))
    {
        Files.Delete(*Temporary,false,true);
        LastError=TEXT("Profil konnte nicht gespeichert werden.");
        return false;
    }
    LastError.Reset();return true;
}
bool UPaxPlayerProfileSubsystem::LoadProfile()
{
    if(!IFileManager::Get().FileExists(*ProfilePath)) return true;
    TArray<uint8> Bytes;
    const int64 Length=IFileManager::Get().FileSize(*ProfilePath);
    if(Length>=48&&Length<=17000&&FFileHelper::LoadFileToArray(Bytes,*ProfilePath)&&DecodeProfile(Bytes)) {LastError.Reset();return true;}
    LastError=TEXT("Profildatei ist beschädigt. Der vorherige Inhalt bleibt erhalten.");
    const FString Backup=ProfilePath+TEXT(".invalid-")+FGuid::NewGuid().ToString(EGuidFormats::Digits);
    bWriteBlocked=!IFileManager::Get().Move(*Backup,*ProfilePath,false,true,false,true);
    if(bWriteBlocked)LastError+=TEXT(" Original konnte nicht gesichert werden. Speichern ist gesperrt.");
    return false;
}
