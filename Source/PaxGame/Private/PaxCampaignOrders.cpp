#include "PaxGalaxyPlayerController.h"
#include "PaxUiTheme.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSelection.h"
#include "PaxCampaignContext.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxFleetSelectionWidget.h"
#include "PaxFleetGlyphsActor.h"
#include "PaxGalaxyMapActor.h"
#include "PaxSelection.h"
#include "PaxSystemDetail.h"
#include "PaxHoloSystemWidget.h"
#include "Blueprint/SlateBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PanelWidget.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"

namespace
{
    bool TraceInput()
    {
        static const bool Enabled = FParse::Param(FCommandLine::Get(), TEXT("PaxInputTrace"));
        return Enabled;
    }
    double TraceDistance(const APaxGalaxyMapActor* Map)
    {return Map&&Map->IsPhysicalSystemModel()&&Map->GetFocusedSystemId()>0?FMath::Max(500000.,Map->GetSystemViewRadius()*12.):500000.;}
}

bool APaxGalaxyPlayerController::AllowsCampaignOrderInput() const
{
    const UPaxCampaignSubsystem* Session = CampaignSession();
    return IsCampaignAppAcceptingInput() && IsCampaignMode() && IsLocalController() && Session && Session->HasActiveGame()
        && Session->IsNetworkSynchronized() && AppShell && AppShell->AllowsOrderInput();
}

int32 APaxGalaxyPlayerController::FindCampaignShipNearCursor() const
{
    float MouseX=0, MouseY=0;
    return GetMousePosition(MouseX,MouseY) ? FindCampaignShipNearScreenPosition(FVector2D(MouseX,MouseY)) : 0;
}

int32 APaxGalaxyPlayerController::FindCampaignShipCalloutAtScreenPosition(const FVector2D& Position) const
{
    if(ActiveBattleViewId>0||!AppShell||AppShell->GetScreen()!=EPaxAppScreen::Galaxy)return 0;
    const auto* Holo=AppShell->GetHoloSystemWidget();
    return Holo?Holo->PickShipCallout(Position):0;
}

int32 APaxGalaxyPlayerController::FindCampaignShipNearScreenPosition(const FVector2D& Position) const
{
    const auto* Session=CampaignSession();
    if(!CampaignVisuals || !Session || !Session->HasActiveGame() || !Session->GetCampaign()->GetState().Setup.bExpandedCatalog) { return 0; }
    if(const int32 Card=FindCampaignShipCalloutAtScreenPosition(Position);Card>0)return Card;
    double Best=14.*14.;int32 BestId=0;
    for(const auto& Ship:Session->GetCampaign()->GetState().Ships)
    {
        if(Ship.Hull<=0) { continue; }
        if(ActiveBattleViewId<=0 && MapActor && MapActor->GetFocusedSystemId()>0 && Ship.SystemId!=MapActor->GetFocusedSystemId() && !Ship.TransitTicks) { continue; }
        FVector World;FVector2D Pixel;
        if(!CampaignVisuals->GetShipWorldPosition(Ship.Id,World) || !ProjectWorldLocationToScreen(World,Pixel,true)) { continue; }
        const double Distance=FVector2D::DistSquared(Position,Pixel);
        if(Distance<Best) { Best=Distance;BestId=Ship.Id; }
    }
    return BestId;
}

bool APaxGalaxyPlayerController::ShipProjectsInFrontOfPlanet(int32 ShipId, int32 PlanetId,
    const FVector& Origin, const FVector& Direction) const
{
    FVector ShipWorld, PlanetWorld;
    if (!CampaignVisuals || !MapActor || !CampaignVisuals->GetShipWorldPosition(ShipId,ShipWorld)
        || !MapActor->GetPlanetPosition(PlanetId,PlanetWorld)) { return false; }
    const FVector Ray=Direction.GetSafeNormal();
    const double ShipDepth=FVector::DotProduct(ShipWorld-Origin,Ray);
    const FVector PlanetOffset=PlanetWorld-Origin;
    const double PlanetDepth=FVector::DotProduct(PlanetOffset,Ray);
    const double PlanetRadius=MapActor->GetPlanetDisplayRadius(PlanetId);
    const double CrossSection=FMath::Square(PlanetRadius)-(PlanetOffset-Ray*PlanetDepth).SizeSquared();
    return ShipDepth>0. && (CrossSection<0. || ShipDepth<PlanetDepth-FMath::Sqrt(CrossSection));
}

