#include "PaxHelpContent.h"

#include "PaxAppShellWidget.h"
#include "PaxHullPanel.h"
#include "PaxShellActionButton.h"
#include "PaxUiTheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
FString HelpText(const TCHAR* Text) { return FPaxLocalization::Translate(FString(Text)); }
}

FString FPaxHelpContent::Title()
{
    return HelpText(TEXT("Hilfe und Steuerung"));
}

FString FPaxHelpContent::Subtitle(EPaxAppScreen Screen)
{
    switch (Screen)
    {
    case EPaxAppScreen::Galaxy: return HelpText(TEXT("Galaxiekarte und Systemansicht"));
    case EPaxAppScreen::Battle: return HelpText(TEXT("Gefecht"));
    case EPaxAppScreen::Research: return HelpText(TEXT("Forschung"));
    case EPaxAppScreen::Fleet: return HelpText(TEXT("Flotte"));
    case EPaxAppScreen::Planet: return HelpText(TEXT("Planetenverwaltung"));
    case EPaxAppScreen::Shipyard: return HelpText(TEXT("Schiffswerft"));
    case EPaxAppScreen::Empire: return HelpText(TEXT("Reich"));
    default: return HelpText(TEXT("Übersicht"));
    }
}

TArray<FString> FPaxHelpContent::Lines(EPaxAppScreen Screen)
{
    TArray<FString> Result;
    Result.Add(HelpText(TEXT("F1 · Hilfe öffnen und schließen")));
    Result.Add(HelpText(TEXT("Esc · Zurück oder Menü")));
    if (Screen < EPaxAppScreen::Galaxy)
    {
        Result.Add(HelpText(TEXT("Pfeiltasten / D-Pad · Auswahl wechseln")));
        Result.Add(HelpText(TEXT("Enter / A · Bestätigen")));
        return Result;
    }
    Result.Add(HelpText(TEXT("Leertaste · Simulation anhalten und fortsetzen")));
    Result.Add(HelpText(TEXT("Strg+K · Schnellzugriff auf Bereiche und Schiffe")));
    switch (Screen)
    {
    case EPaxAppScreen::Galaxy:
        Result.Add(HelpText(TEXT("Linksklick · System, Planet oder Schiff auswählen")));
        Result.Add(HelpText(TEXT("Rechtsklick · Auswahl bewegen oder Angriff befehlen")));
        Result.Add(HelpText(TEXT("Mausrad · Kamera zoomen")));
        Result.Add(HelpText(TEXT("1–9 · Flotte abrufen · Strg+1–9 · zuweisen")));
        break;
    case EPaxAppScreen::Battle:
        Result.Add(HelpText(TEXT("M · Bewegen · A · Angriff · C · Kolonie")));
        Result.Add(HelpText(TEXT("O · Orbit · E · Geleit · B · Werft")));
        Result.Add(HelpText(TEXT("1–9 · Flotte abrufen")));
        Result.Add(HelpText(TEXT("Rechtsklick · Ziel oder Wegpunkt im Gefecht")));
        break;
    case EPaxAppScreen::Research:
        Result.Add(HelpText(TEXT("Technologie anklicken · sofort erforschen")));
        Result.Add(HelpText(TEXT("Forschungsziel setzen · Voraussetzungen werden geplant")));
        break;
    case EPaxAppScreen::Fleet:
        Result.Add(HelpText(TEXT("Schiff anklicken · Auswahl für Befehle")));
        Result.Add(HelpText(TEXT("Gruppe belegen · Schiff einer Flotte 1–9 zuweisen")));
        break;
    default:
        Result.Add(HelpText(TEXT("Rechtsklick auf der Karte · Flugziel")));
        Result.Add(HelpText(TEXT("1–9 · Flotte abrufen")));
        break;
    }
    return Result;
}

void UPaxAppShellWidget::ToggleHelp()
{
    if (!ModalFrame || !ModalHost) { return; }
    if (ModalFrame->GetVisibility() != ESlateVisibility::Collapsed)
    {
        if (bHelpOpen) { CloseModal(); }
        return;
    }
    OpenHelp();
}

void UPaxAppShellWidget::OpenHelp()
{
    if (!ModalFrame || !ModalHost || !WidgetTree) { return; }
    bHelpOpen = true;
    ModalHost->ClearChildren();
    Heading(ModalHost, FPaxHelpContent::Title(), FPaxHelpContent::Subtitle(CurrentScreen));
    for (const FString& Line : FPaxHelpContent::Lines(CurrentScreen))
    {
        auto* Entry = Text(ModalHost, Line, 13, false);
        if (Entry)
        {
            Entry->SetAutoWrapText(true);
            Entry->SetWrapTextAt(400.f);
        }
    }
    auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
    ModalHost->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 12, 0, 0));
    auto* Close = Button(MenuActionCell(Row), TEXT("Schließen"), TEXT("CloseModal"));
    OpenModal(nullptr, Close);
}
