#include "PaxUiTheme.h"
#include "PaxTooltipWidget.h"
#include "Components/Widget.h"
#include "Widgets/IToolTip.h"
#include "Widgets/SToolTip.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "PaxShellActionButton.h"
#include "PaxUiGlyph.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/EditableTextBox.h"
#include "Components/ComboBoxString.h"
#include "Components/ProgressBar.h"
#include "Styling/CoreStyle.h"
#include "Misc/PackageName.h"
#include "Engine/Texture2D.h"
#include "Engine/Engine.h"
#include "PaxGameUserSettings.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"

namespace
{
    FLinearColor Hex(uint8 R, uint8 G, uint8 B, float Alpha = 1.f)
    {
        FLinearColor Result(FColor(R,G,B)); Result.A = Alpha; return Result;
    }
    FSlateBrush Surface(const FLinearColor& Fill, const FLinearColor& Edge, float Weight = 1.f,float Radius=0.f)
    {
        FSlateBrush Brush;
        Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
        Brush.TintColor = FSlateColor(Fill);
        Brush.OutlineSettings.CornerRadii = FVector4(Radius,Radius,Radius,Radius);
        Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        Brush.OutlineSettings.Color = FSlateColor(Edge);
        Brush.OutlineSettings.Width = Weight;
        return Brush;
    }
    FLinearColor Accent(EPaxUiTone Tone)
    {
        if (Tone == EPaxUiTone::Action) { return FPaxUiTheme::Amber(); }
        if (Tone == EPaxUiTone::Danger) { return FPaxUiTheme::Coral(); }
        return Tone == EPaxUiTone::Quiet ? FPaxUiTheme::Secondary() : FPaxUiTheme::Cyan();
    }

    const FLinearColor MetricColors[] = {
        Hex(0xFF,0xDA,0x6A), // Energy
        Hex(0xE9,0xB9,0x8C), // Alloys
        Hex(0xFF,0xD1,0x66), // Credits / legacy influence
        Hex(0xB5,0x8B,0xFF), // Research
        Hex(0x91,0xD9,0xFF), // Population
        Hex(0xFF,0xAE,0x87), // Climate
        Hex(0x55,0xE6,0xAE), // Defense
        Hex(0xFF,0x6B,0x86), // Unrest
        Hex(0xB6,0xEB,0x79), // Food
        Hex(0x69,0xD3,0xFF), // Water
        Hex(0x79,0xE4,0xBD), // Ecology
        Hex(0xFF,0xBC,0x79), // Work
        Hex(0xDF,0xC4,0xA4), // Rocky world
        Hex(0x39,0xD5,0xFF), // Ocean world
        Hex(0xEB,0xAF,0xF0), // Gas giant
        Hex(0x55,0xE6,0xAE), // Health
        Hex(0x39,0xD5,0xFF), // Shield
        Hex(0xB5,0x8B,0xFF), // Experience
    };
    static_assert(UE_ARRAY_COUNT(MetricColors) == static_cast<int32>(EPaxUiMetric::Experience) + 1);
}

