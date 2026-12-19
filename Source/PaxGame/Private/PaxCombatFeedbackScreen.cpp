#include "PaxAppShellWidget.h"
#include "PaxCatalogPresentation.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxHullPanel.h"
#include "PaxShellActionButton.h"
#include "PaxUiTheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/EditableTextBox.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include <algorithm>

namespace
{
    FString FeedbackUi(const std::string& Value) {return UTF8_TO_TCHAR(Value.c_str());}
    FString FeedbackSystem(const FPaxCampaign& Domain,int32 SystemId)
    {const auto* System=Domain.FindSystem(SystemId);return System?FeedbackUi(System->Name):FPaxLocalization::Translate(TEXT("Unbekannter Ort"));}
    FString FeedbackPlanet(const FPaxCampaign& Domain,int32 PlanetId)
    {const auto* Planet=Domain.FindPlanet(PlanetId);return Planet?FString::Printf(TEXT("%s %d"),*FeedbackSystem(Domain,Planet->SystemId),Planet->OrbitIndex+1):FPaxLocalization::Translate(TEXT("Früherer Standort"));}
    FString FeedbackShip(const FPaxCampaign& Domain,int32 ShipId)
    {
        const auto* Ship=Domain.FindShip(ShipId);const auto* Design=Ship?Domain.FindDesign(Ship->DesignId,Ship->DesignRevision):nullptr;
        return Design?FString::Printf(TEXT("%s #%d"),*FeedbackUi(Design->Name),ShipId):FPaxLocalization::Format(TEXT("Schiff #%d"),ShipId);
    }
    FString FeedbackKind(EPaxCampaignEventKind Kind)
    {
        const TCHAR* Key=TEXT("Neues Ereignis");
        switch(Kind)
        {
        case EPaxCampaignEventKind::ResearchCompleted:Key=TEXT("Forschung abgeschlossen");break;
        case EPaxCampaignEventKind::BuildingCompleted:Key=TEXT("Ausbau fertig");break;
        case EPaxCampaignEventKind::ShipCompleted:Key=TEXT("Schiff einsatzbereit");break;
        case EPaxCampaignEventKind::RefitCompleted:Key=TEXT("Umrüstung abgeschlossen");break;
        case EPaxCampaignEventKind::Colonized:Key=TEXT("Kolonie gegründet");break;
        case EPaxCampaignEventKind::Arrived:Key=TEXT("Flotte angekommen");break;
        case EPaxCampaignEventKind::BattleStarted:Key=TEXT("Gefecht begonnen");break;
        case EPaxCampaignEventKind::BattleEnded:Key=TEXT("Gefechtsbericht bereit");break;
        case EPaxCampaignEventKind::ShipDestroyed:Key=TEXT("Schiff verloren");break;
        case EPaxCampaignEventKind::FlagshipLost:Key=TEXT("Kommandoschiff verloren");break;
        default:break;
        }
        return FPaxLocalization::Translate(Key);
    }
    FString FeedbackEndReason(EPaxCampaignBattleEndReason Reason)
    {
        const TCHAR* Key=TEXT("Nicht aufgezeichnet");
        switch(Reason)
        {
        case EPaxCampaignBattleEndReason::Destruction:Key=TEXT("Gegenseite ausgeschaltet");break;
        case EPaxCampaignBattleEndReason::MutualDestruction:Key=TEXT("Gegenseitige Vernichtung");break;
        case EPaxCampaignBattleEndReason::Retreat:Key=TEXT("Rückzug");break;
        case EPaxCampaignBattleEndReason::Diplomacy:Key=TEXT("Diplomatisches Ende");break;
        case EPaxCampaignBattleEndReason::Capture:Key=TEXT("Übernahme");break;
        default:break;
        }
        return FPaxLocalization::Translate(Key);
    }

