#include "PaxResearchGraphWidget.h"

#include "PaxUiTheme.h"
#include "PaxInterfacePaint.h"
#include "PaxGameUserSettings.h"
#include "Engine/Engine.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "Input/CursorReply.h"
#include "Input/Reply.h"
#include "InputCoreTypes.h"
#include "Layout/Clipping.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

#include <algorithm>

namespace
{
    constexpr int32 NodeTitleFontSize = 13;
    constexpr int32 LaneTitleFontSize = 11;
    constexpr float MaxZoom = 1.45f;
    constexpr double DragThresholdSquared = 25.;

    const TCHAR* StatusText(EPaxResearchViewStatus Status)
    {
        switch (Status)
        {
        case EPaxResearchViewStatus::Available: return TEXT("Bereit");
        case EPaxResearchViewStatus::Active: return TEXT("Aktiv");
        case EPaxResearchViewStatus::Paused: return TEXT("Pausiert");
        case EPaxResearchViewStatus::Complete: return TEXT("Erforscht");
        default: return TEXT("Gesperrt");
        }
    }

    FLinearColor StatusColor(EPaxResearchViewStatus Status)
    {
        switch (Status)
        {
        case EPaxResearchViewStatus::Available: return FPaxUiTheme::Ivory();
        case EPaxResearchViewStatus::Active: return FPaxUiTheme::MetricColor(EPaxUiMetric::Research);
        case EPaxResearchViewStatus::Paused: return FPaxUiTheme::MetricColor(EPaxUiMetric::Work);
        case EPaxResearchViewStatus::Complete: return FPaxUiTheme::Ready();
        default: return FPaxUiTheme::Secondary();
        }
    }

    TPair<FString, FString> FitTitle(FString Title, double Width, int32 FontSize = NodeTitleFontSize)
    {
        if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer()) { return {MoveTemp(Title), FString()}; }
        const auto Font = FPaxUiTheme::Font(FontSize, true, true);
        const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        if (Measure->Measure(Title, Font).X <= Width) { return {MoveTemp(Title), FString()}; }
        int32 Split = Title.Len() - 1;
        while (Split > 1 && Measure->Measure(Title, 0, Split, Font).X > Width) { --Split; }
        // Prefer a word or compound separator, but split long German words
        // when the legend would otherwise exceed the card width.
        for (int32 Index = Split; Index > 3; --Index)
        {
            if (FChar::IsWhitespace(Title[Index])) { Split = Index; break; }
            if (Title[Index - 1] == TCHAR('-')) { Split = Index; break; }
        }

        FString First = Title.Left(Split).TrimEnd();
        FString Second = Title.Mid(Split).TrimStart();
        if(Second.Len()<4)
        {
            const FString Ellipsis=TEXT("…");
            while(First.Len()>1&&Measure->Measure(First+Ellipsis,Font).X>Width)First.LeftChopInline(1);
            return {First+Ellipsis,FString()};
        }
        if (Measure->Measure(Second, Font).X <= Width) { return {MoveTemp(First), MoveTemp(Second)}; }
        const FString Ellipsis = TEXT("…");
        while (Second.Len() > 1 && Measure->Measure(Second + Ellipsis, Font).X > Width)
        {
            Second.LeftChopInline(1);
        }
        return {MoveTemp(First), Second + Ellipsis};
    }
}

