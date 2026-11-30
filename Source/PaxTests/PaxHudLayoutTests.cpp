#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Engine/GameInstance.h"
#include "Blueprint/UserWidget.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "PaxHudWidget.h"
#include "PaxInfoPanels.h"
#include "PaxBattleTacticsPanel.h"
#include "PaxNetSessionWidget.h"

namespace
{
	bool ReadFrameBounds(UUserWidget* Widget, FBox2D& Bounds)
	{
		UCanvasPanel* Canvas = Widget != nullptr ? Cast<UCanvasPanel>(Widget->GetRootWidget()) : nullptr;
		if (Canvas == nullptr || Canvas->GetChildrenCount() == 0)
		{
			return false;
		}
		UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(Canvas->GetChildAt(0)->Slot);
		if (Slot == nullptr)
		{
			return false;
		}
		Bounds = FBox2D(Slot->GetPosition(), Slot->GetPosition() + Slot->GetSize());
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHudLayoutTest, "Pax.Quality.Hud.Layout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxHudLayoutTest::RunTest(const FString& Parameters)
{
	if (FAutomationEditorCommonUtils::CreateNewMap() == nullptr)
	{
		AddError(TEXT("Keine Testwelt"));
		return false;
	}
	UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
	UPaxHudWidget* Hud = CreateWidget<UPaxHudWidget>(Instance, UPaxHudWidget::StaticClass());
	UPaxSystemPanel* System = CreateWidget<UPaxSystemPanel>(Instance, UPaxSystemPanel::StaticClass());
	UPaxResearchPanel* Research = CreateWidget<UPaxResearchPanel>(Instance, UPaxResearchPanel::StaticClass());
	UPaxDesignerPanel* Designer = CreateWidget<UPaxDesignerPanel>(Instance, UPaxDesignerPanel::StaticClass());
	UPaxDiplomacyPanel* Diplomacy = CreateWidget<UPaxDiplomacyPanel>(Instance, UPaxDiplomacyPanel::StaticClass());
	UPaxBattleTacticsPanel* Tactics = CreateWidget<UPaxBattleTacticsPanel>(Instance, UPaxBattleTacticsPanel::StaticClass());
	if (!Hud || !System || !Research || !Designer || !Diplomacy || !Tactics)
	{
		AddError(TEXT("UI-Fixture konnte nicht aufgebaut werden"));
		return false;
	}
	Hud->EnsureBuilt();
	System->EnsureBuilt();
	Research->EnsureBuilt();
	Designer->EnsureBuilt();
	Diplomacy->EnsureBuilt();
	Tactics->EnsureBuilt();
	const TArray<UUserWidget*> Widgets = { Hud, System, Research, Designer, Diplomacy, Tactics };
	const TArray<FString> Names = { TEXT("Kommandozeile"), TEXT("System"), TEXT("Forschung"),
		TEXT("Schiffsdesigner"), TEXT("Diplomatie"), TEXT("Gefecht") };
	TArray<FBox2D> Rectangles;
	for (int32 Index = 0; Index < Widgets.Num(); ++Index)
	{
		FBox2D Bounds;
		if (!ReadFrameBounds(Widgets[Index], Bounds))
		{
			AddError(Names[Index] + TEXT(": kein platzierter Canvas-Rahmen"));
			continue;
		}
		const FVector2D Size = Bounds.GetSize();
		TestTrue(Names[Index] + TEXT(": nutzbare Breite"), Size.X >= 220.0);
		TestTrue(Names[Index] + TEXT(": nutzbare Hoehe"), Size.Y >= (Index == 0 ? 48.0 : 180.0));
		TestTrue(Names[Index] + TEXT(": innerhalb 1920x1080"), Bounds.Min.X >= 0.0 && Bounds.Min.Y >= 0.0
			&& Bounds.Max.X <= 1920.0 && Bounds.Max.Y <= 1080.0);
		for (int32 Previous = 0; Previous < Rectangles.Num(); ++Previous)
		{
			TestFalse(Names[Index] + TEXT(" ueberlappt ") + Names[Previous], Bounds.Intersect(Rectangles[Previous]));
		}
		Rectangles.Add(Bounds);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxNetLayoutTest, "Pax.Quality.Hud.NetworkModal",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxNetLayoutTest::RunTest(const FString& Parameters)
{
	UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
	UPaxNetSessionWidget* Network = CreateWidget<UPaxNetSessionWidget>(Instance, UPaxNetSessionWidget::StaticClass());
	if (Network == nullptr)
	{
		AddError(TEXT("Netzwerk-UI konnte nicht aufgebaut werden"));
		return false;
	}
	Network->EnsureBuilt();
	FBox2D Bounds;
	if (!ReadFrameBounds(Network, Bounds))
	{
		AddError(TEXT("Netzwerkdialog hat keinen Canvas-Rahmen"));
		return false;
	}
	TestTrue(TEXT("Netzwerkdialog bietet Platz fuer IP und Aktionen"), Bounds.GetSize().X >= 400.0 && Bounds.GetSize().Y >= 240.0);
	TestTrue(TEXT("Netzwerkdialog ist vom oberen linken HUD abgesetzt"), Bounds.Min.X >= 300.0 && Bounds.Min.Y >= 180.0);
	return true;
}