    struct FPaxReportWeaponLine
    {
        int32 ModuleId = 0;
        uint64 Shots = 0, Hits = 0, Intercepted = 0, ShieldDamage = 0, HullDamage = 0;
    };
    struct FPaxReportTimelineBucket
    {
        uint64 Tick = 0, Shots = 0, Hits = 0, ShieldDamage = 0, HullDamage = 0;
    };
    struct FPaxReportScore
    {
        int32 Value = 50;
        const TCHAR* Grade = TEXT("C");
        FString Detail;
    };
    FString ReportModuleName(const FPaxCampaign& Domain,const int32 ModuleId)
    {
        const auto* Module=Domain.GetModuleDefinition(ModuleId);
        return Module?FeedbackUi(Module->Name):FString::Printf(TEXT("Waffe #%d"),ModuleId);
    }
    const FPaxCampaignBattleSideReport* ReportSide(const FPaxCampaignBattleReport& Report,const int32 EmpireId)
    {
        for(const auto& Side:Report.Sides) {if(Side.EmpireId==EmpireId) {return &Side;}}
        return nullptr;
    }
    struct FPaxReportScorecardSide
    {
        int32 EmpireId = -1;
        bool bPlayer = false;
        FString Role;
        FString Race;
        int32 Joined = 0, Surviving = 0;
        int32 SurvivalPercent = 0, AccuracyPercent = 0, DamageSharePercent = 0;
        uint64 Damage = 0, Hits = 0;
    };
    FPaxReportScorecardSide ReportScorecardSide(const FPaxCampaign& Domain,const FPaxCampaignBattleReport& Report,
        const int32 EmpireId,const bool bPlayer,const uint64 TotalDamage)
    {
        FPaxReportScorecardSide Result;
        Result.EmpireId=EmpireId;Result.bPlayer=bPlayer;
        Result.Role=bPlayer?TEXT("Ihre Seite"):TEXT("Gegenseite");
        if(const auto* Empire=Domain.FindEmpire(EmpireId)) {Result.Race=FeedbackUi(Empire->Race.Name);}
        const auto* Side=ReportSide(Report,EmpireId);
        if(!Side)
        {
            Result.Race=Result.Race.IsEmpty()?TEXT("Keine Aufzeichnung"):Result.Race;
            return Result;
        }
        Result.Joined=Side->JoinedShips;Result.Surviving=Side->SurvivingShips;
        Result.Damage=Side->ShieldDamage+Side->HullDamage;Result.Hits=Side->Hits;
        const uint64 Resolved=Side->Hits+Side->Misses+Side->Intercepted;
        Result.SurvivalPercent=Side->JoinedShips>0?100*Side->SurvivingShips/Side->JoinedShips:0;
        Result.AccuracyPercent=Resolved>0?static_cast<int32>(100*Side->Hits/Resolved):0;
        Result.DamageSharePercent=TotalDamage>0?static_cast<int32>(100*Result.Damage/TotalDamage):0;
        if(Result.Race.IsEmpty()) {Result.Race=TEXT("Frühere Gefechtsseite");}
        return Result;
    }
    FPaxReportScore ScoreReport(const FPaxCampaign& Domain,const FPaxCampaignBattleReport& Report,const int32 Player)
    {
        FPaxReportScore Score;
        const auto* Side=ReportSide(Report,Player);
        if(!Side)
        {
            Score.Detail=TEXT("Keine eigene Seite aufgezeichnet; keine belastbare Bewertung möglich.");
            return Score;
        }
        int32 Value=50;
        if(Report.WinnerEmpireId==Player) {Value+=22;}
        else if(Report.WinnerEmpireId>=0) {Value-=8;}
        const int32 Survival=Side->JoinedShips>0?100*Side->SurvivingShips/Side->JoinedShips:0;
        Value+=(Survival-50)/5;
        const uint64 Resolved=Side->Hits+Side->Misses+Side->Intercepted;
        const int32 Accuracy=Resolved>0?static_cast<int32>(100*Side->Hits/Resolved):0;
        Value+=(Accuracy-50)/5;
        uint64 TotalDamage=0;
        for(const auto& Other:Report.Sides) {TotalDamage+=Other.ShieldDamage+Other.HullDamage;}
        const uint64 OwnDamage=Side->ShieldDamage+Side->HullDamage;
        const int32 DamageShare=TotalDamage>0?static_cast<int32>(100*OwnDamage/TotalDamage):50;
        Value+=(DamageShare-50)/5;
        const auto Telemetry=Domain.GetCombatTelemetry(Report,Player);
        if(Telemetry.MoraleAtEnd<30) {Value-=8;}
        if(Telemetry.AmmoAtEnd<=10) {Value-=5;}
        if(Telemetry.EmptyAmmoShips>0) {Value-=4;}
        if(Telemetry.MaxShieldAdaptationPercent>=15) {Value+=3;}
        Score.Value=FMath::Clamp(Value,0,100);
        Score.Grade=Score.Value>=85?TEXT("A"):Score.Value>=70?TEXT("B"):Score.Value>=50?TEXT("C"):TEXT("D");
        Score.Detail=FString::Printf(TEXT("%s · %d/%d Schiffe überlebt · Trefferquote %d %% · Schadensanteil %d %%"),
            Report.WinnerEmpireId==Player?TEXT("Sieg"):Report.WinnerEmpireId<0?TEXT("Unentschieden"):TEXT("Niederlage"),
            Side->SurvivingShips,Side->JoinedShips,Accuracy,DamageShare);
        return Score;
    }
    TArray<FString> ReportDebrief(const FPaxCampaign& Domain,const FPaxCampaignBattleReport& Report,const int32 Player)
    {
        TArray<FString> Lines;
        const auto* Side=ReportSide(Report,Player);
        if(!Side) {return {TEXT("Für dieses Gefecht fehlt eine eigene Seitenbilanz.")};}
        const uint64 Resolved=Side->Hits+Side->Misses+Side->Intercepted;
        const int32 Accuracy=Resolved>0?static_cast<int32>(100*Side->Hits/Resolved):0;
        if(Report.WinnerEmpireId==Player)
        {Lines.Add(TEXT("Sieg sichern: Überlebende reparieren, Munition auffüllen und den Raum um den Gefechtsort aufklären."));}
        else {Lines.Add(TEXT("Niederlage einordnen: Verluste prüfen und die nächste Begegnung mit größerer Übermacht oder besserer Deckung planen."));}
        if(Side->JoinedShips>0&&Side->SurvivingShips*2<Side->JoinedShips)
        {Lines.Add(TEXT("Mehr als die Hälfte der eigenen Schiffe ging verloren. Führung und Rückzugslinie früher vorbereiten."));}
        if(Resolved>0&&Accuracy<45)
        {Lines.Add(FString::Printf(TEXT("Nur %d %% der aufgelösten Schüsse trafen. Größere Reichweite, Zielerfassung oder eine ruhigere Doktrin prüfen."),Accuracy));}
        if(Lines.Num()<4&&Side->Intercepted>0)
        {Lines.Add(FString::Printf(TEXT("%llu Schüsse wurden abgefangen. Punktverteidigung oder Salvenläufe mit höherer Dichte können das umgehen."),static_cast<unsigned long long>(Side->Intercepted)));}
        if(Lines.Num()<4)
        {Lines.Add(TEXT("Keine kritische Schwachstelle erkannt. Aktuelle Bewaffnung und Doktrin können als Referenz für den nächsten Einsatz dienen."));}
        Lines.SetNum(FMath::Min(4,Lines.Num()));
        return Lines;
    }
    // Presentation-only classification of frozen report telemetry. These
    // thresholds decide which observation is shown and never feed combat,
    // supply, morale, crew or shield rules.
    TArray<FString> ReportActionableDebrief(const FPaxCampaignCombatTelemetry& Telemetry)
    {
        TArray<FString> Lines;
        const bool bAmmoShortage=Telemetry.EmptyAmmoShips>0||Telemetry.AmmoAtEnd<=20;
        Lines.Add(FString::Printf(TEXT("Munitionsmangel · Beobachtung: Munition %d→%d, leere Magazine: %d.\nTesthinweis: %s"),
            Telemetry.AmmoAtStart,Telemetry.AmmoAtEnd,Telemetry.EmptyAmmoShips,
            bAmmoShortage
                ?TEXT("Versorgung und Feuerdisziplin in einem separaten Vergleichsgefecht prüfen; keine Regel automatisch ändern.")
                :TEXT("Keine Auffälligkeit; unter gleichen Bedingungen weiter beobachten.")));
        const int32 CrewLost=FMath::Max(0,Telemetry.CrewAtStart-Telemetry.CrewAtEnd);
        Lines.Add(FString::Printf(TEXT("Crewverluste · Beobachtung: Crew %d→%d (%d verloren).\nTesthinweis: %s"),
            Telemetry.CrewAtStart,Telemetry.CrewAtEnd,CrewLost,
            CrewLost>0
                ?TEXT("Rettung, Deckung oder gezielten Beschuss in einem kontrollierten Gefecht testen; Ursache zuerst isolieren.")
                :TEXT("Keine gemeldeten Verluste; diesen Wert im nächsten Gefecht erneut beobachten.")));
        const bool bMoraleCollapse=Telemetry.MoraleAtEnd<=40;
        Lines.Add(FString::Printf(TEXT("Moralkollaps · Beobachtung: Moral %d→%d.\nTesthinweis: %s"),
            Telemetry.MoraleAtStart,Telemetry.MoraleAtEnd,
            bMoraleCollapse
                ?TEXT("Rückzugslinie, Ruhephase oder Moralschutz testen; Schwellen nicht vorschnell verändern.")
                :TEXT("Kein Kollaps; Moralverlauf unter gleichen Bedingungen weiter beobachten.")));
        Lines.Add(FString::Printf(TEXT("Schildadaption · Beobachtung: max. %d %% auf %d Schiffen.\nTesthinweis: %s"),
            Telemetry.MaxShieldAdaptationPercent,Telemetry.ShieldAdaptedShips,
            Telemetry.MaxShieldAdaptationPercent>0
                ?TEXT("Gemischte Waffenkanäle in einem kontrollierten Gefecht vergleichen; Einzelkanal-Ergebnis nicht verallgemeinern.")
                :TEXT("Keine messbare Adaption; unverändert beobachten.")));
        return Lines;
    }
    TArray<FPaxReportWeaponLine> ReportWeapons(const FPaxCampaign& Domain,const int32 BattleId,const int32 Player)
    {
        TMap<int32,FPaxReportWeaponLine> ByModule;
        for(const auto& Shot:Domain.GetCombatShotJournal())
        {
            if(Shot.BattleId!=BattleId||Shot.SourceEmpireId!=Player) {continue;}
            auto& Line=ByModule.FindOrAdd(Shot.WeaponModuleId);Line.ModuleId=Shot.WeaponModuleId;
            ++Line.Shots;Line.Hits+=Shot.bHit?1:0;Line.Intercepted+=Shot.bIntercepted?1:0;
            Line.ShieldDamage+=Shot.ShieldDamage;Line.HullDamage+=Shot.HullDamage;
        }
        TArray<FPaxReportWeaponLine> Lines;
        for(const auto& Pair:ByModule) {Lines.Add(Pair.Value);}
        Lines.Sort([](const FPaxReportWeaponLine& A,const FPaxReportWeaponLine& B)
        {
            const uint64 ADamage=A.ShieldDamage+A.HullDamage,BDamage=B.ShieldDamage+B.HullDamage;
            return ADamage!=BDamage?ADamage>BDamage:A.Shots>B.Shots;
        });
        return Lines;
    }
    TArray<FPaxReportTimelineBucket> ReportTimeline(const FPaxCampaign& Domain,const FPaxCampaignBattleReport& Report,const int32 Player)
    {
        constexpr uint64 BucketTicks=16; // Four campaign seconds per pulse.
        TMap<uint64,FPaxReportTimelineBucket> ByBucket;
        for(const auto& Shot:Domain.GetCombatShotJournal())
        {
            if(Shot.BattleId!=Report.BattleId||Shot.SourceEmpireId!=Player) {continue;}
            const uint64 Relative=Shot.FireTick>Report.StartedTick?Shot.FireTick-Report.StartedTick:0;
            const uint64 Key=Relative/BucketTicks;
            auto& Bucket=ByBucket.FindOrAdd(Key);Bucket.Tick=Key*BucketTicks;
            ++Bucket.Shots;Bucket.Hits+=Shot.bHit?1:0;
            Bucket.ShieldDamage+=Shot.ShieldDamage;Bucket.HullDamage+=Shot.HullDamage;
        }
        TArray<uint64> Keys;ByBucket.GetKeys(Keys);Keys.Sort();
        TArray<FPaxReportTimelineBucket> Buckets;
        for(const uint64 Key:Keys) {Buckets.Add(ByBucket.FindChecked(Key));}
        return Buckets;
    }
    FString ReportVeteran(const FPaxCampaign& Domain,const int32 ShipId)
    {
        int32 Battles=0,Wins=0,Survived=0,Kills=0;uint64 Dealt=0,Taken=0;
        for(const auto& Report:Domain.GetBattleReports())
        {
            for(const auto& Participant:Report.Participants)
            {
                if(Participant.ShipId!=ShipId) {continue;}
                ++Battles;Wins+=Report.WinnerEmpireId==Participant.OwnerEmpireId?1:0;
                Survived+=!Participant.bDestroyed&&!Participant.bCaptured?1:0;
                Kills+=Participant.Kills;Dealt+=Participant.ShieldDamageDealt+Participant.HullDamageDealt;Taken+=Participant.DamageTaken;break;
            }
        }
        if(Battles==0) {return FString::Printf(TEXT("VETERAN #%d · erster aufgezeichneter Einsatz"),ShipId);}
        return FString::Printf(TEXT("VETERAN #%d · %d Einsätze · %d Siege · %d× überlebt · %d Abschüsse · %llu Schaden · %llu erlitten"),
            ShipId,Battles,Wins,Survived,Kills,static_cast<unsigned long long>(Dealt),static_cast<unsigned long long>(Taken));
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
        FString Detail=FeedbackSystem(Domain,Event.SystemId),Action=FPaxLocalization::Translate(TEXT("Ort ansehen"));
        if(Event.Kind==EPaxCampaignEventKind::ResearchCompleted)
        {
            const auto* Tech=FPaxCampaignCatalog::Tech(Event.EntityId);Detail=Tech?FeedbackUi(Tech->Name):FPaxLocalization::Translate(TEXT("Forschung abgeschlossen"));Action=FPaxLocalization::Translate(TEXT("Freischaltung ansehen"));
        }
        else if(Event.Kind==EPaxCampaignEventKind::BuildingCompleted)
        {
            const auto* Building=FPaxCampaignCatalog::Building(Event.EntityId);
            Detail=(Building?CatalogDisplayName(*Building):FPaxLocalization::Translate(TEXT("Ausbau")))+TEXT(" · ")+(Event.PlanetId?FeedbackPlanet(Domain,Event.PlanetId):Detail+TEXT(" · ")+FPaxLocalization::Translate(TEXT("Ort nicht aufgezeichnet")));
            Action=FPaxLocalization::Translate(Event.PlanetId?TEXT("Standort öffnen"):TEXT("System ansehen"));
        }
        else if(Event.Kind==EPaxCampaignEventKind::ShipCompleted||Event.Kind==EPaxCampaignEventKind::RefitCompleted||Event.Kind==EPaxCampaignEventKind::Arrived)
        {Detail=FeedbackShip(Domain,Event.EntityId)+TEXT(" · ")+Detail;Action=FPaxLocalization::Translate(TEXT("Schiff auswählen"));}
        else if(Event.Kind==EPaxCampaignEventKind::Colonized) {Detail=FeedbackPlanet(Domain,Event.EntityId);Action=FPaxLocalization::Translate(TEXT("Kolonie öffnen"));}
        else if(Event.Kind==EPaxCampaignEventKind::BattleStarted)
        {const auto* Battle=Domain.FindBattle(Event.EntityId);Action=FPaxLocalization::Translate(Battle&&Battle->bActive?TEXT("Zum Gefecht"):TEXT("Bericht öffnen"));}
        else if(Event.Kind==EPaxCampaignEventKind::BattleEnded) {Action=FPaxLocalization::Translate(TEXT("Bericht öffnen"));}
        // Opaque handles are never reused across a campaign replacement. A stale
        // Slate button cannot accidentally target a new event with the same sequence.
        if(NextFeedbackAction<MAX_int32)
        {
            const int32 Handle=NextFeedbackAction++;FeedbackActions.Add(Handle,Event);
            FName WidgetName(*FString::Printf(TEXT("FeedbackEvent_%llu"),static_cast<unsigned long long>(Event.Sequence)));
            if(FindObjectFast<UObject>(WidgetTree.Get(),WidgetName)) {WidgetName=MakeUniqueObjectName(WidgetTree.Get(),UPaxShellActionButton::StaticClass(),WidgetName);}
            auto* Open=Button(Card,FPaxLocalization::Translate(FString(FeedbackCaption(Event.Kind)))+TEXT(" · ")+Detail,TEXT("FeedbackEvent"),Handle,0,WidgetName);
            FPaxUiTheme::SetToolTipText(Open, FText::FromString(Kind+TEXT(" · ")+Detail+TEXT("\n")+Action));
            if(Event.Kind==EPaxCampaignEventKind::BattleStarted||Event.Kind==EPaxCampaignEventKind::ShipDestroyed||Event.Kind==EPaxCampaignEventKind::FlagshipLost)
            {FPaxUiTheme::ApplyButton(Open,EPaxUiTone::Danger);}
        }
    }
    if(FeedbackEvents.Num()>Capacity)
    {
        auto* More=WidgetTree->ConstructWidget<UVerticalBox>();EventRail->AddChildToHorizontalBox(More)->SetPadding(FMargin(2,1));
        Button(More,FPaxLocalization::Format(TEXT("Weitere · %d/%d"),FeedbackPage+1,(FeedbackEvents.Num()+Capacity-1)/Capacity),TEXT("FeedbackMore"));
    }
    auto* Dismiss=WidgetTree->ConstructWidget<UVerticalBox>();EventRail->AddChildToHorizontalBox(Dismiss)->SetPadding(FMargin(2,1));
    Button(Dismiss,TEXT("Ausblenden"),TEXT("FeedbackClear"));
}