EPaxUiTheme FPaxUiTheme::Current()
{const auto* Settings=GEngine?UPaxGameUserSettings::GetPaxSettings():nullptr;return Settings&&Settings->GetInterfaceTheme()==1?EPaxUiTheme::ImperialAtlas:EPaxUiTheme::FleetConsole;}
FLinearColor FPaxUiTheme::Ink() { return Current()==EPaxUiTheme::ImperialAtlas?Hex(0x16,0x0E,0x27):Hex(0x0B,0x10,0x22); }
FLinearColor FPaxUiTheme::Steel() { return Current()==EPaxUiTheme::ImperialAtlas?Hex(0x5F,0x3E,0x74):Hex(0x3F,0x55,0x86); }
FLinearColor FPaxUiTheme::Ivory() { return Current()==EPaxUiTheme::ImperialAtlas?Hex(0xFF,0xED,0xDF):Hex(0xEC,0xF4,0xFF); }
FLinearColor FPaxUiTheme::Cyan() { return Current()==EPaxUiTheme::ImperialAtlas?Hex(0xFF,0xBC,0x79):Hex(0x39,0xD5,0xFF); }
FLinearColor FPaxUiTheme::Amber() { return Hex(0xFF,0xD1,0x66); }
FLinearColor FPaxUiTheme::Coral() { return Hex(0xFF,0x6B,0x86); }
FLinearColor FPaxUiTheme::Secondary() { return Current()==EPaxUiTheme::ImperialAtlas?Hex(0xD2,0xBB,0xD9):Hex(0xAD,0xBD,0xDC); }
FLinearColor FPaxUiTheme::Ready() { return Hex(0x55,0xE6,0xAE); }
FLinearColor FPaxUiTheme::Violet() { return Hex(0xB5,0x8B,0xFF); }
bool FPaxUiTheme::MotionEnabled()
{const auto* Settings=GEngine?UPaxGameUserSettings::GetPaxSettings():nullptr;return !Settings||!Settings->GetReducedMenuMotion();}
FLinearColor FPaxUiTheme::ActionColor(FName Action)
{
    const FString Name=Action.ToString();
    if(Name.Contains(TEXT("Quit"))||Name.Contains(TEXT("Retreat"))||Name.Contains(TEXT("Attack"))||Name==TEXT("PlanetCease"))return Coral();
    if(Name.Contains(TEXT("Research"))||Name.Contains(TEXT("Multiplayer"))||Name.Contains(TEXT("Host"))||Name.Contains(TEXT("Join")))return Violet();
    if(Name.Contains(TEXT("Build"))||Name.Contains(TEXT("Shipyard"))||Name.Contains(TEXT("Options"))||Name==TEXT("Buy")||Name==TEXT("SaveDesign"))return Amber();
    if(Name.Contains(TEXT("Ready"))||Name==TEXT("Resume")||Name==TEXT("Colonize")||Name.Contains(TEXT("SaveSlot")))return Ready();
    return Cyan();
}
namespace
{
    float PaxTextScale()
    {
        const auto* Settings=GEngine?UPaxGameUserSettings::GetPaxSettings():nullptr;
        return Settings?Settings->GetTextScale():1.f;
    }
    int32 ScaledFontSize(int32 Size){return FMath::Max(1,FMath::RoundToInt(static_cast<float>(Size)*PaxTextScale()));}
    const TMap<FString,FString>& EnglishText()
    {
        static const TMap<FString,FString> Map={
            {TEXT("Fortsetzen"),TEXT("Resume")},{TEXT("Neues Spiel"),TEXT("New Game")},{TEXT("NEUES SPIEL"),TEXT("NEW GAME")},
            {TEXT("Spiel laden"),TEXT("Load Game")},{TEXT("SPIEL LADEN"),TEXT("LOAD GAME")},
            {TEXT("Spiel speichern"),TEXT("Save Game")},{TEXT("SPIEL SPEICHERN"),TEXT("SAVE GAME")},
            {TEXT("Mehrspieler · LAN"),TEXT("Multiplayer · LAN")},{TEXT("MEHRSPIELER · LAN"),TEXT("MULTIPLAYER · LAN")},
            {TEXT("Optionen"),TEXT("Options")},{TEXT("OPTIONEN"),TEXT("OPTIONS")},{TEXT("Beenden"),TEXT("Quit")},
            {TEXT("Pax Aeterna beenden? Ungespeicherte Änderungen gehen verloren."),TEXT("Quit Pax Aeterna? Unsaved changes will be lost.")},
            {TEXT("Pax Aeterna beenden? Der aktuelle Spielstand wird automatisch gespeichert."),TEXT("Quit Pax Aeterna? The current save is stored automatically.")},
            {TEXT("Zurück"),TEXT("Back")},{TEXT("Galaxie"),TEXT("Galaxy")},{TEXT("GALAXIE"),TEXT("GALAXY")},
            {TEXT("System"),TEXT("System")},{TEXT("Planeten"),TEXT("Planets")},{TEXT("Forschung"),TEXT("Research")},
            {TEXT("FORSCHUNG"),TEXT("RESEARCH")},{TEXT("Werft"),TEXT("Shipyard")},{TEXT("Flotte"),TEXT("Fleet")},
            {TEXT("Kampf"),TEXT("Battle")},{TEXT("Gefecht"),TEXT("Battle")},{TEXT("Reich"),TEXT("Empire")},{TEXT("REICH"),TEXT("EMPIRE")},{TEXT("Menü"),TEXT("Menu")},
            {TEXT("Zum vorherigen Arbeitsbereich"),TEXT("Previous workspace")},{TEXT("Galaxiekarte"),TEXT("Galaxy map")},
            {TEXT("Systemkarte"),TEXT("System map")},{TEXT("Planetenverwaltung öffnen"),TEXT("Open planet management")},
            {TEXT("Schiffswerft"),TEXT("Shipyard")},{TEXT("Flotten"),TEXT("Fleets")},{TEXT("Hauptmenü"),TEXT("Main menu")},
            {TEXT("Pause"),TEXT("Pause")},{TEXT("Auswahl"),TEXT("Selection")},{TEXT("Bahn 30×"),TEXT("Orbit 30×")},
            {TEXT("Bereit."),TEXT("Ready.")},{TEXT("Energie"),TEXT("Energy")},{TEXT("Legierungen"),TEXT("Alloys")},
            {TEXT("Credits"),TEXT("Credits")},{TEXT("Simulationstempo 0,5× / 1× / 2× / 4×"),TEXT("Simulation speed 0.5× / 1× / 2× / 4×")},
            {TEXT("0,5×"),TEXT("0.5×")},
            {TEXT("Inspektor für die Kartenauswahl öffnen oder schließen"),TEXT("Open or close the inspector for the map selection")},
            {TEXT("Zur Forschung wechseln"),TEXT("Open research")},
            {TEXT("Anzeige"),TEXT("Display")},{TEXT("ANZEIGE"),TEXT("DISPLAY")},{TEXT("Auflösung"),TEXT("Resolution")},
            {TEXT("Fenstermodus"),TEXT("Window mode")},{TEXT("Grafikqualität"),TEXT("Graphics quality")},
            {TEXT("Aktive Anzeige laden"),TEXT("Load active display")},{TEXT("Oberfläche"),TEXT("Interface")},{TEXT("OBERFLÄCHE"),TEXT("INTERFACE")},
            {TEXT("Menüanimation reduzieren"),TEXT("Reduce menu animation")},{TEXT("Kanten-Scrollen"),TEXT("Edge scrolling")},
            {TEXT("Zeiger"),TEXT("Pointers")},
            {TEXT("Eigene Zeiger für Aktion, Text, Ziel, Karte und Größenänderung. Zeiger auf ein Feld führen."),TEXT("Dedicated pointers for action, text, target, map and resizing. Hover a field to preview.")},
            {TEXT("Standard"),TEXT("Default")},{TEXT("Aktion"),TEXT("Action")},{TEXT("Ziel"),TEXT("Target")},{TEXT("Karte"),TEXT("Map")},
            {TEXT("Ziehen"),TEXT("Drag")},{TEXT("Vier-Wege"),TEXT("Four-way")},{TEXT("Breite"),TEXT("Width")},{TEXT("Höhe"),TEXT("Height")},
            {TEXT("Kanten-Scrollen · an"),TEXT("Edge scrolling · on")},{TEXT("Kanten-Scrollen · aus"),TEXT("Edge scrolling · off")},
            {TEXT("Audio"),TEXT("Audio")},{TEXT("AUDIO"),TEXT("AUDIO")},{TEXT("Ereignispause"),TEXT("Event pause")},
            {TEXT("EREIGNISPAUSE"),TEXT("EVENT PAUSE")},{TEXT("Gefechtsfeedback"),TEXT("Combat feedback")},
            {TEXT("GEFECHTSFEEDBACK"),TEXT("COMBAT FEEDBACK")},{TEXT("Gefechts-Impact"),TEXT("Combat impact")},
            {TEXT("Gefechts-Impact · an"),TEXT("Combat impact · on")},{TEXT("Gefechts-Impact · aus"),TEXT("Combat impact · off")},
            {TEXT("Kamera-Shake"),TEXT("Camera shake")},{TEXT("Kamera-Shake · an"),TEXT("Camera shake · on")},
            {TEXT("Kamera-Shake · aus"),TEXT("Camera shake · off")},{TEXT("Treffer-Hitstop"),TEXT("Hit stop")},
            {TEXT("Treffer-Hitstop · an"),TEXT("Hit stop · on")},{TEXT("Treffer-Hitstop · aus"),TEXT("Hit stop · off")},
            {TEXT("Haptik-Stärke"),TEXT("Haptic strength")},{TEXT("Haptik-Mono"),TEXT("Haptic mono")},
            {TEXT("Haptik-Mono · an"),TEXT("Haptic mono · on")},{TEXT("Haptik-Mono · aus"),TEXT("Haptic mono · off")},
            {TEXT("Anzeige anwenden"),TEXT("Apply display")},{TEXT("Vollbild"),TEXT("Fullscreen")},{TEXT("Randlos"),TEXT("Borderless")},
            {TEXT("Fenster"),TEXT("Windowed")},{TEXT("Niedrig"),TEXT("Low")},{TEXT("Mittel"),TEXT("Medium")},{TEXT("Hoch"),TEXT("High")},{TEXT("Episch"),TEXT("Epic")},
            {TEXT("an"),TEXT("on")},{TEXT("aus"),TEXT("off")},{TEXT("Bildrate"),TEXT("Frame rate")},{TEXT("Sprache"),TEXT("Language")},
            {TEXT("Textgröße"),TEXT("Text size")},{TEXT("KI-Verhalten"),TEXT("AI behavior")},{TEXT("Defensiv"),TEXT("Defensive")},
            {TEXT("Rekrut"),TEXT("Recruit")},{TEXT("Erprobt"),TEXT("Seasoned")},{TEXT("Veteran"),TEXT("Veteran")},{TEXT("As"),TEXT("Ace")},
            {TEXT("noch kein Gefecht"),TEXT("no battle yet")},
            {TEXT("%d Einsätze · %d Siege · %d Abschüsse · %llu Schaden"),TEXT("%d sorties · %d victories · %d kills · %llu damage")},
            {TEXT("Offizier"),TEXT("Officer")},{TEXT("Admiral"),TEXT("Admiral")},
            {TEXT("Schwierigkeit und Partieziel"),TEXT("Difficulty and campaign goal")},
            {TEXT("Die Schwierigkeit steuert die gegnerische KI. Das Partieziel beendet die Partie, sobald es erreicht ist. Beide gelten fest für die neue Partie."),TEXT("Difficulty controls the rival AI. The campaign goal ends the campaign once it is reached. Both are fixed for the new campaign.")},
            {TEXT("Die KI bleibt defensiv: Sie späht ab 300 s, greift nur bei zwei Schiffen Überzahl an und baut höchstens so viele Kriegsschiffe wie der Gegner. Bei aktivem Partieziel: Wirtschaft und Forschung 20 % langsamer, Geschenke höchstens alle 120 s, Forschungs- und Wirtschaftsgebäude nur bei Forschungs- oder Wirtschaftsziel alle 90 s (bei Vorherrschaft alle 60 s)."),TEXT("The AI stays defensive: it scouts after 300 s, attacks only with two ships more and builds at most as many warships as the opponent. With an active campaign goal: economy and research 20 % slower, gifts at most every 120 s, research and economy buildings only for a research or economy goal every 90 s (for supremacy every 60 s).")},
            {TEXT("Die KI balanciert Ausbau und Angriff: Sie späht ab 150 s, greift mit einem Schiff Überzahl an und baut ein Kriegsschiff mehr als der Gegner. Bei aktivem Partieziel: Wirtschaft und Forschung mit normalem Tempo, Geschenke höchstens alle 60 s, Forschungs- und Wirtschaftsgebäude alle 60 s."),TEXT("The AI balances expansion and attack: it scouts after 150 s, attacks with one ship more and builds one warship more than the opponent. With an active campaign goal: economy and research at normal tempo, gifts at most every 60 s, research and economy buildings every 60 s.")},
            {TEXT("Die KI rüstet auf und greift früh an: Sie späht ab 75 s, greift schon bei Gleichstand an und baut zwei Kriegsschiffe mehr als der Gegner. Bei aktivem Partieziel: Wirtschaft und Forschung 20 % schneller, Geschenke höchstens alle 24 s, Forschungs- und Wirtschaftsgebäude nur bei Forschungs- oder Wirtschaftsziel alle 45 s (bei Vorherrschaft alle 60 s)."),TEXT("The AI arms up and attacks early: it scouts after 75 s, attacks at equal strength and builds two warships more than the opponent. With an active campaign goal: economy and research 20 % faster, gifts at most every 24 s, research and economy buildings only for a research or economy goal every 45 s (for supremacy every 60 s).")},
            {TEXT("Gilt fest für diese Partie. Warnung bei 75 % und 90 %, Sieg bei 100 %."),TEXT("Fixed for this campaign. Warning at 75 % and 90 %; victory at 100 %.")},
            {TEXT("Endlosspiel: keine Warnstufen, kein Sieg durch ein Ziel. Die Partie endet nur durch Ausschaltung."),TEXT("Endless game: no warning levels and no victory through a goal. The campaign ends only by elimination.")},
            {TEXT("Partieziel"),TEXT("Campaign goal")},{TEXT("Frei"),TEXT("Free")},{TEXT("Frei (Endlosspiel)"),TEXT("Free (Endless)")},{TEXT("Vorherrschaft"),TEXT("Supremacy")},{TEXT("Wirtschaft"),TEXT("Economy")},
            {TEXT("Kontrolliere die Mehrheit aller Systeme."),TEXT("Control the majority of all systems.")},
            {TEXT("Schließe 48 Technologien ab."),TEXT("Complete 48 technologies.")},
            {TEXT("Horte 4000 Ressourcen (Energie, Legierungen, Credits)."),TEXT("Amass 4000 resources (energy, alloys, credits).")},
            {TEXT("Endlosspiel ohne Siegbedingung. Die Partie läuft weiter, bis eine Seite ausscheidet."),TEXT("Endless game without a victory condition. The campaign continues until one side is eliminated.")},
            {TEXT("Partieziel · "),TEXT("Campaign goal · ")},
            {TEXT("Gegnerisches Partieziel · "),TEXT("Opposing campaign goal · ")},
            {TEXT("Vorherrschaft: %d/%d Systeme"),TEXT("Supremacy: %d/%d systems")},
            {TEXT("Forschung: %d/%d Technologien"),TEXT("Research: %d/%d technologies")},
            {TEXT("Wirtschaft: %lld/%lld Ressourcen"),TEXT("Economy: %lld/%lld resources")},
            {TEXT("%d/%d Systeme"),TEXT("%d/%d systems")},
            {TEXT("%d/%d Technologien"),TEXT("%d/%d technologies")},
            {TEXT("%lld/%lld Ressourcen"),TEXT("%lld/%lld resources")},
            {TEXT(" · erreicht"),TEXT(" · reached")},
            {TEXT("Fast erreicht"),TEXT("Nearly reached")},
            {TEXT("Kurz vor dem Ziel"),TEXT("Close to the goal")},
            {TEXT("Partieziel in Reichweite"),TEXT("Campaign goal in reach")},
            {TEXT("Ereignisse & Entscheidungen"),TEXT("Events & decisions")},
            {TEXT("Zwölf deterministische Ereignisse verlangen eine Antwort. Die Ereigniskarte zeigt jede Wirkung vor der Wahl; jede Antwort wirkt genau einmal."),TEXT("Twelve deterministic events require an answer. The event card shows every effect before the choice; each answer applies exactly once.")},
            {TEXT("Offen: %s"),TEXT("Open: %s")},{TEXT("Nächstes Ereignis in %s"),TEXT("Next event in %s")},
            {TEXT("Alle 12 Ereignisse entschieden."),TEXT("All 12 events decided.")},
            {TEXT("Ereignis öffnen"),TEXT("Open event")},
            {TEXT("Öffnet die Ereigniskarte mit allen Antworten und ihrer sichtbaren Wirkung."),TEXT("Opens the event card with every answer and its visible effect.")},
            {TEXT("Eine Antwort ist nötig. Die Ereigniskarte zeigt alle Optionen mit ihrer genauen Wirkung vor der Wahl."),TEXT("An answer is required. The event card shows every option with its exact effect before the choice.")},
            {TEXT("%d/%d Ereignisse bearbeitet. Die Ereigniskarte bleibt bis zum Partieende geschlossen."),TEXT("%d/%d events processed. The event card stays closed until the campaign ends.")},
            {TEXT("%d/%d Ereignisse bearbeitet. Der Zeitplan folgt fest aus dem Seed; zwischen zwei Ereignissen liegen mindestens %d Ticks Sperre."),TEXT("%d/%d events processed. The schedule follows deterministically from the seed; at least %d ticks of lock separate two events.")},
            {TEXT("Ereignis · Eine Antwort wählen. Die angezeigte Wirkung gilt sofort und genau einmal."),TEXT("Event · Choose one answer. The shown effect applies immediately and exactly once.")},
            {TEXT("Antwort %d wählen"),TEXT("Choose answer %d")},
            {TEXT("Wirkung: %s"),TEXT("Effect: %s")},
            {TEXT("%s · Wirkung: %s\n%s"),TEXT("%s · Effect: %s\n%s")},
            {TEXT("%s\nWirkung: %s"),TEXT("%s\nEffect: %s")},
            {TEXT("Wendet die angezeigte Wirkung genau einmal an."),TEXT("Applies the shown effect exactly once.")},
            {TEXT("Ereignis: Entscheidung nötig"),TEXT("Event: decision required")},{TEXT("Ereignis entschieden"),TEXT("Event decided")},
            {TEXT("Ereignis entschieden."),TEXT("Event decided.")},{TEXT("Ereignis #%d"),TEXT("Event #%d")},
            {TEXT("Partieziel: Fast erreicht (75 %)."),TEXT("Campaign goal: nearly reached (75 %).")},
            {TEXT("Partieziel: Kurz vor dem Ziel (90 %)."),TEXT("Campaign goal: close to the goal (90 %).")},
            {TEXT("Mehrheit aller Systeme erringen."),TEXT("Secure a majority of all systems.")},
            {TEXT("48 Technologien abschließen."),TEXT("Complete 48 technologies.")},
            {TEXT("4000 Ressourcen horten."),TEXT("Stockpile 4000 resources.")},
            {TEXT("Endlosspiel ohne Siegbedingung."),TEXT("Endless game without a victory condition.")},
            {TEXT("Rivale (%s): %s"),TEXT("Rival (%s): %s")},
            {TEXT("Gegnerisches Partieziel: Fast erreicht"),TEXT("Opposing campaign goal: nearly reached")},
            {TEXT("Gegnerisches Partieziel: Kurz vor dem Ziel"),TEXT("Opposing campaign goal: close to the goal")},
            {TEXT("%s · %s: %s (%d %%). Bei 100 %% gewinnt das gegnerische Reich."),TEXT("%s · %s: %s (%d %%). At 100 %% the opposing empire wins.")},
            {TEXT("Hilfe"),TEXT("Help")},{TEXT("Hilfe und Steuerung"),TEXT("Help and controls")},
            {TEXT("Hilfe und Steuerung öffnen · F1"),TEXT("Open help and controls · F1")},
            {TEXT("Galaxiekarte und Systemansicht"),TEXT("Galaxy map and system view")},
            {TEXT("Planetenverwaltung"),TEXT("Planet management")},{TEXT("Übersicht"),TEXT("Overview")},
            {TEXT("F1 · Hilfe öffnen und schließen"),TEXT("F1 · Open and close help")},
            {TEXT("Esc · Zurück oder Menü"),TEXT("Esc · Back or menu")},
            {TEXT("Pfeiltasten / D-Pad · Auswahl wechseln"),TEXT("Arrow keys / D-pad · Change selection")},
            {TEXT("Enter / A · Bestätigen"),TEXT("Enter / A · Confirm")},
            {TEXT("Leertaste · Simulation anhalten und fortsetzen"),TEXT("Space · Pause and resume simulation")},
            {TEXT("Strg+K · Schnellzugriff auf Bereiche und Schiffe"),TEXT("Ctrl+K · Quick access to areas and ships")},
            {TEXT("Linksklick · System, Planet oder Schiff auswählen"),TEXT("Left click · Select system, planet or ship")},
            {TEXT("Rechtsklick · Auswahl bewegen oder Angriff befehlen"),TEXT("Right click · Move selection or order attack")},
            {TEXT("Mausrad · Kamera zoomen"),TEXT("Mouse wheel · Zoom camera")},
            {TEXT("1–9 · Flotte abrufen · Strg+1–9 · zuweisen"),TEXT("1–9 · Recall fleet · Ctrl+1–9 · assign")},
            {TEXT("M · Bewegen · A · Angriff · C · Kolonie"),TEXT("M · Move · A · Attack · C · Colonize")},
            {TEXT("O · Orbit · E · Geleit · B · Werft"),TEXT("O · Orbit · E · Escort · B · Shipyard")},
            {TEXT("Rechtsklick · Ziel oder Wegpunkt im Gefecht"),TEXT("Right click · Target or waypoint in battle")},
            {TEXT("1–9 · Flotte abrufen"),TEXT("1–9 · Recall fleet")},
            {TEXT("Technologie anklicken · sofort erforschen"),TEXT("Click technology · research now")},
            {TEXT("Forschungsziel setzen · Voraussetzungen werden geplant"),TEXT("Set research goal · prerequisites are planned")},
            {TEXT("Schiff anklicken · Auswahl für Befehle"),TEXT("Click ship · select for orders")},
            {TEXT("Gruppe belegen · Schiff einer Flotte 1–9 zuweisen"),TEXT("Assign group · add ship to fleet 1–9")},
            {TEXT("Rechtsklick auf der Karte · Flugziel"),TEXT("Right click on map · Move target")},
            {TEXT("Ausgeglichen"),TEXT("Balanced")},{TEXT("Aggressiv"),TEXT("Aggressive")},{TEXT("Deutsch"),TEXT("Deutsch")},{TEXT("English"),TEXT("English")},
            {TEXT("Neon-Konsole"),TEXT("Neon Console")},{TEXT("Retro-Sonnenuntergang"),TEXT("Retro Sunset")},
            {TEXT("Suche"),TEXT("Search")},{TEXT("Bereich"),TEXT("Area")},{TEXT("Forschungslinie"),TEXT("Research line")},
            {TEXT("Zustand"),TEXT("Status")},{TEXT("Alle Bereiche"),TEXT("All areas")},{TEXT("Alle Linien"),TEXT("All lines")},
            {TEXT("Alle Zustände"),TEXT("All statuses")},{TEXT("Bereit"),TEXT("Available")},{TEXT("Gesperrt"),TEXT("Locked")},
            {TEXT("Aktiv"),TEXT("Active")},{TEXT("Unterbrochen"),TEXT("Paused")},{TEXT("Erforscht"),TEXT("Researched")},
            {TEXT("Tech-Tree"),TEXT("Tech tree")},{TEXT("Projektliste"),TEXT("Project list")},{TEXT("Gesamt"),TEXT("Overview")},
            {TEXT("Zum Projekt"),TEXT("Go to project")},{TEXT("Projekt oder Quell-ID"),TEXT("Project or source ID")},
            {TEXT("Forschungsprogramm dieses ursprünglichen Spielstands."),TEXT("Research program of this legacy save.")},
            {TEXT("Wähle ein Projekt im Tech-Tree oder ändere die Filter."),TEXT("Select a project in the tech tree or change the filters.")},
            {TEXT("Keine Projekte für diese Filter. Suchtext oder Bereich ändern."),TEXT("No projects match these filters. Change the search or area.")},
            {TEXT("Forschung beginnen"),TEXT("Start research")},{TEXT("Forschung pausieren"),TEXT("Pause research")},
            {TEXT("Forschung fortsetzen"),TEXT("Resume research")},{TEXT("Aktives Projekt"),TEXT("Active project")},
            {TEXT("Zu diesem Projekt wechseln"),TEXT("Switch to this project")},{TEXT("Forschung wiederaufnehmen"),TEXT("Resume research")},
            {TEXT("Als Forschungsziel setzen"),TEXT("Set as research goal")},{TEXT("Forschungsziel entfernen"),TEXT("Remove research goal")},
            {TEXT("Wirkung"),TEXT("Effect")},{TEXT("Voraussetzungen"),TEXT("Prerequisites")},
            {TEXT("Direkte Folgeprojekte"),TEXT("Direct follow-up projects")},{TEXT("Schaltet frei"),TEXT("Unlocks")},
            {TEXT("Grundlagenprojekt · keine Voraussetzungen"),TEXT("Basic project · no prerequisites")},
            {TEXT("Keine direkten Folgeprojekte."),TEXT("No direct follow-up projects.")},
            {TEXT("Keine zusätzlichen Bauoptionen."),TEXT("No additional build options.")},
            {TEXT("Empfohlene Startziele"),TEXT("Recommended starting goals")},
            {TEXT("Forschungsziel-Vorschau"),TEXT("Research goal preview")},
            {TEXT("Weg zum Ziel: %d Projekt · ca. %lld:%02lld Spielzeit"),TEXT("Route to goal: %d project · about %lld:%02lld game time")},
            {TEXT("Weg zum Ziel: %d Projekte · ca. %lld:%02lld Spielzeit"),TEXT("Route to goal: %d projects · about %lld:%02lld game time")},
            {TEXT("Weg zum Ziel: %d Projekt"),TEXT("Route to goal: %d project")},
            {TEXT("Weg zum Ziel: %d Projekte"),TEXT("Route to goal: %d projects")},
            {TEXT("Schritte:"),TEXT("Steps:")},
            {TEXT("%d. %s · ca. %lld:%02lld Spielzeit"),TEXT("%d. %s · about %lld:%02lld game time")},
            {TEXT("%s · %d Schritt"),TEXT("%s · %d step")},
            {TEXT("%s · %d Schritte"),TEXT("%s · %d steps")},
            {TEXT("Als Forschungsziel setzen und den Weg automatisch abarbeiten"),TEXT("Set as research goal and work through the path automatically")},
            {TEXT("Keine Forschung aktiv"),TEXT("No research active")},{TEXT("Ziel:"),TEXT("Goal:")},
            {TEXT("Pausiert"),TEXT("Paused")},{TEXT("Forschung:"),TEXT("Research:")},
            {TEXT("Fünf lokale Speicherplätze."),TEXT("Five local save slots.")},
            {TEXT("Fünf Speicherplätze und ein automatischer Speicherstand."),TEXT("Five save slots and one automatic save.")},
            {TEXT("Fünf Speicherplätze und die letzten drei automatischen Speicherstände."),TEXT("Five save slots and the last three automatic saves.")},
            {TEXT("Hier speichern"),TEXT("Save here")},{TEXT("Spielstand laden"),TEXT("Load save")},
            {TEXT("Automatisch gespeichert"),TEXT("Autosave")},
            {TEXT("Automatisch gespeichert · Vorheriger"),TEXT("Autosave · Previous")},
            {TEXT("Automatisch gespeichert · Älterer"),TEXT("Autosave · Older")},
            {TEXT("Sicherung wird verwendet"),TEXT("Backup in use")},
            {TEXT("Export und Import"),TEXT("Export and import")},
            {TEXT("Sicherungsdatei für Spielstände. Leer lassen für den Standardordner."),TEXT("Backup file for saves. Leave empty for the default folder.")},
            {TEXT("Dateipfad (leer = Standardordner)"),TEXT("File path (empty = default folder)")},
            {TEXT("Exportieren"),TEXT("Export")},{TEXT("Importieren"),TEXT("Import")},
            {TEXT("Spielstand exportiert nach %s."),TEXT("Save exported to %s.")},
            {TEXT("Spielstand importiert."),TEXT("Save imported.")},
            {TEXT("Spielstand in Slot %d aus Datei überschreiben?"),TEXT("Overwrite save slot %d from file?")},
            {TEXT("Leer"),TEXT("Empty")},
            {TEXT("Startwächter · Sicherer Grafikmodus"),TEXT("Startup guard · Safe graphics mode")},
            {TEXT("Sicheren Grafikmodus starten"),TEXT("Start in safe graphics mode")},
            {TEXT("Normal starten"),TEXT("Start normally")},
            {TEXT("Der letzte Start wurde während der Initialisierung abgebrochen."),TEXT("The last start stopped during initialization.")},
            {TEXT("Die letzte Sitzung wurde unerwartet beendet."),TEXT("The last session ended unexpectedly.")},
            {TEXT("Der letzte Start wurde nicht ordnungsgemäß beendet. Die Startdiagnose ist unvollständig."),TEXT("The last start did not finish cleanly. The startup diagnosis is incomplete.")},
            {TEXT("Initialisierung"),TEXT("Initialization")},
            {TEXT("Titel erreicht"),TEXT("Title reached")},
            {TEXT("Phase: %s · Abgebrochene Starts in Folge: %d"),TEXT("Phase: %s · Consecutive aborted starts: %d")},
            {TEXT("Grafik: %s"),TEXT("Graphics: %s")},
            {TEXT("Qualitätsstufe %d"),TEXT("Quality level %d")},
            {TEXT("Grafiksystem: %s"),TEXT("Graphics system: %s")},
            {TEXT("Treiber %s"),TEXT("Driver %s")},
            {TEXT("Sicherer Grafikmodus war beim letzten Start aktiv."),TEXT("Safe graphics mode was active during the last start.")},
            {TEXT("Sicherer Grafikmodus: 1280×720 im Fenster, Qualitätsstufe 0, VSync, 60 FPS. Die gespeicherten Einstellungen bleiben erhalten."),TEXT("Safe graphics mode: 1280×720 windowed, quality level 0, VSync, 60 FPS. Stored settings are kept.")},
            {TEXT("Sicherer Grafikmodus aktiv: 1280×720 im Fenster, Qualitätsstufe 0, VSync, 60 FPS."),TEXT("Safe graphics mode active: 1280×720 windowed, quality level 0, VSync, 60 FPS.")},
            {TEXT("Die Grafik-Einstellungen sind nicht verfügbar."),TEXT("Graphics settings are not available.")},
            {TEXT("Bestimme deine Spezies und die Größe der Galaxie."),TEXT("Choose your species and the size of the galaxy.")},
            {TEXT("Systeme"),TEXT("Systems")},{TEXT("Startlage"),TEXT("Start setup")},{TEXT("Spezies"),TEXT("Species")},
            {TEXT("SPEZIES"),TEXT("SPECIES")},{TEXT("Eigenes Volk"),TEXT("Custom species")},{TEXT("EIGENES VOLK"),TEXT("CUSTOM SPECIES")},
            {TEXT("Basisrasse"),TEXT("Base species")},{TEXT("Kampagne beginnen"),TEXT("Start campaign")},
            {TEXT("Ganzzahliger Seed"),TEXT("Integer seed")},{TEXT("Name des Volkes"),TEXT("Species name")},
            {TEXT("Grenzsektor-Krise · Aus"),TEXT("Frontier crisis · Off")},{TEXT("Grenzsektor-Krise · An"),TEXT("Frontier crisis · On")},
            {TEXT("Startziele"),TEXT("Opening goals")},{TEXT("Startziele ausklappen"),TEXT("Expand opening goals")},
            {TEXT("Startziele einklappen"),TEXT("Collapse opening goals")},{TEXT("Nach Updates suchen"),TEXT("Check for updates")},
            {TEXT("ERNEUT NACH UPDATES SUCHEN"),TEXT("CHECK FOR UPDATES AGAIN")},{TEXT("Update herunterladen"),TEXT("Download update")},
            {TEXT("Ziele"),TEXT("Goals")},{TEXT("Wirtschaft"),TEXT("Economy")},
            // Dynamic core UI templates and labels.
            {TEXT("Einfluss"),TEXT("Influence")},{TEXT("Forschungsbedarf"),TEXT("Research cost")},
            {TEXT("Schiffsstil: %s"),TEXT("Ship style: %s")},
            {TEXT("Forschungsziel: %s · %d Schritte offen"),TEXT("Research goal: %s · %d steps left")},
            {TEXT("Forschungsziel: %s · Schritt %d/%d · %d Schritte offen"),TEXT("Research goal: %s · step %d/%d · %d steps left")},
            {TEXT("%d Projekte · %d Forschungslinien"),TEXT("%d projects · %d research lines")},
            {TEXT("Forschungsbedarf: %d FP"),TEXT("Research cost: %d RP")},
            {TEXT("Forschung pro Simulationsminute"),TEXT("Research per simulation minute")},
            {TEXT("Forschungsvorrat"),TEXT("Research stockpile")},
            {TEXT("Freigeschaltet"),TEXT("Unlocked")},{TEXT("Aus"),TEXT("Off")},
            {TEXT("Rumpf · %s"),TEXT("Hull · %s")},{TEXT("Modul · %s"),TEXT("Module · %s")},{TEXT("Kern · %s"),TEXT("Core · %s")},
            {TEXT("Stufe %d · %d FP · Basis %d FP"),TEXT("Tier %d · %d RP · base %d RP")},
            {TEXT("Aktiv: %s · %d / %d FP"),TEXT("Active: %s · %d / %d RP")},
            {TEXT("Kein Forschungsprojekt aktiv."),TEXT("No research project active.")},
            {TEXT("Fortschritt: %.2f / %d FP"),TEXT("Progress: %.2f / %d RP")},
            {TEXT("Forschung %.2f FP/Spielmin"),TEXT("Research %.2f RP/game min")},
            {TEXT("\nBergungsanalyse +%d FP/Spielmin · %d:%02d Spielzeit"),TEXT("\nSalvage analysis +%d RP/game min · %d:%02d game time")},
            {TEXT("%s · %lld:%02lld Spielzeit · %lld:%02lld bei %s"),TEXT("%s · %lld:%02lld game time · %lld:%02lld at %s")},
            {TEXT("Abgeschlossen"),TEXT("Completed")},
            {TEXT("Voraussetzungen für den Forschungsbeginn prüfen"),TEXT("Check prerequisites before research starts")},
            {TEXT("Forschung pausiert · Arbeit bleibt erhalten"),TEXT("Research paused · progress is kept")},
            {TEXT("Keine aktive Forschungsausgabe · Labor prüfen"),TEXT("No active research output · check laboratory")},
            {TEXT("Verbleibend"),TEXT("Remaining")},{TEXT("Voraussichtliche Dauer"),TEXT("Estimated duration")},
            {TEXT("%s\nStufe %d · %d FP\n%s"),TEXT("%s\nTier %d · %d RP\n%s")},
            {TEXT("%d von %d Projekten"),TEXT("%d of %d projects")},
            {TEXT("Alle Projekte und ihre direkten Abhängigkeiten"),TEXT("All projects and their direct dependencies")},
            {TEXT("Gefilterte Projekte in einer durchsuchbaren Liste"),TEXT("Filtered projects in a searchable list")},
            {TEXT("Den vollständigen Forschungsbaum einpassen"),TEXT("Fit the full research tree")},
            {TEXT("Zum ausgewählten Projekt springen"),TEXT("Jump to the selected project")},
            {TEXT("Forschungsbaum verkleinern"),TEXT("Zoom out research tree")},
            {TEXT("Forschungsbaum vergrößern"),TEXT("Zoom in research tree")},
            {TEXT("Voraussetzung →"),TEXT("Prerequisite →")},{TEXT("→ Folgeprojekt"),TEXT("→ Follow-up")},
            {TEXT("Ziehen · Zweifinger-Zoom"),TEXT("Drag · two-finger zoom")},
            {TEXT("Ziehen · Mausrad zum Zoomen"),TEXT("Drag · mouse wheel to zoom")},
            {TEXT("Die automatische Reihenfolge für das Forschungsziel beenden."),TEXT("Stop the automatic research goal sequence.")},
            {TEXT("Das Forschungsziel arbeitet die benötigten Voraussetzungen automatisch ab."),TEXT("The research goal works through the required prerequisites automatically.")},
            {TEXT("Forschungsziel-Warteschlange"),TEXT("Research goal queue")},
            {TEXT("Aus Warteschlange entfernen"),TEXT("Remove from queue")},
            {TEXT("Zur Warteschlange hinzufügen"),TEXT("Add to queue")},
            {TEXT("Das Ziel aus der Forschungsziel-Warteschlange entfernen."),TEXT("Remove the goal from the research goal queue.")},
            {TEXT("Ziel hoch"),TEXT("Goal up")},{TEXT("Ziel runter"),TEXT("Goal down")},{TEXT("Ziel streichen"),TEXT("Remove goal")},
            {TEXT("Dieses Ziel in der Warteschlange nach vorne schieben."),TEXT("Move this goal toward the front of the queue.")},
            {TEXT("Dieses Ziel in der Warteschlange nach hinten schieben."),TEXT("Move this goal toward the back of the queue.")},
            {TEXT("Dieses Ziel aus der Warteschlange streichen."),TEXT("Remove this goal from the queue.")},
            {TEXT("Alle Zwischenschritte"),TEXT("All intermediate steps")},
            {TEXT("Keine eigenen Zwischenschritte nötig."),TEXT("No extra intermediate steps needed.")},
            {TEXT("Gesamtrestzeit: ca. %lld:%02lld Spielzeit · Ziele: %d · Schritte: %d"),TEXT("Total remaining time: about %lld:%02lld game time · goals: %d · steps: %d")},
            {TEXT("Gesamtrestzeit: unbekannt · Ziele: %d · Schritte: %d"),TEXT("Total remaining time: unknown · goals: %d · steps: %d")},
            {TEXT("Forschungsziel abgeschlossen."),TEXT("Research goal completed.")},
            {TEXT("Forschungsziel abgeschlossen: %s"),TEXT("Research goal completed: %s")},
            {TEXT("Forschungsziel abgebrochen: %s"),TEXT("Research goal cancelled: %s")},
            {TEXT("Forschungsziel entfernt: %s"),TEXT("Research goal removed: %s")},
            {TEXT("Forschungsziel gesetzt: %s"),TEXT("Research goal set: %s")},
            {TEXT("Aus Warteschlange entfernt: %s"),TEXT("Removed from queue: %s")},
            {TEXT("Zur Warteschlange hinzugefügt: %s"),TEXT("Added to queue: %s")},
            {TEXT("Schritt %d/%d"),TEXT("Step %d/%d")},{TEXT("wartet auf %s"),TEXT("waiting for %s")},
            {TEXT("Das Forschungsziel ist mit den vorhandenen Voraussetzungen nicht erreichbar."),TEXT("The research goal cannot be reached with the available prerequisites.")},
            {TEXT("Forschungsziele benoetigen das erweiterte Regelprofil."),TEXT("Research goals require the expanded rules profile.")},
            {TEXT("Dieses Projekt gehoert zu einer anderen Bauweise."),TEXT("This project belongs to another construction style.")},
            {TEXT("Bereits erforscht."),TEXT("Already researched.")},{TEXT("Technologie nicht gefunden."),TEXT("Technology not found.")},
            {TEXT("noch ca. %lld:%02lld"),TEXT("about %lld:%02lld left")},
            {TEXT("Weg: noch %d Schritt"),TEXT("Route: %d step left")},
            {TEXT("Weg: noch %d Schritte"),TEXT("Route: %d steps left")},
            {TEXT("Schnellzugriff"),TEXT("Quick access")},
            {TEXT("%d Einwohner"),TEXT("%d inhabitants")},
            {TEXT("%d Planeten"),TEXT("%d planets")},
            {TEXT("im Orbit"),TEXT("in orbit")},{TEXT("unterwegs"),TEXT("in transit")},
            {TEXT("im Gefecht"),TEXT("in combat")},{TEXT("Kurs auf %s"),TEXT("Course to %s")},
            {TEXT("läuft"),TEXT("active")},{TEXT("erforscht"),TEXT("researched")},
            {TEXT("%d FP"),TEXT("%d RP")},
            {TEXT("verfügbar"),TEXT("available")},{TEXT("gesperrt"),TEXT("locked")},
            {TEXT("Schnellzugriff öffnen · Strg+K"),TEXT("Open quick access · Ctrl+K")},
            {TEXT("Suchen"),TEXT("Search")},
            {TEXT("Suchen…"),TEXT("Search…")},
            {TEXT("Bereiche, Schiffe, Kolonien, Systeme und Forschung finden. Enter öffnet den ersten Treffer, Esc schließt."),TEXT("Find workspaces, ships, colonies, systems and research. Enter opens the first result, Esc closes.")},
            {TEXT("Bereiche, Schiffe, Kolonien, Systeme und Forschung finden."),TEXT("Find workspaces, ships, colonies, systems and research.")},
            {TEXT("Enter öffnet den ersten Treffer, Esc schließt."),TEXT("Enter opens the first result, Esc closes.")},
            {TEXT("%d Treffer · Enter öffnet den ersten · Esc schließt"),TEXT("%d results · Enter opens the first · Esc closes")},
            {TEXT("Keine Treffer."),TEXT("No results.")},
            {TEXT("Bereich"),TEXT("Area")},
            {TEXT("Kolonie"),TEXT("Colony")},{TEXT("Schiff"),TEXT("Ship")},{TEXT("Schließen"),TEXT("Close")},
            {TEXT("Nächster Vorschlag"),TEXT("Next suggestion")},
            {TEXT("Warteschlange: %d"),TEXT("Queue: %d")},
            // Opening goals.
            {TEXT("Labor erforderlich"),TEXT("Laboratory required")},
            {TEXT("%lld:%02lld Spielzeit"),TEXT("%lld:%02lld game time")},
            {TEXT("Startziele · %d/3   %s"),TEXT("Opening goals · %d/3   %s")},
            {TEXT("Startphase abgeschlossen · 3/3   %s"),TEXT("Opening phase complete · 3/3   %s")},
            {TEXT("Startphase · 3/3 ✓   %s"),TEXT("Opening · 3/3 ✓   %s")},
            {TEXT("Startphase abgeschlossen"),TEXT("Opening phase complete")},
            {TEXT("Neubau: %s · R%d · %s · %s"),TEXT("Building: %s · R%d · %s · %s")},
            {TEXT("Umrüstung: %s · R%d · %s · %s"),TEXT("Refitting: %s · R%d · %s · %s")},
            {TEXT("Bau: %s · %s · %s"),TEXT("Building: %s · %s · %s")},
            {TEXT("Jetzt · %s"),TEXT("Now · %s")},
            {TEXT("Danach · %s"),TEXT("Next · %s")},
            {TEXT("Gesperrt · %s"),TEXT("Locked · %s")},
            {TEXT("Jetzt · Gesperrt · %s"),TEXT("Now · locked · %s")},
            {TEXT("Erreicht"),TEXT("Completed")},
            {TEXT("Eine weitere Welt besiedeln"),TEXT("Colonize another world")},
            {TEXT("Eine zweite Welt besiedeln"),TEXT("Colonize a second world")},
            {TEXT("Technologie erforschen"),TEXT("Research a technology")},
            {TEXT("Ein eigenes Schiff bauen"),TEXT("Build a ship")},
            {TEXT(" · eigene Arche einsetzen"),TEXT(" · deploy own ark")},
            {TEXT("Eine einsatzbereite Arche und eine geeignete Welt finden."),TEXT("Find a ready ark and a suitable world.")},
            {TEXT("%s · %d FP · %s"),TEXT("%s · %d RP · %s")},
            {TEXT("Ein verfügbares Projekt im Forschungsbaum wählen."),TEXT("Choose an available project in the research tree.")},
            {TEXT("Schiff im Bau"),TEXT("Ship under construction")},
            {TEXT("Planetare Werft im Bau"),TEXT("Planetary shipyard under construction")},
            {TEXT("%s auf %s · %s"),TEXT("%s on %s · %s")},
            {TEXT("Eine planetare Werft erforschen und errichten."),TEXT("Research and build a planetary shipyard.")},
            {TEXT(" · Entwurf auswählen und bauen"),TEXT(" · select design and build")},
            {TEXT("Planetare Werft auf %s · %d E · %d Legierungen"),TEXT("Planetary shipyard on %s · %d E · %d alloys")},
            {TEXT("Keine einsatzbereite Arche vorhanden."),TEXT("No ready ark available.")},
            {TEXT("Die Arche ist noch nicht einsatzbereit."),TEXT("The ark is not ready yet.")},
            {TEXT("Keine freie Welt im System der Arche."),TEXT("No free world in the ark's system.")},
            {TEXT("Verwaltungskapazität reicht für keine weitere Kolonie."),TEXT("Administration capacity cannot support another colony.")},
            {TEXT("Kolonietechnik reicht für diese Welt nicht."),TEXT("Colony technology is not sufficient for this world.")},
            {TEXT("Das System der Arche muss zuerst aufgeklärt werden."),TEXT("The ark's system must be scouted first.")},
            {TEXT("Die Arche wird gerade umgebaut."),TEXT("The ark is being refitted.")},
            {TEXT("Keine passende Welt für die Arche verfügbar."),TEXT("No suitable world is available for the ark.")},
            {TEXT("Alle verfügbaren Projekte sind erforscht."),TEXT("All available projects are researched.")},
            {TEXT("Kein Projekt mit erfüllten Voraussetzungen."),TEXT("No project with met prerequisites.")},
            {TEXT("Keine eigene Kolonie vorhanden."),TEXT("No own colony available.")},
            {TEXT("Es fehlen %s."),TEXT("Missing %s.")},
            {TEXT("Rohstoffe für die Werft fehlen."),TEXT("Resources for the shipyard are missing.")},
            {TEXT("Der Planet bearbeitet bereits einen anderen Auftrag."),TEXT("The planet is already working on another job.")},
            {TEXT("Dieses Gebaeude ist bereits in der Warteschlange."),TEXT("This building is already in the queue.")},
            {TEXT("Die Bauwarteschlange ist voll."),TEXT("The construction queue is full.")},
            {TEXT("Auftragsstorno ist in dieser Partie nicht verfuegbar."),TEXT("Order cancellation is not available in this campaign.")},
            {TEXT("Kolonie-Autobau ist in dieser Partie nicht verfuegbar."),TEXT("Colony auto-build is not available in this campaign.")},
            {TEXT("Auftrag nicht gefunden."),TEXT("Order not found.")},
            {TEXT("Der Planet gehoert nicht mehr zu diesem Reich."),TEXT("The planet no longer belongs to this empire.")},
            {TEXT("Ungueltiger Autobau-Zustand."),TEXT("Invalid auto-build state.")},
            {TEXT("Autobau-Schwerpunkt ist in dieser Partie nicht verfuegbar."),TEXT("Auto-build focus is not available in this campaign.")},
            {TEXT("Ungueltiger Autobau-Schwerpunkt."),TEXT("Invalid auto-build focus.")},
            {TEXT("Unbekanntes oder inkompatibles Kolonieverwaltungsprofil."),TEXT("Unknown or incompatible colony management profile.")},
            {TEXT("Auftragslimit erreicht."),TEXT("Job limit reached.")},
            {TEXT("Die Werft gehört zu einer anderen Bauweise."),TEXT("The shipyard belongs to another construction style.")},
            {TEXT("Werft kann derzeit nicht gebaut werden."),TEXT("The shipyard cannot be built right now.")},
            // Header, selection and orders.
            {TEXT("Schiff"),TEXT("Ship")},
            {TEXT("Hülle %d/%d · Schirm %d/%d"),TEXT("Hull %d/%d · Shield %d/%d")},
            {TEXT("Hülle %d/%d · Schild %d/%d"),TEXT("Hull %d/%d · Shield %d/%d")},
            {TEXT("HÜLLE %d/%d"),TEXT("HULL %d/%d")},{TEXT("SCHILD %d/%d"),TEXT("SHIELD %d/%d")},
            {TEXT("%s FP/Spielmin"),TEXT("%s RP/game min")},
            {TEXT("Forschung: %s"),TEXT("Research: %s")},
            {TEXT("Ziel: %s"),TEXT("Goal: %s")},
            {TEXT("Warte auf Reichsdaten"),TEXT("Waiting for empire data")},
            {TEXT("Simulation läuft"),TEXT("Simulation running")},
            {TEXT("Planungsphase"),TEXT("Planning phase")},
            {TEXT("Die Zeit steht still. Plane Forschung, Bauaufträge und die ersten Flottenbewegungen in Ruhe. „Zeit starten“ setzt die Simulation fort."),TEXT("Time is standing still. Plan research, construction orders and your first fleet moves calmly. Start time resumes the simulation.")},
            {TEXT("Zeit starten"),TEXT("Start time")},
            {TEXT("Planung beenden und die Simulationszeit starten"),TEXT("Finish planning and start simulation time")},
            {TEXT("Leertaste: Pause/Fortsetzen"),TEXT("Space: pause/resume")},
            {TEXT("Simulation gestartet."),TEXT("Simulation started.")},
            {TEXT("Orbit-Zeitraffer: %d× (nur Darstellung, jede Bahn bleibt sichtbar%s)"),TEXT("Orbit time-lapse: %d× (display only, every orbit stays visible%s)")},
            {TEXT(", angehalten"),TEXT(", paused")},
            {TEXT("Astronomischer Kalender\n1 Spielsekunde entspricht %.2f Tagen\nTempo skaliert Forschung, Bau, Bewegung und Kampf gemeinsam.\n%s\n%s"),TEXT("Astronomical calendar\n1 game second equals %.2f days\nSpeed scales research, construction, movement and combat together.\n%s\n%s")},
            {TEXT("Bahn %d×"),TEXT("Orbit %d×")},
            {TEXT("Ergebnis"),TEXT("Result")},
            {TEXT("Orbitaler Zeitraffer 1× / 30× / 120×. Nur Darstellung – Simulation, Spielstand und Balance bleiben unverändert."),TEXT("Orbital time-lapse 1× / 30× / 120×. Display only – simulation, save and balance stay unchanged.")},
            {TEXT("Flotteninspektor öffnen"),TEXT("Open fleet inspector")},
            {TEXT("Bringe eine Arche in ein eigenes oder direkt benachbartes System."),TEXT("Bring an ark to an owned or directly adjacent system.")},
            {TEXT("Pro Flug höchstens drei Systemverbindungen."),TEXT("At most three system links per flight.")},
            {TEXT("Maximal 3 Systemverbindungen. Zwischenziel wählen."),TEXT("Destination is more than three system links away. Choose an intermediate stop.")},
            {TEXT("Neue Kolonien muessen in einem eigenen oder direkt benachbarten System liegen."),TEXT("New colonies must be in an owned or directly adjacent system.")},
            {TEXT("Neue Kolonien brauchen ein eigenes oder direkt benachbartes System."),TEXT("New colonies need an owned or directly adjacent system.")},
            {TEXT("Direktflug nach %s\nAnkunft in %d s · %d Schiffe"),TEXT("Direct flight to %s\nArrival in %d s · %d ships")},
            {TEXT("Flugziel %s · gesperrt"),TEXT("Destination %s · locked")},
            {TEXT("Flugziel %s · %d s"),TEXT("Destination %s · %d s")},
            {TEXT("%d / %d Schiffe ausgewählt"),TEXT("%d / %d ships selected")},
            {TEXT("Alle Kampfschiffe wählen"),TEXT("Select all battle ships")},
            {TEXT("Wählt alle eigenen einsatzfähigen Schiffe dieses Gefechts für gemeinsame Befehle."),TEXT("Select all your active ships in this battle for group orders.")},
            {TEXT("%d Schiffe ausgewählt · Befehle gelten für die Auswahl"),TEXT("%d ships selected · orders apply to the selection")},
            {TEXT("Distanzhalten erfordert ein einzelnes Schiff."),TEXT("Keep range requires a single ship.")},
            {TEXT("%d verschiedene Aufträge"),TEXT("%d different orders")},
            {TEXT("Gruppe belegen · unten 1–9 antippen"),TEXT("Assign group · tap 1–9 below")},
            {TEXT("Gruppe belegen"),TEXT("Assign group")},{TEXT("Zuweisung abbrechen"),TEXT("Cancel assignment")},
            {TEXT("Flotte %d · %d abrufen · Strg+%d zuweisen · Umschalt+Klick zuweisen"),TEXT("Fleet %d · recall %d · assign Ctrl+%d · assign Shift+click")},
            // Planet, fleet, shipyard and battle readouts.
            {TEXT("Schiff #%d"),TEXT("Ship #%d")},
            {TEXT("Angriffe · %d im Orbit · %d im Anflug"),TEXT("Attacks · %d in orbit · %d approaching")},
            {TEXT("Der Angriff beginnt im Zielorbit."),TEXT("The attack starts in the target orbit.")},
            {TEXT("%s\nSystemankunft in %s"),TEXT("%s\nSystem arrival in %s")},
            {TEXT("Nachladen · %s"),TEXT("Reloading · %s")},
            {TEXT("Einzelsalve bereit"),TEXT("Single salvo ready")},
            {TEXT("Landung bereit"),TEXT("Landing ready")},{TEXT("Verteidigung unbekannt"),TEXT("Defense unknown")},
            {TEXT("#%d · Landung · %s"),TEXT("#%d · Landing · %s")},
            {TEXT("Landung · "),TEXT("Landing · ")},
            {TEXT("\nLandekosten · %d Energie · %d Legierungen · %d %s"),TEXT("\nLanding cost · %d energy · %d alloys · %d %s")},
            {TEXT("Keine laufenden Aufträge"),TEXT("No active orders")},{TEXT("Werftauftrag"),TEXT("Shipyard order")},
            {TEXT("Wählen Sie einen Planeten auf der Galaxiekarte."),TEXT("Select a planet on the galaxy map.")},
            {TEXT("Gesteinswelt"),TEXT("Rock world")},{TEXT("Ozeanwelt"),TEXT("Ocean world")},{TEXT("Gasriese"),TEXT("Gas giant")},
            {TEXT("Zerstört"),TEXT("Destroyed")},{TEXT("Unbesiedelt"),TEXT("Uninhabited")},
            {TEXT("Umlaufbahn · Radius · Masse\nMittlere Dichte: %d kg/m³\nRotationsperiode: %lld s"),TEXT("Orbit · radius · mass\nMean density: %d kg/m³\nRotation period: %lld s")},
            {TEXT("Bevölkerung"),TEXT("Population")},{TEXT("Klima"),TEXT("Climate")},{TEXT("Verteidigung"),TEXT("Defense")},
            {TEXT("Unruhe"),TEXT("Unrest")},{TEXT("Umweltlast"),TEXT("Ecology")},{TEXT("Nahrung"),TEXT("Food")},{TEXT("Wasser"),TEXT("Water")},
            {TEXT("Kolonisieren"),TEXT("Colonize")},{TEXT("Bringe eine eigene Arche in dieses System."),TEXT("Bring your own ark into this system.")},
            {TEXT("Mit Schiff #%d kolonisieren"),TEXT("Colonize with ship #%d")},
            {TEXT("Basisbauzeit %s"),TEXT("Base build time %s")},{TEXT("Angebote %d–%d von %d"),TEXT("Offers %d–%d of %d")},
            {TEXT("Vorherige Angebote"),TEXT("Previous offers")},{TEXT("Weitere Angebote"),TEXT("More offers")},
            {TEXT("Werft & Schiffsentwürfe"),TEXT("Shipyard & ship designs")},
            {TEXT("Slots %d / %d · %d Module\nMasse %d / %d\nEnergie %d / %d\nHülle %d · Schild %d\n%s"),TEXT("Slots %d / %d · %d modules\nMass %d / %d\nEnergy %d / %d\nHull %d · Shield %d\n%s")},
            {TEXT("Schiffe wählen. Ziel auf der Karte rechtsklicken oder berühren und halten."),TEXT("Select ships. Right-click or touch and hold a target on the map.")},
            {TEXT("Eigene Schiffe"),TEXT("Own ships")},{TEXT("Gegnerische Ziele"),TEXT("Hostile targets")},
            {TEXT("%s · R%d"),TEXT("%s · R%d")},{TEXT("Flotte %d"),TEXT("Fleet %d")},
            {TEXT("%d zugewiesene Schiffe"),TEXT("%d assigned ships")},{TEXT("Noch keine Schiffe zugewiesen."),TEXT("No ships assigned yet.")},
            {TEXT("Ein eigenes Schiff auswählen."),TEXT("Select one of your ships.")},
            {TEXT("Gefecht öffnen"),TEXT("Open battle")},{TEXT("Gefecht automatisch auflösen"),TEXT("Auto-resolve battle")},
            {TEXT("Löst dieses Gefecht sofort mit denselben Kampfformeln auf. Bestätigung erforderlich."),TEXT("Resolves this battle immediately with the same combat formulas. Confirmation required.")},
            {TEXT("Orbit verteidigen"),TEXT("Defend orbit")},{TEXT("Orbit %d verteidigen"),TEXT("Defend orbit %d")},
            {TEXT("An diesem Standort keine unbesiedelte Welt."),TEXT("No uncolonized world at this location.")},
            {TEXT("Werft & Umrüstung"),TEXT("Shipyard & refit")},
            {TEXT("Noch kein Gefecht. Schicken Sie eine bewaffnete Flotte in ein gegnerisches System."),TEXT("No battle yet. Send an armed fleet into a hostile system.")},
            {TEXT("Zum Flottenkommando"),TEXT("Open fleet command")},
            {TEXT("ECHTZEITGEFECHT   /   #%d"),TEXT("REAL-TIME COMBAT   /   #%d")},
            {TEXT("Klick wählt · Rechtsklick: Angriff"),TEXT("Click selects · right-click: attack")},
            {TEXT("Schiff antippen · Ziel gedrückt halten"),TEXT("Tap ship · hold target")},
            {TEXT("Hülle und Schild des ausgewählten Schiffs. Ab 34 % Hülle wird der Zustand angeschlagen, ab 67 % wieder stabil; ein offline geschalteter Schild bleibt als kritisch markiert."),TEXT("Hull and shield of the selected ship. At 34 % hull or less the condition is damaged, at 67 % or more it is stable again; an offline shield stays marked critical.")},
            {TEXT("TAKTIKDUELL · %s"),TEXT("TACTICAL DUEL · %s")},{TEXT("TAKTIKDUELL · Ziel wählen"),TEXT("TACTICAL DUEL · Select target")},
            {TEXT("Ziel erfasst"),TEXT("Target acquired")},{TEXT("Zielsuche"),TEXT("Seeking target")},
            {TEXT("Außer Reichweite"),TEXT("Out of range")},{TEXT("Keine einsatzfähige Waffe"),TEXT("No usable weapon")},
            {TEXT("Letzter Feuerkontakt · #%d"),TEXT("Last target fired on · #%d")},
            {TEXT("GEGENSCHLAG · Deckung kontert den Vorstoß"),TEXT("COUNTER · cover counters the advance")},
            {TEXT("DURCHBRUCH · Vorstoß bricht die Linie"),TEXT("BREAKTHROUGH · advance breaks the line")},
            {TEXT("PATT · Kräfte binden sich"),TEXT("STALEMATE · forces pin each other")},
            {TEXT("DISTANZSPIEL · Reichweite gehalten"),TEXT("RANGE PLAY · distance kept")},
            {TEXT("TAKTIK UNKLAR"),TEXT("TACTIC UNCLEAR")},
            {TEXT("HALTEN"),TEXT("HOLD")},{TEXT("DURCHBRUCH"),TEXT("BREAKTHROUGH")},{TEXT("SCHIRM"),TEXT("SHIELD")},{TEXT("DISTANZ"),TEXT("KEEP RANGE")},
            {TEXT("Halten"),TEXT("Hold")},{TEXT("Durchbruch"),TEXT("Breakthrough")},{TEXT("Schirm"),TEXT("Shield")},
            // Tactic doctrine, meta and hint lines are built from FPaxTacticBalance()
            // in PaxCombatFeedbackScreen.cpp so their numbers cannot drift from the code constants.
            {TEXT("Hält am Feuerpunkt. Wenn kein Ziel mehr in Reichweite ist, rückt das Schiff zu einem neuen Feuerpunkt vor."),TEXT("Holds at the firing point. If no target remains in range, the ship advances to a new firing point.")},
            {TEXT("Rückt bis Waffenreichweite vor · hält Position"),TEXT("Advances to weapon range · holds position")},
            {TEXT("Rückzug"),TEXT("Retreat")},{TEXT("Hält Position"),TEXT("Holding position")},{TEXT("Manövriert"),TEXT("Maneuvering")},
            {TEXT("Hält Distanz"),TEXT("Keeping distance")},{TEXT("Greift an"),TEXT("Attacking")},{TEXT("Bereit"),TEXT("Available")},
            {TEXT("Waffen laden · %s"),TEXT("Weapons reloading · %s")},{TEXT("Waffen bereit"),TEXT("Weapons ready")},
            {TEXT("Rückzug · %.1f s"),TEXT("Retreat · %.1f s")},
            {TEXT("Unterwegs nach %s · %.1f s"),TEXT("En route to %s · %.1f s")},
            {TEXT("Gefecht · Ziel %s"),TEXT("Battle · target %s")},{TEXT("Gefecht · Zielsuche"),TEXT("Battle · seeking target")},
            {TEXT("%s · schützt %s"),TEXT("%s · protects %s")},
            {TEXT("Landung · %s · %.1f s"),TEXT("Landing · %s · %.1f s")},
            {TEXT("Verteidigt Orbit von %s"),TEXT("Defending orbit of %s")},{TEXT("Angriff auf %s"),TEXT("Attack on %s")},
            {TEXT("Orbitalangriff · %s"),TEXT("Orbital attack · %s")},{TEXT("Orbit · %s"),TEXT("Orbit · %s")},
            {TEXT("%s · Nachladen %.1f s"),TEXT("%s · Reloading %.1f s")},
            {TEXT("Angriffsanflug · %s"),TEXT("Attack approach · %s")},
            {TEXT("Position erreicht · %s"),TEXT("Position reached · %s")},{TEXT("Anflug · %s"),TEXT("Approach · %s")},
            {TEXT("Bereit in %s"),TEXT("Ready in %s")},{TEXT("Früherer Standort"),TEXT("Earlier location")},
            // Save slots, clock, pause reasons and options.
            {TEXT("Speicherplatz %d"),TEXT("Save slot %d")},
            {TEXT("Spielstand nicht lesbar"),TEXT("Save could not be read")},
            {TEXT("Kein lesbarer Spielstand in diesem Speicherplatz."),TEXT("No readable save in this slot.")},
            {TEXT("In einer LAN-Partie verwaltet der Host die Spielstände."),TEXT("In a LAN game the host manages the saves.")},
            {TEXT("Der Exportpfad ist leer."),TEXT("The export path is empty.")},
            {TEXT("Der Importpfad ist leer."),TEXT("The import path is empty.")},
            {TEXT("Das Exportziel darf nicht der Spielstand selbst sein."),TEXT("The export destination must not be the save file itself.")},
            {TEXT("Der Spielstand konnte nicht exportiert werden."),TEXT("The save could not be exported.")},
            {TEXT("Die Importdatei fehlt, ist beschädigt oder hat eine nicht unterstützte Größe."),TEXT("The import file is missing, damaged or has an unsupported size.")},
            {TEXT("Die Importdatei ist beschädigt oder hat ein nicht unterstütztes Format."),TEXT("The import file is damaged or has an unsupported format.")},
            {TEXT("Der importierte Spielstand konnte nicht geschrieben werden."),TEXT("The imported save could not be written.")},
            {TEXT("Sicherungen können nur in die manuellen Speicherplätze 1 bis 5 importiert werden."),TEXT("Backups can only be imported into manual save slots 1 to 5.")},
            {TEXT(" · %d Systeme · Seed %d"),TEXT(" · %d systems · seed %d")},
            {TEXT(" · Datei geändert %s UTC"),TEXT(" · file changed %s UTC")},
            {TEXT("Tag %llu · %02llu:%02llu"),TEXT("Day %llu · %02llu:%02llu")},
            {TEXT("Spielzeit %02llu:%02llu"),TEXT("Game time %02llu:%02llu")},
            {TEXT("Verbindung unterbrochen"),TEXT("Connection lost")},{TEXT("Kampagne beendet"),TEXT("Campaign ended")},
            {TEXT("LAN-Partie wird gestartet"),TEXT("LAN game is starting")},
            {TEXT("Menü geöffnet (lokal)"),TEXT("Menu open (local)")},{TEXT("Menü geöffnet"),TEXT("Menu open")},
            {TEXT("Manuell pausiert"),TEXT("Paused manually")},{TEXT("Vom Host pausiert"),TEXT("Paused by host")},{TEXT("Echtzeit"),TEXT("Real time")},
            {TEXT("Auflösung · %s"),TEXT("Resolution · %s")},{TEXT("Fenstermodus · %s"),TEXT("Window mode · %s")},
            {TEXT("Grafikqualität · %s"),TEXT("Graphics quality · %s")},{TEXT("Haptik-Stärke · %.0f %%"),TEXT("Haptic strength · %.0f %%")},
            {TEXT("Gesamt"),TEXT("Master")},{TEXT("Effekte & Atmosphäre"),TEXT("Effects & ambience")},
            {TEXT("Meldungen"),TEXT("Alerts")},{TEXT("Musik"),TEXT("Music")},{TEXT("Bericht"),TEXT("Report")},
            {TEXT("Der Host verwaltet lokale Spielstände."),TEXT("The host manages local saves.")},
            {TEXT("Dieser Speicherplatz ist leer."),TEXT("This save slot is empty.")},
            {TEXT("Der Spielstand kann nicht geladen werden."),TEXT("This save cannot be loaded.")},
            // Update, options, dialogs, feedback and HUD labels.
            {TEXT("%.1f von %.1f MB geladen"),TEXT("%.1f of %.1f MB loaded")},
            {TEXT("NACH UPDATES SUCHEN"),TEXT("CHECK FOR UPDATES")},
            {TEXT("DOWNLOAD ABBRECHEN"),TEXT("CANCEL DOWNLOAD")},
            {TEXT("Download abbrechen"),TEXT("Cancel download")},
            {TEXT("UPDATE JETZT INSTALLIEREN"),TEXT("INSTALL UPDATE NOW")},
            {TEXT("Update jetzt installieren"),TEXT("Install update now")},
            {TEXT("UPDATE WIRD VORBEREITET …"),TEXT("PREPARING UPDATE …")},
            {TEXT("Update wird vorbereitet …"),TEXT("Preparing update …")},
            {TEXT("ANDROID-INSTALLER ERNEUT ÖFFNEN"),TEXT("REOPEN ANDROID INSTALLER")},
            {TEXT("Android-Installer erneut öffnen"),TEXT("Reopen Android installer")},
            {TEXT("NEUE VERSION STARTET …"),TEXT("NEW VERSION IS STARTING …")},
            {TEXT("INSTALLATION ERNEUT VERSUCHEN"),TEXT("RETRY INSTALLATION")},
            {TEXT("Installation erneut versuchen"),TEXT("Retry installation")},
            {TEXT("DOWNLOAD ERNEUT VERSUCHEN"),TEXT("RETRY DOWNLOAD")},
            {TEXT("Download erneut versuchen"),TEXT("Retry download")},{TEXT("ERNEUT SUCHEN"),TEXT("SEARCH AGAIN")},
            {TEXT("Erneut suchen"),TEXT("Check again")},
            {TEXT("UPDATE HERUNTERLADEN"),TEXT("DOWNLOAD UPDATE")},
            {TEXT("Suche nach Updates …"),TEXT("Searching for updates …")},
            {TEXT("Version %s ist aktuell."),TEXT("Version %s is up to date.")},
            {TEXT("Version %s ist verfügbar."),TEXT("Version %s is available.")},
            {TEXT("Update wird geladen … %d %%"),TEXT("Loading update … %d %%")},
            {TEXT("Update %s ist geprüft und bereit zur Installation."),TEXT("Update %s is verified and ready to install.")},
            {TEXT("Update wird geprüft und an Android übergeben …"),TEXT("Verifying update and handing it to Android …")},
            {TEXT("Update wird entpackt und geprüft …"),TEXT("Unpacking and verifying update …")},
            {TEXT("Android-Installer geöffnet. Bestätige die Installation im Systemdialog."),TEXT("Android installer opened. Confirm the installation in the system dialog.")},
            {TEXT("Neue Version startet …"),TEXT("New version is starting …")},
            {TEXT(" · Energie / Legierungen / %s / %s"),TEXT(" · Energy / Alloys / %s / %s")},
            {TEXT("Seed %s · %d Systeme · %s"),TEXT("Seed %s · %d systems · %s")},
            {TEXT("Grundausstattung"),TEXT("Standard equipment")},{TEXT("Erforscht: %s"),TEXT("Researched: %s")},{TEXT("Benötigt: %s"),TEXT("Requires: %s")},
            {TEXT("%s verbleibend"),TEXT("%s remaining")},{TEXT("Unbekannt"),TEXT("Unknown")},{TEXT("%s · Stufe %d"),TEXT("%s · Level %d")},
            {TEXT("%s kolonisieren"),TEXT("Colonize %s")},
            {TEXT("Deckung aktiv"),TEXT("Cover active")},{TEXT("Anschließen"),TEXT("Attach")},{TEXT("Vorstoß"),TEXT("Advance")},
            {TEXT("RÜCKZUG"),TEXT("RETREAT")},{TEXT("SCHILD OFFLINE"),TEXT("SHIELD OFFLINE")},{TEXT("KRITISCH"),TEXT("CRITICAL")},
            {TEXT("ANGESCHLAGEN"),TEXT("DAMAGED")},{TEXT("SCHILD LEER"),TEXT("SHIELD EMPTY")},{TEXT("STABIL"),TEXT("STABLE")},
            {TEXT("TAKTISCHE DOKTRIN"),TEXT("TACTICAL DOCTRINE")},{TEXT("Gefechtsprotokoll"),TEXT("Battle log")},
            {TEXT("Geleit lösen"),TEXT("Release escort")},{TEXT("Hebt den Geleitbefehl für dieses Schiff auf."),TEXT("Releases the escort order for this ship.")},
            {TEXT("Hält die aktuelle Position und feuert auf Ziele in Waffenreichweite."),TEXT("Holds the current position and fires at targets within weapon range.")},
            {TEXT("Rückzug läuft"),TEXT("Retreat in progress")},{TEXT("Auto-Auflösung"),TEXT("Auto-resolve")},{TEXT("Zur Galaxie"),TEXT("To galaxy")},
            {TEXT("Geleit geben"),TEXT("Assign escort")},{TEXT("Das ausgewählte Schiff folgt diesem Verbündeten und deckt ihn mit seiner Punktverteidigung."),TEXT("The selected ship follows this ally and covers them with point defense.")},
            {TEXT("Orbitalangriff"),TEXT("Orbital attack")},{TEXT("Eine Kriegserklärung schaltet den Angriff frei."),TEXT("A declaration of war unlocks the attack.")},
            {TEXT("Krieg erklären"),TEXT("Declare war")},{TEXT("Orbit anfliegen"),TEXT("Approach orbit")},
            {TEXT("Belagern"),TEXT("Besiege")},{TEXT("Einzelsalve"),TEXT("Single salvo")},{TEXT("Landen"),TEXT("Land")},{TEXT("Angriff stoppen"),TEXT("Stop attack")},
            {TEXT("Bauaufträge"),TEXT("Construction orders")},{TEXT("Anlagen"),TEXT("Facilities")},{TEXT("Ausbau"),TEXT("Construction")},
            {TEXT("Kolonie-Autobau: AN"),TEXT("Colony auto-build: ON")},{TEXT("Kolonie-Autobau: AUS"),TEXT("Colony auto-build: OFF")},
            {TEXT("Autobau ist eingeschaltet."),TEXT("Auto-build is on.")},{TEXT("Autobau ist ausgeschaltet."),TEXT("Auto-build is off.")},
            {TEXT("Autobau-Schwerpunkt"),TEXT("Auto-build focus")},{TEXT("Ausgewogen"),TEXT("Balanced")},{TEXT("Industrie"),TEXT("Industry")},{TEXT("Wohnen"),TEXT("Housing")},
            {TEXT("Autobau-Schwerpunkt: %s"),TEXT("Auto-build focus: %s")},
            {TEXT("Auftrag stornieren"),TEXT("Cancel order")},{TEXT("Warteschlange"),TEXT("Queue")},
            {TEXT("Erstattung: %d Energie · %d Legierungen · %d Credits"),TEXT("Refund: %d energy · %d alloys · %d credits")},
            {TEXT("Keine Gebäude."),TEXT("No buildings.")},{TEXT("In dieser Werft Schiffe bauen"),TEXT("Build ships at this shipyard")},
            {TEXT("Gesperrte Angebote ausblenden"),TEXT("Hide locked offers")},{TEXT("Gesperrte Angebote zeigen"),TEXT("Show locked offers")},
            {TEXT("Keine erforschten Bauangebote in diesem Bereich. Forschung öffnen oder gesperrte Angebote einblenden."),TEXT("No researched build options in this area. Open research or show locked offers.")},
            {TEXT("Kolonisierung"),TEXT("Colonization")},{TEXT("Flottenkommando"),TEXT("Fleet command")},
            {TEXT("Startauswahl bearbeiten"),TEXT("Edit start setup")},{TEXT("Kampagne hosten"),TEXT("Host campaign")},{TEXT("Beitreten"),TEXT("Join")},
            {TEXT("Adresse des Hosts, optional mit Port (z. B. 192.168.0.10:7777)."),TEXT("Host address, optionally with port (e.g. 192.168.0.10:7777).")},
            {TEXT("Hostadresse"),TEXT("Host address")},{TEXT("Verbinden"),TEXT("Connect")},
            {TEXT("Keine Netzwerkverwaltung verfügbar."),TEXT("No network management available.")},{TEXT("Keine Kampagnenverwaltung verfügbar."),TEXT("No campaign management available.")},
            {TEXT("Die unter Neues Spiel gewählte Spezies und Galaxie werden verwendet."),TEXT("The species and galaxy selected under New Game are used.")},
            {TEXT("Zwei Spieler · der Host verwaltet die Kampagne und prüft alle Befehle."),TEXT("Two players · the host manages the campaign and verifies all orders.")},
            {TEXT("Audio, Oberfläche, Gefechtsfeedback und Ereignispause wirken sofort. Anzeigeänderungen übernimmst du unten."),TEXT("Audio, interface, combat feedback and event pause apply immediately. Display changes are applied below.")},
            {TEXT("Markierte Ereignisse pausieren."),TEXT("Pause on marked events.")},
            {TEXT("Shake, Hitstop und Pad-Puls; Audio und Zahlen bleiben sichtbar."),TEXT("Shake, hit stop and pad pulse; audio and numbers stay visible.")},
            {TEXT("Zum nächsten Pegel wechseln. Aus, −36, −24, −18, −12, −6 oder 0 dB."),TEXT("Switch to the next level. Off, −36, −24, −18, −12, −6 or 0 dB.")},
            {TEXT("Koralle · Violett · Gold"),TEXT("Coral · Violet · Gold")},{TEXT("Cyan · Violett · Eis"),TEXT("Cyan · Violet · Ice")},
            {TEXT("Die Ereignispause stellt der Host ein."),TEXT("The host controls event pause.")},{TEXT("Ereignispause an"),TEXT("Event pause on")},{TEXT("Ereignispause aus"),TEXT("Event pause off")},
            {TEXT("Wähle die Basis und passe ihre Merkmale an."),TEXT("Choose the base and adjust its traits.")},
            {TEXT("Spiel beenden"),TEXT("Quit game")},{TEXT("Gefecht auflösen"),TEXT("Resolve battle")},{TEXT("Überschreiben"),TEXT("Overwrite")},
            {TEXT("LAN-Partie hosten"),TEXT("Host LAN game")},{TEXT("Abbrechen"),TEXT("Cancel")},{TEXT("Bestätigen"),TEXT("Confirm")},
            {TEXT("Neue Kampagne gestartet."),TEXT("New campaign started.")},{TEXT("Kampagne geladen."),TEXT("Campaign loaded.")},
            {TEXT("Befehl an den Host gesendet · warte auf Bestätigung."),TEXT("Order sent to host · waiting for confirmation.")},
            {TEXT("Befehl angenommen."),TEXT("Order accepted.")},{TEXT("Keine Kampagne gebunden."),TEXT("No campaign bound.")},
            {TEXT("Entwurf an den Host gesendet · warte auf Bestätigung."),TEXT("Design sent to host · waiting for confirmation.")},
            {TEXT("Entwurfsrevision gespeichert."),TEXT("Design revision saved.")},
            {TEXT("Flottenroute fortgesetzt."),TEXT("Fleet route resumed.")},{TEXT("Flottenroute abgebrochen."),TEXT("Fleet route cancelled.")},
            {TEXT("Anzeigeeinstellungen angewendet."),TEXT("Display settings applied.")},
            {TEXT("Der Seed muss eine gültige ganze Zahl sein."),TEXT("The seed must be a valid integer.")},
            {TEXT("Eine neue Kampagne beginnen? Der aktuelle Zustand wird ersetzt. Speichere die laufende Partie vorher, wenn du sie behalten möchtest."),TEXT("Start a new campaign? The current state will be replaced. Save the running game first if you want to keep it.")},
            {TEXT("Diesen Spielstand laden und die laufende Kampagne ersetzen?"),TEXT("Load this save and replace the running campaign?")},
            {TEXT("Spielstand in Slot %d überschreiben?"),TEXT("Overwrite save in slot %d?")},
            {TEXT("Kampagne in Slot %d gespeichert."),TEXT("Campaign saved in slot %d.")},
            {TEXT("Gefecht in %s automatisch auflösen? Die Schlacht wird sofort mit denselben Kampfformeln berechnet; die Ansicht wechselt nicht in den taktischen Modus."),TEXT("Auto-resolve the battle in %s? The battle is calculated immediately with the same combat formulas; the view does not switch to tactical mode.")},
            {TEXT("Gefecht #%d automatisch aufgelöst: %s Bericht im Ereignisstreifen."),TEXT("Battle #%d auto-resolved: %s Report in the event rail.")},
            {TEXT("abgeschlossen."),TEXT("completed.")},{TEXT("Sieg."),TEXT("Victory.")},{TEXT("Niederlage."),TEXT("Defeat.")},{TEXT("Unentschieden."),TEXT("Draw.")},
            {TEXT("Sieg"),TEXT("Victory")},{TEXT("Niederlage"),TEXT("Defeat")},{TEXT("Unentschieden"),TEXT("Draw")},
            {TEXT("Die vorherige Arbeitsfassung ist gesichert. Aktuelle Kopie bei Bedarf speichern und zuerst die vorherige Arbeitsfassung wiederherstellen."),TEXT("The previous working draft is saved. Save the current copy if needed and restore the previous working draft first.")},
            {TEXT("Für diesen Rumpf fehlt ein passender erforschter Kern. Der bisherige Entwurf bleibt erhalten."),TEXT("A matching researched core is missing for this hull. The previous draft is kept.")},
            {TEXT("Dieses Gebäude gehört zum Forschungsweg einer anderen Rasse."),TEXT("This building belongs to another species' research path.")},
            {TEXT("Für dieses Bauangebot zuerst eine eigene Kolonie wählen."),TEXT("Select one of your colonies first for this build option.")},
            {TEXT("Dieser Rumpf gehört zum Forschungsweg einer anderen Rasse."),TEXT("This hull belongs to another species' research path.")},
            {TEXT("Entwurf bleibt erhalten: %s"),TEXT("Design kept: %s")},
            // Event rail, feedback actions and battle-end reasons.
            {TEXT("Forschung abgeschlossen"),TEXT("Research completed")},{TEXT("Ausbau fertig"),TEXT("Construction complete")},
            {TEXT("Schiff einsatzbereit"),TEXT("Ship ready")},{TEXT("Umrüstung abgeschlossen"),TEXT("Refit complete")},
            {TEXT("Kolonie gegründet"),TEXT("Colony founded")},{TEXT("Flotte angekommen"),TEXT("Fleet arrived")},
            {TEXT("Gefecht begonnen"),TEXT("Battle started")},{TEXT("Gefechtsbericht bereit"),TEXT("Battle report ready")},
            {TEXT("Schiff verloren"),TEXT("Ship lost")},{TEXT("Kommandoschiff verloren"),TEXT("Command ship lost")},{TEXT("Neues Ereignis"),TEXT("New event")},
            {TEXT("Neubau"),TEXT("New build")},{TEXT("Umrüstung"),TEXT("Refit")},{TEXT("Kolonie"),TEXT("Colony")},{TEXT("Ankunft"),TEXT("Arrival")},
            {TEXT("Verlust"),TEXT("Loss")},{TEXT("Flaggschiffverlust"),TEXT("Flagship lost")},{TEXT("Ereignis"),TEXT("Event")},
            {TEXT("Gegenseite ausgeschaltet"),TEXT("Opposing side eliminated")},{TEXT("Eine Seite ausgeschaltet"),TEXT("One side eliminated")},{TEXT("Gegenseitige Vernichtung"),TEXT("Mutual destruction")},
            {TEXT("Diplomatisches Ende"),TEXT("Diplomatic ending")},{TEXT("Übernahme"),TEXT("Capture")},{TEXT("Nicht aufgezeichnet"),TEXT("Not recorded")},
            {TEXT("Ort ansehen"),TEXT("View location")},{TEXT("Freischaltung ansehen"),TEXT("View unlock")},
            {TEXT("Standort öffnen"),TEXT("Open location")},{TEXT("System ansehen"),TEXT("View system")},
            {TEXT("Schiff auswählen"),TEXT("Select ship")},{TEXT("Kolonie öffnen"),TEXT("Open colony")},
            {TEXT("Zum Gefecht"),TEXT("Open battle")},{TEXT("Bericht öffnen"),TEXT("Open report")},
            {TEXT("Ort nicht aufgezeichnet"),TEXT("Location not recorded")},{TEXT("Unbekannter Ort"),TEXT("Unknown location")},
            {TEXT("Weitere · %d/%d"),TEXT("More · %d/%d")},{TEXT("Ausblenden"),TEXT("Hide")},
            // Order feedback and selection messages.
            {TEXT("System ausgewählt · Doppelklick oder F fokussiert"),TEXT("System selected · double-click or F focuses")},
            {TEXT("%s ausgewählt · Doppelklick oder F fokussiert"),TEXT("%s selected · double-click or F focuses")},
            {TEXT("Ziel halten für Befehl"),TEXT("Hold target to issue order")},
            {TEXT("Route: einen Stern der Galaxiekarte anwählen."),TEXT("Route: select a star on the galaxy map.")},
            {TEXT("Auswahlgrenze: 64 Schiffe pro Gruppenbefehl."),TEXT("Selection limit: 64 ships per group order.")},
            {TEXT("Wähle zuerst eigene Schiffe mit A."),TEXT("Select your own ships with A first.")},
            {TEXT("Zuerst eigene Schiffe antippen."),TEXT("Tap your own ships first.")},
            {TEXT("Zuerst eigene Schiffe mit LMB oder Auswahlrahmen wählen."),TEXT("Select your own ships with LMB or a selection frame first.")},
            {TEXT("Wähle ein eigenes Schiff in diesem Gefecht."),TEXT("Select one of your ships in this battle.")},
            {TEXT("Kein gültiger Schnitt mit der Bewegungsebene."),TEXT("No valid intersection with the movement plane.")},
            {TEXT("Kein System für dieses Bewegungsziel."),TEXT("No system for this movement destination.")},
            {TEXT("Kein gültiger Punkt in der aktuellen Systemprojektion."),TEXT("No valid point in the current system projection.")},
            {TEXT("Befehl gesendet · wartet auf Host."),TEXT("Order sent · waiting for host.")},
            {TEXT("Befehl für %d Schiffe angenommen."),TEXT("Order accepted for %d ships.")},
            {TEXT("Kurs auf %s · %d Schiffe"),TEXT("Course set to %s · %d ships")},
            {TEXT("Flottenrouten sind in diesem Kampagnenprofil nicht verfügbar."),TEXT("Fleet routes are not available in this campaign profile.")},
            {TEXT("Flottenrouten werden auf der Galaxiekarte geplant."),TEXT("Fleet routes are planned on the galaxy map.")},
            {TEXT("Für Etappen zuerst zur Galaxieübersicht wechseln."),TEXT("Switch to the galaxy overview first for waypoints.")},
            {TEXT("Zuerst eine komplette Flotte über ihren Flottenplatz auswählen."),TEXT("Select a complete fleet via its fleet slot first.")},
            {TEXT("Die Flotte muss vollständig, unversehrt und im Orbit versammelt sein."),TEXT("The fleet must be complete, undamaged and gathered in orbit.")},
            {TEXT("Route planen: Sterne anklicken · Rechtsklick startet · Esc verwirft."),TEXT("Plan route: click stars · right-click starts · Esc discards.")},
            {TEXT("Routenplanung verworfen."),TEXT("Route planning discarded.")},
            {TEXT("Höchstens %d Etappen pro Route."),TEXT("At most %d waypoints per route.")},
            {TEXT("Diese Etappe liegt außerhalb der aktuellen Sprungweite."),TEXT("This waypoint is outside the current jump range.")},
            {TEXT("Etappe %d · %s"),TEXT("Waypoint %d · %s")},{TEXT("Mindestens zwei Etappen planen."),TEXT("Plan at least two waypoints.")},
            {TEXT(" · Pause: Treibstoff"),TEXT(" · Pause: fuel")},{TEXT(" · Pause: Feindkontakt"),TEXT(" · Pause: enemy contact")},
            {TEXT(" · Pause: unterbrochen"),TEXT(" · Pause: interrupted")},{TEXT(" · Pause: blockiert"),TEXT(" · Pause: blocked")},
            {TEXT("Route gestartet · %d Etappen · Pause nach Etappe %d%s"),TEXT("Route started · %d waypoints · pause after waypoint %d%s")},
            {TEXT("Route gestartet · %d Etappen · %d s"),TEXT("Route started · %d waypoints · %d s")},
            {TEXT("Warte auf den Host."),TEXT("Waiting for the host.")},
            {TEXT("Flotte %d ist noch nicht belegt. Mit Strg+%d zuweisen."),TEXT("Fleet %d is not assigned yet. Assign it with Ctrl+%d.")},
            {TEXT("Flotte %d · %d Schiffe ausgewählt."),TEXT("Fleet %d · %d ships selected.")},
            {TEXT("Zuerst eigene Schiffe auswählen, dann einer Flotte zuweisen."),TEXT("Select your own ships first, then assign them to a fleet.")},
            {TEXT("Flotte %d zugewiesen · %d Schiffe."),TEXT("Fleet %d assigned · %d ships.")},
            {TEXT("Diese KI hat noch keine Grenze zu einem feindlichen Reich."),TEXT("This AI has no border with a hostile empire yet.")},
            {TEXT("Grenzlage: %s bereitet einen Vorstoß gegen %s vor."),TEXT("Border situation: %s is preparing an advance against %s.")},
            {TEXT("Befehl erteilt."),TEXT("Order issued.")},{TEXT("Manöverziel erteilt."),TEXT("Maneuver target set.")},
            {TEXT("Hafenvertrag geschlossen."),TEXT("Port contract signed.")},{TEXT("Evakuierung gestartet."),TEXT("Evacuation started.")},
            {TEXT("Fundanalyse gestartet."),TEXT("Salvage analysis started.")},{TEXT("Rohstoffe geborgen."),TEXT("Resources salvaged.")},
            {TEXT("Erste Forschung: Vorschlag wählen; rechts Details prüfen, ggf. scrollen und starten."),TEXT("First research: select a suggestion; review details on the right, scroll if needed, and start it.")},
            {TEXT("Wirtschaft, Flotte oder Kolonie vergleichen."),TEXT("Compare economy, fleet or colony.")},
            {TEXT("Wirtschaft · +10 % Bergbauertrag"),TEXT("Economy · +10% mining yield")},
            {TEXT("Flotte · +5 Pkt. Trefferchance"),TEXT("Fleet · +5 accuracy points")},
            {TEXT("Kolonie · +20 % Wachstum"),TEXT("Colony · +20% growth")},
            {TEXT("Organisch · Nahrung & Wachstum"),TEXT("Organic · food & growth")},
            {TEXT("Kristallin · Planetenschutz"),TEXT("Crystalline · planetary protection")},
            {TEXT("Terranisch · Produktion & Bauzeit"),TEXT("Terran · production & build time")},
            {TEXT("Sporenkultur"),TEXT("Spore culture")},{TEXT("Kristallgitter"),TEXT("Crystal lattice")},{TEXT("Normteile"),TEXT("Standard parts")},
            {TEXT("Tagebau"),TEXT("Open-pit mining")},{TEXT("Zielcomputer"),TEXT("Targeting computer")},{TEXT("Wasseraufbereitung"),TEXT("Water treatment")},
            {TEXT("%s · %d FP"),TEXT("%s · %d RP")},
            {TEXT("Projekt ansehen; die Forschung startet erst nach deiner Bestätigung."),TEXT("View the project; research starts only when you confirm it.")},
            {TEXT("Bergungssignal · %s"),TEXT("Salvage signal · %s")},
            {TEXT("Schiff zum Fund schicken; Lage prüfen."),TEXT("Send a ship to the site; check the situation.")},
            {TEXT("Schiff bereit: System öffnen und Bergung wählen."),TEXT("Ship ready: open the system and choose a salvage option.")},
            {TEXT("Unerkundet: Schiff zum Signal schicken."),TEXT("Unexplored: send a ship to the signal.")},
            {TEXT("Sofort %d Energie / %d Leg. / %d %s ODER +%d FP/Min · 3 Min. Spielzeit."),TEXT("Now: %d energy / %d alloys / %d %s OR +%d RP/min · 3 min. game time.")},
            {TEXT("Nur eine der beiden Optionen ist möglich."),TEXT("Only one of the two options can be chosen.")},
            {TEXT("Trümmerfeld"),TEXT("Debris field")},{TEXT("Sofort bergen"),TEXT("Salvage now")},{TEXT("Fund analysieren"),TEXT("Analyze find")},
            {TEXT("Bekannten Fundort auf der Galaxiekarte öffnen"),TEXT("Show the reported site on the galaxy map")},
            {TEXT("Energie, Legierungen und %s sofort sichern."),TEXT("Recover energy, alloys and %s immediately.")},
            {TEXT("Verstärkt ein aktives Forschungsprojekt. Die Dauer läuft ab dem Auftrag."),TEXT("Boosts active research. The timer starts as soon as the order is given.")},
            {TEXT("Analyse läuft · "),TEXT("Analysis active · ")},{TEXT("#%d · %s bereit"),TEXT("#%d · %s ready")},
            {TEXT("Bonus läuft sofort und wirkt nur bei laufender Forschung."),TEXT("The bonus starts immediately and only helps while research is running.")},
            {TEXT("Keine Forschung aktiv: Die Bonuszeit läuft trotzdem sofort."),TEXT("No research is running: the bonus time still starts immediately.")},
            {TEXT("+%d FP/Min · %lld:%02lld Spielzeit"),TEXT("+%d RP/min · %lld:%02lld game time")},
            {TEXT("Ein eigenes, einsatzbereites Schiff in dieses System bringen."),TEXT("Bring an operational ship of your own to this system.")},
            {TEXT("Entdeckungssignal"),TEXT("Discovery signal")},{TEXT("Entdeckungssignal · %s"),TEXT("Discovery signal · %s")},
            {TEXT("Entdeckungssignal auf der Galaxiekarte öffnen"),TEXT("Show the discovery signal on the galaxy map")},
            {TEXT("Schiff bereit: Ziel öffnen und Entscheidung wählen."),TEXT("Ship ready: open the target and choose a decision.")},
            {TEXT("Ziel aufgedeckt: Schiff in Sensorreichweite bringen."),TEXT("Target uncovered: bring a ship into sensor range.")},
            {TEXT("Signal empfangen: Schiff in Sensorreichweite bringen."),TEXT("Signal received: bring a ship into sensor range.")},
            {TEXT("Sofort %d Energie / %d Leg. / %d %s ODER dauerhafte Sensordaten."),TEXT("Now: %d energy / %d alloys / %d %s OR permanent sensor data.")},
            {TEXT("Schiff zum Signal schicken"),TEXT("Send ship to signal")},
            {TEXT("Setzt Kurs auf das Entdeckungssignal im Zielsystem."),TEXT("Sets course to the discovery signal in the target system.")},
            {TEXT("Sensordaten: Alle Schiffe im Zielsystem dauerhaft aufklären."),TEXT("Sensor data: permanently reveal all ships in the target system.")},
            {TEXT("Material sichern"),TEXT("Secure material")},{TEXT("Sensordaten sichern"),TEXT("Secure sensor data")},
            {TEXT("Sensordaten liefern dauerhaft Aufklärung über alle Schiffe im Zielsystem."),TEXT("Sensor data permanently reveals all ships in the target system.")},
            {TEXT("Signal empfangen · Schiff in Sensorreichweite bringen."),TEXT("Signal received · bring a ship into sensor range.")},
            {TEXT("Signal empfangen · kein einsatzbereites Schiff verfügbar."),TEXT("Signal received · no operational ship available.")},
            {TEXT("Schiff im Zielsystem, aber außerhalb der Sensorreichweite."),TEXT("Ship in the target system, but outside sensor range.")},
            {TEXT("Kein einsatzbereites Schiff kann das Signal erreichen."),TEXT("No operational ship can reach the signal.")},
            {TEXT("#%d · %s · Kurs auf das Signal setzen."),TEXT("#%d · %s · set course for the signal.")},
            {TEXT("#%d · %s · im System, außerhalb der Sensorreichweite."),TEXT("#%d · %s · in the system, outside sensor range.")},
            {TEXT("Ein eigenes, einsatzbereites Schiff in Sensorreichweite bringen."),TEXT("Bring an operational ship of your own into sensor range.")},
            {TEXT("Entscheidung getroffen: Material gesichert."),TEXT("Decision made: material secured.")},
            {TEXT("Entscheidung getroffen: Sensordaten dauerhaft aktiv."),TEXT("Decision made: sensor data permanently active.")},
            {TEXT("Dieses Entdeckungsziel wurde bereits von einem anderen Reich gelöst."),TEXT("Another empire has already resolved this discovery target.")},
            {TEXT("Schiff zum Entdeckungssignal geschickt."),TEXT("Ship sent to the discovery signal.")},
            {TEXT("Sensordaten gesichert."),TEXT("Sensor data secured.")},{TEXT("Material gesichert."),TEXT("Material secured.")},
            {TEXT("Entdeckungsziel entdeckt"),TEXT("Discovery target found")},{TEXT("Entdeckungsziel entschieden"),TEXT("Discovery target resolved")},

            // Empire, route, frontier, free port, outcome and gamepad panels.
            {TEXT("Merkmalspunkte · %d / %d"),TEXT("Trait points · %d / %d")},
            {TEXT("Flaggschiff · +%d %% Feuerkraft"),TEXT("Flagship · +%d %% firepower")},
            {TEXT("Grenzlage"),TEXT("Border situation")},
            {TEXT("Die KI entscheidet über Aufklärung, Grenzverband und Angriff. Die Anzeige kommt direkt aus ihren Schiffen und Kolonien."),TEXT("The AI decides on scouting, border fleet and attack. The display comes directly from its ships and colonies.")},
            {TEXT("Grenzlage auf der Karte"),TEXT("Border situation on map")},
            {TEXT("Wechselt zur Galaxiekarte und markiert Grenzsystem und Angriffsziel."),TEXT("Switches to the galaxy map and marks the border system and attack target.")},
            {TEXT("Strategische Fähigkeiten"),TEXT("Strategic abilities")},
            {TEXT("Aufklärung"),TEXT("Scouting")},
            {TEXT("Grenzverband sammelt sich"),TEXT("Border fleet is massing")},
            {TEXT("Angriff"),TEXT("Attack")},
            {TEXT("Beobachtet"),TEXT("Observed")},
            {TEXT(" · angriffsbereit"),TEXT(" · ready to attack")},
            {TEXT("verfügbar"),TEXT("available")},
            {TEXT("wird ersetzt"),TEXT("being replaced")},
            {TEXT("keine"),TEXT("none")},
            {TEXT("Schiff %d"),TEXT("Ship %d")},
            {TEXT("aktiv"),TEXT("active")},
            {TEXT("Grenzsystem %s · Ziel %s\nAufklärung %d Sprünge · Grenzverband %d · Stärke %d:%d\nArche %s · Geleitschutz %s · Heimwache %s"),TEXT("Border system %s · target %s\nScouting %d jumps · border fleet %d · strength %d:%d\nArk %s · escort %s · home guard %s")},
            {TEXT(" · Heimatschutz aktiv"),TEXT(" · Home guard active")},
            {TEXT("Diplomatie, Aufklärung und strategische Fähigkeiten. Forschung, Ziel und Ressourcen bestimmen die verfügbaren Befehle."),TEXT("Diplomacy, scouting and strategic abilities. Research, target and resources determine the available orders.")},
            {TEXT("Geschätzte Einnahmen und Ausgaben pro Spielminute."),TEXT("Estimated income and expenses per game minute.")},
            {TEXT("Energie: %s / Min"),TEXT("Energy: %s / min")},
            {TEXT("Legierungen: %s / Min"),TEXT("Alloys: %s / min")},
            {TEXT("Credits Einnahmen: +%lld / Min"),TEXT("Credits income: +%lld / min")},
            {TEXT("Credits Instandhaltung: -%lld / Min"),TEXT("Credits maintenance: -%lld / min")},
            {TEXT("Credits Schiffunterhalt: -%lld / Min"),TEXT("Credits ship upkeep: -%lld / min")},
            {TEXT("Credits Forschungsbudget: -%lld / Min"),TEXT("Credits research budget: -%lld / min")},
            {TEXT("Credits Netto: %s / Min"),TEXT("Credits net: %s / min")},
            {TEXT("Forschungspunkte: %s / Min"),TEXT("Research points: %s / min")},
            {TEXT("Diplomatie"),TEXT("Diplomacy")},
            {TEXT("Krieg"),TEXT("War")},
            {TEXT("Kontakt"),TEXT("Contact")},
            {TEXT("Handelsvertrag"),TEXT("Trade agreement")},
            {TEXT("Bündnis"),TEXT("Alliance")},
            {TEXT("Föderation"),TEXT("Federation")},
            {TEXT("%s · Beziehung: %d / 100 · %s"),TEXT("%s · Relation: %d / 100 · %s")},
            {TEXT("Letzte Änderung: %s"),TEXT("Last change: %s")},
            {TEXT("%s · %s"),TEXT("%s · %s")},
            {TEXT("%s angenommen"),TEXT("%s accepted")},
            {TEXT("%s abgelehnt (nötig %d)"),TEXT("%s declined (needs %d)")},
            {TEXT("Noch keine diplomatische Änderung."),TEXT("No diplomacy change yet.")},
            {TEXT("Geschenk überbracht"),TEXT("Gift delivered")},
            {TEXT("Handel abgeschlossen"),TEXT("Trade completed")},
            {TEXT("Technologie geteilt"),TEXT("Technology shared")},
            {TEXT("Krieg erklärt"),TEXT("War declared")},
            {TEXT("Angebot angenommen"),TEXT("Offer accepted")},
            {TEXT("Feste Regeln: Kontakt ab %d, Handelsvertrag ab %d, Bündnis ab %d, Föderation ab %d. Ablehnung %s, Krieg %s."),TEXT("Fixed rules: Contact from %d, Trade agreement from %d, Alliance from %d, Federation from %d. Decline %s, war %s.")},
            {TEXT("%s anbieten (ab %d)"),TEXT("Offer %s (from %d)")},
            {TEXT("Geschenk senden (+%d · %d Einfluss)"),TEXT("Send gift (+%d · %d influence)")},
            {TEXT("Krieg erklären (%s)"),TEXT("Declare war (%s)")},
            {TEXT("Offenes Angebot von %s: %s · läuft in %d s ab."),TEXT("Open offer from %s: %s · expires in %d s.")},
            {TEXT("Angebot annehmen"),TEXT("Accept offer")},
            {TEXT("Beziehung zu %s: %d / 100 · %s · %s"),TEXT("Relation with %s: %d / 100 · %s · %s")},
            {TEXT("Benötigt Forschung: %s (Stufe %d)."),TEXT("Requires research: %s (level %d).")},
            {TEXT("Zuerst das passende Ziel wählen. Der angezeigte Sperrgrund kommt aus der Kampagnenlogik."),TEXT("First select the matching target. The displayed lock reason comes from the campaign rules.")},
            {TEXT("Zielplanet"),TEXT("Target planet")},
            {TEXT("Zielschiff"),TEXT("Target ship")},
            {TEXT("Eigenes ausführendes Schiff"),TEXT("Own acting ship")},
            {TEXT("Anderes Reich"),TEXT("Other empire")},
            {TEXT("Technologie zum Teilen"),TEXT("Technology to share")},
            {TEXT("Handelsmenge, ganze Zahl"),TEXT("Trade amount, integer")},
            {TEXT("System %d / Planet %d · %s"),TEXT("System %d / Planet %d · %s")},
            {TEXT("eigen"),TEXT("own")},
            {TEXT("frei"),TEXT("unclaimed")},
            {TEXT("fremd"),TEXT("foreign")},
            {TEXT(" · eigen"),TEXT(" · own")},
            {TEXT(" · fremd"),TEXT(" · foreign")},
            {TEXT("Planet"),TEXT("Planet")},
            {TEXT("Eigener Planet"),TEXT("Own planet")},
            {TEXT("Feindlicher Planet"),TEXT("Hostile planet")},
            {TEXT("Eigenes Schiff"),TEXT("Own ship")},
            {TEXT("Feindliches Schiff"),TEXT("Hostile ship")},
            {TEXT("Ziel: %s · Abklingzeit %.1f s"),TEXT("Target: %s · cooldown %.1f s")},
            {TEXT("Flottenroute"),TEXT("Fleet route")},
            {TEXT("Route planen"),TEXT("Plan route")},
            {TEXT("Mehrere Etappen für die ausgewählte Flotte vormerken."),TEXT("Queue several waypoints for the selected fleet.")},
            {TEXT("Route starten"),TEXT("Start route")},
            {TEXT("Rechtsklick auf der Karte oder dieser Knopf startet die geplante Route."),TEXT("Right-click on the map or this button starts the planned route.")},
            {TEXT("Route verwerfen"),TEXT("Discard route")},
            {TEXT("Route fortsetzen"),TEXT("Resume route")},
            {TEXT("Route abbrechen"),TEXT("Cancel route")},
            {TEXT("Treibstoff fehlt"),TEXT("Insufficient fuel")},
            {TEXT("Feindkontakt"),TEXT("Enemy contact")},
            {TEXT("unterbrochen"),TEXT("interrupted")},
            {TEXT("blockiert"),TEXT("blocked")},
            {TEXT("bereit"),TEXT("ready")},
            {TEXT("Keine Flotte gewählt · Flottenplatz 1–9 wählen."),TEXT("No fleet selected · choose fleet slot 1–9.")},
            {TEXT("Planung · %d/%d Etappen · Sterne anklicken"),TEXT("Planning · %d/%d waypoints · click stars")},
            {TEXT(" · Pause nach Etappe %d: %s"),TEXT(" · pause after waypoint %d: %s")},
            {TEXT(" · %d s gesamt"),TEXT(" · %d s total")},
            {TEXT("Pausiert · %s · Etappe %d/%d"),TEXT("Paused · %s · waypoint %d/%d")},
            {TEXT("Route läuft · Etappe %d/%d · %s"),TEXT("Route running · waypoint %d/%d · %s")},
            {TEXT("Keine Route · Etappen planen"),TEXT("No route · plan waypoints")},
            {TEXT("Noch keine Etappe · Stern anklicken"),TEXT("No waypoint yet · click a star")},
            {TEXT(" · -%d Treibstoff"),TEXT(" · -%d fuel")},
            {TEXT(" · versorgt"),TEXT(" · supplied")},
            {TEXT(" · ohne Versorgung"),TEXT(" · without supply")},
            {TEXT(" · Pause"),TEXT(" · pause")},
            {TEXT(" · erledigt"),TEXT(" · done")},
            {TEXT(" · nächste"),TEXT(" · next")},
            {TEXT("Grenzsektor"),TEXT("Frontier sector")},
            {TEXT("Ein kurzer Auftrag am Rand des Reichs. Die Lage kommt direkt aus der Simulation; jede Entscheidung verändert den offenen Spielstand."),TEXT("A short mission at the edge of the empire. The situation comes directly from the simulation; every decision changes the open save.")},
            {TEXT("Evakuieren"),TEXT("Evacuate")},
            {TEXT("Bevölkerung aus dem Sektor in die Heimatkolonie bringen. Ein eigenes Schiff muss vor Ort sein."),TEXT("Bring the population from the sector to the home colony. One of your ships must be present.")},
            {TEXT("Handelsroute sichern"),TEXT("Secure trade route")},
            {TEXT("Ein Schiff bringt den Konvoi zur Heimatwelt zurück. Bei Ankunft winken Rohstoffe und Einfluss."),TEXT("A ship brings the convoy back to the home world. On arrival, resources and influence are rewarded.")},
            {TEXT("Sprungtor verteidigen"),TEXT("Defend jump gate")},
            {TEXT("Ein Kriegsschiff hält den Sektor, während ein feindlicher Räuber angreift. Sieg vor Ablauf der Frist."),TEXT("A warship holds the sector while a hostile raider attacks. Win before the deadline.")},
            {TEXT("Sektor auf der Karte"),TEXT("Sector on map")},
            {TEXT("Wechselt zur Galaxiekarte und markiert Sektor und Heimatwelt."),TEXT("Switches to the galaxy map and marks the sector and home world.")},
            {TEXT("%s · Krise öffnet in %s"),TEXT("%s · crisis opens in %s")},
            {TEXT("Noch keine Entscheidung möglich. Ein Schiff kann bereits in den Sektor fliegen."),TEXT("No decision possible yet. A ship can already fly into the sector.")},
            {TEXT("%s · Krise offen · %s"),TEXT("%s · crisis open · %s")},
            {TEXT("Zivilbevölkerung %d · Heimatverbindung %s · Frist %s\nEin eigenes Schiff im Sektor wählen; die Aktion prüft Erreichbarkeit und Schiffstyp."),TEXT("Civilian population %d · home link %s · deadline %s\nSelect one of your ships in the sector; the action checks range and ship type.")},
            {TEXT("Handelsroute läuft · Konvoi #%d kehrt zurück"),TEXT("Trade route running · convoy #%d returning")},
            {TEXT("Ankunft in %s bringt Rohstoffe und Einfluss. Bleibt der Konvoi aus, läuft die Frist ab."),TEXT("Arrival in %s brings resources and influence. If the convoy fails to arrive, the deadline expires.")},
            {TEXT("Sprungtor-Verteidigung läuft"),TEXT("Gate defense running")},
            {TEXT("Feindlicher Räuber #%d im Sektor · Frist %s. Ein eigenes Kriegsschiff muss den Sektor halten."),TEXT("Hostile raider #%d in the sector · deadline %s. One of your warships must hold the sector.")},
            {TEXT(" · Räuber besiegt, Abzug läuft."),TEXT(" · Raider defeated, withdrawal in progress.")},
            {TEXT("Grenzsektor gesichert · %s"),TEXT("Frontier sector secured · %s")},
            {TEXT("Grenzsektor verloren · ☆☆☆"),TEXT("Frontier sector lost · ☆☆☆")},
            {TEXT("Abschlussbewertung %d/3. Die offene Kampagne läuft weiter; der Sektor bleibt Teil des Spiels."),TEXT("Final rating %d/3. The open campaign continues; the sector remains part of the game.")},
            {TEXT("Die Frist ist verstrichen. Einflussverlust %d. Die offene Kampagne läuft weiter."),TEXT("The deadline has passed. Influence loss %d. The open campaign continues.")},
            {TEXT("Ein passendes eigenes Schiff muss im Sektor stehen."),TEXT("A suitable own ship must be in the sector.")},
            {TEXT("Die Entscheidung ist derzeit nicht verfügbar."),TEXT("The decision is currently unavailable.")},
            {TEXT("Bevölkerung in die Heimat bringen."),TEXT("Bring population to the home world.")},
            {TEXT("Konvoi zur Heimatwelt entsenden."),TEXT("Send convoy to the home world.")},
            {TEXT("Kriegsschiff zur Torverteidigung abstellen."),TEXT("Assign warship to gate defense.")},
            {TEXT("Freihafen & Handelskorridor"),TEXT("Free port & trade corridor")},
            {TEXT("Ein neutraler Hafen bietet einen befristeten Vertrag. Lieferungen und Handelsvolumen laufen tick-basiert; ein Raid oder eine Sperre verändert den Korridor dauerhaft."),TEXT("A neutral port offers a time-limited contract. Deliveries and trade volume are tick-based; a raid or blockade permanently changes the corridor.")},
            {TEXT("Hafenvertrag schließen"),TEXT("Sign port contract")},
            {TEXT("Kostet Einfluss, öffnet den Korridor und startet regelmäßige Lieferungen. Das Angebot ist nur eine begrenzte Zeit gültig."),TEXT("Costs influence, opens the corridor and starts regular deliveries. The offer is valid for a limited time.")},
            {TEXT("Geleitschutz entsenden"),TEXT("Send escort")},
            {TEXT("Schickt ein Kriegsschiff in den Hafensektor. Dort verteidigt es den Korridor gegen den angekündigten Räuber."),TEXT("Sends a warship to the port sector. There it defends the corridor against the announced raider.")},
            {TEXT("Korridor sperren"),TEXT("Blockade corridor")},
            {TEXT("Sperrt den Hafen sofort. Einfluss wird frei, aber Handelsvolumen und Ruf brechen ein; der Korridor bleibt bis zur Neuverhandlung dicht."),TEXT("Blocks the port immediately. Influence is freed, but trade volume and reputation collapse; the corridor stays closed until renegotiation.")},
            {TEXT("Korridor auf der Karte"),TEXT("Corridor on map")},
            {TEXT("Wechselt zur Galaxiekarte und markiert Hafen und Heimatverbindung."),TEXT("Switches to the galaxy map and marks the port and home link.")},
            {TEXT("%s · Kontakt in %s"),TEXT("%s · contact in %s")},
            {TEXT("Der neutrale Hafen ist noch unbekannt. Die Simulationsuhr öffnet das Angebot nach 320 Ticks."),TEXT("The neutral port is still unknown. The simulation clock opens the offer after 320 ticks.")},
            {TEXT("%s · Angebot · noch %s"),TEXT("%s · offer · %s left")},
            {TEXT("Handelsvolumen %d · Ruf %d · Vertragskosten %d Einfluss · Verbindung nach %s\nDer Vertrag startet regelmäßige Lieferungen; ein Geleitschiff kann den Korridor vor dem ersten Raid sichern."),TEXT("Trade volume %d · reputation %d · contract cost %d influence · link to %s\nThe contract starts regular deliveries; an escort can secure the corridor before the first raid.")},
            {TEXT("%s · Handelskorridor läuft · Vertrag %s"),TEXT("%s · trade corridor running · contract %s")},
            {TEXT("Handelsvolumen %d · Ruf %d · Lieferungen %d · Eskorte %s\nNächste Lieferung in %s. Ein Raid kündigt sich an; ohne Verteidigung bricht der Korridor ein."),TEXT("Trade volume %d · reputation %d · deliveries %d · escort %s\nNext delivery in %s. A raid is announced; without defense the corridor collapses.")},
            {TEXT("%s · Korridor bedroht · Räuber #%d"),TEXT("%s · corridor threatened · raider #%d")},
            {TEXT("Handelsvolumen %d · Ruf %d · Verteidigungsfrist %s\nEin eigenes Kriegsschiff im Hafensektor muss den Räuber besiegen. Ohne Sieg wird der Korridor gesperrt."),TEXT("Trade volume %d · reputation %d · defense deadline %s\nOne of your warships in the port sector must defeat the raider. Without victory the corridor is blockaded.")},
            {TEXT("%s · Korridor gesperrt"),TEXT("%s · corridor blockaded")},
            {TEXT("Handelsvolumen %d · Ruf %d · Abgeschlossene Lieferungen %d\nDie Sperre stoppt alle Lieferungen; ein neuer Vertrag kann den Hafen wieder öffnen."),TEXT("Trade volume %d · reputation %d · completed deliveries %d\nThe blockade stops all deliveries; a new contract can reopen the port.")},
            {TEXT("%s · Angebot abgelaufen"),TEXT("%s · offer expired")},
            {TEXT("Der Hafen kann neu verhandelt werden; der Korridor bleibt bis zu einem neuen Vertrag geschlossen."),TEXT("The port can be renegotiated; the corridor stays closed until a new contract is signed.")},
            {TEXT("Vertrag schließen: %d Einfluss."),TEXT("Sign contract: %d influence.")},
            {TEXT("Der Hafen verhandelt gerade nicht oder es fehlt Einfluss."),TEXT("The port is not negotiating or there is not enough influence.")},
            {TEXT("Ein Kriegsschiff wird in den Hafensektor entsandt und verteidigt den Korridor."),TEXT("A warship is sent to the port sector and defends the corridor.")},
            {TEXT("Ein eigenes, einsatzbereites Kriegsschiff muss erreichbar sein."),TEXT("A ready own warship must be reachable.")},
            {TEXT("Sperrt den Korridor sofort und hebt Einfluss; Volumen und Ruf fallen."),TEXT("Blocks the corridor immediately and frees influence; volume and reputation drop.")},
            {TEXT("Dieser Hafen kann derzeit nicht gesperrt werden."),TEXT("This port cannot be blockaded right now.")},
            {TEXT("Geleitschutz entsandt."),TEXT("Escort sent.")},
            {TEXT("Handelskorridor gesperrt."),TEXT("Trade corridor blockaded.")},
            {TEXT("Evakuierung gestartet."),TEXT("Evacuation started.")},
            {TEXT("Handelsroute gestartet."),TEXT("Trade route started.")},
            {TEXT("Torverteidigung gestartet."),TEXT("Gate defense started.")},
            {TEXT("KAMPAGNENABSCHLUSS"),TEXT("CAMPAIGN COMPLETE")},
            {TEXT("Karte ansehen"),TEXT("View map")},
            {TEXT("HÖHEPUNKTE"),TEXT("HIGHLIGHTS")},
            {TEXT("Höhepunkt: %s"),TEXT("Highlight: %s")},
            {TEXT("Forschung: %d Technologien freigeschaltet"),TEXT("Research: %d technologies unlocked")},
            {TEXT("Kolonien gegründet: %d · noch gehalten: %d"),TEXT("Colonies founded: %d · still held: %d")},
            {TEXT("Gefechte: %d gewonnen / %d verloren"),TEXT("Battles: %d won / %d lost")},
            {TEXT("Flotte: %d Schiffe verloren · %d einsatzbereit"),TEXT("Fleet: %d ships lost · %d ready")},
            {TEXT("„%s“ · %d Einsätze · %d Siege · %d Abschüsse"),TEXT("„%s“ · %d sorties · %d victories · %d kills")},
            {TEXT("Gefecht bei %s · %s · %.1f s"),TEXT("Battle at %s · %s · %.1f s")},
            {TEXT("Kolonie %s gegründet"),TEXT("Colony %s founded")},
            {TEXT("neue Kolonie"),TEXT("new colony")},
            {TEXT("Unbekannter Ort"),TEXT("Unknown location")},
            {TEXT("Kampagne in %s abgeschlossen"),TEXT("Campaign completed in %s")},
            {TEXT("Urteil: Sieg. Das gegnerische Reich hat keine bewohnte Kolonie und kein einsatzfähiges Schiff mehr."),TEXT("Verdict: Victory. The opposing empire has no inhabited colony and no operational ship left.")},
            {TEXT("Urteil: Unentschieden. Beide Reiche haben ihre letzte Kolonie und ihr letztes Schiff verloren."),TEXT("Verdict: Draw. Both empires have lost their last colony and their last ship.")},
            {TEXT("Urteil: Niederlage. Dein Reich hat seine letzte Kolonie und sein letztes Schiff verloren."),TEXT("Verdict: Defeat. Your empire has lost its last colony and its last ship.")},
            {TEXT("Urteil: Sieg. Partieziel erreicht: %s (%s)."),TEXT("Verdict: Victory. Campaign goal reached: %s (%s).")},
            {TEXT("Urteil: Niederlage. Das gegnerische Reich hat sein Partieziel erreicht: %s (%s)."),TEXT("Verdict: Defeat. The opposing empire has reached its campaign goal: %s (%s).")},
            {TEXT("Karte ansehen öffnet den Rückblick; Befehle sind gesperrt."),TEXT("View map opens the review; orders are locked.")},
            {TEXT("GEFECHTSURTEIL"),TEXT("COMBAT VERDICT")},
            {TEXT("Note %s · %d/100"),TEXT("Grade %s · %d/100")},
            {TEXT("Begründung: %d von %d Schiffen überlebt · Trefferquote %d %% · Schadensanteil %d %%."),TEXT("Reason: %d of %d ships survived · accuracy %d %% · damage share %d %%.")},
            {TEXT("Keine eigene Seite aufgezeichnet; keine belastbare Bewertung möglich."),TEXT("No own side recorded; no reliable assessment possible.")},
            {TEXT("Keine Bewertung"),TEXT("No rating")},
            {TEXT("Sieger: %s"),TEXT("Winner: %s")},
            {TEXT("Kein Sieger"),TEXT("No winner")},
            {TEXT("Ihre Seite"),TEXT("Your side")},
            {TEXT("Gegenseite"),TEXT("Opposing side")},
            {TEXT("Unbekanntes Reich"),TEXT("Unknown empire")},
            {TEXT("NÄCHSTE SCHRITTE"),TEXT("NEXT STEPS")},
            {TEXT("Flotte öffnen"),TEXT("Open fleet")},
            {TEXT("Werft öffnen"),TEXT("Open shipyard")},
            {TEXT("Bericht schließen"),TEXT("Close report")},
            {TEXT("Gefechtsort ansehen"),TEXT("View battle site")},
            {TEXT("Verlustfrei: alle %d eigenen Schiffe überlebten das Gefecht."),TEXT("Lossless: all %d own ships survived the battle.")},
            {TEXT("Verlustfrei: Ihr Schiff überlebte das Gefecht."),TEXT("Lossless: your ship survived the battle.")},
            {TEXT("Überlebt: %d von %d eigenen Schiffen · %llu Schaden verursacht"),TEXT("Survived: %d of %d own ships · %llu damage dealt")},
            {TEXT("Gegnerische Verluste: %d von %d Schiffen ausgeschaltet"),TEXT("Enemy losses: %d of %d ships disabled")},
            {TEXT("%s: %llu Schaden · Abschüsse: %d · Hülle %d→%d"),TEXT("%s: %llu damage · kills: %d · hull %d→%d")},
            {TEXT("Härtester Schlag bei t=%.1f s: %llu Schaden · Schüsse: %llu"),TEXT("Hardest hit at t=%.1f s: %llu damage · shots: %llu")},
            {TEXT("Schadensbilanz: %llu Schild · %llu Hülle verursacht"),TEXT("Damage total: %llu shield · %llu hull dealt")},
            {TEXT("Dauer %.1f s · %s"),TEXT("Duration %.1f s · %s")},
            {TEXT("Für dieses Gefecht fehlt eine eigene Seitenbilanz; die Gegenseite bleibt in der Seitenbilanz sichtbar."),TEXT("This battle has no own side record; the opposing side remains in the side totals.")},
            {TEXT("Du hast das gegnerische Reich ausgeschaltet."),TEXT("You have eliminated the opposing empire.")},
            {TEXT("Beide Reiche wurden ausgeschaltet."),TEXT("Both empires have been eliminated.")},
            {TEXT("Dein Reich hat seine letzte Kolonie und sein letztes Schiff verloren."),TEXT("Your empire has lost its last colony and its last ship.")},
            {TEXT("%s   ·   Kolonien %d   ·   Schiffe %d"),TEXT("%s   ·   colonies %d   ·   ships %d")},
            {TEXT("R-Stick Cursor  ·  A Auswahl  ·  X Befehl  ·  LB/RB Zoom  ·  B Menüfokus"),TEXT("R-stick cursor  ·  A select  ·  X order  ·  LB/RB zoom  ·  B menu focus")},
            {TEXT("Steuerkreuz Auswahl  ·  A Öffnen  ·  Y Forschungsbaum  ·  X Texteingabe  ·  B Zurück"),TEXT("D-pad select  ·  A open  ·  Y tech tree  ·  X text entry  ·  B back")},
            {TEXT("A Öffnen  ·  B Zurück  ·  LB/RB Bereiche  ·  X Texteingabe  ·  Menü Pause"),TEXT("A open  ·  B back  ·  LB/RB areas  ·  X text entry  ·  Menu pause")},
            {TEXT("Steuerkreuz Navigation  ·  A Öffnen  ·  B Zurück  ·  X Texteingabe"),TEXT("D-pad navigation  ·  A open  ·  B back  ·  X text entry")},
            {TEXT("Texteingabe"),TEXT("Text entry")},
            {TEXT("Mit dem Steuerkreuz wählen, mit A eingeben. B bricht ab."),TEXT("Select with the D-pad, enter with A. B cancels.")},
            {TEXT("Groß/Klein"),TEXT("Upper/Lower")},
            {TEXT("Leerzeichen"),TEXT("Space")},
            {TEXT("Löschen"),TEXT("Delete")},
            {TEXT("Übernehmen"),TEXT("Apply")},
        };
        return Map;
    }
}
int32 FPaxLocalization::CurrentLanguage()
{
    const auto* Settings=GEngine?UPaxGameUserSettings::GetPaxSettings():nullptr;
    return Settings?Settings->GetLanguage():0;
}
const TCHAR* FPaxLocalization::LanguageLabel(int32 Language){return Language==1?TEXT("English"):TEXT("Deutsch");}
FString FPaxLocalization::Translate(const FString& Text, int32 Language)
{
    if ((Language<0?CurrentLanguage():Language)!=1) { return Text; }
    if (const FString* Found=EnglishText().Find(Text)) { return *Found; }
    return Text;
}
FText FPaxLocalization::Translate(const FText& Text, int32 Language)
{
    const FString Source=Text.ToString();
    const FString Result=Translate(Source,Language);
    return Result==Source?Text:FText::FromString(Result);
}
FString FPaxLocalization::FormatArgs(const TCHAR* Format, ...)
{
    TCHAR Buffer[4096];
    Buffer[0] = 0;
    va_list Args;
    va_start(Args, Format);
    const TCHAR* Cursor = Format;
    FCString::GetVarArgs(Buffer, UE_ARRAY_COUNT(Buffer), Cursor, Args);
    va_end(Args);
    Buffer[UE_ARRAY_COUNT(Buffer) - 1] = 0;
    return FString(Buffer);
}
FSlateFontInfo FPaxUiTheme::NumberFont(int32 Size)
{return FCoreStyle::GetDefaultFontStyle(TEXT("Mono"),static_cast<float>(ScaledFontSize(Size)));}
FLinearColor FPaxUiTheme::MetricColor(EPaxUiMetric Metric)
{
        return MetricColors[FMath::Clamp(static_cast<int32>(Metric),0,UE_ARRAY_COUNT(MetricColors)-1)];
}
bool FPaxUiTheme::IsMetricColor(const FLinearColor& Color)
{
    for (const FLinearColor& Metric : MetricColors)
    {
        if (Metric.Equals(Color, .001f)) { return true; }
    }
    return false;
}
EPaxUiMetric FPaxUiTheme::PlanetMetric(int32 TypeId)
{
    constexpr EPaxUiMetric Types[] = {EPaxUiMetric::RockyWorld, EPaxUiMetric::OceanWorld, EPaxUiMetric::GasGiant};
    return Types[FMath::Clamp(TypeId, 0, 2)];
}
FSlateFontInfo FPaxUiTheme::Font(int32 Size, bool bBold, bool bDisplay)
{
    auto Result=FCoreStyle::GetDefaultFontStyle(bDisplay?TEXT("BoldCondensed"):bBold?TEXT("Medium"):TEXT("Regular"),static_cast<float>(ScaledFontSize(Size)));
    if(bDisplay)Result.LetterSpacing=70;
    return Result;
}
const FSlateBrush& FPaxUiTheme::PanelBrush()
{
    static const FSlateBrush Fleet = Surface(Hex(0x1B,0x21,0x40,.97f),Hex(0x5B,0x77,0xAA,.95f),1.f,0.f);
    static const FSlateBrush Atlas = Surface(Hex(0x2D,0x1D,0x42,.97f),Hex(0x98,0x6B,0xAB,.95f),1.f,0.f);
    return Current()==EPaxUiTheme::ImperialAtlas?Atlas:Fleet;
}
const FSlateBrush& FPaxUiTheme::SolidBrush()
{
    static const FSlateBrush Fleet = Surface(Hex(0x0F,0x16,0x2C),Hex(0x5B,0x77,0xAA),1.f,0.f);
    static const FSlateBrush Atlas = Surface(Hex(0x1E,0x12,0x30),Hex(0x98,0x6B,0xAB),1.f,0.f);
    return Current()==EPaxUiTheme::ImperialAtlas?Atlas:Fleet;
}
FLinearColor FPaxUiTheme::MenuRowMaskColor()
{
    // PaxInterfacePaint darkens a panel's inner fill to 80% at the bottom. The
    // compact row-stop covers content in that same band, so it uses that tone
    // instead of black and cannot read as a separate stripe on either palette.
    FLinearColor Color=PanelBrush().TintColor.GetSpecifiedColor();
    Color.R*=.8f;Color.G*=.8f;Color.B*=.8f;Color.A=1.f;
    return Color;
}
EPaxUiTone FPaxUiTheme::ToneForAction(FName Action)
{
    if (Action == TEXT("AskQuit") || Action == TEXT("Quit") || Action == TEXT("PlanetCease") || Action == TEXT("Retreat"))
    {
        return EPaxUiTone::Danger;
    }
    const bool Primary = Action == TEXT("Research") || Action == TEXT("Build") || Action == TEXT("BuildShip")
        || Action == TEXT("SaveDesign") || Action == TEXT("SaveSlot") || Action == TEXT("AskStart")
        || Action == TEXT("StartNow") || Action == TEXT("AskHost") || Action == TEXT("HostNow") || Action == TEXT("Join")
        || Action == TEXT("ApplyOptions") || Action == TEXT("AskSave") || Action == TEXT("SaveNow")
        || Action == TEXT("AskLoad") || Action == TEXT("LoadNow") || Action == TEXT("Colonize")
        || Action == TEXT("PlanetSiege") || Action == TEXT("PlanetLand") || Action == TEXT("StartupSafeGraphics")
        || Action == TEXT("StartClock");
    return Primary ? EPaxUiTone::Action : EPaxUiTone::Navigation;
}
FButtonStyle FPaxUiTheme::ButtonStyle(EPaxUiTone Tone, bool bSelected)
{
    FButtonStyle Style;
    const FLinearColor Key = Accent(Tone);
    const FLinearColor Face=Current()==EPaxUiTheme::ImperialAtlas?Hex(0x36,0x25,0x4D):Hex(0x22,0x30,0x52);
    const FLinearColor HoverFace=Current()==EPaxUiTheme::ImperialAtlas?Hex(0x4A,0x31,0x62):Hex(0x2D,0x43,0x6B);
    const FLinearColor Rim=Key.CopyWithNewOpacity(bSelected?1.f:.62f);
    Style.SetNormal(Surface(bSelected?HoverFace:Face,bSelected?Key:Rim,bSelected?1.5f:1.f,2.f));
    Style.SetHovered(Surface(HoverFace,Key,1.5f,2.f));
    Style.SetPressed(Surface(Ink(),Key,1.5f,2.f));
    Style.SetNormalForeground(FSlateColor(bSelected||Tone==EPaxUiTone::Danger?Key:Ivory()));
    Style.SetHoveredForeground(FSlateColor(Ivory()));
    Style.SetPressedForeground(FSlateColor(Key));
    Style.SetDisabled(Surface(Ink(),Steel(),1.f,0.f));
    Style.SetDisabledForeground(FSlateColor(Secondary()));
    // Equal total padding avoids layout jitter; only the pressed content shifts.
    Style.SetNormalPadding(FMargin(0));
    Style.SetPressedPadding(FMargin(1,1,-1,-1));
    return Style;
}
void FPaxUiTheme::ApplyPanel(UBorder* Border, bool bSolid)
{
    if (!Border) { return; }
    Border->SetBrush(bSolid ? SolidBrush() : PanelBrush());
    Border->SetBrushColor(FLinearColor::White);
    Border->SetPadding(FMargin(8));
}
void FPaxUiTheme::ApplyButton(UButton* Button, EPaxUiTone Tone, bool bSelected)
{
    if (!Button) { return; }
    if(auto* Action=Cast<UPaxShellActionButton>(Button))Action->SetSelectionMarked(bSelected);
    const FName Action=Cast<UPaxShellActionButton>(Button)?CastChecked<UPaxShellActionButton>(Button)->Action:NAME_None;
    const auto StyleFor=[Tone,Action](bool bMarked)
    {
        FButtonStyle Style=ButtonStyle(Tone,bMarked);
        if(!Action.IsNone())
        {
            const FLinearColor Key=Tone==EPaxUiTone::Danger?Coral():FPaxUiGlyphCatalog::ForAction(Action)==EPaxUiGlyph::None?Accent(Tone):ActionColor(Action);
            Style.Normal.OutlineSettings.Color=FSlateColor(Key.CopyWithNewOpacity(bMarked?1.f:.62f));
            Style.Hovered.OutlineSettings.Color=FSlateColor(Key);
            Style.Pressed.OutlineSettings.Color=FSlateColor(Key);
            if(bMarked)Style.SetNormalForeground(FSlateColor(Key));
        }
        return Style;
    };
    Button->SetStyle(StyleFor(bSelected||Button->HasKeyboardFocus()));
    const TWeakObjectPtr<UButton> WeakButton(Button);
    Button->OnReceivedFocus.BindLambda([WeakButton,StyleFor]()
    {
        if (UButton* Focused = WeakButton.Get()) { Focused->SetStyle(StyleFor(true)); }
    });
    Button->OnLostFocus.BindLambda([WeakButton,StyleFor,bSelected]()
    {
        if (UButton* Focused = WeakButton.Get())
        {
            const auto* BoundAction=Cast<UPaxShellActionButton>(Focused);
            Focused->SetStyle(StyleFor(BoundAction?BoundAction->IsSelectionMarked():bSelected));
        }
    });
}
void FPaxUiTheme::ApplyText(UTextBlock* Text, int32 Size, bool bSecondary, bool bBold)
{
    if (!Text) { return; }
    Text->SetFont(Font(Size,bBold,Size>=20));
    Text->SetColorAndOpacity(FSlateColor(bSecondary ? Secondary() : Ivory()));
}
void FPaxUiTheme::ApplyMetric(UTextBlock* Text, EPaxUiMetric Metric, int32 Size, bool bBold)
{
    if (!Text) { return; }
    ApplyText(Text, Size, false, bBold);
    Text->SetFont(NumberFont(Size));
    Text->SetColorAndOpacity(FSlateColor(MetricColor(Metric)));
}
void FPaxUiTheme::ApplyInput(UEditableTextBox* Input)
{
    if (!Input) { return; }
    FEditableTextBoxStyle Style = Input->GetWidgetStyle();
    Style.SetBackgroundImageNormal(Surface(Ink(),Hex(0x32,0x4C,0x5C)));
    Style.SetBackgroundImageHovered(Surface(Steel(),Cyan()));
    Style.SetBackgroundImageFocused(Surface(Ink(),Cyan(),2));
    Style.SetBackgroundImageReadOnly(Surface(Ink(),Steel()));
    Style.SetForegroundColor(FSlateColor(Ivory()));
    Style.SetPadding(FMargin(7,4));
    Style.SetFont(Font(13));
    Input->SetWidgetStyle(Style);
    // UE 5.8's setter retains &InStyle in an existing Slate text box. Rebind
    // to the persistent UWidget-owned copy before this local Style expires.
    Input->SetWidgetStyle(Input->GetWidgetStyle());
    Input->SetCursor(EMouseCursor::TextEditBeam);
}

