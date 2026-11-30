#include "PaxSectorSurvivalMenuWidget.h"
#include "PaxPlayerProfileSubsystem.h"
#include "PaxShellActionButton.h"
#include "PaxCampaignSubsystem.h"
#include "PaxLanRequestedMode.h"
#include "PaxHullPanel.h"
#include "PaxUiTheme.h"
#include "PaxUiGlyph.h"
#include "PaxSurvivalCatalogPresentation.h"
#include "FPaxSectorSurvival.h"
#include "Blueprint/WidgetTree.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ComboBoxString.h"
#include "Components/ScrollBox.h"
#include "Components/ButtonSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"

void UPaxSectorSurvivalMenuWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if(GEngine)
    {
        NetworkFailureHandle=GEngine->OnNetworkFailure().AddUObject(this,&ThisClass::NetworkFailed);
        TravelFailureHandle=GEngine->OnTravelFailure().AddUObject(this,&ThisClass::TravelFailed);
    }
}
void UPaxSectorSurvivalMenuWidget::NativeDestruct()
{
    if(GEngine)
    {
        GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
        GEngine->OnTravelFailure().Remove(TravelFailureHandle);
    }
    Super::NativeDestruct();
}
void UPaxSectorSurvivalMenuWidget::NetworkFailed(UWorld* World,UNetDriver*,ENetworkFailure::Type,const FString& Error)
{
    if((World==GetWorld()||(!World&&bJoining))&&Feedback)
    {
        bJoining=false;
        if(Join)Join->SetIsEnabled(true);
        if(GetGameInstance())if(auto* Campaign=GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>())Campaign->SetAuxiliaryModeActive(false);
        Feedback->SetText(FText::FromString(TEXT("LAN-Verbindung fehlgeschlagen. Adresse prüfen und erneut beitreten. ")+Error));
    }
}
void UPaxSectorSurvivalMenuWidget::TravelFailed(UWorld* World,ETravelFailure::Type,const FString& Error)
{
    if(World==GetWorld()&&Feedback)
    {
        bJoining=false;
        if(Join)Join->SetIsEnabled(true);
        if(GetGameInstance())if(auto* Campaign=GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>())Campaign->SetAuxiliaryModeActive(false);
        Feedback->SetText(FText::FromString(TEXT("Sektor konnte nicht geladen werden. ")+Error));
    }
}