bool UPaxAppShellWidget::HandleFeedbackAction(UPaxShellActionButton* Control)
{
    if(Control->Action==TEXT("ReportPage"))
    {
        if(Control->Id!=BattleReportPage)
        {
            BattleReportPage=Control->Id;PlayReportCue(EPaxReportInteraction::Page,BattleReportPage);RefreshPage();
        }
        return true;
    }
    if(Control->Action==TEXT("ReportOverviewReveal"))
    {
        bBattleReportOverviewReveal=!bBattleReportOverviewReveal;
        PlayReportCue(EPaxReportInteraction::Reveal,bBattleReportOverviewReveal?1:0);RefreshPage();return true;
    }
    if(Control->Action==TEXT("ReportReveal"))
    {
        bBattleReportReveal=!bBattleReportReveal;
        PlayReportCue(EPaxReportInteraction::Reveal,bBattleReportReveal?1:0);RefreshPage();return true;
    }
    if(Control->Action==TEXT("ReportClose")) {ShowScreen(EPaxAppScreen::Galaxy);return true;}
    if(Control->Action==TEXT("ReportFleet")) {CloseBattleReport();ShowScreen(EPaxAppScreen::Fleet);return true;}
    if(Control->Action==TEXT("ReportYard")) {CloseBattleReport();ShowScreen(EPaxAppScreen::Shipyard);return true;}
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

void UPaxAppShellWidget::PlayReportCue(const EPaxReportInteraction Interaction,const int32 Context)
{
    const EPaxAudioCue Cue=UPaxGameAudioSubsystem::ReportCue(Interaction);
    if(Cue>=EPaxAudioCue::Count) {return;}
    LastReportAudioCue=UPaxGameAudioSubsystem::CueName(Cue);
    ++ReportAudioTriggerCount;
    if(auto* Audio=UPaxGameAudioSubsystem::Get(this)) {Audio->NotifyReportInteraction(Interaction,Context);}
}

void UPaxAppShellWidget::CloseBattleReport()
{
    if(BattleReportBattleId<=0) {return;}
    PlayReportCue(EPaxReportInteraction::Close,BattleReportBattleId);
    BattleReportBattleId=0;BattleReportPage=0;bBattleReportReveal=false;bBattleReportOverviewReveal=false;
}

void UPaxAppShellWidget::BuildBattleReportScorecard(UVerticalBox* Parent,const FPaxCampaignBattleReport& Report)
{
    const int32 Player=Campaign->GetPlayerEmpireId();
    uint64 TotalDamage=0;
    for(const auto& Side:Report.Sides) {TotalDamage+=Side.ShieldDamage+Side.HullDamage;}
    int32 EnemyId=-1;
    for(const auto& Side:Report.Sides) {if(Side.EmpireId!=Player) {EnemyId=Side.EmpireId;break;}}
    const auto PlayerScore=ReportScorecardSide(*Campaign->GetCampaign(),Report,Player,true,TotalDamage);
    const auto EnemyScore=ReportScorecardSide(*Campaign->GetCampaign(),Report,EnemyId,false,TotalDamage);
    const float BarMinWidth=bCompactViewport?64.f:100.f;
    const float ValueWidth=bCompactViewport?36.f:42.f;
    const float LabelWidth=bCompactViewport?78.f:96.f;

    auto* Card=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("BattleReportScorecard"));
    FPaxUiTheme::ApplyPanel(Card,true);
    Card->SetPadding(FMargin(12,8));
    auto* Body=WidgetTree->ConstructWidget<UVerticalBox>();
    Card->SetContent(Body);
    Parent->AddChildToVerticalBox(Card)->SetPadding(FMargin(0,2,0,8));

    auto* ScoreHeader=WidgetTree->ConstructWidget<UHorizontalBox>();
    Body->AddChildToVerticalBox(ScoreHeader)->SetPadding(FMargin(0,0,0,5));
    auto* PlayerCaption=Text(nullptr,FString::Printf(TEXT("%s · %s"),*PlayerScore.Role,*PlayerScore.Race),14);
    PlayerCaption->SetAutoWrapText(false);PlayerCaption->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    PlayerCaption->SetColorAndOpacity(FPaxUiTheme::Cyan());
    ScoreHeader->AddChildToHorizontalBox(PlayerCaption)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    auto* CenterCaption=Text(nullptr,TEXT("GEFECHTSVERGLEICH"),11,true);
    CenterCaption->SetAutoWrapText(false);CenterCaption->SetJustification(ETextJustify::Center);
    auto* CenterSlot=ScoreHeader->AddChildToHorizontalBox(CenterCaption);
    CenterSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));CenterSlot->SetPadding(FMargin(8,0));CenterSlot->SetVerticalAlignment(VAlign_Center);
    auto* EnemyCaption=Text(nullptr,FString::Printf(TEXT("%s · %s"),*EnemyScore.Race,*EnemyScore.Role),14);
    EnemyCaption->SetAutoWrapText(false);EnemyCaption->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);EnemyCaption->SetJustification(ETextJustify::Right);
    EnemyCaption->SetColorAndOpacity(FPaxUiTheme::Coral());
    ScoreHeader->AddChildToHorizontalBox(EnemyCaption)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

    auto AddBar=[&](UHorizontalBox* Row,const int32 Percent,const bool bPlayer,const FName Name)
    {
        auto* Bar=WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(),Name);
        FPaxUiTheme::ApplyProgress(Bar,bPlayer?EPaxUiMetric::Defense:EPaxUiMetric::Unrest);
        Bar->SetFillColorAndOpacity(bPlayer?FPaxUiTheme::Cyan():FPaxUiTheme::Coral());
        Bar->SetPercent(FMath::Clamp(Percent/100.f,0.f,1.f));
        Bar->SetBarFillType(EProgressBarFillType::LeftToRight);
        auto* Size=WidgetTree->ConstructWidget<USizeBox>();Size->SetHeightOverride(8.f);Size->SetMinDesiredWidth(BarMinWidth);Size->SetContent(Bar);
        auto* Slot=Row->AddChildToHorizontalBox(Size);Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));Slot->SetVerticalAlignment(VAlign_Center);
        Slot->SetPadding(bPlayer?FMargin(0,0,4,0):FMargin(4,0,0,0));
    };
    auto AddValue=[&](UHorizontalBox* Row,const int32 Percent,const bool bPlayer,const FName Name)
    {
        auto* Value=Text(nullptr,FString::Printf(TEXT("%d%%"),Percent),12,false,Name);
        Value->SetAutoWrapText(false);Value->SetJustification(bPlayer?ETextJustify::Right:ETextJustify::Left);
        auto* Size=WidgetTree->ConstructWidget<USizeBox>();Size->SetWidthOverride(ValueWidth);Size->SetContent(Value);
        auto* Slot=Row->AddChildToHorizontalBox(Size);Slot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));Slot->SetVerticalAlignment(VAlign_Center);
        Slot->SetPadding(bPlayer?FMargin(0,0,4,0):FMargin(4,0,0,0));
    };
    auto AddMetric=[&](const TCHAR* Caption,const int32 PlayerPercent,const int32 EnemyPercent,const TCHAR* PlayerBarName,const TCHAR* EnemyBarName,const TCHAR* PlayerValueName,const TCHAR* EnemyValueName)
    {
        auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();
        Body->AddChildToVerticalBox(Row)->SetPadding(FMargin(0,2));
        AddBar(Row,PlayerPercent,true,FName(PlayerBarName));
        AddValue(Row,PlayerPercent,true,FName(PlayerValueName));
        auto* Label=Text(nullptr,Caption,11,true);Label->SetAutoWrapText(false);Label->SetJustification(ETextJustify::Center);
        auto* LabelSize=WidgetTree->ConstructWidget<USizeBox>();LabelSize->SetWidthOverride(LabelWidth);LabelSize->SetContent(Label);
        auto* LabelSlot=Row->AddChildToHorizontalBox(LabelSize);LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));LabelSlot->SetVerticalAlignment(VAlign_Center);
        AddValue(Row,EnemyPercent,false,FName(EnemyValueName));
        AddBar(Row,EnemyPercent,false,FName(EnemyBarName));
    };
    AddMetric(TEXT("Überlebt"),PlayerScore.SurvivalPercent,EnemyScore.SurvivalPercent,
        TEXT("ReportScorePlayerSurvival"),TEXT("ReportScoreEnemySurvival"),TEXT("ReportScorePlayerSurvivalValue"),TEXT("ReportScoreEnemySurvivalValue"));
    AddMetric(TEXT("Trefferquote"),PlayerScore.AccuracyPercent,EnemyScore.AccuracyPercent,
        TEXT("ReportScorePlayerAccuracy"),TEXT("ReportScoreEnemyAccuracy"),TEXT("ReportScorePlayerAccuracyValue"),TEXT("ReportScoreEnemyAccuracyValue"));
    AddMetric(TEXT("Schadensanteil"),PlayerScore.DamageSharePercent,EnemyScore.DamageSharePercent,
        TEXT("ReportScorePlayerDamage"),TEXT("ReportScoreEnemyDamage"),TEXT("ReportScorePlayerDamageValue"),TEXT("ReportScoreEnemyDamageValue"));

    auto* Footer=WidgetTree->ConstructWidget<UHorizontalBox>();
    Body->AddChildToVerticalBox(Footer)->SetPadding(FMargin(0,5,0,0));
    auto* PlayerFigures=Text(nullptr,FString::Printf(TEXT("%d/%d Schiffe · %llu Schaden · %llu Treffer"),
        PlayerScore.Surviving,PlayerScore.Joined,static_cast<unsigned long long>(PlayerScore.Damage),static_cast<unsigned long long>(PlayerScore.Hits)),11,true);
    PlayerFigures->SetAutoWrapText(false);PlayerFigures->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    Footer->AddChildToHorizontalBox(PlayerFigures)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    auto* EnemyFigures=Text(nullptr,FString::Printf(TEXT("%llu Treffer · %llu Schaden · %d/%d Schiffe"),
        static_cast<unsigned long long>(EnemyScore.Hits),static_cast<unsigned long long>(EnemyScore.Damage),EnemyScore.Surviving,EnemyScore.Joined),11,true);
    EnemyFigures->SetAutoWrapText(false);EnemyFigures->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);EnemyFigures->SetJustification(ETextJustify::Right);
    Footer->AddChildToHorizontalBox(EnemyFigures)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
}

