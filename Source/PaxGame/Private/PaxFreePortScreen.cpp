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
FString FreePortSystemName(const FPaxCampaign& Domain, int32 SystemId)
{
    const auto* System = Domain.FindSystem(SystemId);
    return System ? UTF8_TO_TCHAR(System->Name.c_str()) : TEXT("–");
}

FString FreePortTimeText(uint64 Ticks)
{
    const int64 Seconds = static_cast<int64>((Ticks * 4 + 3) / 4);
    return FString::Printf(TEXT("%lld:%02lld"), Seconds / 60, Seconds % 60);
}

FPaxCampaignCommand FreePortCommand(int32 Player, const FPaxCampaignFreePort& Port, int32 ShipId, EPaxFreePortChoice Choice)
{
    FPaxCampaignCommand Command;
    Command.Kind = EPaxCampaignCommandKind::FreePort;
    Command.EmpireId = Player;
    Command.DestinationSystemId = Port.SystemId;
    Command.ShipId = ShipId;
    Command.DefinitionId = static_cast<int32>(Choice);
    return Command;
}

void SetFreePortText(UTextBlock* Label, const FString& Value)
{
    if (Label && !Label->GetText().EqualTo(FText::FromString(Value))) { Label->SetText(FText::FromString(Value)); }
}

void SetFreePortEnabled(UPaxShellActionButton* Button, bool bEnabled)
{
    if (Button && Button->GetIsEnabled() != bEnabled) { Button->SetIsEnabled(bEnabled); }
}
}

void UPaxAppShellWidget::BuildFreePortPanel(UVerticalBox* Content)
{
    const auto* Domain = Campaign && Campaign->HasActiveGame() ? Campaign->GetCampaign() : nullptr;
    if (!Domain || Domain->GetState().Setup.FreePortVersion != 1 || !Content) { return; }
    if (!FreePortSection)
    {
        FreePortSection = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("FreePortSection"));
        Text(FreePortSection, TEXT("Freihafen & Handelskorridor"), 20);
        Text(FreePortSection, TEXT("Ein neutraler Hafen bietet einen befristeten Vertrag. Lieferungen und Handelsvolumen laufen tick-basiert; ein Raid oder eine Sperre verändert den Korridor dauerhaft."),
            12, true)->SetWrapTextAt(440);
        FreePortStatusText = Text(FreePortSection, TEXT(""), 15, false, TEXT("FreePortStatus"));
        FreePortStatusText->SetWrapTextAt(440);
        FreePortDetailText = Text(FreePortSection, TEXT(""), 12, true, TEXT("FreePortDetail"));
        FreePortDetailText->SetWrapTextAt(440);
        FreePortContractButton = Button(FreePortSection, TEXT("Hafenvertrag schließen"), TEXT("FreePortContract"), 1, 0, TEXT("FreePortContract"), false,
            TEXT("Kostet Einfluss, öffnet den Korridor und startet regelmäßige Lieferungen. Das Angebot ist nur eine begrenzte Zeit gültig."));
        FreePortEscortButton = Button(FreePortSection, TEXT("Geleitschutz entsenden"), TEXT("FreePortEscort"), 2, 0, TEXT("FreePortEscort"), false,
            TEXT("Schickt ein Kriegsschiff in den Hafensektor. Dort verteidigt es den Korridor gegen den angekündigten Räuber."));
        FreePortBlockadeButton = Button(FreePortSection, TEXT("Korridor sperren"), TEXT("FreePortBlockade"), 3, 0, TEXT("FreePortBlockade"), false,
            TEXT("Sperrt den Hafen sofort. Einfluss wird frei, aber Handelsvolumen und Ruf brechen ein; der Korridor bleibt bis zur Neuverhandlung dicht."));
        FreePortFocusButton = Button(FreePortSection, TEXT("Korridor auf der Karte"), TEXT("FreePortFocus"), 0, 0, TEXT("FreePortFocus"), false,
            TEXT("Wechselt zur Galaxiekarte und markiert Hafen und Heimatverbindung."));
        FreePortContractButton->Activated.BindUObject(this, &UPaxAppShellWidget::HandleFreePortAction);
        FreePortEscortButton->Activated.BindUObject(this, &UPaxAppShellWidget::HandleFreePortAction);
        FreePortBlockadeButton->Activated.BindUObject(this, &UPaxAppShellWidget::HandleFreePortAction);
        FreePortFocusButton->Activated.BindUObject(this, &UPaxAppShellWidget::HandleFreePortFocus);
        for (auto* Control : { FreePortContractButton.Get(), FreePortEscortButton.Get(), FreePortBlockadeButton.Get(), FreePortFocusButton.Get() })
        {
            CastChecked<USizeBox>(Control->GetParent())->SetMinDesiredHeight(38);
        }
    }
    else
    {
        FreePortSection->RemoveFromParent();
    }
    Content->AddChildToVerticalBox(FreePortSection);
    RefreshFreePortPanel();
}

