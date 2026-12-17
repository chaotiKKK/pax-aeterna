#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/GameInstance.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxEmpireEconomyOverviewTest, "Pax.Campaign.UI.EmpireEconomyOverview",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxEmpireEconomyOverviewTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.VisualStyle = 0;
    if (!TestTrue(TEXT("Empire economy fixture starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetEmpireAIForTesting(1, false);
    auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Empire economy shell"), Shell)) { return false; }
    Shell->BindCampaign(Session);
    Shell->ShowScreen(EPaxAppScreen::Empire);
    const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
    SlateRoot->SlatePrepass(1.f);
    bool bHasOverview = false;
    bool bHasNet = false;
    TArray<UWidget*> Widgets;
    Shell->WidgetTree->GetAllWidgets(Widgets);
    for (UWidget* Widget : Widgets)
    {
        if (const auto* Text = Cast<UTextBlock>(Widget))
        {
            const FString Value = Text->GetText().ToString();
            if (Value.Contains(TEXT("Wirtschaft"))) { bHasOverview = true; }
            if (Value.Contains(TEXT("Credits Netto"))) { bHasNet = true; }
        }
    }
    TestTrue(TEXT("Empire screen shows the economy overview"), bHasOverview);
    TestTrue(TEXT("Empire screen shows net credits"), bHasNet);
    return true;
}