void UPaxAppShellWidget::BuildBattleReport(UVerticalBox* Parent,int32 BattleId)
{
    const auto& Domain=*Campaign->GetCampaign();const auto* Report=Domain.GetBattleReport(BattleId);
    if(!Report)
    {Text(Parent,TEXT("Für dieses frühere Gefecht wurden keine Detaildaten aufgezeichnet."),16,true);return;}
    if(BattleReportBattleId!=BattleId)
    {
        // A report switch closes the previous report before the new one opens.
        CloseBattleReport();
        BattleReportBattleId=BattleId;
        PlayReportCue(EPaxReportInteraction::Open,BattleId);
    }
    FString Winner=TEXT("Kein Sieger");
    if(const auto* Empire=Domain.FindEmpire(Report->WinnerEmpireId)) {Winner=FeedbackUi(Empire->Race.Name);}
    const int32 Player=Campaign->GetPlayerEmpireId();
    const FPaxReportScore Score=ScoreReport(Domain,*Report,Player);
    FString Summary=FString::Printf(TEXT("%s · %s\nSieger: %s\nDauer %.1f s"),*FeedbackSystem(Domain,Report->SystemId),*FeedbackEndReason(Report->EndReason),*Winner,(Report->EndedTick-Report->StartedTick)*FPaxCampaign::TickSeconds);
    Summary+=FString::Printf(TEXT("\nGEFECHTSURTEIL %d/100 (%s)"),Score.Value,Score.Grade);
    auto* OverviewTab=Button(Parent,TEXT("Übersicht"),TEXT("ReportPage"),0);
    FPaxUiTheme::ApplyButton(OverviewTab,EPaxUiTone::Navigation,BattleReportPage==0);
    auto* ParticipantsTab=Button(Parent,TEXT("Teilnehmer"),TEXT("ReportPage"),1);
    FPaxUiTheme::ApplyButton(ParticipantsTab,EPaxUiTone::Navigation,BattleReportPage==1);
    auto* AnalysisTab=Button(Parent,TEXT("Analyse"),TEXT("ReportPage"),2);
    FPaxUiTheme::ApplyButton(AnalysisTab,EPaxUiTone::Navigation,BattleReportPage==2);
    auto* TimelineTab=Button(Parent,TEXT("Verlauf"),TEXT("ReportPage"),3);
    FPaxUiTheme::ApplyButton(TimelineTab,EPaxUiTone::Navigation,BattleReportPage==3);
    if(BattleReportPage==0)
    {
    if(!BattleReportSummaryText)
    {BattleReportSummaryText=Text(Parent,Summary,18,true);BattleReportSummaryText->Rename(TEXT("BattleReportSummary"),WidgetTree.Get());}
    else {BattleReportSummaryText->RemoveFromParent();Parent->AddChildToVerticalBox(BattleReportSummaryText);BattleReportSummaryText->SetText(FText::FromString(Summary));}
    BuildBattleReportScorecard(Parent,*Report);
    if(Report->bStatisticsTruncated) {Text(Parent,TEXT("Die statistische Obergrenze wurde erreicht. Summen sind unvollständig."),14,true);}
    Heading(Parent,TEXT("Nachbesprechung"),TEXT("Automatische Auswertung"));
    Text(Parent,Score.Detail,13,true);
    for(const FString& Line:ReportDebrief(Domain,*Report,Player)) {Text(Parent,FString(TEXT("• "))+Line,13,true);}
    Heading(Parent,TEXT("Actionable Debrief"),TEXT("Regelbasiert aus eingefrorenen Gefechtswerten · keine KI-Texte · keine automatische Regeländerung"));
    const TArray<FString> Actionable=ReportActionableDebrief(Domain.GetCombatTelemetry(*Report,Player));
    const FName ActionableNames[]={TEXT("ReportDebriefAmmo"),TEXT("ReportDebriefCrew"),TEXT("ReportDebriefMorale"),TEXT("ReportDebriefShield")};
    for(int32 Index=0;Index<Actionable.Num()&&Index<UE_ARRAY_COUNT(ActionableNames);++Index)
    {Text(Parent,Actionable[Index],13,true,ActionableNames[Index]);}
    auto* Details=Button(Parent,bBattleReportOverviewReveal?TEXT("Details ausblenden"):TEXT("Details einblenden"),TEXT("ReportOverviewReveal"),0,0,TEXT("ReportOverviewDetails"));
    FPaxUiTheme::ApplyButton(Details,EPaxUiTone::Navigation,bBattleReportOverviewReveal);
    if(bBattleReportOverviewReveal)
    {
        Heading(Parent,TEXT("Seitenbilanzen"),TEXT("Vollständige Werte je Gefechtsseite"));
        for(const auto& Side:Report->Sides)
        {
            const auto* Empire=Domain.FindEmpire(Side.EmpireId);
            Heading(Parent,Empire?FeedbackUi(Empire->Race.Name):TEXT("Frühere Gefechtsseite"),Side.EmpireId==Campaign->GetPlayerEmpireId()?TEXT("Ihre Seite"):TEXT("Gegenseite"));
            Text(Parent,FString::Printf(TEXT("%d beteiligt · %d überlebt (davon %d Rückzug)\n%d zerstört · %d übernommen\n%llu Schüsse · %llu Treffer · %llu verfehlt · %llu abgefangen\nSchaden verursacht: %llu Schild · %llu Hülle"),
                Side.JoinedShips,Side.SurvivingShips,Side.RetreatedShips,Side.DestroyedShips,Side.CapturedShips,
                static_cast<unsigned long long>(Side.Shots),static_cast<unsigned long long>(Side.Hits),static_cast<unsigned long long>(Side.Misses),static_cast<unsigned long long>(Side.Intercepted),
                static_cast<unsigned long long>(Side.ShieldDamage),static_cast<unsigned long long>(Side.HullDamage)),14,true);
            const auto Telemetry=Domain.GetCombatTelemetry(*Report,Side.EmpireId);
            Text(Parent,FString::Printf(TEXT("Telemetrie: Moral %d→%d · Crew %d→%d · Munition %d→%d\nSchildadaption max. %d %% (%d Schiffe) · Schild-Offline %llu (%d Schiffe) · DoT %llu (%d Schiffe) · leere Magazine %d"),
                Telemetry.MoraleAtStart,Telemetry.MoraleAtEnd,Telemetry.CrewAtStart,Telemetry.CrewAtEnd,
                Telemetry.AmmoAtStart,Telemetry.AmmoAtEnd,Telemetry.MaxShieldAdaptationPercent,Telemetry.ShieldAdaptedShips,
                static_cast<unsigned long long>(Telemetry.ShieldOfflineEvents),Telemetry.ShieldOfflineShips,
                static_cast<unsigned long long>(Telemetry.DotDamage),Telemetry.DotShips,Telemetry.EmptyAmmoShips),13,true);
            if(Side.UnattributedDamageTaken) {Text(Parent,FString::Printf(TEXT("Zusätzlich erlittener, keinem Schützen zugeordneter Schaden: %llu"),static_cast<unsigned long long>(Side.UnattributedDamageTaken)),13,true);}
        }
    }
    }
    else if (BattleReportPage==1)
    {
    Text(Parent,TEXT("Schiffe und damalige Entwürfe"),18);
    Text(Parent,FString::Printf(TEXT("%d Teilnehmer aufgezeichnet. Die Grundzeile bleibt sichtbar; Detailwerte lassen sich als Abschnitt einblenden."),static_cast<int32>(Report->Participants.size())),13,true);
    auto* Reveal=Button(Parent,bBattleReportReveal?TEXT("Detailwerte ausblenden"):TEXT("Detailwerte einblenden"),TEXT("ReportReveal"));
    FPaxUiTheme::ApplyButton(Reveal,EPaxUiTone::Navigation,bBattleReportReveal);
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
        if(!bBattleReportReveal) {continue;}
        if(Participant.Shots||Participant.DamageTaken||Participant.Kills)
        {
            Text(Parent,FString::Printf(TEXT("  %llu Schüsse · %llu Treffer · %llu verfehlt · %llu abgefangen · %llu kritisch\n  Verursacht: %llu Schild · %llu Hülle · Erlitten: %llu · Abschüsse: %d"),
                static_cast<unsigned long long>(Participant.Shots),static_cast<unsigned long long>(Participant.Hits),
                static_cast<unsigned long long>(Participant.Misses),static_cast<unsigned long long>(Participant.Intercepted),
                static_cast<unsigned long long>(Participant.CriticalHits),static_cast<unsigned long long>(Participant.ShieldDamageDealt),
                static_cast<unsigned long long>(Participant.HullDamageDealt),static_cast<unsigned long long>(Participant.DamageTaken),
                Participant.Kills),12,true);
        }
        if(Participant.MoraleAtStart!=Participant.MoraleAtEnd||Participant.CrewAtStart!=Participant.CrewAtEnd
            ||Participant.AmmoAtStart!=Participant.AmmoAtEnd||Participant.ShieldAdaptationAtStart!=Participant.ShieldAdaptationAtEnd
            ||Participant.ShieldOfflineEvents||Participant.DotDamageTaken)
        {
            Text(Parent,FString::Printf(TEXT("  Moral %d→%d · Crew %d→%d · Munition %d→%d · Adaption %d→%d %%\n  Schild-Offline: %llu · DoT: %llu"),
                Participant.MoraleAtStart,Participant.MoraleAtEnd,Participant.CrewAtStart,Participant.CrewAtEnd,
                Participant.AmmoAtStart,Participant.AmmoAtEnd,Participant.ShieldAdaptationAtStart,Participant.ShieldAdaptationAtEnd,
                static_cast<unsigned long long>(Participant.ShieldOfflineEvents),static_cast<unsigned long long>(Participant.DotDamageTaken)),12,true);
        }
        if(Current&&Current->Hull>0&&Current->OwnerEmpireId==Campaign->GetPlayerEmpireId())
        {Button(Parent,TEXT("Überlebendes Schiff auswählen"),TEXT("FeedbackSelectShip"),Current->Id);}
    }
    if(Report->Participants.size()>32) {Text(Parent,TEXT("Weitere Teilnehmer sind in den Seitenbilanzen enthalten."),13,true);}
    if(Report->bParticipantsTruncated) {Text(Parent,TEXT("Die begrenzte Detailaufzeichnung enthält nicht alle Teilnehmer. Die Seitenbilanzen bleiben separat ausgewiesen."),13,true);}
    }
    else if (BattleReportPage==2)
    {
    Heading(Parent,TEXT("Waffenwirkung"),TEXT("Tatsächliche Treffer und gedeckter Schaden"));
    const auto WeaponLines=ReportWeapons(Domain,Report->BattleId,Player);
    if(WeaponLines.IsEmpty()) {Text(Parent,TEXT("Für dieses Gefecht sind keine eigenen Schüsse im Journal erhalten. Die Seitenbilanz bleibt maßgeblich."),13,true);}
    int32 WeaponShown=0;
    for(const auto& Line:WeaponLines)
    {
        if(WeaponShown++>=8) {break;}
        const int32 Accuracy=Line.Shots>0?static_cast<int32>(100*Line.Hits/Line.Shots):0;
        Text(Parent,FString::Printf(TEXT("%s · %llu Schüsse · %llu Treffer (%d %%) · %llu abgefangen\n%llu Schild · %llu Hülle"),
            *ReportModuleName(Domain,Line.ModuleId),static_cast<unsigned long long>(Line.Shots),static_cast<unsigned long long>(Line.Hits),Accuracy,
            static_cast<unsigned long long>(Line.Intercepted),static_cast<unsigned long long>(Line.ShieldDamage),static_cast<unsigned long long>(Line.HullDamage)),13,true);
    }
    if(WeaponLines.Num()>8) {Text(Parent,FString::Printf(TEXT("Weitere %d Waffenmodule sind in der Seitenbilanz enthalten."),WeaponLines.Num()-8),13,true);}
    Heading(Parent,TEXT("Veteranenakte"),TEXT("Letzte aufgezeichnete Einsätze"));
    int32 VeteranShown=0;
    for(const auto& Participant:Report->Participants)
    {
        if(Participant.OwnerEmpireId!=Player) {continue;}
        const auto* Current=Domain.FindShip(Participant.ShipId);
        if(!Current||Current->Hull<=0) {continue;}
        Text(Parent,FeedbackShip(Domain,Participant.ShipId)+TEXT("\n")+ReportVeteran(Domain,Participant.ShipId),13,true);
        if(++VeteranShown>=4) {break;}
    }
    if(VeteranShown==0) {Text(Parent,TEXT("Kein überlebendes eigenes Schiff besitzt einen aktuellen Veteranenbericht."),13,true);}
    Text(Parent,TEXT("Die Veteranenakte verdichtet ausschließlich die noch vorhandenen, abgeschlossenen Gefechtsberichte. Ältere Einsätze außerhalb des Berichtsfensters werden nicht geschätzt."),12,true);
    }
    else
    {
    Heading(Parent,TEXT("Gefechtsverlauf"),TEXT("Schadenspuls je vier Sekunden"));
    const auto Timeline=ReportTimeline(Domain,*Report,Player);
    if(Timeline.IsEmpty()) {Text(Parent,TEXT("Kein eigener Schussverlauf im Journal erhalten; die aggregierte Seitenbilanz bleibt gültig."),13,true);}
    int32 BucketShown=0;
    for(const auto& Bucket:Timeline)
    {
        if(BucketShown++>=14) {break;}
        Text(Parent,FString::Printf(TEXT("t=%05.1f s · %llu Schüsse · %llu Treffer · %llu Schild / %llu Hülle"),
            Bucket.Tick*FPaxCampaign::TickSeconds,static_cast<unsigned long long>(Bucket.Shots),static_cast<unsigned long long>(Bucket.Hits),
            static_cast<unsigned long long>(Bucket.ShieldDamage),static_cast<unsigned long long>(Bucket.HullDamage)),13,true);
    }
    if(Timeline.Num()>14) {Text(Parent,FString::Printf(TEXT("Der Verlauf wird nach 14 Pulsen verdichtet; %d weitere Pulse stecken in der Gesamtbilanz."),Timeline.Num()-14),13,true);}
    Heading(Parent,TEXT("Schnellaktionen"),TEXT("Direkt zum nächsten Schritt"));
    Text(Parent,TEXT("Flotte prüfen, beschädigte Schiffe reparieren oder in der Werft einen konkreten Konter entwerfen. Der Bericht bleibt schreibgeschützt."),13,true);
    }
    Button(Parent,TEXT("Flotte öffnen"),TEXT("ReportFleet"));
    Button(Parent,TEXT("Werft öffnen"),TEXT("ReportYard"));
    Button(Parent,TEXT("Gefechtsort ansehen"),TEXT("FeedbackBattleLocation"),Report->SystemId);
    Button(Parent,TEXT("Bericht schließen"),TEXT("ReportClose"));
}