int32 UPaxAppShellWidget::FindFreePortShip() const
{
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    if (!Domain) { return 0; }
    const int32 Player = Campaign->GetPlayerEmpireId();
    const auto Port = Domain->GetFreePort();
    if (Port.SystemId <= 0) { return 0; }
    const auto Try = [&](const FPaxCampaignShip& Ship)
    {
        if (Ship.OwnerEmpireId != Player || Ship.Hull <= 0) { return false; }
        return Domain->CanCommand(FreePortCommand(Player, Port, Ship.Id, EPaxFreePortChoice::Escort)).Ok();
    };
    if (const auto* Selected = Domain->FindShip(SelectedShipId); Selected && Try(*Selected)) { return Selected->Id; }
    for (const auto& Ship : Domain->GetState().Ships)
        if (Try(Ship)) { return Ship.Id; }
    return 0;
}

void UPaxAppShellWidget::RefreshFreePortPanel()
{
    if (!FreePortStatusText || !FreePortDetailText || !Campaign || !Campaign->HasActiveGame()) { return; }
    const auto* Domain = Campaign->GetCampaign();
    if (!Domain || Domain->GetState().Setup.FreePortVersion != 1) { return; }
    const auto Port = Domain->GetFreePort();
    if (Port.SystemId <= 0) { return; }

    uint64 Signature = 1469598103934665603ull;
    const auto Mix = [&Signature](uint64 Value) { Signature = (Signature ^ Value) * 1099511628211ull; };
    Mix(static_cast<uint64>(Port.State));
    Mix(static_cast<uint64>(Port.SystemId));
    Mix(static_cast<uint64>(Port.ContractLevel));
    Mix(static_cast<uint64>(Port.TradeVolume));
    Mix(static_cast<uint64>(Port.Reputation));
    Mix(static_cast<uint64>(Port.EscortShipId));
    Mix(static_cast<uint64>(Port.RaiderShipId));
    Mix(static_cast<uint64>(Port.Deliveries));
    Mix(static_cast<uint64>(Port.RaidsRepelled));
    Mix(Port.NextDeliveryTick > Domain->GetState().Tick ? Port.NextDeliveryTick - Domain->GetState().Tick : 0);
    Mix(Port.RaidDeadlineTick > Domain->GetState().Tick ? Port.RaidDeadlineTick - Domain->GetState().Tick : 0);
    if (Signature == FreePortPanelSignature) { return; }
    FreePortPanelSignature = Signature;

    const int32 Player = Campaign->GetPlayerEmpireId();
    const uint64 Now = Domain->GetState().Tick;
    const uint64 UntilContact = Port.ContactTick > Now ? Port.ContactTick - Now : 0;
    const uint64 UntilOfferEnd = Port.OfferExpiresTick > Now ? Port.OfferExpiresTick - Now : 0;
    const uint64 UntilContractEnd = Port.ContractEndsTick > Now ? Port.ContractEndsTick - Now : 0;
    const uint64 UntilDelivery = Port.NextDeliveryTick > Now ? Port.NextDeliveryTick - Now : 0;
    const uint64 UntilRaidDeadline = Port.RaidDeadlineTick > Now ? Port.RaidDeadlineTick - Now : 0;
    const FString PortName = FreePortSystemName(*Domain, Port.SystemId);
    const FString HomeName = FreePortSystemName(*Domain, Port.HomeSystemId);
    FString Status;
    FString Detail;
    FLinearColor Tint = FPaxUiTheme::Secondary();
    if (Port.State == EPaxFreePortState::Hidden)
    {
        Status = FPaxLocalization::Format(TEXT("%s · Kontakt in %s"), *PortName, *FreePortTimeText(UntilContact));
        Detail = FPaxLocalization::Translate(TEXT("Der neutrale Hafen ist noch unbekannt. Die Simulationsuhr öffnet das Angebot nach 320 Ticks."));
        Tint = FPaxUiTheme::Amber();
    }
    else if (Port.State == EPaxFreePortState::Offered)
    {
        Status = FPaxLocalization::Format(TEXT("%s · Angebot · noch %s"), *PortName, *FreePortTimeText(UntilOfferEnd));
        Detail = FPaxLocalization::Format(TEXT("Handelsvolumen %d · Ruf %d · Vertragskosten %d Einfluss · Verbindung nach %s\nDer Vertrag startet regelmäßige Lieferungen; ein Geleitschiff kann den Korridor vor dem ersten Raid sichern."),
            Port.TradeVolume, Port.Reputation, FPaxCampaign::FreePortContractInfluenceCost, *HomeName);
        Tint = FPaxUiTheme::Amber();
    }
    else if (Port.State == EPaxFreePortState::Contracted)
    {
        Status = FPaxLocalization::Format(TEXT("%s · Handelskorridor läuft · Vertrag %s"), *PortName, *FreePortTimeText(UntilContractEnd));
        Detail = FPaxLocalization::Format(TEXT("Handelsvolumen %d · Ruf %d · Lieferungen %d · Eskorte %s\nNächste Lieferung in %s. Ein Raid kündigt sich an; ohne Verteidigung bricht der Korridor ein."),
            Port.TradeVolume, Port.Reputation, Port.Deliveries, *FPaxLocalization::Translate(Port.EscortShipId ? *FString::Printf(TEXT("#%d"), Port.EscortShipId) : TEXT("keine")),
            *FreePortTimeText(UntilDelivery));
        Tint = FPaxUiTheme::Cyan();
    }
    else if (Port.State == EPaxFreePortState::Contested)
    {
        Status = FPaxLocalization::Format(TEXT("%s · Korridor bedroht · Räuber #%d"), *PortName, Port.RaiderShipId);
        Detail = FPaxLocalization::Format(TEXT("Handelsvolumen %d · Ruf %d · Verteidigungsfrist %s\nEin eigenes Kriegsschiff im Hafensektor muss den Räuber besiegen. Ohne Sieg wird der Korridor gesperrt."),
            Port.TradeVolume, Port.Reputation, *FreePortTimeText(UntilRaidDeadline));
        Tint = FPaxUiTheme::Coral();
    }
    else if (Port.State == EPaxFreePortState::Blockaded)
    {
        Status = FPaxLocalization::Format(TEXT("%s · Korridor gesperrt"), *PortName);
        Detail = FPaxLocalization::Format(TEXT("Handelsvolumen %d · Ruf %d · Abgeschlossene Lieferungen %d\nDie Sperre stoppt alle Lieferungen; ein neuer Vertrag kann den Hafen wieder öffnen."),
            Port.TradeVolume, Port.Reputation, Port.Deliveries);
        Tint = FPaxUiTheme::Coral();
    }
    else
    {
        Status = FPaxLocalization::Format(TEXT("%s · Angebot abgelaufen"), *PortName);
        Detail = FPaxLocalization::Translate(TEXT("Der Hafen kann neu verhandelt werden; der Korridor bleibt bis zu einem neuen Vertrag geschlossen."));
        Tint = FPaxUiTheme::Secondary();
    }
    SetFreePortText(FreePortStatusText, Status);
    FreePortStatusText->SetColorAndOpacity(FSlateColor(Tint));
    SetFreePortText(FreePortDetailText, Detail);

    const bool bPending = Campaign->IsCommandPending() || Campaign->HasEnded();
    const auto Can = [&](EPaxFreePortChoice Choice, int32 ShipId)
    {
        return !bPending && Domain->CanCommand(FreePortCommand(Player, Port, ShipId, Choice)).Ok();
    };
    SetFreePortEnabled(FreePortContractButton, Can(EPaxFreePortChoice::Contract, 0));
    SetFreePortEnabled(FreePortEscortButton, Can(EPaxFreePortChoice::Escort, FindFreePortShip()));
    SetFreePortEnabled(FreePortBlockadeButton, Can(EPaxFreePortChoice::Blockade, 0));
    SetFreePortEnabled(FreePortFocusButton, Port.SystemId > 0 && Domain->FindSystem(Port.SystemId) != nullptr);
    if (FreePortContractButton)
    {
        FPaxUiTheme::SetToolTipText(FreePortContractButton, FText::FromString(Can(EPaxFreePortChoice::Contract, 0)
            ? FPaxLocalization::Format(TEXT("Vertrag schließen: %d Einfluss."), FPaxCampaign::FreePortContractInfluenceCost)
            : FPaxLocalization::Translate(TEXT("Der Hafen verhandelt gerade nicht oder es fehlt Einfluss."))));
    }
    if (FreePortEscortButton)
    {
        FPaxUiTheme::SetToolTipText(FreePortEscortButton, FText::FromString(Can(EPaxFreePortChoice::Escort, FindFreePortShip())
            ? FPaxLocalization::Translate(TEXT("Ein Kriegsschiff wird in den Hafensektor entsandt und verteidigt den Korridor."))
            : FPaxLocalization::Translate(TEXT("Ein eigenes, einsatzbereites Kriegsschiff muss erreichbar sein."))));
    }
    if (FreePortBlockadeButton)
    {
        FPaxUiTheme::SetToolTipText(FreePortBlockadeButton, FText::FromString(Can(EPaxFreePortChoice::Blockade, 0)
            ? FPaxLocalization::Translate(TEXT("Sperrt den Korridor sofort und hebt Einfluss; Volumen und Ruf fallen."))
            : FPaxLocalization::Translate(TEXT("Dieser Hafen kann derzeit nicht gesperrt werden."))));
    }
}

