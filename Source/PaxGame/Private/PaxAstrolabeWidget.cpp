#include "PaxAstrolabeWidget.h"
#include "PaxUiTheme.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Rendering/DrawElements.h"

namespace
{
    class SPaxAstrolabe : public SLeafWidget
    {
    public:
        SLATE_BEGIN_ARGS(SPaxAstrolabe) : _Motif(0) {}
            SLATE_ARGUMENT(int32, Motif)
        SLATE_END_ARGS()
        void Construct(const FArguments& Args)
        {
            Motif = Args._Motif;
            SetVisibility(EVisibility::HitTestInvisible);
            const int32 Rings = Motif == 0 ? 5 : 2;
            for (int32 Ring = 0; Ring < Rings; ++Ring)
            {
                TArray<FVector2D> Points;
                const double Radius = 105.0 + Ring*60.0;
                for (int32 Index = 0; Index <= 96; ++Index)
                {
                    const double Angle = Index*2.0*PI/96.0;
                    const FVector2D P(FMath::Cos(Angle)*Radius, FMath::Sin(Angle)*Radius*.69);
                    Points.Add(FVector2D(500,500) + P.GetRotated(19.0+Motif*13.0));
                }
                Orbits.Add(MoveTemp(Points));
            }
            FRandomStream Random(4103+Motif*73);
            for (int32 Index = 0; Index < (Motif == 0 ? 58 : 9); ++Index)
            {
                Stars.Add(FVector2D(Random.FRandRange(80,920),Random.FRandRange(160,840)));
            }
        }
    private:
        int32 Motif = 0;
        TArray<TArray<FVector2D>> Orbits;
        TArray<FVector2D> Stars;
        virtual FVector2D ComputeDesiredSize(float) const override { return Motif == 0 ? FVector2D(700,600) : FVector2D(88,88); }
        virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
            FSlateWindowElementList& Draw, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override
        {
            const FVector2D Size = Geometry.GetLocalSize();
            const float Scale = static_cast<float>(FMath::Min(Size.X,Size.Y)/1000.0);
            const FVector2D Offset = (Size-FVector2D(1000,1000)*Scale)*.5;
            const FPaintGeometry Paint = Geometry.ToPaintGeometry(FVector2D(1000,1000),FSlateLayoutTransform(Scale,Offset));
            FLinearColor Line = FPaxUiTheme::Cyan(); Line.A = Motif == 0 ? .32f : .8f;
            for (const auto& Orbit : Orbits) { FSlateDrawElement::MakeLines(Draw,Layer,Paint,Orbit,ESlateDrawEffect::None,Line,true,1.f); }
            TArray<FVector2D> Axis = {FVector2D(80,500),FVector2D(920,500)};
            FSlateDrawElement::MakeLines(Draw,Layer,Paint,Axis,ESlateDrawEffect::None,Line,true,1.f);
            Axis = {FVector2D(500,120),FVector2D(500,880)};
            FSlateDrawElement::MakeLines(Draw,Layer,Paint,Axis,ESlateDrawEffect::None,Line,true,1.f);
            for (int32 Index = 0; Index < Stars.Num(); ++Index)
            {
                const FVector2D P = Stars[Index];
                const double Radius = Index%7 == 0 ? 4 : 1.5;
                TArray<FVector2D> Mark = {P-FVector2D(Radius,0),P+FVector2D(Radius,0)};
                FSlateDrawElement::MakeLines(Draw,Layer+1,Paint,Mark,ESlateDrawEffect::None,Index%7 == 0 ? FPaxUiTheme::Amber() : FPaxUiTheme::Ivory(),true,1.4f);
                if (Index%7 == 0)
                {
                    Mark = {P-FVector2D(0,Radius),P+FVector2D(0,Radius)};
                    FSlateDrawElement::MakeLines(Draw,Layer+1,Paint,Mark,ESlateDrawEffect::None,FPaxUiTheme::Amber(),true,1.4f);
                }
            }
            for (int32 Index = 0; Index < 6 && Index+1 < Stars.Num(); ++Index)
            {
                Axis = {Stars[Index],Stars[Index+1]};
                FSlateDrawElement::MakeLines(Draw,Layer,Paint,Axis,ESlateDrawEffect::None,Line,true,1.f);
            }
            return Layer+1;
        }
    };
}

TSharedRef<SWidget> UPaxAstrolabeWidget::RebuildWidget()
{
    Chart = SNew(SPaxAstrolabe).Motif(Motif);
    return Chart.ToSharedRef();
}
void UPaxAstrolabeWidget::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren); Chart.Reset();
}
