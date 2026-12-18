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
            {TEXT("Zurück"),TEXT("Back")},{TEXT("Galaxie"),TEXT("Galaxy")},{TEXT("GALAXIE"),TEXT("GALAXY")},
            {TEXT("System"),TEXT("System")},{TEXT("Planeten"),TEXT("Planets")},{TEXT("Forschung"),TEXT("Research")},
            {TEXT("FORSCHUNG"),TEXT("RESEARCH")},{TEXT("Werft"),TEXT("Shipyard")},{TEXT("Flotte"),TEXT("Fleet")},
            {TEXT("Kampf"),TEXT("Battle")},{TEXT("Gefecht"),TEXT("Battle")},{TEXT("Reich"),TEXT("Empire")},{TEXT("REICH"),TEXT("EMPIRE")},{TEXT("Menü"),TEXT("Menu")},
            {TEXT("Zum vorherigen Arbeitsbereich"),TEXT("Previous workspace")},{TEXT("Galaxiekarte"),TEXT("Galaxy map")},
            {TEXT("Systemkarte"),TEXT("System map")},{TEXT("Planetenverwaltung öffnen"),TEXT("Open planet management")},
            {TEXT("Schiffswerft"),TEXT("Shipyard")},{TEXT("Flotten"),TEXT("Fleets")},{TEXT("Hauptmenü"),TEXT("Main menu")},
            {TEXT("Pause"),TEXT("Pause")},{TEXT("Auswahl"),TEXT("Selection")},{TEXT("Bahn 30×"),TEXT("Orbit 30×")},
            {TEXT("Bereit."),TEXT("Ready.")},{TEXT("Energie"),TEXT("Energy")},{TEXT("Legierungen"),TEXT("Alloys")},
            {TEXT("Credits"),TEXT("Credits")},{TEXT("Simulationstempo 1× / 2× / 4×"),TEXT("Simulation speed 1× / 2× / 4×")},
            {TEXT("Inspektor für die Kartenauswahl öffnen oder schließen"),TEXT("Open or close the inspector for the map selection")},
            {TEXT("Zur Forschung wechseln"),TEXT("Open research")},
            {TEXT("Anzeige"),TEXT("Display")},{TEXT("ANZEIGE"),TEXT("DISPLAY")},{TEXT("Auflösung"),TEXT("Resolution")},
            {TEXT("Fenstermodus"),TEXT("Window mode")},{TEXT("Grafikqualität"),TEXT("Graphics quality")},
            {TEXT("Aktive Anzeige laden"),TEXT("Load active display")},{TEXT("Oberfläche"),TEXT("Interface")},{TEXT("OBERFLÄCHE"),TEXT("INTERFACE")},
            {TEXT("Menüanimation reduzieren"),TEXT("Reduce menu animation")},{TEXT("Kanten-Scrollen"),TEXT("Edge scrolling")},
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
            {TEXT("Keine Forschung aktiv"),TEXT("No research active")},{TEXT("Ziel:"),TEXT("Goal:")},
            {TEXT("Pausiert"),TEXT("Paused")},{TEXT("Forschung:"),TEXT("Research:")},
            {TEXT("Fünf lokale Speicherplätze."),TEXT("Five local save slots.")},
            {TEXT("Fünf Speicherplätze und ein automatischer Speicherstand."),TEXT("Five save slots and one automatic save.")},
            {TEXT("Hier speichern"),TEXT("Save here")},{TEXT("Spielstand laden"),TEXT("Load save")},
            {TEXT("Automatisch gespeichert"),TEXT("Autosave")},{TEXT("Leer"),TEXT("Empty")},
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
        || Action == TEXT("PlanetSiege") || Action == TEXT("PlanetLand");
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
    return SNew(SBox)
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
