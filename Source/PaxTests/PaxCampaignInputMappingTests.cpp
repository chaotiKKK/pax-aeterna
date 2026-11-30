#include "Misc/AutomationTest.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerInput.h"
#include "InputCoreTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignInputSettingsTest, "Pax.Campaign.Input.LoadedMappings",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxCampaignInputSettingsTest::RunTest(const FString& Parameters)
{
    const UInputSettings* Settings = GetDefault<UInputSettings>();
    if (!TestNotNull(TEXT("Actual engine input settings are loaded"), Settings)) { return false; }
    struct FActionExpectation { FName Name; FKey Key; };
    const TArray<FActionExpectation> Actions = {
        {TEXT("PaxSelect"), EKeys::LeftMouseButton},
        {TEXT("PaxOrbitHold"), EKeys::RightMouseButton},
        {TEXT("PaxPanHold"), EKeys::MiddleMouseButton},
        {TEXT("PaxScrollUp"), EKeys::MouseScrollUp},
        {TEXT("PaxScrollDown"), EKeys::MouseScrollDown}};
    for (const auto& Expected : Actions)
    {
        TArray<FInputActionKeyMapping> Mappings;
        Settings->GetActionMappingByName(Expected.Name, Mappings);
        AddInfo(FString::Printf(TEXT("Loaded action %s: %d mappings, expected key %s"),
            *Expected.Name.ToString(), Mappings.Num(), *Expected.Key.GetFName().ToString()));
        const bool Found = Mappings.ContainsByPredicate([&Expected](const FInputActionKeyMapping& Mapping)
        {
            return Mapping.Key == Expected.Key && !Mapping.bShift && !Mapping.bCtrl && !Mapping.bAlt && !Mapping.bCmd;
        });
        TestTrue(FString::Printf(TEXT("Real UInputSettings resolves %s to its unmodified mouse key"), *Expected.Name.ToString()), Found);
    }
    struct FAxisExpectation { FName Name; FKey Key; };
    const TArray<FAxisExpectation> Axes = {
        {TEXT("PaxMouseX"), EKeys::MouseX}, {TEXT("PaxMouseY"), EKeys::MouseY}};
    for (const auto& Expected : Axes)
    {
        TArray<FInputAxisKeyMapping> Mappings;
        Settings->GetAxisMappingByName(Expected.Name, Mappings);
        AddInfo(FString::Printf(TEXT("Loaded axis %s: %d mappings, expected key %s"),
            *Expected.Name.ToString(), Mappings.Num(), *Expected.Key.GetFName().ToString()));
        TestTrue(FString::Printf(TEXT("Real UInputSettings resolves %s with scale one"), *Expected.Name.ToString()),
            Mappings.ContainsByPredicate([&Expected](const FInputAxisKeyMapping& Mapping)
            {
                return Mapping.Key == Expected.Key && FMath::IsNearlyEqual(Mapping.Scale, 1.f);
            }));
    }
    return true;
}
