#include "PaxAppShellWidget.h"
#include "PaxCatalogPresentation.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "PaxUiTheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/EditableTextBox.h"
#include "Components/SizeBox.h"
#include <algorithm>

namespace
{
    FString FeedbackUi(const std::string& Value) {return UTF8_TO_TCHAR(Value.c_str());}
    FString FeedbackSystem(const FPaxCampaign& Domain,int32 SystemId)
    {const auto* System=Domain.FindSystem(SystemId);return System?FeedbackUi(System->Name):TEXT("Unbekannter Ort");}
    FString FeedbackPlanet(const FPaxCampaign& Domain,int32 PlanetId)
    {const auto* Planet=Domain.FindPlanet(PlanetId);return Planet?FString::Printf(TEXT("%s %d"),*FeedbackSystem(Domain,Planet->SystemId),Planet->OrbitIndex+1):TEXT("Früherer Standort");}
    FString FeedbackShip(const FPaxCampaign& Domain,int32 ShipId)
    {
        const auto* Ship=Domain.FindShip(ShipId);const auto* Design=Ship?Domain.FindDesign(Ship->DesignId,Ship->DesignRevision):nullptr;
        return Design?FString::Printf(TEXT("%s #%d"),*FeedbackUi(Design->Name),ShipId):FString::Printf(TEXT("Schiff #%d"),ShipId);
    }
    const TCHAR* FeedbackKind(EPaxCampaignEventKind Kind)
    {
        switch(Kind)
        {
        case EPaxCampaignEventKind::ResearchCompleted:return TEXT("Forschung abgeschlossen");
        case EPaxCampaignEventKind::BuildingCompleted:return TEXT("Ausbau fertig");
        case EPaxCampaignEventKind::ShipCompleted:return TEXT("Schiff einsatzbereit");
        case EPaxCampaignEventKind::RefitCompleted:return TEXT("Umrüstung abgeschlossen");
        case EPaxCampaignEventKind::Colonized:return TEXT("Kolonie gegründet");
        case EPaxCampaignEventKind::Arrived:return TEXT("Flotte angekommen");
        case EPaxCampaignEventKind::BattleStarted:return TEXT("Gefecht begonnen");
        case EPaxCampaignEventKind::BattleEnded:return TEXT("Gefechtsbericht bereit");
        case EPaxCampaignEventKind::ShipDestroyed:return TEXT("Schiff verloren");
        case EPaxCampaignEventKind::FlagshipLost:return TEXT("Kommandoschiff verloren");
        default:return TEXT("Neues Ereignis");
        }
    }
    const TCHAR* FeedbackEndReason(EPaxCampaignBattleEndReason Reason)
    {
        switch(Reason)
        {
        case EPaxCampaignBattleEndReason::Destruction:return TEXT("Gegenseite ausgeschaltet");
        case EPaxCampaignBattleEndReason::MutualDestruction:return TEXT("Gegenseitige Vernichtung");
        case EPaxCampaignBattleEndReason::Retreat:return TEXT("Rückzug");
        case EPaxCampaignBattleEndReason::Diplomacy:return TEXT("Diplomatisches Ende");
        case EPaxCampaignBattleEndReason::Capture:return TEXT("Übernahme");
        default:return TEXT("Nicht aufgezeichnet");
        }
    }

    struct FTacticCopy
    {
        EPaxCampaignTactic Tactic;
        const TCHAR* Title;
        const TCHAR* Doctrine;
        const TCHAR* Meta;
        const TCHAR* Hint;
    };
    const FTacticCopy& TacticCopy(EPaxCampaignTactic Tactic)
    {
        static const FTacticCopy Copies[] = {
            {EPaxCampaignTactic::Hold, TEXT("HALTEN"), TEXT("+10 % Treffer · −10 % Hülle"),
                TEXT("Rückt bis Waffenreichweite vor · hält Position"),
                TEXT("Halten: +10 % Trefferchance und −10 % eingehender Hüllenschaden; rückt bis zur Waffenreichweite vor und hält dann die Position.")},
            {EPaxCampaignTactic::Breakthrough, TEXT("DURCHBRUCH"), TEXT("+25 % Schaden · 130 % Tempo"),
                TEXT("−5 % Ausweichen · schließt auf"),
                TEXT("Durchbruch: +25 % Angriffsschaden, 130 % Tempo und kürzerer Gefechtsabstand; −5 % Ausweichen, weil der Vorstoß die Deckung öffnet.")},
            {EPaxCampaignTactic::Shield, TEXT("SCHIRM"), TEXT("−10 % Schaden · +5 Schildregen"),
                TEXT("+15 % Absorption · 80 % Tempo"),
                TEXT("Schirm: −10 % Angriffsschaden, +5 Prozentpunkte Schildregeneration, +15 % Absorption und −10 % eingehender Hüllenschaden; 80 % Tempo.")},
            {EPaxCampaignTactic::KeepRange, TEXT("DISTANZ"), TEXT("+10 % Ausweichen · −5 % Schaden"),
                TEXT("Standoff 72–90 % · weicht Nahkämpfen aus"),
                TEXT("Distanz: hält das Ziel in Reichweite der weitreichendsten einsatzbereiten Raumwaffe, +10 % Ausweichen, −5 % Angriffsschaden; weicht aus, wenn es zu nah kommt.")},
        };
        for(const FTacticCopy& Copy:Copies) {if(Copy.Tactic==Tactic) {return Copy;}}
        return Copies[0];
    }