FString UPaxAppShellWidget::DescribeShipOrder(const FPaxCampaignShip& Ship) const
{
    const auto& Domain=*Campaign->GetCampaign();
    if(Ship.bRetreating) {return FPaxLocalization::Format(TEXT("Rückzug · %.1f s"),Ship.RetreatTicks*FPaxCampaign::TickSeconds);}
    if(Ship.TransitTicks>0) {return FPaxLocalization::Format(TEXT("Unterwegs nach %s · %.1f s"),*FeedbackSystem(Domain,Ship.DestinationSystemId),Ship.TransitTicks*FPaxCampaign::TickSeconds);}
    if(Ship.BattleId)
    {
        const FString Battle=Ship.TargetShipId?FPaxLocalization::Format(TEXT("Gefecht · Ziel %s"),*FeedbackShip(Domain,Ship.TargetShipId)):FPaxLocalization::Translate(TEXT("Gefecht · Zielsuche"));
        return Ship.DefensePlanetId?FPaxLocalization::Format(TEXT("%s · schützt %s"),*Battle,*FeedbackPlanet(Domain,Ship.DefensePlanetId)):Battle;
    }
    const uint64 Tick=Domain.GetState().Tick;
    if(Ship.NavigationPlanetId && Ship.PlanetLandingCompleteTick>Tick)
    {
        return FPaxLocalization::Format(TEXT("Landung · %s · %.1f s"),
            *FeedbackPlanet(Domain,Ship.NavigationPlanetId),(Ship.PlanetLandingCompleteTick-Tick)*FPaxCampaign::TickSeconds);
    }
    if(Ship.DefensePlanetId) {return FPaxLocalization::Format(TEXT("Verteidigt Orbit von %s"),*FeedbackPlanet(Domain,Ship.DefensePlanetId));}
    if(Ship.OrderKind==EPaxCampaignOrderKind::Attack) {return FPaxLocalization::Format(TEXT("Angriff auf %s"),*FeedbackShip(Domain,Ship.AttackTargetShipId));}
    if(Ship.OrderKind==EPaxCampaignOrderKind::Navigate)
    {
        const FString Target=Ship.NavigationPlanetId?FeedbackPlanet(Domain,Ship.NavigationPlanetId):FeedbackSystem(Domain,Ship.SystemId);
        if(Ship.bNavigationArrived && Ship.NavigationPlanetId)
        {
            const FString Status=FPaxLocalization::Format(Ship.bSiegeOrder ? TEXT("Orbitalangriff · %s") : TEXT("Orbit · %s"),*Target);
            if(Ship.PlanetFireReadyTick>Tick)
            {
                return FPaxLocalization::Format(TEXT("%s · Nachladen %.1f s"),*Status,(Ship.PlanetFireReadyTick-Tick)*FPaxCampaign::TickSeconds);
            }
            return Status;
        }
        if(Ship.bSiegeOrder){return FPaxLocalization::Format(TEXT("Angriffsanflug · %s"),*Target);}
        return FPaxLocalization::Format(Ship.bNavigationArrived?TEXT("Position erreicht · %s"):TEXT("Anflug · %s"),*Target);
    }
    return FPaxLocalization::Format(TEXT("Bereit in %s"),*FeedbackSystem(Domain,Ship.SystemId));
}

