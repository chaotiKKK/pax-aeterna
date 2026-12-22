#include "PaxAppShellWidget.h"
#include "PaxCatalogPresentation.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignBriefing.h"
#include "PaxCampaignGoal.h"
#include "PaxCampaignDiplomacy.h"
#include "PaxGameUserSettings.h"
#include "PaxHullPanel.h"
#include "PaxShellActionButton.h"
#include "PaxUiTheme.h"
#include "FPaxCampaignAbilities.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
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
    auto* PageBody=Bodies[EPaxAppScreen::Empire].Get();const auto& State=Domain->GetState();const int32 Player=Campaign->GetPlayerEmpireId();
    if (AbilityAmountInput) {AbilityAmount=AbilityAmountInput->GetText().ToString();}
    bUpdatingAbilityControls=true;
    UVerticalBox* Body=PageBody;
    // The overview scrolls as one page on every viewport: once the chronicle has entries,
    // the economy block, the column row and the chronicle no longer fit one fixed frame.
    auto* Scroll=WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(),TEXT("EmpireScroll"));
    Scroll->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
    if(auto* ScrollSlot=PageBody->AddChildToVerticalBox(Scroll)){ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));}
    Body=WidgetTree->ConstructWidget<UVerticalBox>();
    Body->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Scroll->AddChild(Body);
    // The campaign goal is a rule stored in the campaign setup, not a local preference.
    // The viewed empire is the local player, also after a local empire switch.
    const int32 GoalOwner = Player;
    const auto Goal = FPaxCampaignGoalTracker::Evaluate(*Domain, GoalOwner, static_cast<EPaxCampaignGoal>(FMath::Clamp(State.Setup.CampaignGoal, 0, 3)));
    Heading(Body,TEXT("Reich"),TEXT("Diplomatie, Aufklärung und strategische Fähigkeiten. Forschung, Ziel und Ressourcen bestimmen die verfügbaren Befehle."));
    if (auto* GoalLine = Text(Body, FPaxCampaignGoalTracker::Headline(Goal, Player != GoalOwner) + TEXT(" – ") + FPaxCampaignGoalTracker::ShortDescription(Goal.Goal), 14, true, TEXT("CampaignGoalSummary")))
    {
        const int32 WarnLevel = Goal.Goal == EPaxCampaignGoal::Free || Goal.bReached ? 0
            : FMath::Max(FPaxCampaignGoalTracker::WarningLevel(Goal), State.GoalWarningLevel);
        if (WarnLevel >= 1) { GoalLine->SetColorAndOpacity(FSlateColor(WarnLevel >= 2 ? FPaxUiTheme::Coral() : FPaxUiTheme::Amber())); }
    }
    // The rival pursues the same campaign goal and can win with it.
    if (Goal.Goal != EPaxCampaignGoal::Free)
    {
        for (const auto& Empire : State.Empires)
        {
            if (Empire.Id == GoalOwner) { continue; }
            const auto RivalGoal = FPaxCampaignGoalTracker::Current(*Domain, Empire.Id);
            auto* RivalLine = Text(Body, FPaxCampaignGoalTracker::OpponentHeadline(RivalGoal, Ui(Empire.Race.Name)), 14, true, TEXT("CampaignGoalRivalSummary"));
            const int32 RivalWarn = RivalGoal.bReached ? 0 : FPaxCampaignGoalTracker::WarningLevel(RivalGoal);
            if (RivalWarn >= 1) { RivalLine->SetColorAndOpacity(FSlateColor(RivalWarn >= 2 ? FPaxUiTheme::Coral() : FPaxUiTheme::Amber())); }
            break;
        }
    }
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
    // Desktop keeps a bounded row so the diplomacy card stays whole inside its column
    // scroll; compact stretches the row inside the scrolling page.
    auto* Row=Columns(Body,bCompactViewport?0.f:420.f);auto* Targets=Column(Row,350);auto* Actions=Column(Row);
    // The diplomacy card is the first decision panel of the action column; the
    // page header keeps its height so the column scroll and pointer tests stay intact.
    BuildDiplomacyCard(Actions,*Domain,Player);
    BuildFrontierPanel(Actions);
    BuildFreePortPanel(Actions);
    BuildDecisionEventPanel(Actions);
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
    if (auto* PageScroll=Cast<UScrollBox>(PageBody->GetChildAt(0))) { Scrolls.Add(EPaxAppScreen::Empire,PageScroll); }
}

