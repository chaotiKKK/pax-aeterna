#include "PaxAppShellWidget.h"
#include "PaxCatalogPresentation.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignBriefing.h"
#include "PaxShellActionButton.h"
#include "PaxUiTheme.h"
#include "FPaxCampaignAbilities.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace { FString Ui(const std::string& Value) {return UTF8_TO_TCHAR(Value.c_str());} }

FPaxCampaignCommand UPaxAppShellWidget::AbilityCommand(int32 AbilityId) const
{
    auto Cmd=Command(EPaxCampaignCommandKind::Ability);
    Cmd.DefinitionId=AbilityId;Cmd.PlanetId=AbilityPlanetId;Cmd.TargetShipId=AbilityShipId;
    Cmd.ShipId=AbilitySourceId;Cmd.X=AbilityEmpireId;
    if (AbilityId==static_cast<int32>(EPaxCampaignAbility::ShareTechnology)) {Cmd.Y=AbilityTechId;}
    else if (AbilityId==static_cast<int32>(EPaxCampaignAbility::ResourceTrade)) {Cmd.Y=FCString::Atoi(*(AbilityAmountInput?AbilityAmountInput->GetText().ToString():AbilityAmount));}
    return Cmd;
}

void UPaxAppShellWidget::BuildEmpire()
{
    const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;if (!Domain) {return;}
    auto* Body=Bodies[EPaxAppScreen::Empire].Get();const auto& State=Domain->GetState();const int32 Player=Campaign->GetPlayerEmpireId();
    if (AbilityAmountInput) {AbilityAmount=AbilityAmountInput->GetText().ToString();}
    bUpdatingAbilityControls=true;
    Heading(Body,TEXT("Reich"),TEXT("Diplomatie, Aufklärung und strategische Fähigkeiten. Forschung, Ziel und Ressourcen bestimmen die verfügbaren Befehle."));
    Heading(Body,TEXT("Lagebericht"),TEXT("Dringendste Lagen zuerst. Jede Aktion führt direkt zum passenden Ort."));
    const TArray<PaxBriefing::FPaxBriefingItem> Briefing=PaxBriefing::BuildBriefing(*Domain,Player,4);
    if (Briefing.IsEmpty()) {Text(Body,TEXT("Keine dringenden Lagen. Die Lage ist ruhig."),16,true);}
    for (int32 Index=0;Index<Briefing.Num();++Index)
    {
        const auto& Item=Briefing[Index];
        const TCHAR* Severity=Item.Severity==PaxBriefing::EPaxBriefingSeverity::Critical?TEXT("Kritisch")
            :Item.Severity==PaxBriefing::EPaxBriefingSeverity::Warning?TEXT("Warnung")
            :Item.Severity==PaxBriefing::EPaxBriefingSeverity::Opportunity?TEXT("Chance"):TEXT("Info");
        Text(Body,FPaxLocalization::Format(TEXT("%s · %s"),*FPaxLocalization::Translate(Severity),*FPaxLocalization::Translate(Item.Title)),16,false);
        Text(Body,FPaxLocalization::Translate(Item.Detail),14,true);
        FName Action=TEXT("BriefingEmpire");
        if (Item.Target==PaxBriefing::EPaxBriefingTarget::Battle) {Action=TEXT("BriefingBattle");}
        else if (Item.Target==PaxBriefing::EPaxBriefingTarget::Ship) {Action=TEXT("BriefingShip");}
        else if (Item.Target==PaxBriefing::EPaxBriefingTarget::Planet) {Action=TEXT("BriefingPlanet");}
        else if (Item.Target==PaxBriefing::EPaxBriefingTarget::Research) {Action=TEXT("BriefingResearch");}
        auto* Control=Button(Body,Item.ActionLabel,Action,Item.EntityId,Item.SecondaryId,
            FName(*FString::Printf(TEXT("BriefingAction%d"),Index)));
        FPaxUiTheme::ApplyButton(Control,Item.Severity==PaxBriefing::EPaxBriefingSeverity::Critical?EPaxUiTone::Danger
            :Item.Severity==PaxBriefing::EPaxBriefingSeverity::Opportunity?EPaxUiTone::Action:EPaxUiTone::Navigation);
    }
    Heading(Body,TEXT("Wirtschaft"),TEXT("Geschätzte Einnahmen und Ausgaben pro Spielminute."));
    const auto Economy=Domain->GetEconomyBreakdown(Player);
    const auto Signed=[](int64 Value){return Value>=0?FString::Printf(TEXT("+%lld"),static_cast<long long>(Value)):FString::Printf(TEXT("%lld"),static_cast<long long>(Value));};
    auto* EconomyRow=WidgetTree->ConstructWidget<UHorizontalBox>();
    Body->AddChildToVerticalBox(EconomyRow);
    auto* EconomyLeft=WidgetTree->ConstructWidget<UVerticalBox>();
    auto* EconomyRight=WidgetTree->ConstructWidget<UVerticalBox>();
    if(auto* LeftSlot=EconomyRow->AddChildToHorizontalBox(EconomyLeft)){LeftSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));}
    if(auto* RightSlot=EconomyRow->AddChildToHorizontalBox(EconomyRight)){RightSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));}
    Text(EconomyLeft,FPaxLocalization::Format(TEXT("Energie: %s / Min"),*Signed(Economy.EnergyPerMinute)),16);
    Text(EconomyLeft,FPaxLocalization::Format(TEXT("Legierungen: %s / Min"),*Signed(Economy.AlloysPerMinute)),16);
    Text(EconomyLeft,FPaxLocalization::Format(TEXT("Credits Einnahmen: +%lld / Min"),static_cast<long long>(Economy.CreditsIncomePerMinute)),16);
    Text(EconomyLeft,FPaxLocalization::Format(TEXT("Credits Netto: %s / Min"),*Signed(Economy.CreditsNetPerMinute)),16);
    Text(EconomyRight,FPaxLocalization::Format(TEXT("Credits Instandhaltung: -%lld / Min"),static_cast<long long>(Economy.CreditsMaintenancePerMinute)),16);
    Text(EconomyRight,FPaxLocalization::Format(TEXT("Credits Schiffunterhalt: -%lld / Min"),static_cast<long long>(Economy.CreditsShipUpkeepPerMinute)),16);
    Text(EconomyRight,FPaxLocalization::Format(TEXT("Credits Forschungsbudget: -%lld / Min"),static_cast<long long>(Economy.CreditsResearchPerMinute)),16);
    Text(EconomyRight,FPaxLocalization::Format(TEXT("Forschungspunkte: %s / Min"),*Signed(Economy.ResearchFPPerMinute)),16);
    auto* Row=Columns(Body);auto* Targets=Column(Row,350);auto* Actions=Column(Row);
    BuildFrontierPanel(Actions);
    BuildFreePortPanel(Actions);
    BuildAiBorderPanel(Actions);
    Heading(Targets,TEXT("Ziele"),TEXT("Zuerst das passende Ziel wählen. Der angezeigte Sperrgrund kommt aus der Kampagnenlogik."));
    auto MakeChoice=[this,Targets](const FString& Label)
    {
        Text(Targets,Label,16,true);
        auto* Choice=WidgetTree->ConstructWidget<UComboBoxString>();StyleChoice(Choice);
        Targets->AddChildToVerticalBox(Choice)->SetPadding(FMargin(0,0,0,12));return Choice;
    };
    AbilityPlanetChoice=MakeChoice(TEXT("Zielplanet"));
    AbilityShipChoice=MakeChoice(TEXT("Zielschiff"));
    AbilitySourceChoice=MakeChoice(TEXT("Eigenes ausführendes Schiff"));
    AbilityEmpireChoice=MakeChoice(TEXT("Anderes Reich"));
    AbilityTechChoice=MakeChoice(TEXT("Technologie zum Teilen"));
    auto AddOption=[](UComboBoxString* Choice,int32 Id,const FString& Name,int32 Selected)
    {
        const FString Option=FString::Printf(TEXT("%d · %s"),Id,*Name);Choice->AddOption(Option);if (Id==Selected) {Choice->SetSelectedOption(Option);}
    };
    if (!AbilityPlanetId) {AbilityPlanetId=SelectedPlanetId;}
    if (!AbilitySourceId) {AbilitySourceId=SelectedShipId;}
    for (const auto& Planet:State.Planets)
    {
        if (Planet.bDestroyed) {continue;}
        const TCHAR* Relation=Planet.OwnerEmpireId==Player?TEXT("eigen"):Planet.OwnerEmpireId<0?TEXT("frei"):TEXT("fremd");
        FString Name=FPaxLocalization::Format(TEXT("System %d / Planet %d · %s"),Planet.SystemId,Planet.OrbitIndex+1,*FPaxLocalization::Translate(Relation));
        AddOption(AbilityPlanetChoice,Planet.Id,Name,AbilityPlanetId);
    }
    for (const auto& Ship:State.Ships)
    {
        if (Ship.Hull<=0) {continue;}
        const auto* Design=Domain->FindDesign(Ship.DesignId,Ship.DesignRevision);
        const FString Name=(Design?Ui(Design->Name):FPaxLocalization::Translate(TEXT("Schiff")))+FPaxLocalization::Translate(Ship.OwnerEmpireId==Player?TEXT(" · eigen"):TEXT(" · fremd"));
        AddOption(AbilityShipChoice,Ship.Id,Name,AbilityShipId);
        if (Ship.OwnerEmpireId==Player) {AddOption(AbilitySourceChoice,Ship.Id,Name,AbilitySourceId);}
    }
    for (const auto& Empire:State.Empires)
    {
        if (Empire.Id==Player) {continue;}
        if (AbilityEmpireId<0) {AbilityEmpireId=Empire.Id;}
        AddOption(AbilityEmpireChoice,Empire.Id,Ui(Empire.Race.Name),AbilityEmpireId);
    }
    if (const auto* Empire=Domain->FindEmpire(Player))
    {
        for (int32 Id:Empire->CompletedTechIds)
        {
            const auto* Tech=FPaxCampaignCatalog::Tech(Id);if (!Tech) {continue;}
            if (!AbilityTechId) {AbilityTechId=Id;}
            AddOption(AbilityTechChoice,Id,Ui(Tech->Name),AbilityTechId);
        }
    }
    AbilityAmountInput=Input(Targets,AbilityAmount,TEXT("Handelsmenge, ganze Zahl"),TEXT("EmpireTradeAmount"));
    AbilityAmountInput->OnTextChanged.AddDynamic(this,&UPaxAppShellWidget::HandleAbilityAmountChanged);
    for (UComboBoxString* Choice:{AbilityPlanetChoice.Get(),AbilityShipChoice.Get(),AbilitySourceChoice.Get(),AbilityEmpireChoice.Get(),AbilityTechChoice.Get()})
    {Choice->OnSelectionChanged.AddDynamic(this,&UPaxAppShellWidget::HandleAbilityTargetChanged);}
    bUpdatingAbilityControls=false;
    const TCHAR* TargetNames[]={TEXT("Planet"),TEXT("Eigener Planet"),TEXT("Feindlicher Planet"),TEXT("Eigenes Schiff"),TEXT("Feindliches Schiff"),TEXT("Anderes Reich")};
    for (const auto& Ability:FPaxCampaignAbilityCatalog::Definitions())
    {
        const auto Cmd=AbilityCommand(Ability.Id);const auto Result=Domain->CanCommand(Cmd);
        Text(Actions,CatalogDisplayName(Ability),22);Text(Actions,CatalogDisplayDescription(Ability),16,true);
        Text(Actions,FPaxLocalization::Format(TEXT("Ziel: %s · Abklingzeit %.1f s"),*FPaxLocalization::Translate(TargetNames[static_cast<int32>(Ability.Target)]),Ability.CooldownTicks*FPaxCampaign::TickSeconds),14,true);
        FPaxCampaignStock Cost;
        Cost.Energy = Ability.EnergyCost;
        Cost.Alloys = Ability.AlloyCost;
        Cost.Influence = Ability.InfluenceCost;
        AddCostReadout(Actions, Cost);
        if (!Ability.RequiredStatKey.empty())
        {
            const auto* Stat=FPaxResearchCatalog::StatByKey(Ability.RequiredStatKey);
            Text(Actions,FPaxLocalization::Format(TEXT("Benötigt: %s"),*(Stat?Ui(Stat->Name):Ui(Ability.RequiredStatKey))),14,true);
        }
        auto* Control = Button(Actions,CatalogDisplayName(Ability),TEXT("EmpireAbility"),Ability.Id,0,NAME_None,
            Result.Ok()&&!Campaign->IsCommandPending(),Availability(Result));
        auto* Status = Text(Actions,Availability(Result),12,true);
        BindWorkspaceGate(Control, Cmd, Status, FString(), true);
    }
    Heading(Body,TEXT("Chronik"),TEXT("Neueste Ereignisse zuerst. Kategorie wählen, um die Liste zu filtern."));
    auto* FilterRow=WidgetTree->ConstructWidget<UHorizontalBox>();Body->AddChildToVerticalBox(FilterRow);
    const TCHAR* FilterNames[]={TEXT("Alle"),TEXT("Militär"),TEXT("Forschung"),TEXT("Reich")};
    for (int32 Index=0;Index<4;++Index)
    {
        auto* FilterButton=Button(MenuActionCell(FilterRow),FilterNames[Index],TEXT("ChronicleFilter"),Index,0,
            FName(*FString::Printf(TEXT("ChronicleFilter%d"),Index)));
        FPaxUiTheme::ApplyButton(FilterButton,EPaxUiTone::Navigation,ChronicleFilter==Index);
    }
    const auto Entries=PaxChronicle::Build(*Domain,Player,static_cast<PaxChronicle::EPaxChronicleFilter>(FMath::Clamp(ChronicleFilter,0,3)),8);
    if (Entries.IsEmpty()) {Text(Body,TEXT("Noch keine Ereignisse aufgezeichnet."),16,true);}
    for (const auto& Entry:Entries)
    {
        Text(Body,FPaxLocalization::Format(TEXT("%s · %s"),*Entry.TimeText,*FPaxLocalization::Translate(Entry.Title)),16,false);
        Text(Body,FPaxLocalization::Translate(Entry.Detail),14,true);
        if (Entry.BattleId>0)
        {
            Button(Body,TEXT("Gefechtsbericht öffnen"),TEXT("SelectBattle"),Entry.BattleId,0,
                FName(*FString::Printf(TEXT("ChronicleBattle%llu"),static_cast<unsigned long long>(Entry.Sequence))));
        }
    }
}

void UPaxAppShellWidget::HandleAbilityTargetChanged(FString Value,ESelectInfo::Type Method)
{
    if (bUpdatingAbilityControls) {return;}
    AbilityPlanetId=FCString::Atoi(*AbilityPlanetChoice->GetSelectedOption());
    AbilityShipId=FCString::Atoi(*AbilityShipChoice->GetSelectedOption());
    AbilitySourceId=FCString::Atoi(*AbilitySourceChoice->GetSelectedOption());
    AbilityEmpireId=FCString::Atoi(*AbilityEmpireChoice->GetSelectedOption());
    AbilityTechId=FCString::Atoi(*AbilityTechChoice->GetSelectedOption());
    if (!RefreshLiveWorkspace()) { bPageDirty = true; }
}

void UPaxAppShellWidget::HandleAbilityAmountChanged(const FText& Value)
{
    AbilityAmount = Value.ToString();
    if (!bUpdatingAbilityControls && !RefreshLiveWorkspace()) { bPageDirty = true; }
}