    const TCHAR* FeedbackCaption(EPaxCampaignEventKind Kind)
    {
        switch(Kind)
        {
        case EPaxCampaignEventKind::ResearchCompleted:return TEXT("Forschung");
        case EPaxCampaignEventKind::BuildingCompleted:return TEXT("Ausbau");
        case EPaxCampaignEventKind::ShipCompleted:return TEXT("Neubau");
        case EPaxCampaignEventKind::RefitCompleted:return TEXT("Umrüstung");
        case EPaxCampaignEventKind::Colonized:return TEXT("Kolonie");
        case EPaxCampaignEventKind::Arrived:return TEXT("Ankunft");
        case EPaxCampaignEventKind::BattleStarted:return TEXT("Gefecht");
        case EPaxCampaignEventKind::BattleEnded:return TEXT("Bericht");
        case EPaxCampaignEventKind::ShipDestroyed:return TEXT("Verlust");
        case EPaxCampaignEventKind::FlagshipLost:return TEXT("Flaggschiffverlust");
        default:return TEXT("Ereignis");
        }
    }
}

void UPaxAppShellWidget::PrimeFeedbackCursor()
{
    FeedbackEvents.Reset();FeedbackActions.Reset();FeedbackPage=0;FeedbackRailSignature=MAX_uint64;
    FeedbackGeneration=Campaign?Campaign->GetPresentationGeneration():0;
    FeedbackPlayer=Campaign?Campaign->GetPlayerEmpireId():-1;
    const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;
    FeedbackSequence=Domain&&Domain->GetState().NextEventSequence>0?Domain->GetState().NextEventSequence-1:0;
}

bool UPaxAppShellWidget::IsRelevantFeedback(const FPaxCampaignEvent& Event) const
{
    const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;if (!Domain) {return false;}
    const int32 Player=Campaign->GetPlayerEmpireId();
    if (Event.Kind==EPaxCampaignEventKind::BattleStarted||Event.Kind==EPaxCampaignEventKind::BattleEnded)
    {
        if(const auto* Report=Domain->GetBattleReport(Event.EntityId))
        {for(const auto& Side:Report->Sides) {if(Side.EmpireId==Player) {return true;}}}
        if(const auto* Battle=Domain->FindBattle(Event.EntityId))
        {for(int32 Id:Battle->ShipIds) {const auto* Ship=Domain->FindShip(Id);if(Ship&&Ship->OwnerEmpireId==Player) {return true;}}}
        return false;
    }
    if (Event.EmpireId!=Player) {return false;}
    return Event.Kind==EPaxCampaignEventKind::ResearchCompleted||Event.Kind==EPaxCampaignEventKind::BuildingCompleted
        ||Event.Kind==EPaxCampaignEventKind::ShipCompleted||Event.Kind==EPaxCampaignEventKind::RefitCompleted
        ||Event.Kind==EPaxCampaignEventKind::Colonized||Event.Kind==EPaxCampaignEventKind::Arrived
        ||Event.Kind==EPaxCampaignEventKind::ShipDestroyed||Event.Kind==EPaxCampaignEventKind::FlagshipLost;
}

void UPaxAppShellWidget::CollectFeedbackEvents()
{
    if (!Campaign||!Campaign->HasActiveGame()) {return;}
    if(FeedbackGeneration!=Campaign->GetPresentationGeneration()||FeedbackPlayer!=Campaign->GetPlayerEmpireId())
    {PrimeFeedbackCursor();return;}
    for(const auto& Event:Campaign->GetCampaign()->GetState().Events)
    {
        if(Event.Sequence<=FeedbackSequence) {continue;}
        FeedbackSequence=Event.Sequence;
        if(!IsRelevantFeedback(Event)) {continue;}
        FeedbackEvents.Insert(Event,0);
        if(FeedbackEvents.Num()>24) {FeedbackEvents.SetNum(24);}
        FeedbackPage=0;
        FeedbackRailSignature=MAX_uint64;
    }
}