void FPaxUiTheme::ApplyChoice(UComboBoxString* Choice)
{
    if (!Choice) {return;}
    auto Style=Choice->GetWidgetStyle();
    auto Combo=Style.ComboButtonStyle;
    Combo.SetButtonStyle(ButtonStyle(EPaxUiTone::Navigation));
    Combo.SetMenuBorderBrush(SolidBrush());Combo.SetMenuBorderPadding(FMargin(4));
    Style.SetComboButtonStyle(Combo);Choice->SetWidgetStyle(Style);
    auto Item=Choice->GetItemStyle();
    Item.SetEvenRowBackgroundBrush(SolidBrush());Item.SetOddRowBackgroundBrush(SolidBrush());
    // A selected row has to read as selected at a glance, hover or not: the resting
    // row stays ink with a steel rim, the chosen one takes the accent face and rim.
    Item.SetActiveBrush(Surface(Steel(),Cyan(),1.5f));
    Item.SetInactiveBrush(Surface(Ink(),Steel(),1.f));
    Item.SetActiveHoveredBrush(Surface(Steel(),Cyan(),2));Item.SetInactiveHoveredBrush(Surface(Steel(),Cyan(),2));
    Item.SetTextColor(FSlateColor(Ivory()));Item.SetSelectedTextColor(FSlateColor(Cyan()));
    Choice->SetItemStyle(Item);Choice->SetContentPadding(FMargin(7,4));
    Choice->SetCursor(EMouseCursor::Hand);
}