bool APaxGalaxyPlayerController::IsCampaignPointerOverUi() const
{
    if (!AppShell || !FSlateApplication::IsInitialized()) { return false; }
    const FVector2D Cursor = FSlateApplication::Get().GetCursorPos();
    return AppShell->IsPointerOverControls(Cursor);
}

bool APaxGalaxyPlayerController::IsCampaignTouchOverUi(const FVector2D& ScreenPosition) const
{
    if (!AppShell || !FSlateApplication::IsInitialized()) { return false; }
    FVector2D AbsolutePosition;
    USlateBlueprintLibrary::ScreenToWidgetAbsolute(this, ScreenPosition, AbsolutePosition);
    return AppShell->IsPointerOverControls(AbsolutePosition);
}

void APaxGalaxyPlayerController::SelectCampaignShips(const TArray<int32>& ShipIds, bool bAdditive)
{
    const auto* Session = CampaignSession();
    if (!Session || !Session->HasActiveGame() || !Session->IsNetworkSynchronized()) { ClearCampaignSelection(); return; }
    SelectedCampaignShipIds = PaxCampaignSelection::Select(*Session->GetCampaign(), Session->GetPlayerEmpireId(),
        SelectedCampaignShipIds, ShipIds, bAdditive);
    if (CampaignVisuals) { CampaignVisuals->SetSelectedShips(SelectedCampaignShipIds); }
    if (FleetGlyphs) { FleetGlyphs->SetSelectedShips(SelectedCampaignShipIds); }
    if(AppShell) {AppShell->SetSelectedFleetNumber(0);}
    UpdateCampaignSelectionDisplay();
    if (AppShell && !SelectedCampaignShipIds.IsEmpty()) { AppShell->SetSelectedShipContext(SelectedCampaignShipIds[0]); }
    if (TraceInput()) { UE_LOG(LogTemp, Display, TEXT("[PaxInputTrace] Selection result candidates=%d additive=%d count=%d"), ShipIds.Num(), bAdditive, SelectedCampaignShipIds.Num()); }
    if(!SelectedCampaignShipIds.IsEmpty())
    {
        if(auto* Audio=UPaxGameAudioSubsystem::Get(this)){Audio->NotifySelection();}
        if(AppShell){AppShell->PlayAndroidSelectionOrderHaptic(PaxHaptics::EKind::Selection);}
    }
    RefreshCampaignJumpPreview();
}

void APaxGalaxyPlayerController::HandleCampaignInspectorSelection(int32 ShipId)
{
    SelectCampaignShips({ShipId});
}

void APaxGalaxyPlayerController::ClearCampaignSelection()
{
    SelectedCampaignShipIds.Reset();
    LastCampaignOrderFeedback.Empty();
    CancelCampaignSelection();
    if (CampaignVisuals) { CampaignVisuals->SetSelectedShips({}); }
    if (FleetGlyphs) { FleetGlyphs->SetSelectedShips({}); }
    if(AppShell) {AppShell->SetSelectedFleetNumber(0);}
    UpdateCampaignSelectionDisplay();
    RefreshCampaignJumpPreview();
}

void APaxGalaxyPlayerController::BeginCampaignSelection()
{
    const bool Allowed = AllowsCampaignOrderInput();
    const bool UiBlocked = Allowed && IsCampaignPointerOverUi();
    if (!Allowed || UiBlocked)
    {
        if (TraceInput()) { UE_LOG(LogTemp, Display, TEXT("[PaxInputTrace] Begin rejected frame=%llu allowed=%d uiBlocked=%d"), GFrameCounter, Allowed, UiBlocked); }
        return;
    }
    float X = 0, Y = 0;
    if (!GetMousePosition(X, Y))
    {
        if (TraceInput()) { UE_LOG(LogTemp, Display, TEXT("[PaxInputTrace] Begin rejected frame=%llu mousePositionUnavailable=1"), GFrameCounter); }
        return;
    }
    GamepadSelectionSeat = 0;
    BeginCampaignSelectionAt(FVector2D(X,Y),IsInputKeyDown(EKeys::LeftShift)||IsInputKeyDown(EKeys::RightShift));
}

void APaxGalaxyPlayerController::BeginCampaignSelectionAt(const FVector2D& Position, bool bAdditive)
{
    bCampaignSelecting = true;
    bCampaignMarquee = false;
    bCampaignAdditive = bAdditive;
    CampaignDragStart = CampaignDragEnd = Position;
    if (TraceInput()) { UE_LOG(LogTemp, Display, TEXT("[PaxInputTrace] Begin frame=%llu start=(%.2f,%.2f) additive=%d"), GFrameCounter, CampaignDragStart.X, CampaignDragStart.Y, bCampaignAdditive); }
}

