#include "PaxTacticalHud.h"
#include "PaxTacticalHudWidget.h"
#include "PaxAppShellWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"

UPaxTacticalHudWidget* BuildPaxTacticalHud(UPaxAppShellWidget* Shell,UOverlay* Overlay,UPaxCampaignSubsystem* Session)
{
    if(!Shell||!Shell->WidgetTree||!Overlay)return nullptr;
    auto* Hud=Shell->WidgetTree->ConstructWidget<UPaxTacticalHudWidget>(UPaxTacticalHudWidget::StaticClass(),TEXT("CampaignTacticalHud"));
    Hud->SetContext(Shell,Session);
    auto* Slot=Overlay->AddChildToOverlay(Hud);Slot->SetHorizontalAlignment(HAlign_Fill);Slot->SetVerticalAlignment(VAlign_Fill);
    return Hud;
}