void UPaxAppShellWidget::RefreshFeedbackRail()
{
    if(!EventRail) {return;}
    const bool Active=Campaign&&Campaign->HasActiveGame()&&Campaign->IsNetworkSynchronized()&&CurrentScreen>=EPaxAppScreen::Galaxy;
    const int32 Capacity=bCompactViewport?2:3;
    const uint64 Signature=(FeedbackSequence*1315423911ULL)^(uint64(FeedbackEvents.Num())<<8)
        ^(uint64(Capacity)<<4)^uint64(Active)^(uint64(FeedbackPage)<<16);
    const auto RailVisibility=Active&&!FeedbackEvents.IsEmpty()?ESlateVisibility::SelfHitTestInvisible:ESlateVisibility::Collapsed;
    if(EventRail->GetVisibility()!=RailVisibility) { EventRail->SetVisibility(RailVisibility); }
    if(Signature==FeedbackRailSignature) {return;}
    bool bPressed=false;
    UWidgetTree::ForWidgetAndChildren(EventRail, [&bPressed](UWidget* Widget)
    {
        if (const auto* Action=Cast<UPaxShellActionButton>(Widget)) { bPressed|=Action->IsPressed(); }
    });
    if (Active&&bPressed) { return; }
    FeedbackRailSignature=Signature;EventRail->ClearChildren();FeedbackActions.Reset();
    if(!Active||FeedbackEvents.IsEmpty()) {return;}
    const auto& Domain=*Campaign->GetCampaign();
    FeedbackPage=FMath::Clamp(FeedbackPage,0,FMath::Max(0,(FeedbackEvents.Num()-1)/Capacity));
    const int32 First=FeedbackPage*Capacity;
    for(int32 Index=First;Index<FMath::Min(FeedbackEvents.Num(),First+Capacity);++Index)
    {
        const auto& Event=FeedbackEvents[Index];
        auto* Card=WidgetTree->ConstructWidget<UVerticalBox>();
        auto* CardSlot=EventRail->AddChildToHorizontalBox(Card);CardSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));CardSlot->SetPadding(FMargin(4,1,4,1));
        const FString Kind=FeedbackKind(Event.Kind);
        FString Detail=FeedbackSystem(Domain,Event.SystemId),Action=TEXT("Ort ansehen");
        if(Event.Kind==EPaxCampaignEventKind::ResearchCompleted)
        {
            const auto* Tech=FPaxCampaignCatalog::Tech(Event.EntityId);Detail=Tech?FeedbackUi(Tech->Name):TEXT("Forschung abgeschlossen");Action=TEXT("Freischaltung ansehen");
        }
        else if(Event.Kind==EPaxCampaignEventKind::BuildingCompleted)
        {
            const auto* Building=FPaxCampaignCatalog::Building(Event.EntityId);
            Detail=(Building?CatalogDisplayName(*Building):TEXT("Ausbau"))+TEXT(" · ")+(Event.PlanetId?FeedbackPlanet(Domain,Event.PlanetId):Detail+TEXT(" · Ort nicht aufgezeichnet"));
            Action=Event.PlanetId?TEXT("Standort öffnen"):TEXT("System ansehen");
        }
        else if(Event.Kind==EPaxCampaignEventKind::ShipCompleted||Event.Kind==EPaxCampaignEventKind::RefitCompleted||Event.Kind==EPaxCampaignEventKind::Arrived)
        {Detail=FeedbackShip(Domain,Event.EntityId)+TEXT(" · ")+Detail;Action=TEXT("Schiff auswählen");}
        else if(Event.Kind==EPaxCampaignEventKind::Colonized) {Detail=FeedbackPlanet(Domain,Event.EntityId);Action=TEXT("Kolonie öffnen");}
        else if(Event.Kind==EPaxCampaignEventKind::BattleStarted)
        {const auto* Battle=Domain.FindBattle(Event.EntityId);Action=Battle&&Battle->bActive?TEXT("Zum Gefecht"):TEXT("Bericht öffnen");}
        else if(Event.Kind==EPaxCampaignEventKind::BattleEnded) {Action=TEXT("Bericht öffnen");}
        // Opaque handles are never reused across a campaign replacement. A stale
        // Slate button cannot accidentally target a new event with the same sequence.
        if(NextFeedbackAction<MAX_int32)
        {
            const int32 Handle=NextFeedbackAction++;FeedbackActions.Add(Handle,Event);
            FName WidgetName(*FString::Printf(TEXT("FeedbackEvent_%llu"),static_cast<unsigned long long>(Event.Sequence)));
            if(FindObjectFast<UObject>(WidgetTree.Get(),WidgetName)) {WidgetName=MakeUniqueObjectName(WidgetTree.Get(),UPaxShellActionButton::StaticClass(),WidgetName);}
            auto* Open=Button(Card,FString(FeedbackCaption(Event.Kind))+TEXT(" · ")+Detail,TEXT("FeedbackEvent"),Handle,0,WidgetName);
            FPaxUiTheme::SetToolTipText(Open, FText::FromString(Kind+TEXT(" · ")+Detail+TEXT("\n")+Action));
            if(Event.Kind==EPaxCampaignEventKind::BattleStarted||Event.Kind==EPaxCampaignEventKind::ShipDestroyed||Event.Kind==EPaxCampaignEventKind::FlagshipLost)
            {FPaxUiTheme::ApplyButton(Open,EPaxUiTone::Danger);}
        }
    }
    if(FeedbackEvents.Num()>Capacity)
    {
        auto* More=WidgetTree->ConstructWidget<UVerticalBox>();EventRail->AddChildToHorizontalBox(More)->SetPadding(FMargin(2,1));
        Button(More,FString::Printf(TEXT("Weitere · %d/%d"),FeedbackPage+1,(FeedbackEvents.Num()+Capacity-1)/Capacity),TEXT("FeedbackMore"));
    }
    auto* Dismiss=WidgetTree->ConstructWidget<UVerticalBox>();EventRail->AddChildToHorizontalBox(Dismiss)->SetPadding(FMargin(2,1));
    Button(Dismiss,TEXT("Ausblenden"),TEXT("FeedbackClear"));
}

