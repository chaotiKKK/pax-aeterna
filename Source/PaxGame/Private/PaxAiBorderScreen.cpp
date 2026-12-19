#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxShellActionButton.h"
#include "PaxUiTheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
FString BorderPhaseLabel(EPaxAiBorderPhase Phase)
{
    switch (Phase)
    {
    case EPaxAiBorderPhase::Expanding: return FPaxLocalization::Translate(TEXT("Ausbau"));
    case EPaxAiBorderPhase::Scouting: return FPaxLocalization::Translate(TEXT("Aufklärung"));
    case EPaxAiBorderPhase::Massing: return FPaxLocalization::Translate(TEXT("Grenzverband sammelt sich"));
    case EPaxAiBorderPhase::Attacking: return FPaxLocalization::Translate(TEXT("Angriff"));
    default: return FPaxLocalization::Translate(TEXT("Beobachtet"));
    }
}

FString BorderSystemName(const FPaxCampaign& Domain, int32 SystemId)
{
    const auto* System = Domain.FindSystem(SystemId);
    return System ? UTF8_TO_TCHAR(System->Name.c_str()) : TEXT("–");
}
}

void UPaxAppShellWidget::BuildAiBorderPanel(UVerticalBox* Content)
{
    const auto* Domain = Campaign && Campaign->HasActiveGame() ? Campaign->GetCampaign() : nullptr;
    if (!Domain || !Content) { return; }
    const FPaxCampaignEmpire* AiEmpire = nullptr;
    for (const auto& Empire : Domain->GetState().Empires)
    {
        if (Empire.bAI) { AiEmpire = &Empire; break; }
    }
    if (!AiEmpire) { return; }

    AiBorderEmpireId = AiEmpire->Id;
    AiBorderPanelSignature = 0;
    Text(Content, TEXT("Grenzlage"), 22);
    Text(Content, TEXT("Die KI entscheidet über Aufklärung, Grenzverband und Angriff. Die Anzeige kommt direkt aus ihren Schiffen und Kolonien."), 13, true);
    AiBorderStatusText = Text(Content, TEXT(""), 16, false, TEXT("AiBorderStatus"));
    AiBorderStatusText->SetWrapTextAt(420);
    AiBorderDetailText = Text(Content, TEXT(""), 13, true, TEXT("AiBorderDetail"));
    AiBorderDetailText->SetWrapTextAt(420);
    AiBorderFocusButton = Button(Content, TEXT("Grenzlage auf der Karte"), TEXT("AiBorderFocus"), AiBorderEmpireId, 0,
        TEXT("AiBorderFocus"), false, TEXT("Wechselt zur Galaxiekarte und markiert Grenzsystem und Angriffsziel."));
    Text(Content, TEXT("Strategische Fähigkeiten"), 18);
    RefreshAiBorderPanel();
}

void UPaxAppShellWidget::RefreshAiBorderPanel()
{
    if (!AiBorderStatusText || !AiBorderDetailText || !Campaign || !Campaign->HasActiveGame()) { return; }
    const auto* Domain = Campaign->GetCampaign();
    const FPaxCampaignEmpire* AiEmpire = Domain->FindEmpire(AiBorderEmpireId);
    if (!AiEmpire || !AiEmpire->bAI) { return; }
    const FPaxAiBorderReport Report = Domain->GetAiBorderReport(AiBorderEmpireId);

    uint64 Signature = 1469598103934665603ull;
    const auto Mix = [&Signature](uint64 Value) { Signature = (Signature ^ Value) * 1099511628211ull; };
    Mix(static_cast<uint64>(Report.Phase));
    Mix(static_cast<uint64>(Report.BorderSystemId));
    Mix(static_cast<uint64>(Report.TargetSystemId));
    Mix(static_cast<uint64>(Report.BorderFleetCount));
    Mix(static_cast<uint64>(Report.OwnStrength));
    Mix(static_cast<uint64>(Report.TargetStrength));
    Mix(static_cast<uint64>(Report.ScoutDistance));
    Mix(static_cast<uint64>(Report.ReserveShipId));
    Mix(static_cast<uint64>(Report.bArkAvailable ? 1 : 2));
    Mix(static_cast<uint64>(Report.bArkReplacementQueued ? 1 : 2));
    Mix(static_cast<uint64>(Report.bColonyEscort ? 1 : 2));
    Mix(static_cast<uint64>(Report.bHomeThreatened ? 1 : 2));
    if (Signature == AiBorderPanelSignature) { return; }
    AiBorderPanelSignature = Signature;

    const FString RaceName = UTF8_TO_TCHAR(AiEmpire->Race.Name.c_str());
    FString Status = FString::Printf(TEXT("%s · %s"), *RaceName, *BorderPhaseLabel(Report.Phase));
    if (Report.Phase == EPaxAiBorderPhase::Attacking) { Status += FPaxLocalization::Translate(TEXT(" · angriffsbereit")); }
    AiBorderStatusText->SetText(FText::FromString(Status));
    const FLinearColor Tint = Report.Phase == EPaxAiBorderPhase::Attacking ? FPaxUiTheme::Coral()
        : Report.Phase == EPaxAiBorderPhase::Massing ? FPaxUiTheme::Amber()
        : Report.Phase == EPaxAiBorderPhase::Scouting ? FPaxUiTheme::Cyan()
        : FPaxUiTheme::Secondary();
    AiBorderStatusText->SetColorAndOpacity(FSlateColor(Tint));

    FString ArkState = FPaxLocalization::Translate(Report.bArkAvailable ? TEXT("verfügbar") : Report.bArkReplacementQueued ? TEXT("wird ersetzt") : TEXT("keine"));
    FString Reserve = Report.ReserveShipId ? FPaxLocalization::Format(TEXT("Schiff %d"), Report.ReserveShipId) : FPaxLocalization::Translate(TEXT("keine"));
    FString Detail = FPaxLocalization::Format(
        TEXT("Grenzsystem %s · Ziel %s\nAufklärung %d Sprünge · Grenzverband %d · Stärke %d:%d\nArche %s · Geleitschutz %s · Heimwache %s"),
        *BorderSystemName(*Domain, Report.BorderSystemId), *BorderSystemName(*Domain, Report.TargetSystemId),
        Report.ScoutDistance, Report.BorderFleetCount, Report.OwnStrength, Report.TargetStrength,
        *ArkState, *FPaxLocalization::Translate(Report.bColonyEscort ? TEXT("aktiv") : TEXT("keine")), *Reserve);
    if (Report.bHomeThreatened) { Detail += FPaxLocalization::Translate(TEXT(" · Heimatschutz aktiv")); }
    AiBorderDetailText->SetText(FText::FromString(Detail));
    if (AiBorderFocusButton) { AiBorderFocusButton->SetIsEnabled(Report.TargetSystemId > 0 && Report.BorderSystemId > 0); }
}
