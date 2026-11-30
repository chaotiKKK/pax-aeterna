#include "Misc/AutomationTest.h"
#include "../PaxSurvivalUiTour.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalUiTourIsolationTest,"Pax.Survival.Qa.UiTourIsolation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxSurvivalUiTourIsolationTest::RunTest(const FString&)
{
    const FString Folder=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Automation")/
        (TEXT("Survival UI Tour ")+FGuid::NewGuid().ToString(EGuidFormats::Digits)));
    const FString Prefix=Folder/TEXT("capture");
    const FString UserDir=Folder/TEXT("isolated-user");
    const FString Args=FString::Printf(TEXT("-PaxSurvivalUiTour=\"%s\" -PaxSurvivalUiTourTheme=1 -UserDir=\"%s\""),
        *Prefix,*UserDir);
    using namespace PaxSurvivalUiTour;
    const auto Request=ParseRequest(*(Args+TEXT(" -PaxSurvivalUiTourDefeat")));
    if(!TestTrue(TEXT("Explicit tour accepts an isolated quoted path and a natural defeat"),
        Request.IsValid() && Request.Theme==1 && Request.bDefeat))return false;
    TestFalse(TEXT("A normal start has no tour"),ParseRequest(TEXT("-windowed")).bRequested);
    TestFalse(TEXT("An existing Survival input probe cannot share the tour"),
        ParseRequest(*(Args+TEXT(" -PaxSurvivalCapture=Wave"))).IsValid());
    TestFalse(TEXT("A tour may not use a null renderer"),ParseRequest(*(Args+TEXT(" -NullRHI"))).IsValid());
    TestFalse(TEXT("Case-insensitive duplicate keys are ambiguous"),
        ParseRequest(*(Args+TEXT(" -paxsurvivaluitourtheme=0"))).IsValid());
    TestFalse(TEXT("Defeat is a bare opt-in flag"),ParseRequest(*(Args+TEXT(" -PaxSurvivalUiTourDefeat="))).IsValid());
    auto Foreign=Request;
    Foreign.UserDir=Folder/TEXT("../existing-profile");
    FString Error;
    TestFalse(TEXT("A directory outside the evidence root cannot be used"),ValidateFreshEvidence(Foreign,Error));
    if(!TestTrue(TEXT("A fresh unique output and profile path are allowed"),ValidateFreshEvidence(Request,Error)))return false;
    const FString Existing=Prefix+TEXT("-pause.png");
    if(!IFileManager::Get().MakeDirectory(*Folder,true)||!FFileHelper::SaveStringToFile(TEXT("existing proof"),*Existing))return false;
    ON_SCOPE_EXIT {IFileManager::Get().Delete(*Existing,false,true);IFileManager::Get().DeleteDirectory(*Folder,false,false);};
    TestFalse(TEXT("An earlier PNG is never overwritten"),ValidateFreshEvidence(Request,Error));
    FString Preserved;
    TestTrue(TEXT("The earlier evidence was preserved"),FFileHelper::LoadFileToString(Preserved,*Existing)&&Preserved==TEXT("existing proof"));
    return true;
}
#endif