bool UPaxAppShellWidget::HandleFeedbackAction(UPaxShellActionButton* Control)
{
    if(Control->Action==TEXT("FeedbackClear"))
    {FeedbackEvents.Reset();FeedbackActions.Reset();FeedbackPage=0;FeedbackRailSignature=MAX_uint64;RefreshFeedbackRail();return true;}
    if(Control->Action==TEXT("FeedbackMore"))
    {const int32 FeedbackPages=FMath::Max(1,(FeedbackEvents.Num()+(bCompactViewport?1:2))/(bCompactViewport?2:3));FeedbackPage=(FeedbackPage+1)%FeedbackPages;FeedbackRailSignature=MAX_uint64;RefreshFeedbackRail();return true;}
    if(Control->Action==TEXT("FeedbackBattleLocation"))
    {SelectSystem(Control->Id);ShowScreen(EPaxAppScreen::Galaxy);OnSystemFocusRequested.Broadcast(Control->Id);return true;}
    if(Control->Action==TEXT("FeedbackSelectShip")) {SelectShip(Control->Id);return true;}
    if(Control->Action!=TEXT("FeedbackEvent")) {return false;}
    const auto* Stored=FeedbackActions.Find(Control->Id);
    if(!Stored||!Campaign||FeedbackGeneration!=Campaign->GetPresentationGeneration()) {return true;}
    const FPaxCampaignEvent Event=*Stored;const auto& Domain=*Campaign->GetCampaign();
    if(!IsRelevantFeedback(Event)) {return true;}
    if(Event.Kind==EPaxCampaignEventKind::ResearchCompleted)
    {ShowScreen(EPaxAppScreen::Research);SelectResearch(Event.EntityId);return true;}
    if(Event.Kind==EPaxCampaignEventKind::BuildingCompleted&&Event.PlanetId)
    {
        const auto* Planet=Domain.FindPlanet(Event.PlanetId);
        if(Planet&&!Planet->bDestroyed&&Planet->OwnerEmpireId==Campaign->GetPlayerEmpireId())
        {SelectedPlanetId=Planet->Id;SelectedSystemId=Planet->SystemId;if(!NavigateUnlock(EUnlockKind::Building,Event.EntityId)){ShowPlanet(Planet->Id);}return true;}
    }
    if(Event.Kind==EPaxCampaignEventKind::Colonized) {ShowPlanet(Event.EntityId);return true;}
    if(Event.Kind==EPaxCampaignEventKind::ShipCompleted||Event.Kind==EPaxCampaignEventKind::RefitCompleted||Event.Kind==EPaxCampaignEventKind::Arrived)
    {
        const auto* Ship=Domain.FindShip(Event.EntityId);
        if(Ship&&Ship->Hull>0&&Ship->OwnerEmpireId==Campaign->GetPlayerEmpireId()) {SelectShip(Ship->Id);return true;}
    }
    if(Event.Kind==EPaxCampaignEventKind::BattleStarted||Event.Kind==EPaxCampaignEventKind::BattleEnded)
    {if(Domain.FindBattle(Event.EntityId)||Domain.GetBattleReport(Event.EntityId)) {SelectedBattleId=Event.EntityId;ShowScreen(EPaxAppScreen::Battle);return true;}}
    if(Domain.FindSystem(Event.SystemId)) {SelectSystem(Event.SystemId);ShowScreen(EPaxAppScreen::Galaxy);OnSystemFocusRequested.Broadcast(Event.SystemId);}
    return true;
}