void APaxGalaxyPlayerController::CancelCampaignSelection()
{
    bCampaignSelecting = bCampaignMarquee = false;
    GamepadSelectionSeat = 0;
    if (FleetSelectionHud) { FleetSelectionHud->SetMarquee(false, CampaignDragStart, CampaignDragEnd); }
}

void APaxGalaxyPlayerController::UpdateCampaignPointer()
{
    if (!AllowsCampaignOrderInput()) { CancelCampaignSelection(); ContextGesture.Cancel(); bOrbitHeld=false; UpdateCampaignSelectionDisplay(); return; }
    if (bCampaignSelecting && !GamepadSelectionSeat)
    {
        float X = 0, Y = 0;
        if (GetMousePosition(X, Y)) { CampaignDragEnd = FVector2D(X, Y); }
        bCampaignMarquee |= FVector2D::Distance(CampaignDragStart, CampaignDragEnd) >= MarqueeDistance;
        if (FleetSelectionHud) { FleetSelectionHud->SetMarquee(bCampaignMarquee, CampaignDragStart, CampaignDragEnd); }
        // Slate sees releases over UI too, so a drag cannot stay stuck if a child consumed MouseUp.
        if (FSlateApplication::IsInitialized() && !FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton))
        {
            if (TraceInput()) { UE_LOG(LogTemp, Display, TEXT("[PaxInputTrace] End requested by Slate-release fallback frame=%llu"), GFrameCounter); }
            EndCampaignSelection();
        }
    }
    if (ContextGesture.IsActive() && FSlateApplication::IsInitialized()
        && !FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::RightMouseButton))
    { OnOrbitReleased(); }
    UpdateCampaignSelectionDisplay();
}

void APaxGalaxyPlayerController::EndCampaignSelection()
{
    if (!bCampaignSelecting) { return; }
    float X = 0, Y = 0;
    const FVector2D Position = GetMousePosition(X,Y) ? FVector2D(X,Y) : CampaignDragEnd;
    EndCampaignSelectionAt(Position,false);
}