void UPaxAppShellWidget::HandleFreePortAction(UPaxShellActionButton* Control)
{
    if (!Control || !Control->GetIsEnabled() || CurrentScreen != EPaxAppScreen::Empire
        || !Campaign || !Campaign->IsNetworkSynchronized() || !Campaign->HasActiveGame() || Campaign->HasEnded()) { return; }
    const auto* Domain = Campaign->GetCampaign();
    if (!Domain) { return; }
    const auto Port = Domain->GetFreePort();
    const auto Choice = static_cast<EPaxFreePortChoice>(Control->Id);
    const int32 ShipId = Choice == EPaxFreePortChoice::Escort ? FindFreePortShip() : 0;
    if (Choice == EPaxFreePortChoice::Escort && ShipId <= 0) { NotifyResult(false, FString()); return; }
    const auto Order = FreePortCommand(Campaign->GetPlayerEmpireId(), Port, ShipId, Choice);
    if (Submit(Order))
    {
        Control->PulseValue();
        NotifyResult(true, Choice == EPaxFreePortChoice::Contract ? TEXT("Hafenvertrag geschlossen.")
            : Choice == EPaxFreePortChoice::Escort ? TEXT("Geleitschutz entsandt.") : TEXT("Handelskorridor gesperrt."));
    }
    RefreshFreePortPanel();
}

void UPaxAppShellWidget::HandleFreePortFocus(UPaxShellActionButton* Control)
{
    if (!Control || !Control->GetIsEnabled() || CurrentScreen != EPaxAppScreen::Empire || !Campaign) { return; }
    const auto Port = Campaign->GetCampaign() ? Campaign->GetCampaign()->GetFreePort() : FPaxCampaignFreePort{};
    if (auto* PC = Cast<APaxGalaxyPlayerController>(GetOwningPlayer())) { PC->FocusFreePortCorridor(Port.SystemId); }
}
