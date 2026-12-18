#include "PaxGalaxyPlayerController.h"

#include "Engine/World.h"
#include "FPaxCampaign.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"

namespace
{
constexpr double MaxStarPickDistance = 6000.0;
}

int32 APaxGalaxyPlayerController::ResolveCampaignJumpPreviewSystem(const FVector2D& ScreenPosition) const
{
    if (!MapActor || !GetWorld()) { return 0; }
    FVector Origin, Direction;
    if (!DeprojectScreenPositionToWorld(ScreenPosition.X, ScreenPosition.Y, Origin, Direction)) { return 0; }
    const FVector PlaneNormal = MapActor->GetActorTransform().GetUnitAxis(EAxis::Z);
    const double Denominator = FVector::DotProduct(Direction, PlaneNormal);
    if (FMath::Abs(Denominator) < 1.e-9) { return 0; }
    const double AlongRay = FVector::DotProduct(MapActor->GetActorLocation() - Origin, PlaneNormal) / Denominator;
    if (AlongRay <= 0.) { return 0; }
    const FVector Point = Origin + Direction * AlongRay;
    int32 Best = 0;
    double BestDistance = TNumericLimits<double>::Max();
    for (const int32 SystemId : MapActor->GetStarSystemIds())
    {
        const double Distance = FVector::DistSquared2D(Point, MapActor->FindStarPositionById(SystemId));
        if (Distance < BestDistance) { BestDistance = Distance; Best = SystemId; }
    }
    return BestDistance <= FMath::Square(MaxStarPickDistance) ? Best : 0;
}

void APaxGalaxyPlayerController::RefreshCampaignJumpPreview()
{
    auto* Session = CampaignSession();
    const auto* Domain = Session && Session->HasActiveGame() ? Session->GetCampaign() : nullptr;
    const bool bEligible = Domain && AppShell && MapActor && !bCampaignSelecting
        && AppShell->GetScreen() == EPaxAppScreen::Galaxy && MapActor->GetFocusedSystemId() == 0
        && AllowsCampaignOrderInput() && !SelectedCampaignShipIds.IsEmpty();
    if (!bEligible)
    {
        const bool bHadTarget = CampaignJumpPreviewSystemId != 0;
        CampaignJumpPreviewSystemId = 0;
        CampaignJumpPreviewSignature = 0;
        if (bHadTarget && AppShell) { AppShell->SetJumpPreviewTarget(0); }
        if (!CampaignJumpPreviewReachable.IsEmpty()) { CampaignJumpPreviewReachable.Reset(); }
        int32 Hovered = 0;
        if (Domain && AppShell && MapActor && !bCampaignSelecting && !bCampaignRoutePlanning
            && AppShell->GetScreen() == EPaxAppScreen::Galaxy && MapActor->GetFocusedSystemId() == 0
            && AllowsStrategicInput())
        {
            FVector2D Pointer = FVector2D::ZeroVector;
            bool bHasPointer = false;
            bool bOverUi = false;
            if (GamepadMapSeat != 0 && CanUseGamepadMap())
            {
                Pointer = GamepadCursor;
                bHasPointer = true;
                bOverUi = IsCampaignTouchOverUi(Pointer);
            }
            else
            {
                float X = 0.f, Y = 0.f;
                if (GetMousePosition(X, Y)) { Pointer = FVector2D(X, Y); bHasPointer = true; }
                bOverUi = IsCampaignPointerOverUi();
            }
            if (bHasPointer && !bOverUi) { Hovered = MapActor->PickStarSystemAtScreenPosition(Pointer); }
        }
        if (MapActor) { MapActor->SetJumpPreviewTargets({}, Hovered); }
        return;
    }

    // The valid direct-flight set depends only on selection, hulls and position; the
    // hovered star changes every frame and must not rebuild it.
    uint64 Signature = 1469598103934665603ull;
    const auto Mix = [&Signature](uint64 Value) { Signature = (Signature ^ Value) * 1099511628211ull; };
    Mix(static_cast<uint64>(Domain->GetState().Tick));
    const int32 EmpireId = Session->GetPlayerEmpireId();
    for (const int32 ShipId : SelectedCampaignShipIds)
    {
        Mix(static_cast<uint64>(ShipId));
        if (const auto* Ship = Domain->FindShip(ShipId))
        {
            Mix(static_cast<uint64>(Ship->SystemId));
            Mix(static_cast<uint64>(Ship->Hull));
            Mix(static_cast<uint64>(Ship->TransitTicks));
        }
    }
    const bool bRecomputed = Signature != CampaignJumpPreviewSignature;
    if (bRecomputed)
    {
        CampaignJumpPreviewSignature = Signature;
        CampaignJumpPreviewReachable.Reset();
        for (const auto& System : Domain->GetState().Systems)
        {
            bool bAll = true;
            for (const int32 ShipId : SelectedCampaignShipIds)
            {
                if (!Domain->CanNavigate(EmpireId, ShipId, 0, 0, 0, System.Id).Ok()) { bAll = false; break; }
            }
            if (bAll) { CampaignJumpPreviewReachable.Add(System.Id); }
        }
    }

    FVector2D Pointer = FVector2D::ZeroVector;
    bool bHasPointer = false;
    bool bOverUi = false;
    if (GamepadMapSeat != 0 && CanUseGamepadMap())
    {
        Pointer = GamepadCursor;
        bHasPointer = true;
        bOverUi = IsCampaignTouchOverUi(Pointer);
    }
    else
    {
        float X = 0.f, Y = 0.f;
        if (GetMousePosition(X, Y)) { Pointer = FVector2D(X, Y); bHasPointer = true; }
        bOverUi = IsCampaignPointerOverUi();
    }
    int32 Hovered = 0;
    if (bHasPointer && !bOverUi) { Hovered = ResolveCampaignJumpPreviewSystem(Pointer); }
    if (Hovered != CampaignJumpPreviewSystemId)
    {
        CampaignJumpPreviewSystemId = Hovered;
        AppShell->SetJumpPreviewTarget(Hovered);
    }
    else if (bRecomputed && Hovered)
    {
        // A changed order can make the hovered flight target unavailable;
        // keep the footer and tooltip truthful.
        AppShell->RefreshJumpPreview();
    }
    MapActor->SetJumpPreviewTargets(CampaignJumpPreviewReachable, CampaignJumpPreviewSystemId);
}
