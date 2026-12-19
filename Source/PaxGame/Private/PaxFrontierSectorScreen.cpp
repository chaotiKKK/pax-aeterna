#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxShellActionButton.h"
#include "PaxUiTheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
FString FrontierSystemName(const FPaxCampaign& Domain, int32 SystemId)
{
    const auto* System = Domain.FindSystem(SystemId);
    return System ? UTF8_TO_TCHAR(System->Name.c_str()) : TEXT("–");
}

FString FrontierTimeText(uint64 Ticks)
{
    const int64 Seconds = static_cast<int64>((Ticks * 4 + 3) / 4);
    return FString::Printf(TEXT("%lld:%02lld"), Seconds / 60, Seconds % 60);
}

FString FrontierStars(int32 Stars)
{
    FString Result;
    for (int32 Index = 0; Index < 3; ++Index) { Result += Index < Stars ? TEXT("★") : TEXT("☆"); }
    return Result;
}

FPaxCampaignCommand FrontierCommand(int32 Player, const FPaxFrontierSector& Site, int32 ShipId, EPaxFrontierSectorChoice Choice)
{
    FPaxCampaignCommand Command;
    Command.Kind = EPaxCampaignCommandKind::FrontierSector;
    Command.EmpireId = Player;
    Command.DestinationSystemId = Site.SystemId;
    Command.ShipId = ShipId;
    Command.DefinitionId = static_cast<int32>(Choice);
    return Command;
}

void SetText(UTextBlock* Label, const FString& Value)
{
    if (Label && !Label->GetText().EqualTo(FText::FromString(Value))) { Label->SetText(FText::FromString(Value)); }
}

void SetEnabled(UPaxShellActionButton* Button, bool bEnabled)
{
    if (Button && Button->GetIsEnabled() != bEnabled) { Button->SetIsEnabled(bEnabled); }
}
}

void UPaxAppShellWidget::BuildFrontierPanel(UVerticalBox* Content)
{
    const auto* Domain = Campaign && Campaign->HasActiveGame() ? Campaign->GetCampaign() : nullptr;
    if (!Domain || Domain->GetState().Setup.FrontierSectorVersion != 1 || !Content) { return; }
    if (!FrontierSection)
    {
        FrontierSection = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("FrontierSection"));
        Text(FrontierSection, TEXT("Grenzsektor"), 20);
        Text(FrontierSection, TEXT("Ein kurzer Auftrag am Rand des Reichs. Die Lage kommt direkt aus der Simulation; jede Entscheidung verändert den offenen Spielstand."),
            12, true)->SetWrapTextAt(420);
        FrontierStatusText = Text(FrontierSection, TEXT(""), 15, false, TEXT("FrontierStatus"));
        FrontierStatusText->SetWrapTextAt(420);
        FrontierDetailText = Text(FrontierSection, TEXT(""), 12, true, TEXT("FrontierDetail"));
        FrontierDetailText->SetWrapTextAt(420);
        FrontierEvacuateButton = Button(FrontierSection, TEXT("Evakuieren"), TEXT("FrontierEvacuate"), 1, 0, TEXT("FrontierEvacuate"), false,
            TEXT("Bevölkerung aus dem Sektor in die Heimatkolonie bringen. Ein eigenes Schiff muss vor Ort sein."));
        FrontierTradeButton = Button(FrontierSection, TEXT("Handelsroute sichern"), TEXT("FrontierTrade"), 2, 0, TEXT("FrontierTrade"), false,
            TEXT("Ein Schiff bringt den Konvoi zur Heimatwelt zurück. Bei Ankunft winken Rohstoffe und Einfluss."));
        FrontierDefendButton = Button(FrontierSection, TEXT("Sprungtor verteidigen"), TEXT("FrontierDefend"), 3, 0, TEXT("FrontierDefend"), false,
            TEXT("Ein Kriegsschiff hält den Sektor, während ein feindlicher Räuber angreift. Sieg vor Ablauf der Frist."));
        FrontierFocusButton = Button(FrontierSection, TEXT("Sektor auf der Karte"), TEXT("FrontierFocus"), 0, 0, TEXT("FrontierFocus"), false,
            TEXT("Wechselt zur Galaxiekarte und markiert Sektor und Heimatwelt."));
        for (auto* Control : { FrontierEvacuateButton.Get(), FrontierTradeButton.Get(), FrontierDefendButton.Get() })
        {
            Control->Activated.BindUObject(this, &UPaxAppShellWidget::HandleFrontierAction);
        }
        FrontierFocusButton->Activated.BindUObject(this, &UPaxAppShellWidget::HandleFrontierFocus);
        for (auto* Control : { FrontierEvacuateButton.Get(), FrontierTradeButton.Get(), FrontierDefendButton.Get(), FrontierFocusButton.Get() })
        {
            CastChecked<USizeBox>(Control->GetParent())->SetMinDesiredHeight(38);
        }
    }
    else
    {
        FrontierSection->RemoveFromParent();
    }
    Content->AddChildToVerticalBox(FrontierSection);
    RefreshFrontierPanel();
}