void APaxGalaxyPlayerController::EndCampaignSelectionAt(const FVector2D& Position, bool bExplicitPosition)
{
    if (!bCampaignSelecting) { return; }
    CampaignDragEnd = Position;
    const bool OverUi = bExplicitPosition ? IsCampaignTouchOverUi(Position) : IsCampaignPointerOverUi();
    const bool WasMarquee = bCampaignMarquee || FVector2D::Distance(CampaignDragStart, CampaignDragEnd) >= MarqueeDistance;
    const bool Additive = bCampaignAdditive;
    if (TraceInput())
    {
        UE_LOG(LogTemp, Display, TEXT("[PaxInputTrace] End frame=%llu start=(%.2f,%.2f) end=(%.2f,%.2f) distance=%.2f wasMarquee=%d additive=%d allowed=%d uiBlocked=%d previousCount=%d"),
            GFrameCounter, CampaignDragStart.X, CampaignDragStart.Y, CampaignDragEnd.X, CampaignDragEnd.Y,
            FVector2D::Distance(CampaignDragStart, CampaignDragEnd), WasMarquee, Additive,
            AllowsCampaignOrderInput(), OverUi, SelectedCampaignShipIds.Num());
    }
    CancelCampaignSelection();
    if (!AllowsCampaignOrderInput()) { return; }
    if (bCampaignRoutePlanning)
    {
        int32 Star = ResolveCampaignJumpPreviewSystem(Position);
        if (Star <= 0 && MapActor) { Star = MapActor->PickStarSystemAtScreenPosition(Position); }
        if (Star > 0) { AddCampaignRouteWaypoint(Star); }
        else { CampaignOrderFeedback(TEXT("Route: einen Stern der Galaxiekarte anwählen.")); }
        return;
    }
    const auto* Session = CampaignSession();
    if (WasMarquee && CampaignVisuals)
    {
        TArray<FPaxProjectedCampaignShip> Projected;
        for (const auto& Ship : Session->GetCampaign()->GetState().Ships)
        {
            if (Ship.Hull <= 0 || Ship.OwnerEmpireId != Session->GetPlayerEmpireId()) { continue; }
            FBox2D ScreenBounds(ForceInit);
            FVector GlyphWorld;FVector2D GlyphPixel;
            bool Any=FleetGlyphs&&FleetGlyphs->GetGlyphWorldLocationForShip(Ship.Id,GlyphWorld)
                &&ProjectWorldLocationToScreen(GlyphWorld,GlyphPixel,true);
            if (Any)
            {
                // A visible cohort represents every live local member, including
                // hulls behind the camera. Match the diamond's click selection.
                ScreenBounds=FBox2D(GlyphPixel-FVector2D(14,14),GlyphPixel+FVector2D(14,14));
            }
            else
            {
                FBox Bounds;
                if (!CampaignVisuals->GetShipWorldBounds(Ship.Id,Bounds)||!Bounds.IsValid) {continue;}
                for (int32 Corner=0;Corner<8;++Corner)
                {
                    const FVector World((Corner&1)?Bounds.Max.X:Bounds.Min.X,
                        (Corner&2)?Bounds.Max.Y:Bounds.Min.Y,(Corner&4)?Bounds.Max.Z:Bounds.Min.Z);
                    FVector2D Pixel;
                    if (ProjectWorldLocationToScreen(World,Pixel,true)) {ScreenBounds+=Pixel;Any=true;}
                }
            }
            if (Any)
            {
                Projected.Add({Ship.Id, ScreenBounds, true});
                if (TraceInput()) { UE_LOG(LogTemp, Display, TEXT("[PaxInputTrace] Project ship=%d min=(%.2f,%.2f) max=(%.2f,%.2f)"), Ship.Id, ScreenBounds.Min.X, ScreenBounds.Min.Y, ScreenBounds.Max.X, ScreenBounds.Max.Y); }
            }
        }
        SelectedCampaignShipIds = PaxCampaignSelection::Marquee(*Session->GetCampaign(), Session->GetPlayerEmpireId(),
            SelectedCampaignShipIds, Projected, CampaignDragStart, CampaignDragEnd, Additive);
        if (CampaignVisuals) { CampaignVisuals->SetSelectedShips(SelectedCampaignShipIds); }
        if (FleetGlyphs) { FleetGlyphs->SetSelectedShips(SelectedCampaignShipIds); }
        if(AppShell) {AppShell->SetSelectedFleetNumber(0);}
        if (SelectedCampaignShipIds.Num() == FPaxCampaign::MaxCommandShips) { CampaignOrderFeedback(TEXT("Auswahlgrenze: 64 Schiffe pro Gruppenbefehl.")); }
        UpdateCampaignSelectionDisplay();
        if (AppShell && !SelectedCampaignShipIds.IsEmpty()) { AppShell->SetSelectedShipContext(SelectedCampaignShipIds[0]); }
        if (TraceInput()) { UE_LOG(LogTemp, Display, TEXT("[PaxInputTrace] Marquee result projected=%d count=%d system=%d"), Projected.Num(), SelectedCampaignShipIds.Num(), Selection ? Selection->GetSelectedSystemId() : -1); }
        return;
    }
    if (OverUi) { return; }
    if(const int32 Card=FindCampaignShipCalloutAtScreenPosition(Position);Card>0)
    {
        if(const auto* Ship=Session->GetCampaign()->FindShip(Card);Ship&&Ship->OwnerEmpireId==Session->GetPlayerEmpireId())
            SelectCampaignShips({Card},Additive);
        return;
    }
    if(ActiveBattleViewId<=0&&AppShell->GetScreen()==EPaxAppScreen::Galaxy)
    {
        const auto* Holo=AppShell->GetHoloSystemWidget();
        if(const int32 Planet=Holo?Holo->PickPlanetCallout(Position):0;Planet>0)
        {AppShell->ShowPlanet(Planet);return;}
    }
    FVector Origin, Direction;
    const bool Deprojected = bExplicitPosition ? DeprojectScreenPositionToWorld(Position.X,Position.Y,Origin,Direction)
        : DeprojectMousePositionToWorld(Origin,Direction);
    if (!Deprojected) { return; }
    const auto FindNearbyShip = [this,bExplicitPosition,&Position]()
    { return bExplicitPosition ? FindCampaignShipNearScreenPosition(Position) : FindCampaignShipNearCursor(); };
    FHitResult Hit; FCollisionQueryParams Query; Query.bTraceComplex = true;
    const bool HitObject = GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * TraceDistance(MapActor), ECC_Visibility, Query);
    const bool Physical=ActiveBattleViewId<=0&&MapActor&&MapActor->IsPhysicalSystemModel()&&MapActor->GetFocusedSystemId()>0;
    int32 FleetNumber=0;TArray<int32> FleetShips;
    if(HitObject && FleetGlyphs && FleetGlyphs->ResolveFleetHit(Hit.GetComponent(),FleetNumber,FleetShips))
    {
        SelectCampaignShips(FleetShips,Additive);if(AppShell)AppShell->SetSelectedFleetNumber(FleetNumber);return;
    }
    if (HitObject)
    {
        const int32 ShipId = CampaignVisuals ? CampaignVisuals->GetShipIdForComponent(Hit.GetComponent()) : 0;
        if (ShipId > 0)
        {
            if (const auto* Ship=Session->GetCampaign()->FindShip(ShipId); Ship&&Ship->OwnerEmpireId==Session->GetPlayerEmpireId())
            {SelectCampaignShips({ShipId}, Additive);}
            return;
        }
        const int32 PlanetId = MapActor && MapActor->GetSystemDetail() ? MapActor->GetSystemDetail()->GetPlanetIdForComponent(Hit.GetComponent()) : 0;
        if (PlanetId > 0)
        {
            const int32 Nearby=Physical ? FindNearbyShip() : 0;
            if (Nearby>0 && ShipProjectsInFrontOfPlanet(Nearby,PlanetId,Origin,Direction))
            {
                if (const auto* Ship=Session->GetCampaign()->FindShip(Nearby); Ship&&Ship->OwnerEmpireId==Session->GetPlayerEmpireId())
                    SelectCampaignShips({Nearby},Additive);
                return;
            }
            AppShell->ShowPlanet(PlanetId);
            return;
        }
        const int32 LinkedSystem = MapActor ? MapActor->GetLinkedSystemForComponent(Hit.GetComponent()) : 0;
        if (LinkedSystem > 0 && AllowsStrategicInput())
        {
            AppShell->SelectSystem(LinkedSystem);
            if (Selection) { Selection->SelectAtWorldPosition(MapActor->FindStarPositionById(LinkedSystem)); }
            FocusSelectedSystem();
            return;
        }
    }
    int32 StarSystem = HitObject && MapActor ? MapActor->GetSystemForStarComponent(Hit.GetComponent(),Hit.Item) : 0;
    if(Physical&&!StarSystem)
    {
        int32 PlanetId=0;bool Star=false;
        MapActor->PickSystemBody(Origin,Direction,PlanetId,Star);
        const int32 NearbyShip=FindNearbyShip();
        if (!Star && (!PlanetId || ShipProjectsInFrontOfPlanet(NearbyShip,PlanetId,Origin,Direction)))
        {
            if (const auto* Ship=Session->GetCampaign()->FindShip(NearbyShip); Ship&&Ship->OwnerEmpireId==Session->GetPlayerEmpireId())
            { SelectCampaignShips({NearbyShip},Additive); return; }
        }
        if(PlanetId>0) {AppShell->ShowPlanet(PlanetId);return;}
        if (Star) { StarSystem = MapActor->GetFocusedSystemId(); }
    }
    bool bFromCaption = false;
    if(!Physical && !StarSystem)
    {
        const int32 NearbyShip=FindNearbyShip();
        if(const auto* Ship=Session->GetCampaign()->FindShip(NearbyShip);Ship&&Ship->OwnerEmpireId==Session->GetPlayerEmpireId())
        {SelectCampaignShips({NearbyShip},Additive);return;}
        if (ActiveBattleViewId <= 0 && MapActor && AppShell->GetScreen() == EPaxAppScreen::Galaxy)
        { StarSystem = MapActor->PickStarSystemAtScreenPosition(Position, 0.0, &bFromCaption); }
    }
    SelectCampaignShips({}, Additive);
    // Empty floor deselects ships without collapsing the focused system view.
    if (StarSystem > 0)
    {
        if (bExplicitPosition) { FocusCampaignStar(StarSystem); }
        else
        {
            // A single click only selects. Keep the right inspector closed when it
            // would cover the click, so the second click of a double-click still lands.
            int32 ViewX = 0, ViewY = 0; GetViewportSize(ViewX, ViewY);
            const bool bPanelWouldCoverClick = ViewX > 0 && Position.X > double(ViewX) - 320.0;
            SelectCampaignStar(StarSystem, !bFromCaption && !bPanelWouldCoverClick);
        }
    }
    if (TraceInput()) { UE_LOG(LogTemp, Display, TEXT("[PaxInputTrace] Click result starSystem=%d count=%d retainedSystem=%d"), StarSystem, SelectedCampaignShipIds.Num(), Selection ? Selection->GetSelectedSystemId() : -1); }
}