class SPaxResearchGraph : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SPaxResearchGraph) {}
        SLATE_EVENT(FPaxGraphProjectSelected, OnProjectSelected)
        SLATE_ARGUMENT(FSlateBrush, ResearchArtwork)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        OnProjectSelected = Args._OnProjectSelected;
        SetClipping(EWidgetClipping::ClipToBounds);
        Scale = GEngine && UPaxGameUserSettings::GetPaxSettings()
            ? FMath::Clamp(UPaxGameUserSettings::GetPaxSettings()->GetTextScale(), 1.f, 2.f) : 1.f;
        ColumnStep = 250. * Scale;
        RowStep = 74. * Scale;
        CardWidth = 224. * Scale;
        CardHeight = 59. * Scale;
        Pad = 16. * Scale;
        const auto& Catalog = FPaxResearchCatalog::Technologies();
        const auto& CatalogLines = FPaxResearchCatalog::Lines();
        const auto& CatalogCategories = FPaxResearchCatalog::Categories();
        static const auto Layout = FPaxResearchViewModel::BuildGraph(Catalog, CatalogLines);
        TMap<int32, const FPaxResearchLineDefinition*> Lines;
        TMap<int32, const FPaxResearchCategoryDefinition*> Categories;
        for (const auto& Line : CatalogLines) { Lines.Add(Line.Id, &Line); }
        for (const auto& Category : CatalogCategories) { Categories.Add(Category.Id, &Category); }

        Nodes.Reserve(static_cast<int32>(Layout.Nodes.size()));
        for (const auto& Node : Layout.Nodes)
        {
            const auto* Tech = FPaxResearchCatalog::Tech(Node.TechId);
            if (!Tech) { continue; }
            const FVector2D Origin(Pad + Node.Column * ColumnStep, Pad + Node.Row * RowStep);
            ById.Add(Node.TechId, Nodes.Num());
            FSlateBrush Symbol;
            const int32 Tile = Tech->Id - 1000;
            constexpr int32 Grid = 32;
            if (Args._ResearchArtwork.GetResourceObject() && Tile >= 0 && Tile < Grid * Grid)
            {
                Symbol = Args._ResearchArtwork;
                const FVector2D Cell(Tile % Grid, Tile / Grid);
                Symbol.SetUVRegion(FBox2D(Cell / Grid, (Cell + FVector2D(1., 1.)) / Grid));
            }
            const double TitleWidth = CardWidth - (Symbol.GetResourceObject() ? 55. : 22.) * Scale;
            Nodes.Add({Origin, FitTitle(UTF8_TO_TCHAR(Tech->Name.c_str()), TitleWidth), MoveTemp(Symbol), Tech->Id, Tech->Tier});
            while (Lanes.Num() <= Node.Row) { Lanes.AddDefaulted(); }
            auto& Lane = Lanes[Node.Row];
            if (Lane.Name.IsEmpty())
            {
                if (const auto* Line = Lines.FindRef(Tech->LineId)) { Lane.Name = UTF8_TO_TCHAR(Line->Name.c_str()); }
                if (const auto* Category = Categories.FindRef(Tech->CategoryId)) { Lane.Category = UTF8_TO_TCHAR(Category->ShortName.c_str()); }
            }
            GraphSize.X = FMath::Max(GraphSize.X, Origin.X + CardWidth + Pad);
            GraphSize.Y = FMath::Max(GraphSize.Y, Origin.Y + CardHeight + Pad);
        }
        for (const auto& Edge : Layout.Edges)
        {
            const int32* From = ById.Find(Edge.PrerequisiteId);
            const int32* To = ById.Find(Edge.ProjectId);
            if (From && To) { Edges.Emplace(*From, *To); }
        }
    }

    void UpdateDisplay(const TMap<int32, FPaxResearchViewState>* ChangedStates, const TSet<int32>* ChangedMatches,
        int32 Selection, bool bUseFilter)
    {
        if (ChangedStates) { Status = *ChangedStates; }
        if (ChangedMatches) { Matching = *ChangedMatches; }
        bFiltering = bUseFilter;
        if (SelectedId != Selection)
        {
            SelectedId = Selection;
            Related.Reset();
            for (const auto& Edge : Edges)
            {
                const int32 From = Nodes[Edge.Key].Id;
                const int32 To = Nodes[Edge.Value].Id;
                if (To == SelectedId) { Related.Add(From); }
                if (From == SelectedId) { Related.Add(To); }
            }
        }
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    void RequestFocus(int32 Id)
    {
        FocusId = Id;
        bPendingCamera = true;
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    void ChangeZoom(float Factor)
    {
        const FVector2D Size = GetTickSpaceGeometry().GetLocalSize();
        const FVector2D Center = Size * .5;
        TransformCamera(Size, Center, Center, Factor);
    }

private:
    struct FNode
    {
        FVector2D Origin;
        TPair<FString, FString> Caption;
        FSlateBrush Symbol;
        int32 Id = 0;
        int32 Tier = 0;
    };

    struct FLane
    {
        FString Name;
        FString Category;
    };

    struct FTouchContact
    {
        uint32 Id;
        FVector2D Start;
        FVector2D Position;
    };

    FPaxGraphProjectSelected OnProjectSelected;
    TArray<FNode> Nodes;
    TArray<FLane> Lanes;
    mutable TArray<TPair<FString, FString>> LaneCaptions;
    mutable int32 LaneCaptionWidth = INDEX_NONE;
    TArray<TPair<int32, int32>> Edges;
    TMap<int32, int32> ById;
    TMap<int32, FPaxResearchViewState> Status;
    TSet<int32> Matching;
    TSet<int32> Related;
    FVector2D GraphSize{1., 1.};
    mutable FVector2D Offset{0., 0.};
    mutable float Zoom = .96f;
    mutable bool bPendingCamera = true;
    int32 FocusId = 0;
    int32 SelectedId = 0;
    int32 PressedId = 0;
    int32 HoveredId = 0;
    int32 GamepadFocusId = 0;
    uint32 ActivePointer = MAX_uint32;
    bool bFiltering = false;
    bool bPointerDown = false;
    bool bMoved = false;
    FVector2D PointerStart{0., 0.};
    FVector2D PreviousPointer{0., 0.};
    TArray<FTouchContact, TInlineAllocator<2>> TouchContacts;
    int32 TouchPressedId = 0;
    bool bTouchDragging = false;

    double Scale = 1.;
    double ColumnStep = 250.;
    double RowStep = 74.;
    double CardWidth = 224.;
    double CardHeight = 59.;
    double Pad = 16.;
    double RailWidth(const FVector2D& Size) const { return FMath::Min(Size.X * .28, 148. * Scale); }
    FBox2D NodeRect(const FNode& Node) const { return {Node.Origin, Node.Origin + FVector2D(CardWidth, CardHeight)}; }

    void FitLaneCaptions(int32 Width) const
    {
        if (LaneCaptionWidth == Width) { return; }
        LaneCaptionWidth = Width;
        LaneCaptions.Reset(Lanes.Num());
        for (const auto& Lane : Lanes)
        {
            LaneCaptions.Add(FitTitle(Lane.Name, Width, LaneTitleFontSize));
        }
    }

    float FitZoom(const FVector2D& Size) const
    {
        const double Width = FMath::Max(1., Size.X - RailWidth(Size) - 16. * Scale);
        return static_cast<float>(FMath::Clamp(FMath::Min(Width / GraphSize.X, (Size.Y - 16. * Scale) / GraphSize.Y), .015, static_cast<double>(MaxZoom)));
    }

    FVector2D BoundedOffset(const FVector2D& Size) const
    {
        const double Left = RailWidth(Size);
        const FVector2D Extent = GraphSize * Zoom;
        const auto Axis = [](double Value, double Begin, double End, double Length)
        {
            if (Length <= End - Begin) { return Begin + (End - Begin - Length) * .5; }
            return FMath::Clamp(Value, End - Length, Begin);
        };
        return {Axis(Offset.X, Left, Size.X, Extent.X), Axis(Offset.Y, 0., Size.Y, Extent.Y)};
    }

    void ApplyCamera(const FVector2D& Size) const
    {
        if (Size.X <= 1. || Size.Y <= 1.) { return; }
        if (bPendingCamera)
        {
            const FVector2D Middle((RailWidth(Size) + Size.X) * .5, Size.Y * .44);
            if (const int32* Index = ById.Find(FocusId))
            {
                Zoom = .96f;
                Offset = Middle - NodeRect(Nodes[*Index]).GetCenter() * Zoom;
            }
            else
            {
                Zoom = FitZoom(Size);
                Offset = FVector2D(RailWidth(Size), 0.);
            }
            bPendingCamera = false;
        }
        Offset = BoundedOffset(Size);
    }

    void TransformCamera(const FVector2D& Size, const FVector2D& PreviousPin, const FVector2D& Pin, float Factor)
    {
        ApplyCamera(Size);
        const FVector2D WorldPoint = (PreviousPin - Offset) / Zoom;
        Zoom = FMath::Clamp(Zoom * Factor, FitZoom(Size), MaxZoom);
        Offset = Pin - WorldPoint * Zoom;
        Offset = BoundedOffset(Size);
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    int32 HitProject(const FVector2D& Local, const FVector2D& Size) const
    {
        if (Local.X < RailWidth(Size) || Local.X > Size.X || Local.Y < 0. || Local.Y > Size.Y) { return 0; }
        const FVector2D World = (Local - Offset) / Zoom;
        for (const auto& Node : Nodes)
        {
            if (NodeRect(Node).IsInside(World)) { return Node.Id; }
        }
        return 0;
    }

    FReply BeginPointer(const FGeometry& Geometry, const FPointerEvent& Event, bool bSelect)
    {
        if (bPointerDown || !TouchContacts.IsEmpty()) { return FReply::Unhandled(); }
        const FVector2D Size = Geometry.GetLocalSize();
        ApplyCamera(Size);
        bPointerDown = true;
        ActivePointer = Event.GetPointerIndex();
        bMoved = false;
        PointerStart = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
        PreviousPointer = PointerStart;
        PressedId = bSelect ? HitProject(PointerStart, Size) : 0;
        return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse);
    }

    FReply MovePointer(const FGeometry& Geometry, const FPointerEvent& Event)
    {
        const FVector2D Size = Geometry.GetLocalSize();
        const FVector2D Local = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
        ApplyCamera(Size);
        if (bPointerDown)
        {
            if (Event.GetPointerIndex() != ActivePointer) { return FReply::Unhandled(); }
            if (!bMoved && (Local - PointerStart).SizeSquared() < DragThresholdSquared) { return FReply::Handled(); }
            bMoved = true;
            Offset += Local - PreviousPointer;
            PreviousPointer = Local;
            Offset = BoundedOffset(Size);
            Invalidate(EInvalidateWidgetReason::Paint);
            return FReply::Handled();
        }
        const int32 NewHover = HitProject(Local, Size);
        if (NewHover != HoveredId)
        {
            HoveredId = NewHover;
            const auto* Hovered = FPaxResearchCatalog::Tech(HoveredId);
            FPaxUiTheme::SetToolTipText(*this, Hovered ? FText::FromString(UTF8_TO_TCHAR(Hovered->Name.c_str())) : FText::GetEmpty());
            Invalidate(EInvalidateWidgetReason::Paint);
        }
        return FReply::Unhandled();
    }

    FReply EndPointer(const FGeometry& Geometry, const FPointerEvent& Event)
    {
        if (!bPointerDown || Event.GetPointerIndex() != ActivePointer) { return FReply::Unhandled(); }
        bPointerDown = false;
        const int32 Clicked = bMoved ? 0 : HitProject(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()), Geometry.GetLocalSize());
        if (Clicked && Clicked == PressedId) { OnProjectSelected.ExecuteIfBound(Clicked); }
        return FReply::Handled().ReleaseMouseCapture();
    }

    FVector2D ComputeDesiredSize(float) const override { return FVector2D(460., 250.); }
    bool SupportsKeyboardFocus() const override { return true; }

    FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        const FKey Key = Event.GetEffectingButton();
        if (Key != EKeys::LeftMouseButton && Key != EKeys::MiddleMouseButton && Key != EKeys::RightMouseButton) { return FReply::Unhandled(); }
        return BeginPointer(Geometry, Event, Key == EKeys::LeftMouseButton);
    }

    FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override { return MovePointer(Geometry, Event); }
    FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override { return EndPointer(Geometry, Event); }
    FCursorReply OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) const override
    {
        if (bPointerDown) { return FCursorReply::Cursor(bMoved ? EMouseCursor::GrabHandClosed : EMouseCursor::GrabHand); }
        return FCursorReply::Cursor(HoveredId ? EMouseCursor::Hand : EMouseCursor::GrabHand);
    }
    int32 FindTouch(uint32 Id) const
    {
        return TouchContacts.IndexOfByPredicate([Id](const FTouchContact& Touch) { return Touch.Id == Id; });
    }

    FReply OnTouchStarted(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        const uint32 Id = Event.GetPointerIndex();
        const FVector2D Local = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
        if (bPointerDown || Local.ContainsNaN()) { return FReply::Unhandled(); }
        if (FindTouch(Id) != INDEX_NONE) { return FReply::Handled(); }

        const bool bFirstContact = TouchContacts.IsEmpty();
        if (bFirstContact)
        {
            const FVector2D Size = Geometry.GetLocalSize();
            ApplyCamera(Size);
            TouchPressedId = HitProject(Local, Size);
            bTouchDragging = false;
        }
        else
        {
            // Once a second finger joins, no release in this gesture can select a card.
            TouchPressedId = 0;
            bTouchDragging = true;
        }
        TouchContacts.Add({Id, Local, Local});
        FReply Reply = FReply::Handled().CaptureMouse(SharedThis(this));
        if (bFirstContact) { Reply.SetUserFocus(SharedThis(this), EFocusCause::Mouse); }
        return Reply;
    }

    FReply OnTouchFirstMove(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        return OnTouchMoved(Geometry, Event);
    }

    FReply OnTouchMoved(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        const int32 ContactIndex = FindTouch(Event.GetPointerIndex());
        if (ContactIndex == INDEX_NONE) { return FReply::Unhandled(); }
        const FVector2D Local = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
        if (Local.ContainsNaN()) { return FReply::Handled(); }

        FTouchContact& Contact = TouchContacts[ContactIndex];
        const FVector2D Previous = Contact.Position;
        Contact.Position = Local;
        const FVector2D Size = Geometry.GetLocalSize();
        if (TouchContacts.Num() == 1)
        {
            if (bTouchDragging || (Local - Contact.Start).SizeSquared() >= DragThresholdSquared)
            {
                TransformCamera(Size, bTouchDragging ? Previous : Contact.Start, Local, 1.f);
                TouchPressedId = 0;
                bTouchDragging = true;
            }
        }
        else if (ContactIndex < 2)
        {
            const FVector2D Other = TouchContacts[1 - ContactIndex].Position;
            const double PreviousDistance = FVector2D::Distance(Previous, Other);
            const double Distance = FVector2D::Distance(Local, Other);
            const float Factor = PreviousDistance > 1. && Distance > 1. ? float(Distance / PreviousDistance) : 1.f;
            TransformCamera(Size, (Previous + Other) * .5, (Local + Other) * .5, Factor);
        }
        return FReply::Handled();
    }

    FReply OnTouchEnded(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        const int32 ContactIndex = FindTouch(Event.GetPointerIndex());
        if (ContactIndex == INDEX_NONE) { return FReply::Unhandled(); }

        const FVector2D Local = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
        const bool bTap = TouchPressedId != 0
            && (Local - TouchContacts[ContactIndex].Start).SizeSquared() < DragThresholdSquared;
        const int32 Clicked = bTap ? HitProject(Local, Geometry.GetLocalSize()) : 0;
        TouchContacts.RemoveAt(ContactIndex);
        const int32 Pressed = TouchPressedId;
        TouchPressedId = 0;
        if (Clicked && Clicked == Pressed) { OnProjectSelected.ExecuteIfBound(Clicked); }
        return FReply::Handled().ReleaseMouseCapture();
    }

    void OnMouseCaptureLost(const FCaptureLostEvent& Event) override
    {
        const uint32 Id = static_cast<uint32>(Event.PointerIndex);
        if (bPointerDown && Id == ActivePointer) { bPointerDown = false; }
        const int32 ContactIndex = FindTouch(Id);
        if (ContactIndex != INDEX_NONE)
        {
            TouchContacts.RemoveAt(ContactIndex);
            TouchPressedId = 0;
        }
    }
    void OnMouseLeave(const FPointerEvent&) override
    {
        HoveredId = 0;
        FPaxUiTheme::SetToolTipText(*this, FText::GetEmpty());
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    FReply OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        const FVector2D Point = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
        TransformCamera(Geometry.GetLocalSize(), Point, Point, FMath::Pow(1.18f, Event.GetWheelDelta()));
        return FReply::Handled();
    }

    FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override
    {
        const FKey Key = Event.GetKey();
        const FVector2D Size = Geometry.GetLocalSize();
        if (Key==EKeys::Gamepad_FaceButton_Bottom)
        {
            if (!Event.IsRepeat())
            {
                const int32 Project = ById.Contains(GamepadFocusId) ? GamepadFocusId : SelectedId;
                if (ById.Contains(Project)) { OnProjectSelected.ExecuteIfBound(Project); }
                else
                {
                    const auto* First=Nodes.FindByPredicate([this](const FNode& Node){return !bFiltering||Matching.Contains(Node.Id);});
                    if (First) { OnProjectSelected.ExecuteIfBound(First->Id); RequestFocus(First->Id); }
                }
            }
            return FReply::Handled();
        }
        if (Key==EKeys::Gamepad_LeftTrigger || Key==EKeys::Gamepad_RightTrigger)
        {
            const FVector2D Center=Size*.5;
            TransformCamera(Size,Center,Center,Key==EKeys::Gamepad_RightTrigger?1.18f:1.f/1.18f);
            return FReply::Handled();
        }
        FVector2D Direction=FVector2D::ZeroVector;
        if (Key==EKeys::Gamepad_DPad_Left) { Direction.X=-1.; }
        else if (Key==EKeys::Gamepad_DPad_Right) { Direction.X=1.; }
        else if (Key==EKeys::Gamepad_DPad_Up) { Direction.Y=-1.; }
        else if (Key==EKeys::Gamepad_DPad_Down) { Direction.Y=1.; }
        if (!Direction.IsNearlyZero())
        {
            MoveGamepadFocus(Direction);
            return FReply::Handled();
        }
        if (Key == EKeys::Home) { RequestFocus(0); return FReply::Handled(); }
        if (Key == EKeys::Add || Key == EKeys::Equals || Key == EKeys::Subtract || Key == EKeys::Hyphen)
        {
            const FVector2D Center = Size * .5;
            TransformCamera(Size, Center, Center, Key == EKeys::Add || Key == EKeys::Equals ? 1.18f : 1.f / 1.18f);
            return FReply::Handled();
        }
        FVector2D Delta = FVector2D::ZeroVector;
        if (Key == EKeys::Up) { Delta.Y = 75.; }
        else if (Key == EKeys::Down) { Delta.Y = -75.; }
        else if (Key == EKeys::Left) { Delta.X = 75.; }
        else if (Key == EKeys::Right) { Delta.X = -75.; }
        else { return FReply::Unhandled(); }
        ApplyCamera(Size);
        Offset += Delta;
        Offset = BoundedOffset(Size);
        Invalidate(EInvalidateWidgetReason::Paint);
        return FReply::Handled();
    }

    void MoveGamepadFocus(const FVector2D& Direction)
    {
        if (Nodes.IsEmpty()) { return; }
        const int32* Index=ById.Find(GamepadFocusId);
        if (!Index) { Index=ById.Find(SelectedId); }
        if (!Index)
        {
            const auto* First=Nodes.FindByPredicate([this](const FNode& Node){return !bFiltering||Matching.Contains(Node.Id);});
            if (First) { GamepadFocusId=First->Id; RequestFocus(GamepadFocusId); }
            return;
        }
        const FVector2D Current=Nodes[*Index].Origin;
        const FNode* Nearest=nullptr;
        double Best=TNumericLimits<double>::Max();
        for (const auto& Node:Nodes)
        {
            if (bFiltering&&!Matching.Contains(Node.Id)) { continue; }
            const FVector2D Delta=Node.Origin-Current;
            const double Along=FVector2D::DotProduct(Delta,Direction);
            if (Along<=1.) { continue; }
            const double Across=FMath::Abs(Delta.X*Direction.Y-Delta.Y*Direction.X);
            const double Cost=Along+Across*2.2;
            if (Cost<Best) { Best=Cost;Nearest=&Node; }
        }
        if (Nearest) { GamepadFocusId=Nearest->Id; RequestFocus(GamepadFocusId); }
    }

    int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Draw,
        int32 Layer, const FWidgetStyle&, bool) const override
    {
        const FVector2D Size = Geometry.GetLocalSize();
        if (Size.X <= 1. || Size.Y <= 1.) { return Layer; }
        ApplyCamera(Size);
        const double Rail = RailWidth(Size);
        const FBox2D Canvas(FVector2D(Rail, 0.), Size);
        const auto* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
        const FLinearColor Base = FPaxUiTheme::Ink();
        const FLinearColor Panel = FPaxUiTheme::PanelBrush().TintColor.GetSpecifiedColor();
        const FLinearColor Warm = FPaxUiTheme::Amber();
        const FLinearColor Accent = FPaxUiTheme::Violet();
        const FLinearColor Selection = FPaxUiTheme::Cyan();
        TArray<FSlateVertex> CardVertices[2];
        TArray<SlateIndex> CardIndices[2];
        const auto ToScreen = [&](const FVector2D& Point) { return Offset + Point * Zoom; };
        const auto Box = [&](int32 Z, const FVector2D& Point, const FVector2D& Extent, FLinearColor Tint, bool bRound = false)
        {
            if(bRound)
            {
                const auto CardGeometry=Geometry.MakeChild(Extent,FSlateLayoutTransform(Point));
                const int32 Batch=Z==4?0:1;
                PaxInterfacePaint::AppendFill(CardVertices[Batch],CardIndices[Batch],CardGeometry,
                    PaxInterfacePaint::Outline(FVector2f(Extent),0,5.f*Zoom),Tint,Tint,Extent.Y);
                return;
            }
            FSlateDrawElement::MakeBox(Draw, Layer + Z, Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Point)),
                White, ESlateDrawEffect::None, Tint);
        };
        const auto Label = [&](int32 Z, const FVector2D& Point, const FString& Text, int32 FontSize, FLinearColor Tint, bool bBold = false, float Scale = 1.f)
        {
            const auto Place = Geometry.ToPaintGeometry(FVector2D(CardWidth, CardHeight), FSlateLayoutTransform(Scale, Point));
            FSlateDrawElement::MakeText(Draw, Layer + Z, Place, Text, FPaxUiTheme::Font(FontSize, bBold,bBold), ESlateDrawEffect::None, Tint);
        };
        Box(0, FVector2D::ZeroVector, Size, Base);
        Draw.PushClip(FSlateClippingZone(Geometry.ToPaintGeometry(Size - FVector2D(Rail, 0.), FSlateLayoutTransform(FVector2D(Rail, 0.)))));
        for (int32 Row = 0; Row < Lanes.Num(); ++Row)
        {
            const double Y = ToScreen(FVector2D(0., Pad + Row * RowStep - 7.)).Y;
            if (Y < -RowStep * Zoom || Y > Size.Y) { continue; }
            if (Row % 2 == 0) { Box(1, FVector2D(Rail, Y), FVector2D(Size.X - Rail, RowStep * Zoom), Panel.CopyWithNewOpacity(.13f)); }
            Box(1, FVector2D(Rail, Y), FVector2D(Size.X - Rail, 1.), Accent.CopyWithNewOpacity(.06f));
        }
        const auto EdgeGeometry = Geometry.ToPaintGeometry();
        for (const auto& Edge : Edges)
        {
            const auto& From = Nodes[Edge.Key];
            const auto& To = Nodes[Edge.Value];
            const FVector2D Start = ToScreen(From.Origin + FVector2D(CardWidth, CardHeight * .5));
            const double ArrowLength = 7. * Scale;
            const FVector2D End = ToScreen(To.Origin + FVector2D(0., CardHeight * .5));
            const FBox2D Bounds(FVector2D(FMath::Min(Start.X, End.X), FMath::Min(Start.Y, End.Y)) - FVector2D(2., 2.),
                FVector2D(FMath::Max(Start.X, End.X), FMath::Max(Start.Y, End.Y)) + FVector2D(2., 2.));
            if (!Canvas.Intersect(Bounds)) { continue; }
            const bool bIncoming = To.Id == SelectedId;
            const bool bOutgoing = From.Id == SelectedId;
            const bool bHighlighted = bIncoming || bOutgoing;
            const float Alpha = bHighlighted ? .93f : bFiltering ? .10f : .32f;
            const FLinearColor Tint = (bIncoming ? Warm : Accent).CopyWithNewOpacity(Alpha);
            const double Mid=(Start.X+End.X)*.5;
            const double Bend=FMath::Min(6.*Zoom,FMath::Abs(End.Y-Start.Y)*.5);
            const double Sign=End.Y>=Start.Y?1.:-1.;
            const TArray<FVector2D> Conduit={Start,{Mid-Bend,Start.Y},{Mid,Start.Y+Sign*Bend},
                {Mid,End.Y-Sign*Bend},{Mid+Bend,End.Y},End};
            FSlateDrawElement::MakeLines(Draw,Layer+(bHighlighted?3:2),EdgeGeometry,Conduit,
                ESlateDrawEffect::None,Tint,true,bHighlighted?1.8f:1.f);
            Box(3,Start-FVector2D(1.5),FVector2D(3.),Tint);
            Box(3,End-FVector2D(1.5),FVector2D(3.),Tint);
            if (bHighlighted && Zoom > .35f)
            {
                const TArray<FVector2D> Arrow = { End - FVector2D(ArrowLength, ArrowLength * .57), End, End - FVector2D(ArrowLength, -ArrowLength * .57) };
                FSlateDrawElement::MakeLines(Draw, Layer + 3, EdgeGeometry, Arrow, ESlateDrawEffect::None, Tint, true, 1.7f);
            }
        }
        for (const auto& Node : Nodes)
        {
            const FVector2D Point = ToScreen(Node.Origin);
            const FVector2D Extent(CardWidth * Zoom, CardHeight * Zoom);
            if (!Canvas.Intersect(FBox2D(Point, Point + Extent))) { continue; }
            const bool bSelected = Node.Id == SelectedId;
            const bool bRelated = Related.Contains(Node.Id);
            const bool bMatch = !bFiltering || Matching.Contains(Node.Id);
            const bool bHover = Node.Id==HoveredId || (Node.Id==GamepadFocusId && HasKeyboardFocus());
            const auto* ProjectStatus = Status.Find(Node.Id);
            const auto State = ProjectStatus ? ProjectStatus->Status : EPaxResearchViewStatus::Locked;
            const double Progress = State == EPaxResearchViewStatus::Complete ? 1. : ProjectStatus ? FMath::Clamp(ProjectStatus->ProgressPermille / 1000., 0., 1.) : 0.;
            const FLinearColor Tone = StatusColor(State);
            const float Alpha = bMatch || bSelected || bRelated || bHover ? 1.f : .32f;
            const FLinearColor Fill = FMath::Lerp(Base, Panel, bSelected || bHover ? .83f : .50f);
            if (Zoom < .28f)
            {
                Box(4, Point, Extent, Tone.CopyWithNewOpacity(Alpha * .32f));
                if (Progress > 0.)
                {
                    Box(5, Point, FVector2D(Extent.X * Progress, Extent.Y),
                        FPaxUiTheme::Ready().CopyWithNewOpacity(Alpha * .8f));
                }
                continue;
            }
            if (bSelected || bRelated || bHover)
            {
                Box(4, Point - FVector2D(1., 1.) * Scale, Extent + FVector2D(2., 2.) * Scale,
                    (bSelected ? Selection : Tone).CopyWithNewOpacity(bSelected ? .95f : .52f), true);
            }
            Box(5, Point, Extent, Fill, true);
            if (Progress > 0.)
            {
                const FLinearColor ProgressTone = FPaxUiTheme::Ready();
                Box(6, Point + FVector2D(2., 2.) * Scale * Zoom,
                    FVector2D((CardWidth - 4. * Scale) * Progress, CardHeight - 4. * Scale) * Zoom,
                    ProgressTone.CopyWithNewOpacity(Alpha * (State == EPaxResearchViewStatus::Complete ? .42f : .25f)));
                Box(6, Point + FVector2D(2. * Scale, CardHeight - 5. * Scale) * Zoom,
                    FVector2D((CardWidth - 4. * Scale) * Progress, 3. * Scale) * Zoom, ProgressTone.CopyWithNewOpacity(Alpha));
            }
            Box(6, Point + FVector2D(0., 8. * Scale) * Zoom, FVector2D(3. * Scale, CardHeight - 16. * Scale) * Zoom, Tone.CopyWithNewOpacity(Alpha));
            if (Zoom >= .48f)
            {
                const bool bHasSymbol = Node.Symbol.GetResourceObject() != nullptr;
                if (bHasSymbol)
                {
                    const auto Place = Geometry.ToPaintGeometry(FVector2D(23., 23.) * Scale * Zoom,
                        FSlateLayoutTransform(Point + FVector2D(11., 18.) * Scale * Zoom));
                    FSlateDrawElement::MakeBox(Draw, Layer + 7, Place, &Node.Symbol, ESlateDrawEffect::None,
                        FLinearColor::White.CopyWithNewOpacity(Alpha * .8f));
                }
                const double TextStart = (bHasSymbol ? 42. : 12.) * Scale;
                const bool bTwoLines = !Node.Caption.Value.IsEmpty();
                const FLinearColor CaptionColor = FPaxUiTheme::Ivory().CopyWithNewOpacity(Alpha);
                Label(7, Point + FVector2D(TextStart, (bTwoLines ? 4. : 8.) * Scale) * Zoom,
                    Node.Caption.Key, NodeTitleFontSize, CaptionColor, true, Zoom);
                if (bTwoLines)
                {
                    Label(7, Point + FVector2D(TextStart, 21. * Scale) * Zoom, Node.Caption.Value, NodeTitleFontSize, CaptionColor, true, Zoom);
                }
                const FString Info = State == EPaxResearchViewStatus::Active || State == EPaxResearchViewStatus::Paused
                    ? FString::Printf(TEXT("%s - %d %%"), StatusText(State), FMath::FloorToInt(Progress * 100.))
                    : FString::Printf(TEXT("Stufe %d - %s"), Node.Tier, StatusText(State));
                Label(7, Point + FVector2D(TextStart, (bTwoLines ? 40. : 31.) * Scale) * Zoom, Info, 10, Tone.CopyWithNewOpacity(Alpha), false, Zoom);
            }
        }
        PaxInterfacePaint::Submit(Draw,Layer+4,CardVertices[0],CardIndices[0]);
        PaxInterfacePaint::Submit(Draw,Layer+5,CardVertices[1],CardIndices[1]);
        Draw.PopClip();

        if (Zoom >= .48f && Rail > 80.)
        {
            const double LabelX = 8. * Scale;
            const double CategoryAndGap = 19. * Scale;
            const double TitleLineHeight = 16. * Scale;
            const double RowHeight = RowStep * Zoom;
            FitLaneCaptions(FMath::FloorToInt32(Rail - LabelX - 8. * Scale));
            Box(7, FVector2D::ZeroVector, FVector2D(Rail, Size.Y), FMath::Lerp(Base, Panel, .35f));
            Box(8, FVector2D(Rail - 1., 0.), FVector2D(1., Size.Y), Accent.CopyWithNewOpacity(.26f));
            Draw.PushClip(FSlateClippingZone(Geometry.ToPaintGeometry(FVector2D(Rail - 6. * Scale, Size.Y), FSlateLayoutTransform())));
            for (int32 Row = 0; Row < Lanes.Num(); ++Row)
            {
                const double Y = ToScreen(FVector2D(0., Pad + Row * RowStep)).Y;
                if (Y < -RowHeight || Y > Size.Y) { continue; }
                const auto& Caption = LaneCaptions[Row];
                const bool bTwoLines = !Caption.Value.IsEmpty();
                const bool bShowCategory = !bTwoLines || RowHeight >= CategoryAndGap + 2. * TitleLineHeight;
                if (bShowCategory)
                {
                    Label(9, FVector2D(LabelX, Y + 5. * Scale), Lanes[Row].Category, 9, Accent);
                }
                const double CaptionY = Y + (bShowCategory ? CategoryAndGap : 3. * Scale);
                Label(9, FVector2D(LabelX, CaptionY), Caption.Key, LaneTitleFontSize, FPaxUiTheme::Ivory(), true);
                if (bTwoLines)
                {
                    Label(9, FVector2D(LabelX, CaptionY + TitleLineHeight), Caption.Value,
                        LaneTitleFontSize, FPaxUiTheme::Ivory(), true);
                }
            }
            Draw.PopClip();
        }
        return Layer + 9;
    }
};