void FPaxUiTheme::ApplyProgress(UProgressBar* Progress,EPaxUiMetric Metric)
{
    if(!Progress)return;
    FProgressBarStyle Style;
    Style.SetBackgroundImage(Surface(Ink(),Steel(),1.f,0.f));
    FSlateBrush Fill;Fill.DrawAs=ESlateBrushDrawType::Image;Fill.TintColor=FSlateColor(FLinearColor::White);
    Style.SetFillImage(Fill);Style.SetMarqueeImage(Fill);
    Progress->SetWidgetStyle(Style);
    Progress->SetFillColorAndOpacity(MetricColor(Metric));
    Progress->SetBorderPadding(FVector2D(2,2));
}

bool FPaxUiTheme::TryArt(const TCHAR* AssetName,FSlateBrush& Out,int32 Index,int32 Grid)
{
    const FString Package=FString(TEXT("/Game/Pax/UI/"))+AssetName;
    if (!FPackageName::DoesPackageExist(Package)) {return false;}
    UTexture2D* Texture=LoadObject<UTexture2D>(nullptr,*(Package+TEXT(".")+AssetName));
    if (!Texture) {return false;}
    Out=FSlateBrush();Out.SetResourceObject(Texture);Out.DrawAs=ESlateBrushDrawType::Image;
    // Cold editor loads may expose a 32px async placeholder. Admitted artwork
    // has a fixed, source-verified aspect ratio independent of streaming.
    Out.ImageSize=FString(AssetName)==TEXT("T_TitlePanorama")?FVector2D(1920,1080):FVector2D(256,256);
    if (Index>=0&&Grid>0)
    {
        const double Step=1.0/Grid;const int32 Column=Index%Grid,Row=Index/Grid;
        Out.SetUVRegion(FBox2D(FVector2D(Column*Step,Row*Step),FVector2D((Column+1)*Step,(Row+1)*Step)));
    }
    return true;
}