int32 UPaxAppShellWidget::FindFrontierShip(EPaxFrontierSectorChoice Choice) const
{
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    if (!Domain) { return 0; }
    const int32 Player = Campaign->GetPlayerEmpireId();
    const auto Site = Domain->GetFrontierSector();
    const auto Try = [&](const FPaxCampaignShip& Ship)
    {
        if (Ship.OwnerEmpireId != Player || Ship.Hull <= 0 || Ship.SystemId != Site.SystemId) { return false; }
        return Domain->CanCommand(FrontierCommand(Player, Site, Ship.Id, Choice)).Ok();
    };
    if (const auto* Selected = Domain->FindShip(SelectedShipId); Selected && Try(*Selected)) { return Selected->Id; }
    for (const auto& Ship : Domain->GetState().Ships)
    {
        if (Try(Ship)) { return Ship.Id; }
    }
    return 0;
}

void UPaxAppShellWidget::RefreshFrontierPanel()
{
    if (!FrontierStatusText || !FrontierDetailText || !Campaign || !Campaign->HasActiveGame()) { return; }
    const auto* Domain = Campaign->GetCampaign();
    if (!Domain || Domain->GetState().Setup.FrontierSectorVersion != 1) { return; }
    const auto Site = Domain->GetFrontierSector();
    if (Site.SystemId <= 0) { return; }

    uint64 Signature = 1469598103934665603ull;
    const auto Mix = [&Signature](uint64 Value) { Signature = (Signature ^ Value) * 1099511628211ull; };
    Mix(static_cast<uint64>(Site.State));
    Mix(static_cast<uint64>(Site.Choice));
    Mix(static_cast<uint64>(Site.SystemId));
    Mix(static_cast<uint64>(Site.CivilianPopulation));
    Mix(static_cast<uint64>(Site.ResultStars));
    Mix(static_cast<uint64>(Site.bSuccess ? 1 : 2));
    Mix(static_cast<uint64>(Site.ConvoyShipId));
    Mix(static_cast<uint64>(Site.RaiderShipId));
    const uint64 Remaining = Site.DeadlineTick > Domain->GetState().Tick ? Site.DeadlineTick - Domain->GetState().Tick : 0;
    Mix(Remaining / 4);
    if (Signature == FrontierPanelSignature) { return; }
    FrontierPanelSignature = Signature;

    const int32 Player = Campaign->GetPlayerEmpireId();
    const auto* Colony = Domain->FindPlanet(Site.ColonyPlanetId);
    FString Status;
    FString Detail;
    FLinearColor Tint = FPaxUiTheme::Secondary();
    if (Site.State == EPaxFrontierSectorState::Pending)
    {
        Status = FPaxLocalization::Format(TEXT("%s · Krise öffnet in %s"), *FrontierSystemName(*Domain, Site.SystemId),
            *FrontierTimeText(Site.OpenedTick - Domain->GetState().Tick));
        Detail = FPaxLocalization::Translate(TEXT("Noch keine Entscheidung möglich. Ein Schiff kann bereits in den Sektor fliegen."));
        Tint = FPaxUiTheme::Amber();
    }
    else if (Site.State == EPaxFrontierSectorState::Open)
    {
        Status = FPaxLocalization::Format(TEXT("%s · Krise offen · %s"), *FrontierSystemName(*Domain, Site.SystemId),
            *FrontierTimeText(Remaining));
        Detail = FPaxLocalization::Format(TEXT("Zivilbevölkerung %d · Heimatverbindung %s · Frist %s\nEin eigenes Schiff im Sektor wählen; die Aktion prüft Erreichbarkeit und Schiffstyp."),
            Site.CivilianPopulation, *FrontierSystemName(*Domain, Site.HomeSystemId), *FrontierTimeText(Remaining));
        Tint = FPaxUiTheme::Coral();
    }
    else if (Site.State == EPaxFrontierSectorState::Active)
    {
        if (Site.Choice == EPaxFrontierSectorChoice::TradeRoute)
        {
            Status = FPaxLocalization::Format(TEXT("Handelsroute läuft · Konvoi #%d kehrt zurück"), Site.ConvoyShipId);
            Detail = FPaxLocalization::Format(TEXT("Ankunft in %s bringt Rohstoffe und Einfluss. Bleibt der Konvoi aus, läuft die Frist ab."),
                *FrontierSystemName(*Domain, Site.HomeSystemId));
            Tint = FPaxUiTheme::Cyan();
        }
        else
        {
            const auto* Raider = Domain->FindShip(Site.RaiderShipId);
            Status = FPaxLocalization::Translate(TEXT("Sprungtor-Verteidigung läuft"));
            Detail = FPaxLocalization::Format(TEXT("Feindlicher Räuber #%d im Sektor · Frist %s. Ein eigenes Kriegsschiff muss den Sektor halten."),
                Site.RaiderShipId, *FrontierTimeText(Remaining));
            if (!Raider || Raider->Hull <= 0) { Detail += FPaxLocalization::Translate(TEXT(" · Räuber besiegt, Abzug läuft.")); }
            Tint = FPaxUiTheme::Coral();
        }
    }
    else
    {
        Status = Site.bSuccess
            ? FPaxLocalization::Format(TEXT("Grenzsektor gesichert · %s"), *FrontierStars(Site.ResultStars))
            : FPaxLocalization::Translate(TEXT("Grenzsektor verloren · ☆☆☆"));
        Detail = Site.bSuccess
            ? FPaxLocalization::Format(TEXT("Abschlussbewertung %d/3. Die offene Kampagne läuft weiter; der Sektor bleibt Teil des Spiels."), Site.ResultStars)
            : FPaxLocalization::Format(TEXT("Die Frist ist verstrichen. Einflussverlust %d. Die offene Kampagne läuft weiter."), FPaxCampaign::FrontierFailureInfluenceLoss);
        Tint = Site.bSuccess ? FPaxUiTheme::Ready() : FPaxUiTheme::Secondary();
    }
    SetText(FrontierStatusText, Status);
    FrontierStatusText->SetColorAndOpacity(FSlateColor(Tint));
    SetText(FrontierDetailText, Detail);

    const bool bPending = Campaign->IsCommandPending() || Campaign->HasEnded();
    const auto SetAction = [&](UPaxShellActionButton* Button, EPaxFrontierSectorChoice Choice, const TCHAR* Label)
    {
        if (!Button) { return; }
        const bool bEnabled = !bPending && FindFrontierShip(Choice) > 0;
        SetEnabled(Button, bEnabled);
        FPaxUiTheme::SetToolTipText(Button, FText::FromString(bEnabled ? FString(Label) : (Site.State == EPaxFrontierSectorState::Open
            ? TEXT("Ein passendes eigenes Schiff muss im Sektor stehen.") : TEXT("Die Entscheidung ist derzeit nicht verfügbar."))));
    };
    SetAction(FrontierEvacuateButton, EPaxFrontierSectorChoice::Evacuate, TEXT("Bevölkerung in die Heimat bringen."));
    SetAction(FrontierTradeButton, EPaxFrontierSectorChoice::TradeRoute, TEXT("Konvoi zur Heimatwelt entsenden."));
    SetAction(FrontierDefendButton, EPaxFrontierSectorChoice::DefendGate, TEXT("Kriegsschiff zur Torverteidigung abstellen."));
    SetEnabled(FrontierFocusButton, Site.SystemId > 0 && Domain->FindSystem(Site.SystemId) != nullptr);
}