void UPaxResearchGraphWidget::UpdateProjects(const std::vector<FPaxResearchViewState>& States,
    const std::vector<int32_t>& Matches, int32 SelectedId)
{
    const bool bStatesChanged = !bHasData || ProjectStates.Num() != static_cast<int32>(States.size())
        || std::any_of(States.begin(), States.end(), [this](const FPaxResearchViewState& State)
        {
            const auto* Previous = ProjectStates.Find(State.TechId);
            return !Previous || Previous->Status != State.Status || Previous->ProgressPermille != State.ProgressPermille;
        });
    const bool bMatchesChanged = !bHasData || MatchingProjects.Num() != static_cast<int32>(Matches.size())
        || std::any_of(Matches.begin(), Matches.end(), [this](int32 Match) { return !MatchingProjects.Contains(Match); });
    if (!bStatesChanged && !bMatchesChanged && SelectedProject == SelectedId) { return; }

    if (bStatesChanged)
    {
        ProjectStates.Reset();
        for (const auto& State : States) { ProjectStates.Add(State.TechId, State); }
    }
    if (bMatchesChanged)
    {
        MatchingProjects.Reset();
        for (int32 Match : Matches) { MatchingProjects.Add(Match); }
    }
    SelectedProject = SelectedId;
    bHasData = true;
    if (Graph)
    {
        Graph->UpdateDisplay(bStatesChanged ? &ProjectStates : nullptr, bMatchesChanged ? &MatchingProjects : nullptr,
            SelectedProject, MatchingProjects.Num() != ProjectStates.Num());
    }
}