bool FPaxUiTheme::MeshyArt(const TCHAR* AssetName,FSlateBrush& Out,int32 Index,int32 Grid)
{
    static TMap<FString,TStrongObjectPtr<UTexture2D>> Cache;
    const FString Name(AssetName);
    TStrongObjectPtr<UTexture2D>* Found=Cache.Find(Name);
    if(!Found)
    {
        const FString Package=FString(TEXT("/Game/Pax/UI/Meshy/"))+Name;
        UTexture2D* Texture=FPackageName::DoesPackageExist(Package)
            ?LoadObject<UTexture2D>(nullptr,*(Package+TEXT(".")+Name)):nullptr;
        Found=&Cache.Add(Name,TStrongObjectPtr<UTexture2D>(Texture));
    }
    UTexture2D* Texture=Found->Get();
    if(!Texture)return false;
    Out=FSlateBrush();Out.SetResourceObject(Texture);Out.DrawAs=ESlateBrushDrawType::Image;
    Out.TintColor=FSlateColor(FLinearColor::White);
    if(Name==TEXT("T_MeshyMenuBackground")){Out.ImageSize=FVector2D(1024,512);}
    else if(Name==TEXT("T_MeshyNavGlyphs")||Name==TEXT("T_MeshyCommandGlyphs")){Out.ImageSize=FVector2D(128,128);}
    else{Out.ImageSize=FVector2D(256,256);}
    Out.Margin=FMargin(0);
    if(Index>=0&&Grid>0)
    {
        const double Step=1.0/Grid;const int32 Column=Index%Grid,Row=Index/Grid;
        Out.SetUVRegion(FBox2D(FVector2D(Column*Step,Row*Step),FVector2D((Column+1)*Step,(Row+1)*Step)));
    }
    return true;
}