void APaxGalaxyPlayerController::SelectCampaignStar(int32 SystemId, bool bAllowInspector)
{
    if (!AllowsStrategicInput() || !AppShell || !MapActor || !Selection || SystemId <= 0
        || !MapActor->GetStarSystemIds().Contains(SystemId)) { return; }
    if (AppShell->GetSelectedSystemId() != SystemId) { AppShell->SelectSystem(SystemId); }
    Selection->SelectAtWorldPosition(MapActor->FindStarPositionById(SystemId));
    LastHoloProjectionRevision = MapActor->GetProjectionRevision();
    if (bAllowInspector) { AppShell->SetInspectorExpanded(true); }
    FString Name;
    if (const auto* Session = CampaignSession(); Session && Session->HasActiveGame())
    {
        for (const auto& System : Session->GetCampaign()->GetState().Systems)
        { if (System.Id == SystemId) { Name = UTF8_TO_TCHAR(System.Name.c_str()); break; } }
    }
    CampaignOrderFeedback(Name.IsEmpty() ? FPaxLocalization::Translate(TEXT("System ausgewählt · Doppelklick oder F fokussiert"))
        : FPaxLocalization::Format(TEXT("%s ausgewählt · Doppelklick oder F fokussiert"), *Name));
    if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifySelection(); }
}