FString UPaxAppShellWidget::DescribeTactic(EPaxCampaignTactic Tactic) const
{
    return FPaxLocalization::Translate(TacticCopy(Tactic).Hint);
}

FString UPaxAppShellWidget::DescribeTacticTitle(EPaxCampaignTactic Tactic) const
{
    return FPaxLocalization::Translate(TacticCopy(Tactic).Title);
}

FString UPaxAppShellWidget::DescribeTacticDoctrine(EPaxCampaignTactic Tactic) const
{
    return FPaxLocalization::Translate(TacticCopy(Tactic).Doctrine);
}

FString UPaxAppShellWidget::DescribeTacticMeta(EPaxCampaignTactic Tactic) const
{
    return FPaxLocalization::Translate(TacticCopy(Tactic).Meta);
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

FString UPaxAppShellWidget::GetBattleTacticClash() const
{
    return BattleTacticClash.IsValid() ? BattleTacticClash->GetText().ToString() : FString();
}

FString UPaxAppShellWidget::GetBattleTacticColorHex() const
{
    if(!BattleTacticTitle.IsValid()) {return FString();}
    const FColor Color=BattleTacticTitle->GetColorAndOpacity().GetSpecifiedColor().ToFColor(true);
    return FString::Printf(TEXT("#%02X%02X%02X"),Color.R,Color.G,Color.B);
}

void UPaxAppShellWidget::ShowUiFeedback(const FString& Message)
{
    const FString Localized = FPaxLocalization::Translate(Message);
    LastShellFeedback=Localized;
    if(StatusText) {StatusText->SetText(FText::FromString(Localized));FPaxUiTheme::SetToolTipText(StatusText, FText::FromString(Localized));}
}