void UPaxAppShellWidget::RefreshDesignComparison()
{
    if(!DesignComparisonText||!Campaign||!bHasComparisonBase) {return;}
    const auto& Domain=*Campaign->GetCampaign();const auto& Base=ComparisonBase;
    const auto* Hull=Domain.GetHullDefinition(Draft.HullId);
    const auto BaseCost=Domain.DesignCost(Base),CurrentCost=Domain.DesignCost(Draft);
    const int32 BaseHull=Domain.GetDesignHull(Base),CurrentHull=Domain.GetDesignHull(Draft);
    const int32 BaseShield=Domain.GetDesignShield(Base),CurrentShield=Domain.GetDesignShield(Draft);
    const int32 BasePower=Domain.GetDesignPowerOutput(Base),CurrentPower=Domain.GetDesignPowerOutput(Draft);
    const int32 BaseDraw=Domain.DesignPowerDraw(Base),CurrentDraw=Domain.DesignPowerDraw(Draft);
    FString Value=FString::Printf(TEXT("Ausgang: %s\nHülle %d → %d (%+d) · Schild %d → %d (%+d)\nGeschwindigkeit %.1f %% → %.1f %%\nEnergie %d/%d → %d/%d · Reserve %+d\nSlots %d → %d / %d · Masse %d → %d / %d\nKosten E %d → %d · Legierungen %d → %d\n%s %d → %d · Forschung %d → %d\nUnterhalt %.2f → %.2f %s/min"),
        *FeedbackUi(Base.Name),BaseHull,CurrentHull,CurrentHull-BaseHull,BaseShield,CurrentShield,CurrentShield-BaseShield,
        Domain.GetDesignSpeedPermille(Base)/10.,Domain.GetDesignSpeedPermille(Draft)/10.,BaseDraw,BasePower,CurrentDraw,CurrentPower,CurrentPower-CurrentDraw,
        Domain.GetDesignUsedSlots(Base),Domain.GetDesignUsedSlots(Draft),Domain.GetDesignModuleSlots(Draft),Domain.GetDesignMass(Base),Domain.GetDesignMass(Draft),Hull?Hull->Mass:0,
        BaseCost.Energy,CurrentCost.Energy,BaseCost.Alloys,CurrentCost.Alloys,CampaignCurrencyCaption(),BaseCost.Influence,CurrentCost.Influence,BaseCost.Research,CurrentCost.Research,
        Domain.GetDesignUpkeepPerMinute(Base)/100.,Domain.GetDesignUpkeepPerMinute(Draft)/100.,CampaignCurrencyCaption());
    if(Hull&&!Hull->Role.empty()) {Value=TEXT("Rolle: ")+FeedbackUi(Hull->Role)+TEXT("\n")+Value;}
    const auto Profile=Domain.GetDesignWeaponProfile(Draft);
    Value+=FString::Printf(TEXT("\n\nNominales Waffenprofil · %d Waffen · %d Basissalven\nReichweite %d–%d · gemeinsamer Zyklus %.2f s\nTreffer, Zielschutz und Gefechtseffekte verändern das tatsächliche Ergebnis."),
        Profile.WeaponCount,Profile.BaseSalvoCount,Profile.MinimumRange,Profile.MaximumRange,Profile.NominalSharedCooldownTicks*FPaxCampaign::TickSeconds);
    for(const auto& Weapon:Profile.Weapons)
    {
        const auto* Module=Domain.GetModuleDefinition(Weapon.WeaponModuleId);
        Value+=FString::Printf(TEXT("\nSlot %d · %s: %d × %d Basis · Reichweite %d"),Weapon.SlotIndex+1,Module?*FeedbackUi(Module->Name):TEXT("Waffe"),Weapon.BaseSalvos,Weapon.DamagePerSalvo,Weapon.Range);
    }
    if(Hull&&Hull->BattleSpeed>0)
    {
        Value+=FString::Printf(TEXT("\nRumpfprofil: %s · Panzerung %d · Ausweichen %d %% · Gefechtstempo %d · Initiative %d"),
            *FeedbackUi(Hull->Role),Hull->Armour,Hull->EvasionPercent,Hull->BattleSpeed,Hull->Initiative);
    }
    const auto DraftEstimate=Domain.EstimateDesignCombat(Draft,Base);
    const auto BaseEstimate=Domain.EstimateDesignCombat(Base,Draft);
    Value+=FString::Printf(TEXT("\n\nGefechtsschätzung\n%s gegen %s: Treffer %d %% · Schild %d/Runde · Hülle %d/Runde · TTK ca. %d Runden\n%s gegen %s: Treffer %d %% · TTK ca. %d Runden\nNominalwerte ohne kritische Treffer, Punktverteidigung und Taktikboni."),
        *FeedbackUi(Draft.Name),*FeedbackUi(Base.Name),DraftEstimate.HitChancePercent,DraftEstimate.ShieldDamagePerRound,DraftEstimate.HullDamagePerRound,DraftEstimate.RoundsToKill,
        *FeedbackUi(Base.Name),*FeedbackUi(Draft.Name),BaseEstimate.HitChancePercent,BaseEstimate.RoundsToKill);
    DesignComparisonText->SetText(FText::FromString(Value));
}