void UPaxAppShellWidget::BuildDiplomacyCard(UVerticalBox* Body,const FPaxCampaign& Domain,int32 Player)
{
    if (!Body) { return; }
    DiplomacyPendingText.Reset();
    const FPaxCampaignEmpire* Rival=nullptr;
    for (const auto& Empire:Domain.GetState().Empires) { if (Empire.Id!=Player) { Rival=&Empire; break; } }
    if (!Rival) { return; }
    const FPaxCampaignRelation* Stored=Domain.FindRelation(Player,Rival->Id);
    const FPaxCampaignRelation Relation=Stored?*Stored:FPaxCampaignRelation();
    auto* Card=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("DiplomacyCard"));
    FPaxUiTheme::ApplyPanel(Card,true);
    Card->SetPadding(FMargin(14,10));
    auto* Layout=WidgetTree->ConstructWidget<UVerticalBox>();
    Layout->SetVisibility(ESlateVisibility::HitTestInvisible);
    Card->SetContent(Layout);
    Text(Layout,TEXT("Diplomatie"),22,false,TEXT("DiplomacyCardTitle"));
    const float WrapWidth=bCompactViewport?400.f:760.f;
    const float CellWidth=bCompactViewport?200.f:360.f;
    Text(Layout,PaxDiplomacy::RelationText(Ui(Rival->Race.Name),Relation),16,false,TEXT("DiplomacyValueText"));
    auto* Bar=WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(),TEXT("DiplomacyValueBar"));
    Bar->SetVisibility(ESlateVisibility::HitTestInvisible);
    Bar->SetPercent(FMath::Clamp(Relation.Value/100.f,0.f,1.f));
    Bar->SetToolTip(nullptr);
    FPaxUiTheme::ApplyProgress(Bar,EPaxUiMetric::Influence);
    auto* BarSize=WidgetTree->ConstructWidget<USizeBox>();
    BarSize->SetHeightOverride(6.f);
    BarSize->SetVisibility(ESlateVisibility::HitTestInvisible);
    BarSize->SetContent(Bar);
    if (auto* BarSlot=Layout->AddChildToVerticalBox(BarSize)) { BarSlot->SetPadding(FMargin(0,2,0,6)); }
    auto* Delta=Text(Layout,PaxDiplomacy::ChangeText(Relation),14,true,TEXT("DiplomacyDeltaText"));
    Delta->SetColorAndOpacity(FSlateColor(Relation.LastDelta>0?FPaxUiTheme::Ready():Relation.LastDelta<0?FPaxUiTheme::Coral():FPaxUiTheme::Secondary()));
    Text(Layout,PaxDiplomacy::RuleSummary(),12,true,TEXT("DiplomacyRuleText"))->SetWrapTextAt(WrapWidth);
    const auto MakeCommand=[this,Rival](int32 AbilityId)
    {
        auto Cmd=Command(EPaxCampaignCommandKind::Ability);Cmd.DefinitionId=AbilityId;Cmd.X=Rival->Id;return Cmd;
    };
    // Disabled card actions name missing research first, then the campaign rule reason.
    const auto ActionStatus=[this,&Domain,Player](int32 AbilityId,const FPaxCampaignResult& Result)
    {
        return AbilityLockReason(Domain,Player,AbilityId,Result);
    };
    if (Relation.PendingFromEmpireId>=0)
    {
        const auto* Sender=Domain.FindEmpire(Relation.PendingFromEmpireId);
        const uint64_t Now=Domain.GetState().Tick;
        const uint64_t Remaining=Relation.OfferExpiresTick>Now?Relation.OfferExpiresTick-Now:0;
        const int32 SecondsLeft=static_cast<int32>(FMath::Min<uint64>(Remaining,999999ull)/10);
        DiplomacyPendingText=Text(Layout,FPaxLocalization::Format(TEXT("Offenes Angebot von %s: %s · läuft in %d s ab."),*(Sender?Ui(Sender->Race.Name):FString(TEXT("?"))),*PaxDiplomacy::LevelName(static_cast<EPaxCampaignRelation>(FMath::Clamp(Relation.PendingLevel,0,4))),SecondsLeft),14,false,TEXT("DiplomacyPendingText"));
        const int32 AcceptId=static_cast<int32>(EPaxCampaignAbility::AcceptDiplomacy);
        const auto Cmd=MakeCommand(AcceptId);const auto Result=Domain.CanCommand(Cmd);
        const FString Reason=ActionStatus(AcceptId,Result);
        auto* Accept=Button(Layout,TEXT("Angebot annehmen"),TEXT("DiplomacyAction"),AcceptId,Rival->Id,TEXT("DiplomacyAccept"),Result.Ok()&&!Campaign->IsCommandPending(),Reason);
        if (Result.Ok()) { FPaxUiTheme::ApplyButton(Accept,EPaxUiTone::Action); } else { Text(Layout,Reason,12,true); }
    }
    // Six actions in a 2 x 3 grid keep the card compact inside the desktop action column.
    // The compact viewport stacks them in one column so long labels still fit at large text sizes.
    auto* Grid=WidgetTree->ConstructWidget<UVerticalBox>();
    Grid->SetVisibility(ESlateVisibility::HitTestInvisible);
    Layout->AddChildToVerticalBox(Grid);
    TArray<UHorizontalBox*> GridRows;
    const int32 GridRowCount=bCompactViewport?6:3;
    for (int32 Index=0;Index<GridRowCount;++Index)
    {
        auto* GridRow=WidgetTree->ConstructWidget<UHorizontalBox>();
        GridRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        Grid->AddChildToVerticalBox(GridRow);
        GridRows.Add(GridRow);
    }
    const auto AddCell=[this,&Domain,&MakeCommand,&ActionStatus,Rival,CellWidth](UHorizontalBox* Row,int32 AbilityId,const FString& Label,FName Name,EPaxUiTone Tone)
    {
        auto* Cell=WidgetTree->ConstructWidget<UVerticalBox>();
        Cell->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        if (auto* CellSlot=Row->AddChildToHorizontalBox(Cell)) { CellSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); CellSlot->SetPadding(FMargin(0,0,4,0)); CellSlot->SetVerticalAlignment(VAlign_Top); }
        const auto Cmd=MakeCommand(AbilityId);const auto Result=Domain.CanCommand(Cmd);
        const FString Reason=ActionStatus(AbilityId,Result);
        auto* Control=Button(Cell,Label,TEXT("DiplomacyAction"),AbilityId,Rival->Id,Name,Result.Ok()&&!Campaign->IsCommandPending(),Reason);
        // Every row keeps a named hint so the live refresh can show the lock reason, collapse it
        // when the action becomes free and enable or lock the fixed rival target without a rebuild.
        auto* Hint=Text(Cell,Result.Ok()?FString():Reason,12,true,FName(*FString::Printf(TEXT("DiplomacyHint%d"),AbilityId)));
        if (Hint) { Hint->SetWrapTextAt(CellWidth); Hint->SetVisibility(Result.Ok()?ESlateVisibility::Collapsed:ESlateVisibility::Visible); BindWorkspaceGate(Control,Cmd,Hint,FString(),true,true,true); }
        if (Result.Ok()) { FPaxUiTheme::ApplyButton(Control,Tone); }
    };
    const auto GridRowFor=[this,&GridRows](int32 GridIndex){return GridRows[bCompactViewport?GridIndex:GridIndex/2];};
    const EPaxCampaignRelation Levels[]={EPaxCampaignRelation::Contact,EPaxCampaignRelation::Trade,EPaxCampaignRelation::Alliance,EPaxCampaignRelation::Federation};
    const int32 OfferIds[]={static_cast<int32>(EPaxCampaignAbility::OfferContact),static_cast<int32>(EPaxCampaignAbility::OfferTrade),static_cast<int32>(EPaxCampaignAbility::OfferAlliance),static_cast<int32>(EPaxCampaignAbility::OfferFederation)};
    const FName OfferNames[]={TEXT("DiplomacyOfferContact"),TEXT("DiplomacyOfferTrade"),TEXT("DiplomacyOfferAlliance"),TEXT("DiplomacyOfferFederation")};
    for (int32 Index=0;Index<4;++Index)
    {
        const FString Label=FPaxLocalization::Format(TEXT("%s anbieten (ab %d)"),*PaxDiplomacy::LevelName(Levels[Index]),FPaxCampaign::DiplomacyThresholdFor(Levels[Index]));
        AddCell(GridRowFor(Index),OfferIds[Index],Label,OfferNames[Index],EPaxUiTone::Action);
    }
    const int32 GiftId=static_cast<int32>(EPaxCampaignAbility::SendGift);
    const auto* Gift=FPaxCampaignAbilityCatalog::Find(GiftId);
    AddCell(GridRowFor(4),GiftId,FPaxLocalization::Format(TEXT("Geschenk senden (+%d · %d Einfluss)"),FPaxCampaign::DiplomacyGiftDelta,Gift?Gift->InfluenceCost:0),TEXT("DiplomacyGift"),EPaxUiTone::Action);
    const int32 WarId=static_cast<int32>(EPaxCampaignAbility::DeclareWar);
    AddCell(GridRowFor(5),WarId,FPaxLocalization::Format(TEXT("Krieg erklären (%s)"),*PaxDiplomacy::DeltaText(FPaxCampaign::DiplomacyWarDelta)),TEXT("DiplomacyWar"),EPaxUiTone::Danger);
    if (bCompactViewport) { Body->AddChildToVerticalBox(Card)->SetPadding(FMargin(0,0,0,10)); }
    else
    {
        auto* Size=WidgetTree->ConstructWidget<USizeBox>();
        Size->SetWidthOverride(820.f);
        Size->SetContent(Card);
        if (auto* CardSlot=Body->AddChildToVerticalBox(Size))
        {
            CardSlot->SetPadding(FMargin(0,0,0,10));
            CardSlot->SetHorizontalAlignment(HAlign_Left);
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