void APaxGalaxyPlayerController::CampaignOrderFeedback(const FString& Message)
{
    LastCampaignOrderFeedback = FPaxLocalization::Translate(Message);
    CampaignFeedbackUntil = FPlatformTime::Seconds() + 8.;
    UpdateCampaignSelectionDisplay();
}

void APaxGalaxyPlayerController::UpdateCampaignSelectionDisplay()
{
    const TArray<int32> Previous = SelectedCampaignShipIds;
    const auto* Session = CampaignSession();
    if (Session && Session->HasActiveGame())
    {
        SelectedCampaignShipIds = PaxCampaignSelection::Select(*Session->GetCampaign(), Session->GetPlayerEmpireId(),
            SelectedCampaignShipIds, {}, true);
    }
    else { SelectedCampaignShipIds.Reset(); }
    if (CampaignVisuals && Previous != SelectedCampaignShipIds) { CampaignVisuals->SetSelectedShips(SelectedCampaignShipIds); }
    if (FleetGlyphs && Previous != SelectedCampaignShipIds) { FleetGlyphs->SetSelectedShips(SelectedCampaignShipIds); }
    if (FPlatformTime::Seconds() > CampaignFeedbackUntil) { LastCampaignOrderFeedback.Empty(); }
    if(AppShell)
    {
        AppShell->SetFleetSelection(SelectedCampaignShipIds);
#if PLATFORM_ANDROID || PLATFORM_IOS
        if (LastCampaignOrderFeedback.IsEmpty() && !SelectedCampaignShipIds.IsEmpty())
        { AppShell->SetOrderFeedback(TEXT("Ziel halten für Befehl")); }
        else
#endif
        { AppShell->SetOrderFeedback(LastCampaignOrderFeedback); }
    }
    if (FleetSelectionHud)
    {
        const bool Visible = AllowsCampaignOrderInput();
        FleetSelectionHud->SetVisibility(Visible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        FleetSelectionHud->SetSelectionDisplay(SelectedCampaignShipIds.Num(), LastCampaignOrderFeedback);
    }
}

void APaxGalaxyPlayerController::PublishOrderResult(bool bAccepted)
{
    if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyOrderResult(bAccepted); }
    if (auto* Shell = GetAppShell())
    {
        Shell->FlashOrderResult(bAccepted);
        Shell->PlayAndroidSelectionOrderHaptic(PaxHaptics::EKind::Order, bAccepted ? 1.f : .65f);
    }
}