bool FPaxUiTheme::MeshyMenuBackground(FSlateBrush& Out)
{
    return MeshyArt(TEXT("T_MeshyMenuBackground"),Out);
}

TSharedRef<SWidget> FPaxUiTheme::MakeToolTipContent(const TAttribute<FText>& Text)
{
    // The tooltip presenter arranges its child at the child's desired width. A
    // wrapped text block can collapse to a narrow first-pass width and split even
    // short captions like "Fortsetzen" mid-word, so keep the box at least as wide
    // as its widest source line (up to the 360 px tooltip cap).
    const TAttribute<FOptionalSize> MinWidth = TAttribute<FOptionalSize>::CreateLambda([Text]() -> FOptionalSize
    {
        const FText Value = Text.Get();
        if (Value.IsEmptyOrWhitespace() || !FSlateApplication::IsInitialized()) { return FOptionalSize(48.f); }
        FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer();
        if (!Renderer) { return FOptionalSize(48.f); }
        const FSlateFontInfo Font = FPaxUiTheme::Font(14);
        TArray<FString> Lines;
        Value.ToString().ParseIntoArrayLines(Lines);
        double Widest = 0.;
        for (const FString& Line : Lines)
        {
            if (!Line.IsEmpty()) { Widest = FMath::Max(Widest, Renderer->GetFontMeasureService()->Measure(Line, Font).X); }
        }
        return FOptionalSize(static_cast<float>(FMath::Clamp(Widest + 26., 48., 360.)));
    });
    return SNew(SBox)
        .MinDesiredWidth(MinWidth)
        .MaxDesiredWidth(360.f)
        [
            SNew(SBorder)
            .BorderImage_Lambda([]() { return &FPaxUiTheme::PanelBrush(); })
            .Padding(FMargin(12.f, 9.f))
            [
                SNew(STextBlock)
                .Text(Text)
                .Font_Lambda([]() { return FPaxUiTheme::Font(14); })
                .ColorAndOpacity_Lambda([]() { return FSlateColor(FPaxUiTheme::Ivory()); })
                .WrapTextAt(336.f)
                .AutoWrapText(true)
                .WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
            ]
        ];
}