float UPaxResearchGraphWidget::GetProjectProgress(int32 TechId) const
{
    const auto* State = ProjectStates.Find(TechId);
    return State ? (State->Status == EPaxResearchViewStatus::Complete ? 1.f : FMath::Clamp(State->ProgressPermille / 1000.f, 0.f, 1.f)) : 0.f;
}

void UPaxResearchGraphWidget::ShowOverview() { FocusProject(0); }

void UPaxResearchGraphWidget::FocusProject(int32 TechId)
{
    PendingFocus = TechId;
    if (Graph) { Graph->RequestFocus(TechId); }
}

void UPaxResearchGraphWidget::AdjustZoom(float Factor)
{
    if (Graph) { Graph->ChangeZoom(Factor); }
}

TSharedRef<SWidget> UPaxResearchGraphWidget::RebuildWidget()
{
    FPaxUiTheme::TryArt(TEXT("T_ResearchAtlas"), ResearchArtwork);
    Graph = SNew(SPaxResearchGraph).OnProjectSelected(OnProjectSelected).ResearchArtwork(ResearchArtwork);
    if (bHasData)
    {
        Graph->UpdateDisplay(&ProjectStates, &MatchingProjects, SelectedProject, MatchingProjects.Num() != ProjectStates.Num());
    }
    Graph->RequestFocus(PendingFocus);
    return Graph.ToSharedRef();
}

void UPaxResearchGraphWidget::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    Graph.Reset();
}