void APaxGalaxyPlayerController::IssueCampaignContextOrder(const FVector2D* TouchPosition)
{
    CancelCampaignSelection();
    auto* Session = CampaignSession();
    if (!Session || Session->HasEnded() || !AllowsCampaignOrderInput()
        || (TouchPosition ? IsCampaignTouchOverUi(*TouchPosition) : IsCampaignPointerOverUi())) { return; }
    bool bReportRejected=true;
    ON_SCOPE_EXIT{if(bReportRejected){PublishOrderResult(false);}};
    if (SelectedCampaignShipIds.IsEmpty())
    {
        CampaignOrderFeedback(TouchPosition==&GamepadCursor ? TEXT("Wähle zuerst eigene Schiffe mit A.")
            : TouchPosition ? TEXT("Zuerst eigene Schiffe antippen.") : TEXT("Zuerst eigene Schiffe mit LMB oder Auswahlrahmen wählen."));
        return;
    }
    const auto* Domain = Session->GetCampaign();
    const bool bBattleScreen = AppShell->GetScreen() == EPaxAppScreen::Battle;
    const auto* ViewedBattle = bBattleScreen
        ? Domain->FindBattle(AppShell->GetSelectedBattleId()) : nullptr;
    if (bBattleScreen && (!ViewedBattle || !ViewedBattle->bActive)) { bReportRejected=false; return; }
    TArray<int32> ActingShips = SelectedCampaignShipIds;
    if (ViewedBattle)
    {
        ActingShips.RemoveAll([Domain, ViewedBattle](int32 Id)
        {
            const auto* Ship = Domain->FindShip(Id);
            return !Ship || Ship->Hull<=0 || Ship->BattleId!=ViewedBattle->Id;
        });
        if (ActingShips.IsEmpty())
        {
            CampaignOrderFeedback(TEXT("Wähle ein eigenes Schiff in diesem Gefecht."));
            return;
        }
    }
    FPaxCampaignCommand Command;
    Command.EmpireId = Session->GetPlayerEmpireId();
    Command.ShipIds.assign(ActingShips.begin(), ActingShips.end());
    FVector Origin, Direction;
    const bool bDeprojected = TouchPosition ? DeprojectScreenPositionToWorld(TouchPosition->X, TouchPosition->Y, Origin, Direction)
        : DeprojectMousePositionToWorld(Origin, Direction);
    if (!bDeprojected || !MapActor) { return; }
    FHitResult Hit; FCollisionQueryParams Query; Query.bTraceComplex = true;
    const bool HitObject = GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * TraceDistance(MapActor), ECC_Visibility, Query);
    int32 TargetSystem = 0;
    int32 TargetPlanet = 0;
    const double TickFraction = FMath::Clamp(Session->GetClockRemainder() / FPaxCampaign::TickSeconds, 0., .999999);
    int32 TargetShipId = HitObject && CampaignVisuals ? CampaignVisuals->GetShipIdForComponent(Hit.GetComponent()) : 0;
    if(!TargetShipId && HitObject && FleetGlyphs) { FleetGlyphs->ResolveFleetTarget(Hit.GetComponent(),TargetShipId); }
    if(!ViewedBattle&&HitObject&&MapActor->GetSystemDetail())TargetPlanet=MapActor->GetSystemDetail()->GetPlanetIdForComponent(Hit.GetComponent());
    if(!ViewedBattle&&HitObject)
    {
        TargetSystem=MapActor->GetLinkedSystemForComponent(Hit.GetComponent());
        if(!TargetSystem)TargetSystem=MapActor->GetSystemForStarComponent(Hit.GetComponent(),Hit.Item);
    }
    if(!TargetShipId&&!TargetPlanet&&!TargetSystem&&!ViewedBattle&&MapActor->IsPhysicalSystemModel())
    {
        bool Star=false;
        if(MapActor->PickSystemBody(Origin,Direction,TargetPlanet,Star)&&Star)TargetSystem=MapActor->GetFocusedSystemId();
    }
    if (!TargetShipId && !TargetSystem)
    {
        const int32 Nearby=TouchPosition ? FindCampaignShipNearScreenPosition(*TouchPosition) : FindCampaignShipNearCursor();
        if (!TargetPlanet || (MapActor->IsPhysicalSystemModel() && ShipProjectsInFrontOfPlanet(Nearby,TargetPlanet,Origin,Direction)))
        { TargetShipId=Nearby; }
    }
    if(!ViewedBattle&&ActiveBattleViewId<=0&&AppShell->GetScreen()==EPaxAppScreen::Galaxy)
    {
        float MouseX=0,MouseY=0;
        if(TouchPosition||GetMousePosition(MouseX,MouseY))
        {
            const auto* Holo=AppShell->GetHoloSystemWidget();
            const int32 Planet=Holo?Holo->PickPlanetCallout(TouchPosition?*TouchPosition:FVector2D(MouseX,MouseY)):0;
            // A painted label is an explicit object target, regardless of the
            // background hull or floor crossed by the ray behind that label.
            if(Planet>0){TargetPlanet=Planet;TargetShipId=TargetSystem=0;}
        }
    }
    if (TargetShipId > 0)
    {
        const auto Result = PaxCampaignContext::ResolveObjectOrder(*Domain, Command.EmpireId, ActingShips,
            ViewedBattle ? ViewedBattle->Id : 0, TargetShipId, 0, Command, TickFraction);
        if (!Result) { CampaignOrderFeedback(UTF8_TO_TCHAR(Result.Message.c_str())); return; }
    }
    else if (TargetPlanet>0)
    {
        const auto Result = PaxCampaignContext::ResolveObjectOrder(*Domain, Command.EmpireId, ActingShips,
            ViewedBattle ? ViewedBattle->Id : 0, 0, TargetPlanet, Command, TickFraction);
        if (!Result) { CampaignOrderFeedback(UTF8_TO_TCHAR(Result.Message.c_str())); return; }
    }
    else if (TargetSystem>0)
    {
        Command.Kind = EPaxCampaignCommandKind::Navigate;
        Command.DestinationSystemId = TargetSystem;
    }
    else
    {
        const auto* Battle = ViewedBattle;
        double FlightHeight = 1400.;
        FVector ShipWorld;
        if (!Battle && CampaignVisuals && CampaignVisuals->GetShipWorldPosition(ActingShips[0], ShipWorld))
        {
            const auto* Ship = Domain->FindShip(ActingShips[0]);
            if (Ship) { FlightHeight = MapActor->GetActorTransform().InverseTransformVector(ShipWorld - MapActor->FindStarPositionById(Ship->SystemId)).Z; }
        }
        FVector Point;
        const FTransform Plane = Battle ? FTransform(MapActor->FindStarPositionById(Battle->SystemId))
            : MapActor->GetActorTransform();
        if (!PaxCampaignContext::IntersectMovementPlane(Origin, Direction, Plane, Battle != nullptr, FlightHeight, Point,TraceDistance(MapActor)))
        { CampaignOrderFeedback(TEXT("Kein gültiger Schnitt mit der Bewegungsebene.")); return; }
        int32 SystemId = Battle ? Battle->SystemId : MapActor->GetFocusedSystemId();
        if (!SystemId)
        {
            double Best = TNumericLimits<double>::Max();
            for (int32 Candidate : MapActor->GetStarSystemIds())
            {
                const double D = FVector::DistSquared2D(Point, MapActor->FindStarPositionById(Candidate));
                if (D < Best) { Best = D; SystemId = Candidate; }
            }
        }
        if (!SystemId) { CampaignOrderFeedback(TEXT("Kein System für dieses Bewegungsziel.")); return; }
        FVector Local;
        if(!Battle&&MapActor->IsPhysicalSystemModel())
        {
            if(!MapActor->WorldToNavigation(SystemId,Point,Local)) {CampaignOrderFeedback(TEXT("Kein gültiger Punkt in der aktuellen Systemprojektion."));return;}
        }
        else if (Battle) { Local=Point-MapActor->FindStarPositionById(SystemId); }
        else { Local=MapActor->GetActorTransform().InverseTransformVector(Point - MapActor->FindStarPositionById(SystemId)); }
        Command.Kind = Battle ? EPaxCampaignCommandKind::BattleMove : EPaxCampaignCommandKind::Navigate;
        Command.DestinationSystemId = Battle ? 0 : SystemId;
        // The overview ray can land in interstellar space. Use the nearest
        // system's centre for such a click instead of submitting invalid local coordinates.
        if (!Battle && MapActor->GetFocusedSystemId()<=0 && (FMath::Abs(Local.X)>11990. || FMath::Abs(Local.Y)>11990.))
        {Local=FVector::ZeroVector;}
        Command.X = FMath::RoundToInt(Local.X); Command.Y = FMath::RoundToInt(Local.Y);
    }
    const auto Available = Domain->CanCommand(Command);
    if (!Available) { CampaignOrderFeedback(UTF8_TO_TCHAR(Available.Message.c_str())); return; }
    const bool Accepted = Session->SubmitCommand(Command);
    bReportRejected=false;
    if(!Accepted||!Session->IsNetworkClient())
    {PublishOrderResult(Accepted);}
    FString Destination;
    if (const auto* System=Domain->FindSystem(Command.DestinationSystemId)) {Destination=UTF8_TO_TCHAR(System->Name.c_str());}
    CampaignOrderFeedback(Accepted ? (Session->IsCommandPending() ? FPaxLocalization::Translate(TEXT("Befehl gesendet · wartet auf Host."))
        : Destination.IsEmpty()?FPaxLocalization::Format(TEXT("Befehl für %d Schiffe angenommen."), ActingShips.Num())
        : FPaxLocalization::Format(TEXT("Kurs auf %s · %d Schiffe"), *Destination, ActingShips.Num())) : Session->GetLastError());
}