FButtonStyle FPaxUiTheme::TransparentButtonStyle()
{
    FButtonStyle Style;
    FSlateBrush None; None.DrawAs=ESlateBrushDrawType::NoDrawType;
    FSlateBrush Hover=Surface(Hex(0x39,0xD5,0xFF,.10f),Hex(0x39,0xD5,0xFF,.45f),1.f,2.f);
    FSlateBrush Pressed=Surface(Hex(0x39,0xD5,0xFF,.18f),Hex(0x39,0xD5,0xFF,.75f),1.f,2.f);
    Style.SetNormal(None);Style.SetHovered(Hover);Style.SetPressed(Pressed);Style.SetDisabled(None);
    Style.SetNormalPadding(FMargin(0));Style.SetPressedPadding(FMargin(0));
    return Style;
}

void FPaxUiTheme::SetToolTipText(UWidget* Widget, const FText& Text)
{
    if (!Widget)
    {
        return;
    }

    UPaxTooltipWidget* Body = Cast<UPaxTooltipWidget>(Widget->GetToolTip());
    const TSharedPtr<SWidget> PreviousWidget = Widget->GetCachedWidget();
    const TSharedPtr<IToolTip> PreviousTooltip = PreviousWidget.IsValid()
        ? PreviousWidget->GetToolTip() : nullptr;
    const TSharedPtr<SWidget> PreviousContent = Body ? Body->GetCachedWidget() : nullptr;
    const bool bKeepPopup = Body && Body->GetSource() == Widget && PreviousTooltip.IsValid()
        && PreviousContent.IsValid() && PreviousTooltip->GetContentWidget() == PreviousContent.ToSharedRef();

    // Keep the UMG property and its field notification intact. The Slate default
    // created by this call is replaced in the same transaction before painting.
    const FText Localized = FPaxLocalization::Translate(Text);
    Widget->SetToolTipText(Localized);
    if (Localized.IsEmptyOrWhitespace())
    {
        Widget->SetToolTip(nullptr);
        return;
    }

    if (!Body || Body->GetSource() != Widget)
    {
        Body = NewObject<UPaxTooltipWidget>(Widget, NAME_None, RF_Transient);
        Body->SetSource(Widget);
        Body->SetVisibility(ESlateVisibility::HitTestInvisible);
    }

    const TSharedPtr<SWidget> CurrentWidget = Widget->GetCachedWidget();
    if (bKeepPopup && CurrentWidget == PreviousWidget && Widget->GetToolTip() == Body)
    {
        // Restore the same IToolTip, not merely equivalent content: a live text
        // update must not restart the summon delay or blink an open popup.
        CurrentWidget->SetToolTip(PreviousTooltip);
    }
    else
    {
        // ToolTipWidget is a strong UMG property and survives Slate rebuilding.
        // UWidget gives custom bodies a borderless, zero-margin Slate wrapper.
        Widget->SetToolTip(Body);
    }
}

void FPaxUiTheme::SetToolTipText(SWidget& Widget, const FText& Text)
{
    const FText Localized = FPaxLocalization::Translate(Text);
    if (Localized.IsEmptyOrWhitespace())
    {
        Widget.SetToolTip(TSharedPtr<IToolTip>());
        return;
    }

    const TSharedPtr<IToolTip> Tooltip = SNew(SToolTip)
        .BorderImage(nullptr)
        .TextMargin(FMargin(0))
        [
            MakeToolTipContent(TAttribute<FText>(Localized))
        ];
    Widget.SetToolTip(Tooltip);
}