bool UPaxAppShellWidget::StartInspectedHullCopy()
{
    if(!Campaign||InspectedPartKind!=EUnlockKind::Hull) {return false;}
    if(bHasPreservedWorkingDraft)
    {ShowUiFeedback(TEXT("Die vorherige Arbeitsfassung ist gesichert. Aktuelle Kopie bei Bedarf speichern und zuerst die vorherige Arbeitsfassung wiederherstellen."));return false;}
    const auto& Domain=*Campaign->GetCampaign();const int32 Player=Campaign->GetPlayerEmpireId();
    const auto* Hull=FPaxCampaignCatalog::Hull(InspectedPartId);
    if(!Hull||!Domain.HasTech(Player,Hull->RequiredTechId)) {return false;}
    FPaxCampaignDesign Candidate;Candidate.Id=0;Candidate.Revision=1;Candidate.OwnerEmpireId=Player;
    const FString WorkingName=DesignNameInput?DesignNameInput->GetText().ToString():FeedbackUi(Draft.Name);
    Candidate.HullId=Hull->Id;Candidate.Name=TCHAR_TO_UTF8(*(WorkingName.Left(22)+TEXT(" Kopie")));Candidate.ModuleIds.clear();
    bool Valid=false;
    for(const auto& Core:FPaxCampaignCatalog::Cores())
    {
        if((Core.Id>=1000)!=Domain.GetState().Setup.bExpandedCatalog||!Domain.HasTech(Player,Core.RequiredTechId)) {continue;}
        Candidate.CoreId=Core.Id;
        if(Domain.CanDesign(Player,Candidate.Name,Candidate.HullId,Candidate.CoreId,Candidate.ModuleIds).Ok()) {Valid=true;break;}
    }
    if(!Valid) {ShowUiFeedback(TEXT("Für diesen Rumpf fehlt ein passender erforschter Kern. Der bisherige Entwurf bleibt erhalten."));return false;}
    if(DesignNameInput) {Draft.Name=TCHAR_TO_UTF8(*DesignNameInput->GetText().ToString());}
    PreservedWorkingDraft=Draft;PreservedComparisonBase=ComparisonBase;bHasPreservedWorkingDraft=true;
    Draft=MoveTemp(Candidate);ComparisonBase=Draft;bHasComparisonBase=true;
    DesignNameInput=nullptr;OnDraftDesignChanged.Broadcast();RefreshPage();return true;
}

void UPaxAppShellWidget::RestoreWorkingDraft()
{
    if(!bHasPreservedWorkingDraft) {return;}
    Draft=PreservedWorkingDraft;ComparisonBase=PreservedComparisonBase;bHasComparisonBase=true;bHasPreservedWorkingDraft=false;
    DesignNameInput=nullptr;OnDraftDesignChanged.Broadcast();RefreshPage();
}