TSharedRef<SWidget> UPaxSectorSurvivalMenuWidget::RebuildWidget()
{
    if(!WidgetTree)WidgetTree=NewObject<UWidgetTree>(this,TEXT("SurvivalSetupTree"));
    if(!WidgetTree->RootWidget)
    {
        auto* Root=WidgetTree->ConstructWidget<UVerticalBox>();WidgetTree->RootWidget=Root;
        auto* Scroll=WidgetTree->ConstructWidget<UScrollBox>();
        Scroll->SetAllowOverscroll(false);Scroll->SetAnimateWheelScrolling(FPaxUiTheme::MotionEnabled());
        Scroll->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
        Scroll->SetScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll);
        Root->AddChildToVerticalBox(Scroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        auto* Body=WidgetTree->ConstructWidget<UVerticalBox>();Scroll->AddChild(Body);
        auto Text=[&](const FString& Caption,int32 Size,FLinearColor Color,FName Name=NAME_None)
        {
            auto* Result=WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),Name);
            Result->SetText(FText::FromString(Caption));
            FPaxUiTheme::ApplyText(Result,Size);Result->SetAutoWrapText(true);
            Result->SetColorAndOpacity(Color);return Result;
        };
        auto Header=[&](UVerticalBox* Parent,const TCHAR* Caption,int32 Size,EPaxUiGlyph Kind,FLinearColor Color)
        {
            auto* Line=WidgetTree->ConstructWidget<UHorizontalBox>();
            auto* Icon=WidgetTree->ConstructWidget<UPaxUiGlyph>();Icon->SetGlyph(Kind);Icon->SetTint(Color);
            auto* IconSlot=Line->AddChildToHorizontalBox(Icon);IconSlot->SetPadding(FMargin(0,0,8,0));IconSlot->SetVerticalAlignment(VAlign_Center);
            Line->AddChildToHorizontalBox(Text(Caption,Size,Color))->SetVerticalAlignment(VAlign_Center);
            Parent->AddChildToVerticalBox(Line)->SetPadding(FMargin(0,1,0,5));
        };
        auto Chamber=[&](const TCHAR* Caption,EPaxUiGlyph Icon,FLinearColor Color)
        {
            auto* Frame=WidgetTree->ConstructWidget<UPaxHullPanel>();
            FPaxUiTheme::ApplyPanel(Frame);Frame->SetPadding(FMargin(12,8));
            auto* Content=WidgetTree->ConstructWidget<UVerticalBox>();Frame->SetContent(Content);
            Header(Content,Caption,16,Icon,Color);
            Body->AddChildToVerticalBox(Frame)->SetPadding(FMargin(0,0,0,6));
            return Content;
        };
        auto Button=[&](const FString& Caption,FName Action,EPaxUiTone Tone)
        {
            auto* Result=WidgetTree->ConstructWidget<UPaxShellActionButton>();Result->InitializeAction(Action);
            Result->Activated.BindUObject(this,&ThisClass::Activate);FPaxUiTheme::ApplyButton(Result,Tone);
            Result->AddChild(Text(Caption,15,FPaxUiTheme::Ivory()));
            if(auto* ContentSlot=Cast<UButtonSlot>(Result->GetContentSlot()))ContentSlot->SetPadding(FMargin(10,8));
            return Result;
        };
        const FSlateChildSize Fill(ESlateSizeRule::Fill);
        Header(Body,TEXT("SECTOR SURVIVAL"),26,EPaxUiGlyph::Battle,FPaxUiTheme::Ivory());
        Body->AddChildToVerticalBox(Text(TEXT("24 Wellen · bis zu sechs Waffen"),14,FPaxUiTheme::Secondary()))->SetPadding(FMargin(0,0,0,6));
        auto* Pilot=Chamber(TEXT("P1 · PILOTENAUSWAHL"),EPaxUiGlyph::Fleet,FPaxUiTheme::Cyan());
        auto* PilotChoices=WidgetTree->ConstructWidget<UHorizontalBox>();
        Pilot->AddChildToVerticalBox(PilotChoices)->SetPadding(FMargin(0,0,0,5));
        RaceChoice=WidgetTree->ConstructWidget<UComboBoxString>();FPaxUiTheme::ApplyChoice(RaceChoice);
        RaceChoice->OnGenerateWidgetEvent.BindDynamic(this,&ThisClass::MakeChoiceLabel);
        for(const TCHAR* Race:{TEXT("Terraner"),TEXT("Organische"),TEXT("Kristalline")})RaceChoice->AddOption(Race);
        auto* RaceSlot=PilotChoices->AddChildToHorizontalBox(RaceChoice);RaceSlot->SetSize(Fill);RaceSlot->SetPadding(FMargin(0,0,6,0));
        RoleChoice=WidgetTree->ConstructWidget<UComboBoxString>();FPaxUiTheme::ApplyChoice(RoleChoice);
        RoleChoice->OnGenerateWidgetEvent.BindDynamic(this,&ThisClass::MakeChoiceLabel);
        PilotChoices->AddChildToHorizontalBox(RoleChoice)->SetSize(Fill);
        auto* PilotStats=WidgetTree->ConstructWidget<UHorizontalBox>();
        HullValue=Text(TEXT(""),14,FPaxUiTheme::MetricColor(EPaxUiMetric::Health),TEXT("SurvivalSetupHull"));
        ShieldValue=Text(TEXT(""),14,FPaxUiTheme::MetricColor(EPaxUiMetric::Shield),TEXT("SurvivalSetupShield"));
        SpeedValue=Text(TEXT(""),14,FPaxUiTheme::MetricColor(EPaxUiMetric::Energy),TEXT("SurvivalSetupSpeed"));
        for(auto* Value:{HullValue.Get(),ShieldValue.Get(),SpeedValue.Get()})
        {
            Value->SetFont(FPaxUiTheme::NumberFont(14));
            Value->SetAutoWrapText(false);
            PilotStats->AddChildToHorizontalBox(Value)->SetPadding(FMargin(0,0,12,0));
        }
        Pilot->AddChildToVerticalBox(PilotStats)->SetPadding(FMargin(0,0,0,4));
        Description=Text(TEXT(""),14,FPaxUiTheme::Ivory());Pilot->AddChildToVerticalBox(Description);
        auto* Start=WidgetTree->ConstructWidget<UHorizontalBox>();
        Pilot->AddChildToVerticalBox(Start)->SetPadding(FMargin(0,6,0,0));
        Seed=WidgetTree->ConstructWidget<UEditableTextBox>();FPaxUiTheme::ApplyInput(Seed);
        Seed->SetText(FText::FromString(TEXT("42")));Seed->SetHintText(FText::FromString(TEXT("Galaktischer Seed")));
        auto* SeedSlot=Start->AddChildToHorizontalBox(Seed);SeedSlot->SetSize(Fill);SeedSlot->SetPadding(FMargin(0,0,6,0));
        Solo=Button(TEXT("Solo starten"),TEXT("Solo"),EPaxUiTone::Action);
        Start->AddChildToHorizontalBox(Solo)->SetSize(Fill);
        auto* Local=Chamber(TEXT("P2 · COUCH-KOOP"),EPaxUiGlyph::Multiplayer,FPaxUiTheme::Amber());
        GuestChoice=WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(),TEXT("SurvivalGuestArchetype"));
        FPaxUiTheme::ApplyChoice(GuestChoice);
        GuestChoice->OnGenerateWidgetEvent.BindDynamic(this,&ThisClass::MakeChoiceLabel);
        const auto* CouchProfile=GetGameInstance()?GetGameInstance()->GetSubsystem<UPaxPlayerProfileSubsystem>():nullptr;
        const TArray<int32> GuestUnlocks=CouchProfile?CouchProfile->GetUnlockedArchetypes():TArray<int32>{1,11,21};
        const TCHAR* RaceNames[]={TEXT("Terraner"),TEXT("Organische"),TEXT("Kristalline")};
        for(const auto& Archetype:FPaxSurvivalCatalog::Archetypes())
        {
            GuestArchetypes.Add(Archetype.Id);
            GuestChoice->AddOption(FString::Printf(TEXT("%s · %s%s"),RaceNames[static_cast<int32>(Archetype.Race)],
                UTF8_TO_TCHAR(Archetype.Name),GuestUnlocks.Contains(Archetype.Id)?TEXT(""):TEXT(" · gesperrt")));
        }
        GuestChoice->SetSelectedIndex(GuestArchetypes.IndexOfByKey(GuestSelected));
        GuestChoice->OnSelectionChanged.AddDynamic(this,&ThisClass::GuestChanged);
        Local->AddChildToVerticalBox(GuestChoice)->SetPadding(FMargin(0,0,0,5));
        Couch=Button(TEXT("Couch-Koop starten"),TEXT("Couch"),EPaxUiTone::Action);Local->AddChildToVerticalBox(Couch);
        auto* Lan=Chamber(TEXT("LAN-MEHRSPIELER"),EPaxUiGlyph::Multiplayer,FPaxUiTheme::Violet());
        Address=WidgetTree->ConstructWidget<UEditableTextBox>();FPaxUiTheme::ApplyInput(Address);
        Address->SetHintText(FText::FromString(TEXT("Host-IP, z. B. 192.168.1.20")));
        Lan->AddChildToVerticalBox(Address)->SetPadding(FMargin(0,0,0,5));
        auto* LanButtons=WidgetTree->ConstructWidget<UHorizontalBox>();Lan->AddChildToVerticalBox(LanButtons);
        Host=Button(TEXT("LAN-Lobby hosten"),TEXT("Host"),EPaxUiTone::Navigation);
        Join=Button(TEXT("LAN-Lobby beitreten"),TEXT("Join"),EPaxUiTone::Navigation);
        auto* HostSlot=LanButtons->AddChildToHorizontalBox(Host);HostSlot->SetSize(Fill);HostSlot->SetPadding(FMargin(0,0,6,0));
        LanButtons->AddChildToHorizontalBox(Join)->SetSize(Fill);
        Feedback=Text(TEXT(""),13,FPaxUiTheme::Amber());Root->AddChildToVerticalBox(Feedback);
        Root->AddChildToVerticalBox(Button(TEXT("Zurück zum Hauptmenü"),TEXT("Back"),EPaxUiTone::Quiet))->SetPadding(FMargin(0,4,0,0));
        if(const auto* Profile=GetGameInstance()?GetGameInstance()->GetSubsystem<UPaxPlayerProfileSubsystem>():nullptr)Selected=Profile->GetSelectedArchetype();
        RaceChoice->SetSelectedIndex((Selected-1)/10);
        RaceChoice->OnSelectionChanged.AddDynamic(this,&ThisClass::RaceChanged);
        RoleChoice->OnSelectionChanged.AddDynamic(this,&ThisClass::RoleChanged);
        PopulateRoles();
    }
    return Super::RebuildWidget();
}
UWidget* UPaxSectorSurvivalMenuWidget::MakeChoiceLabel(FString Value)
{
    auto* Label=WidgetTree->ConstructWidget<UTextBlock>();
    Label->SetText(FText::FromString(Value));FPaxUiTheme::ApplyText(Label,14);
    Label->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);Label->SetClipping(EWidgetClipping::ClipToBounds);
    return Label;
}
void UPaxSectorSurvivalMenuWidget::RaceChanged(FString,ESelectInfo::Type)
{
    if(!bPopulating){Selected=RaceChoice->GetSelectedIndex()*10+1;PopulateRoles();}
}
void UPaxSectorSurvivalMenuWidget::PopulateRoles()
{
    bPopulating=true;VisibleArchetypes.Reset();RoleChoice->ClearOptions();
    const auto* Profile=GetGameInstance()?GetGameInstance()->GetSubsystem<UPaxPlayerProfileSubsystem>():nullptr;
    const TArray<int32> Unlocked=Profile?Profile->GetUnlockedArchetypes():TArray<int32>{1,11,21};
    for(const auto& Definition:FPaxSurvivalCatalog::Archetypes())
    {
        if(static_cast<int32>(Definition.Race)!=RaceChoice->GetSelectedIndex())continue;
        VisibleArchetypes.Add(Definition.Id);
        RoleChoice->AddOption(FString(UTF8_TO_TCHAR(Definition.Name))+(Unlocked.Contains(Definition.Id)?TEXT(""):TEXT(" · gesperrt")));
    }
    const int32 Index=VisibleArchetypes.IndexOfByKey(Selected);
    RoleChoice->SetSelectedIndex(Index==INDEX_NONE?0:Index);
    bPopulating=false;RefreshSelection();
}
void UPaxSectorSurvivalMenuWidget::RoleChanged(FString,ESelectInfo::Type)
{
    if(bPopulating)return;
    const int32 Index=RoleChoice->GetSelectedIndex();if(VisibleArchetypes.IsValidIndex(Index))Selected=VisibleArchetypes[Index];
    RefreshSelection();
}
void UPaxSectorSurvivalMenuWidget::GuestChanged(FString,ESelectInfo::Type)
{
    const int32 Index=GuestChoice->GetSelectedIndex();
    if(!GuestArchetypes.IsValidIndex(Index))return;
    GuestSelected=GuestArchetypes[Index];
    RefreshSelection();
}
void UPaxSectorSurvivalMenuWidget::RefreshSelection()
{
    const auto* Definition=FPaxSurvivalCatalog::Archetype(Selected);if(!Definition)return;
    HullValue->SetText(FText::FromString(FString::Printf(TEXT("Hülle %d"),Definition->Health)));
    ShieldValue->SetText(FText::FromString(FString::Printf(TEXT("Schild %d"),Definition->Shield)));
    SpeedValue->SetText(FText::FromString(FString::Printf(TEXT("Tempo %d"),Definition->Speed)));
    FString Detail=FString::Printf(TEXT("%s · %s\nStartwaffe %s\n%s"),UTF8_TO_TCHAR(Definition->Role),
        UTF8_TO_TCHAR(Definition->Description),UTF8_TO_TCHAR(FPaxSurvivalCatalog::Weapon(Definition->WeaponId)->Name),
        *FPaxSurvivalCatalogPresentation::Modifier(Definition->Trait,Definition->TraitValue));
    const FString Tradeoff=FPaxSurvivalCatalogPresentation::Modifier(Definition->Tradeoff,Definition->TradeoffValue);
    if(!Tradeoff.IsEmpty())Detail+=TEXT(" · ")+Tradeoff;
    Description->SetText(FText::FromString(Detail));
    const auto* Profile=GetGameInstance()?GetGameInstance()->GetSubsystem<UPaxPlayerProfileSubsystem>():nullptr;
    const bool bUnlocked=Profile?Profile->GetUnlockedArchetypes().Contains(Selected):Definition->bStarter;
    const auto* Guest=FPaxSurvivalCatalog::Archetype(GuestSelected);
    const bool bGuestUnlocked=Guest&&(Guest->bStarter||(Profile&&Profile->GetUnlockedArchetypes().Contains(GuestSelected)));
    Solo->SetIsEnabled(bUnlocked);Host->SetIsEnabled(bUnlocked);
    Couch->SetIsEnabled(bUnlocked&&bGuestUnlocked);
    if(!bJoining)Feedback->SetText(FText::FromString(!bUnlocked?TEXT("P1-Rolle gesperrt. Neue Rollen werden durch Wellen-Meilensteine oder Kampagnenforschung freigeschaltet."):
        !bGuestUnlocked?TEXT("Die gewählte P2-Rolle ist noch gesperrt."):TEXT("")));
}
bool UPaxSectorSurvivalMenuWidget::IsValidLanAddress(const FString& Value)
{
    auto Digits=[](const FString& Text)
    {
        if(Text.IsEmpty())return false;
        for(TCHAR Ch:Text)if(Ch<TEXT('0')||Ch>TEXT('9'))return false;
        return true;
    };
    FString HostName=Value,PortText;
    if(Value.Split(TEXT(":"),&HostName,&PortText))
    {
        if(!Digits(PortText)||PortText.Len()>5||FCString::Atoi(*PortText)<1||FCString::Atoi(*PortText)>65535)return false;
    }
    if(HostName.Equals(TEXT("localhost"),ESearchCase::IgnoreCase))return true;
    TArray<FString> Octets;HostName.ParseIntoArray(Octets,TEXT("."),false);if(Octets.Num()!=4)return false;
    for(const FString& Octet:Octets)
        if(!Digits(Octet)||Octet.Len()>3||FCString::Atoi(*Octet)>255)return false;
    return FCString::Atoi(*Octets[0])>0&&FCString::Atoi(*Octets[0])<224;
}
void UPaxSectorSurvivalMenuWidget::Activate(UPaxShellActionButton* Control)
{
    if(Control->Action==TEXT("Back")){OnClose.ExecuteIfBound();return;}
    if(bJoining)return;
    auto* Profile=GetGameInstance()?GetGameInstance()->GetSubsystem<UPaxPlayerProfileSubsystem>():nullptr;
    const bool bCouch=Control->Action==TEXT("Couch");
    const auto* Guest=FPaxSurvivalCatalog::Archetype(GuestSelected);
    if(bCouch&&(!Guest||(!Guest->bStarter&&(!Profile||!Profile->GetUnlockedArchetypes().Contains(GuestSelected)))))
    {Feedback->SetText(FText::FromString(TEXT("Die gewählte Startoption für Spieler 2 ist noch gesperrt.")));return;}
    if(!Profile||!Profile->SetSelectedArchetype(Selected))
    {Feedback->SetText(FText::FromString(TEXT("Startoption gesperrt oder Profil nicht speicherbar.")));return;}
    if(Control->Action==TEXT("Join"))
    {
        const FString Target=Address->GetText().ToString().TrimStartAndEnd();
        if(!IsValidLanAddress(Target)){Feedback->SetText(FText::FromString(TEXT("Bitte gültige LAN-IPv4-Adresse und optional :Port eingeben.")));return;}
        if(GetOwningPlayer())
        {
            if(auto* Campaign=GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>()){Campaign->SetMenuPaused(true);Campaign->SetAuxiliaryModeActive(true);}
            bJoining=true;Join->SetIsEnabled(false);Feedback->SetText(FText::FromString(TEXT("Verbinde mit ")+Target+TEXT(" …")));
            GetOwningPlayer()->ClientTravel(PaxLanRequestedMode::ForJoin(Target,PaxLanRequestedMode::EMode::SectorSurvival),TRAVEL_Absolute);
        }
        return;
    }
    const FString SeedText=Seed->GetText().ToString().TrimStartAndEnd();
    uint64 SeedValue=0;
    if(SeedText.IsEmpty()||SeedText.Len()>18){Feedback->SetText(FText::FromString(TEXT("Seed muss aus höchstens 18 Ziffern bestehen.")));return;}
    for(TCHAR Digit:SeedText)
    {
        if(Digit<TEXT('0')||Digit>TEXT('9')){Feedback->SetText(FText::FromString(TEXT("Seed muss eine positive ganze Zahl sein.")));return;}
        SeedValue=SeedValue*10+(Digit-TEXT('0'));
    }
    if(auto* Campaign=GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>()){Campaign->SetMenuPaused(true);Campaign->SetAuxiliaryModeActive(true);}
    FString Options=FString::Printf(TEXT("SurvivalSeed=%llu%s"),static_cast<unsigned long long>(SeedValue),Control->Action==TEXT("Host")?TEXT("?listen"):TEXT(""));
    if(bCouch)Options+=FString::Printf(TEXT("?SurvivalCouchPlayers=2?SurvivalGuestArchetype=%d"),GuestSelected);
    UGameplayStatics::OpenLevel(this,FName(TEXT("/Game/Pax/Maps/SectorSurvival")),true,Options);
}