void UPaxAppShellWidget::HandleFrontierAction(UPaxShellActionButton* Control)
{
    if (!Control || !Control->GetIsEnabled() || CurrentScreen != EPaxAppScreen::Empire
        || !Campaign || !Campaign->IsNetworkSynchronized() || !Campaign->HasActiveGame() || Campaign->HasEnded()) { return; }
    const auto* Domain = Campaign->GetCampaign();
    if (!Domain) { return; }
    const auto Site = Domain->GetFrontierSector();
    const auto Choice = static_cast<EPaxFrontierSectorChoice>(Control->Id);
    const int32 ShipId = FindFrontierShip(Choice);
    if (ShipId <= 0) { NotifyResult(false, FString()); return; }
    const auto Order = FrontierCommand(Campaign->GetPlayerEmpireId(), Site, ShipId, Choice);
    if (Submit(Order))
    {
        NotifyResult(true, Choice == EPaxFrontierSectorChoice::Evacuate ? TEXT("Evakuierung gestartet.")
            : Choice == EPaxFrontierSectorChoice::TradeRoute ? TEXT("Handelsroute gestartet.") : TEXT("Torverteidigung gestartet."));
    }
    RefreshFrontierPanel();
}

void UPaxAppShellWidget::HandleFrontierFocus(UPaxShellActionButton* Control)
{
    if (!Control || !Control->GetIsEnabled() || CurrentScreen != EPaxAppScreen::Empire || !Campaign) { return; }
    const auto Site = Campaign->GetCampaign() ? Campaign->GetCampaign()->GetFrontierSector() : FPaxFrontierSector{};
    if (auto* PC = Cast<APaxGalaxyPlayerController>(GetOwningPlayer())) { PC->FocusFrontierSector(Site.SystemId); }
}