void UPaxAppShellWidget::BuildBattleReport(UVerticalBox* Parent,int32 BattleId)
{
    const auto& Domain=*Campaign->GetCampaign();const auto* Report=Domain.GetBattleReport(BattleId);
    if(!Report)
    {Text(Parent,TEXT("Für dieses frühere Gefecht wurden keine Detaildaten aufgezeichnet."),16,true);return;}
    FString Winner=TEXT("Kein Sieger");
    if(const auto* Empire=Domain.FindEmpire(Report->WinnerEmpireId)) {Winner=FeedbackUi(Empire->Race.Name);}
    const FString Summary=FString::Printf(TEXT("%s · %s\nSieger: %s\nDauer %.1f s"),*FeedbackSystem(Domain,Report->SystemId),FeedbackEndReason(Report->EndReason),*Winner,(Report->EndedTick-Report->StartedTick)*FPaxCampaign::TickSeconds);
    if(!BattleReportSummaryText)
    {BattleReportSummaryText=Text(Parent,Summary,18,true);BattleReportSummaryText->Rename(TEXT("BattleReportSummary"),WidgetTree.Get());}
    else {BattleReportSummaryText->RemoveFromParent();Parent->AddChildToVerticalBox(BattleReportSummaryText);BattleReportSummaryText->SetText(FText::FromString(Summary));}
    if(Report->bStatisticsTruncated) {Text(Parent,TEXT("Die statistische Obergrenze wurde erreicht. Summen sind unvollständig."),14,true);}
    for(const auto& Side:Report->Sides)
    {
        const auto* Empire=Domain.FindEmpire(Side.EmpireId);
        Heading(Parent,Empire?FeedbackUi(Empire->Race.Name):TEXT("Frühere Gefechtsseite"),Side.EmpireId==Campaign->GetPlayerEmpireId()?TEXT("Ihre Seite"):TEXT("Gegenseite"));
        Text(Parent,FString::Printf(TEXT("%d beteiligt · %d überlebt (davon %d Rückzug)\n%d zerstört · %d übernommen\n%llu Schüsse · %llu Treffer · %llu verfehlt · %llu abgefangen\nSchaden verursacht: %llu Schild · %llu Hülle"),
            Side.JoinedShips,Side.SurvivingShips,Side.RetreatedShips,Side.DestroyedShips,Side.CapturedShips,
            static_cast<unsigned long long>(Side.Shots),static_cast<unsigned long long>(Side.Hits),static_cast<unsigned long long>(Side.Misses),static_cast<unsigned long long>(Side.Intercepted),
            static_cast<unsigned long long>(Side.ShieldDamage),static_cast<unsigned long long>(Side.HullDamage)),14,true);
        if(Side.UnattributedDamageTaken) {Text(Parent,FString::Printf(TEXT("Zusätzlich erlittener, keinem Schützen zugeordneter Schaden: %llu"),static_cast<unsigned long long>(Side.UnattributedDamageTaken)),13,true);}
    }
    Text(Parent,TEXT("Schiffe und damalige Entwürfe"),18);
    int32 Shown=0;
    for(const auto& Participant:Report->Participants)
    {
        if(Shown++>=32) {break;}
        const auto* Design=Domain.FindDesign(Participant.DesignId,Participant.DesignRevision);
        const auto* Current=Domain.FindShip(Participant.ShipId);
        const FString Description=FString::Printf(TEXT("%s #%d · R%d · Hülle %d → %d · Schild %d → %d · %s"),
            Design?*FeedbackUi(Design->Name):TEXT("Früherer Entwurf"),Participant.ShipId,Participant.DesignRevision,
            Participant.HullAtStart,Participant.HullAtEnd,Participant.ShieldAtStart,Participant.ShieldAtEnd,
            Participant.bCaptured?TEXT("übernommen"):Participant.bDestroyed?TEXT("zerstört"):Participant.bRetreated?TEXT("zurückgezogen"):TEXT("überlebt"));
        Text(Parent,Description,13,true);
        if(Participant.Shots||Participant.DamageTaken||Participant.Kills)
        {
            Text(Parent,FString::Printf(TEXT("  %llu Schüsse · %llu Treffer · %llu verfehlt · %llu abgefangen · %llu kritisch\n  Verursacht: %llu Schild · %llu Hülle · Erlitten: %llu · Abschüsse: %d"),
                static_cast<unsigned long long>(Participant.Shots),static_cast<unsigned long long>(Participant.Hits),
                static_cast<unsigned long long>(Participant.Misses),static_cast<unsigned long long>(Participant.Intercepted),
                static_cast<unsigned long long>(Participant.CriticalHits),static_cast<unsigned long long>(Participant.ShieldDamageDealt),
                static_cast<unsigned long long>(Participant.HullDamageDealt),static_cast<unsigned long long>(Participant.DamageTaken),
                Participant.Kills),12,true);
        }
        if(Current&&Current->Hull>0&&Current->OwnerEmpireId==Campaign->GetPlayerEmpireId())
        {Button(Parent,TEXT("Überlebendes Schiff auswählen"),TEXT("FeedbackSelectShip"),Current->Id);}
    }
    if(Report->Participants.size()>32) {Text(Parent,TEXT("Weitere Teilnehmer sind in den Seitenbilanzen enthalten."),13,true);}
    if(Report->bParticipantsTruncated) {Text(Parent,TEXT("Die begrenzte Detailaufzeichnung enthält nicht alle Teilnehmer. Die Seitenbilanzen bleiben separat ausgewiesen."),13,true);}
    Button(Parent,TEXT("Gefechtsort ansehen"),TEXT("FeedbackBattleLocation"),Report->SystemId);
}

FString UPaxAppShellWidget::DescribeShipOrder(const FPaxCampaignShip& Ship) const
{
    const auto& Domain=*Campaign->GetCampaign();
    if(Ship.bRetreating) {return FString::Printf(TEXT("Rückzug · %.1f s"),Ship.RetreatTicks*FPaxCampaign::TickSeconds);}
    if(Ship.TransitTicks>0) {return FString::Printf(TEXT("Unterwegs nach %s · %.1f s"),*FeedbackSystem(Domain,Ship.DestinationSystemId),Ship.TransitTicks*FPaxCampaign::TickSeconds);}
    if(Ship.BattleId)
    {
        const FString Battle=Ship.TargetShipId?TEXT("Gefecht · Ziel ")+FeedbackShip(Domain,Ship.TargetShipId):TEXT("Gefecht · Zielsuche");
        return Battle+(Ship.DefensePlanetId?TEXT(" · schützt ")+FeedbackPlanet(Domain,Ship.DefensePlanetId):FString());
    }
    const uint64 Tick=Domain.GetState().Tick;
    if(Ship.NavigationPlanetId && Ship.PlanetLandingCompleteTick>Tick)
    {
        return FString::Printf(TEXT("Landung · %s · %.1f s"),
            *FeedbackPlanet(Domain,Ship.NavigationPlanetId),(Ship.PlanetLandingCompleteTick-Tick)*FPaxCampaign::TickSeconds);
    }
    if(Ship.DefensePlanetId) {return TEXT("Verteidigt Orbit von ")+FeedbackPlanet(Domain,Ship.DefensePlanetId);}
    if(Ship.OrderKind==EPaxCampaignOrderKind::Attack) {return TEXT("Angriff auf ")+FeedbackShip(Domain,Ship.AttackTargetShipId);}
    if(Ship.OrderKind==EPaxCampaignOrderKind::Navigate)
    {
        const FString Target=Ship.NavigationPlanetId?FeedbackPlanet(Domain,Ship.NavigationPlanetId):FeedbackSystem(Domain,Ship.SystemId);
        if(Ship.bNavigationArrived && Ship.NavigationPlanetId)
        {
            const FString Status=(Ship.bSiegeOrder ? TEXT("Orbitalangriff · ") : TEXT("Orbit · "))+Target;
            if(Ship.PlanetFireReadyTick>Tick)
            {
                return Status+FString::Printf(TEXT(" · Nachladen %.1f s"),(Ship.PlanetFireReadyTick-Tick)*FPaxCampaign::TickSeconds);
            }
            return Status;
        }
        if(Ship.bSiegeOrder){return TEXT("Angriffsanflug · ")+Target;}
        return (Ship.bNavigationArrived?TEXT("Position erreicht · "):TEXT("Anflug · "))+Target;
    }
    return TEXT("Bereit in ")+FeedbackSystem(Domain,Ship.SystemId);
}

FString UPaxAppShellWidget::DescribeTactic(EPaxCampaignTactic Tactic) const
{
    return TacticCopy(Tactic).Hint;
}

FString UPaxAppShellWidget::DescribeTacticTitle(EPaxCampaignTactic Tactic) const
{
    return TacticCopy(Tactic).Title;
}

FString UPaxAppShellWidget::DescribeTacticDoctrine(EPaxCampaignTactic Tactic) const
{
    return TacticCopy(Tactic).Doctrine;
}

FString UPaxAppShellWidget::DescribeTacticMeta(EPaxCampaignTactic Tactic) const
{
    return TacticCopy(Tactic).Meta;
}

FString UPaxAppShellWidget::GetBattleTacticTitle() const
{
    return BattleTacticTitle.IsValid() ? BattleTacticTitle->GetText().ToString() : FString();
}

FString UPaxAppShellWidget::GetBattleTacticDoctrine() const
{
    return BattleTacticReadout.IsValid() ? BattleTacticReadout->GetText().ToString() : FString();
}

FString UPaxAppShellWidget::GetBattleTacticMeta() const
{
    return BattleTacticMeta.IsValid() ? BattleTacticMeta->GetText().ToString() : FString();
}

FString UPaxAppShellWidget::GetBattleTacticColorHex() const
{
    if(!BattleTacticTitle.IsValid()) {return FString();}
    const FColor Color=BattleTacticTitle->GetColorAndOpacity().GetSpecifiedColor().ToFColor(true);
    return FString::Printf(TEXT("#%02X%02X%02X"),Color.R,Color.G,Color.B);
}

void UPaxAppShellWidget::ShowUiFeedback(const FString& Message)
{
    LastShellFeedback=Message;
    if(StatusText) {StatusText->SetText(FText::FromString(Message));FPaxUiTheme::SetToolTipText(StatusText, FText::FromString(Message));}
}
