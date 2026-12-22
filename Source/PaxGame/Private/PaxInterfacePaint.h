#pragma once

#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

/** Resolution-independent, original hull geometry. No image streaming or per-frame asset loads. */
namespace PaxInterfacePaint
{
inline TArray<FVector2f> Outline(FVector2f Size,float Inset,float Cut)
{
    const float L=Inset,T=Inset,R=FMath::Max(L,Size.X-Inset),B=FMath::Max(T,Size.Y-Inset);
    Cut=FMath::Clamp(Cut,0.f,FMath::Min(R-L,B-T)*.3f);
    const float Step=FMath::Min(2.f,Cut*.5f);
    return {{L+Cut,T},{R-Cut,T},{R-Cut,T+Step},{R-Step,T+Step},{R-Step,T+Cut},{R,T+Cut},
        {R,B-Cut},{R-Step,B-Cut},{R-Step,B-Step},{R-Cut,B-Step},{R-Cut,B},
        {L+Cut,B},{L+Cut,B-Step},{L+Step,B-Step},{L+Step,B-Cut},{L,B-Cut},
        {L,T+Cut},{L+Step,T+Cut},{L+Step,T+Step},{L+Cut,T+Step}};
}
inline void AppendFill(TArray<FSlateVertex>& Vertices,TArray<SlateIndex>& Indices,const FGeometry& Geometry,
    const TArray<FVector2f>& Points,const FLinearColor& Top,const FLinearColor& Bottom,float Height)
{
    const int32 BaseIndex=Vertices.Num();
    FVector2f Center(0,0);for(const FVector2f& Point:Points)Center+=Point;
    Center/=FMath::Max(1,Points.Num());
    const FLinearColor Mid=FMath::Lerp(Top,Bottom,FMath::Clamp(Center.Y/FMath::Max(Height,1.f),0.f,1.f));
    Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Enabled>(Geometry.GetAccumulatedRenderTransform(),Center,FVector2f(.5f),Mid.ToFColor(true)));
    for(const FVector2f& Point:Points)
    {
        const FLinearColor Color=FMath::Lerp(Top,Bottom,FMath::Clamp(Point.Y/FMath::Max(Height,1.f),0.f,1.f));
        Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Enabled>(Geometry.GetAccumulatedRenderTransform(),
            Point,FVector2f(.5f,.5f),Color.ToFColor(true)));
    }
    // Center fans also cover the deliberately stepped, non-convex corner cuts.
    for(int32 I=0;I<Points.Num();++I){Indices.Add(BaseIndex);Indices.Add(BaseIndex+1+I);Indices.Add(BaseIndex+1+(I+1)%Points.Num());}
}
inline void Submit(FSlateWindowElementList& Out,int32 Layer,const TArray<FSlateVertex>& Vertices,const TArray<SlateIndex>& Indices)
{
    if(Vertices.IsEmpty())return;
    const auto Resource=FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
    FSlateDrawElement::MakeCustomVerts(Out,Layer,Resource,Vertices,Indices,nullptr,0,0);
}
inline void Fill(FSlateWindowElementList& Out,int32 Layer,const FGeometry& Geometry,
    const TArray<FVector2f>& Points,const FLinearColor& Top,const FLinearColor& Bottom,float Height)
{
    TArray<FSlateVertex> Vertices;Vertices.Reserve(Points.Num());
    TArray<SlateIndex> Indices;Indices.Reserve((Points.Num()-2)*3);
    AppendFill(Vertices,Indices,Geometry,Points,Top,Bottom,Height);
    Submit(Out,Layer,Vertices,Indices);
}
struct FHullPaintCache
{
    bool bValid=false,bPressed=false,bActive=false,bEnabled=false,bPanel=false,bFocused=false;
    float Scale=1.f,Lift=0.f,Glow=0.f;
    FVector2f Size=FVector2f::ZeroVector;
    FSlateRenderTransform Transform;
    FLinearColor Fill,Edge;
    TArray<FSlateVertex> Vertices;
    TArray<SlateIndex> Indices;
};
inline void Rectangle(FHullPaintCache& Cache,const FGeometry& Geometry,FVector2f Min,FVector2f Max,FLinearColor Color)
{
    if(Max.X<=Min.X||Max.Y<=Min.Y)return;
    const int32 Base=Cache.Vertices.Num();
    for(const FVector2f Point:{Min,FVector2f(Max.X,Min.Y),Max,FVector2f(Min.X,Max.Y)})
        Cache.Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Enabled>(Geometry.GetAccumulatedRenderTransform(),Point,FVector2f(.5f),Color.ToFColor(true)));
    for(int32 I:{0,1,2,0,2,3})Cache.Indices.Add(Base+I);
}
/**
 * Paints the hull plate. Scale/Lift are the interaction feedback: the plate grows and
 * lifts on hover, sinks on press, and both are zero when motion is reduced. They are
 * applied as a render transform, so layout, hit-testing and the vertex colours (the
 * vertical fill gradient) stay exactly as authored.
 */
inline int32 Hull(FSlateWindowElementList& Out,int32 Layer,const FGeometry& Geometry,
    FLinearColor FillColor,FLinearColor Edge,bool bPressed,bool bActive,bool bEnabled,bool bPanel,
    FHullPaintCache* Retained=nullptr,float Scale=1.f,float Lift=0.f,float Glow=0.f,bool bFocused=false)
{
    const FVector2f Size(Geometry.GetLocalSize());
    if(Size.X<4||Size.Y<4)return Layer;
    FHullPaintCache Local;auto& Cache=Retained?*Retained:Local;
    const FGeometry Painted=(FMath::IsNearlyEqual(Scale,1.f,.0001f)&&FMath::IsNearlyZero(Lift,.0001f))
        ?Geometry
        :Geometry.MakeChild(FSlateRenderTransform(FScale2D(Scale),FVector2f(0.f,Lift)),FVector2f(.5f,.5f));
    const auto& Transform=Painted.GetAccumulatedRenderTransform();
    if(!Cache.bValid||Cache.Size!=Size||Cache.Transform!=Transform||!Cache.Fill.Equals(FillColor,.00001f)||!Cache.Edge.Equals(Edge,.00001f)
        ||Cache.bPressed!=bPressed||Cache.bActive!=bActive||Cache.bEnabled!=bEnabled||Cache.bPanel!=bPanel||Cache.bFocused!=bFocused
        ||!FMath::IsNearlyEqual(Cache.Scale,Scale,.0001f)||!FMath::IsNearlyEqual(Cache.Lift,Lift,.0001f)
        ||!FMath::IsNearlyEqual(Cache.Glow,Glow,.0001f))
    {
        Cache.bValid=true;Cache.Size=Size;Cache.Transform=Transform;Cache.Fill=FillColor;Cache.Edge=Edge;
        Cache.bPressed=bPressed;Cache.bActive=bActive;Cache.bEnabled=bEnabled;Cache.bPanel=bPanel;Cache.bFocused=bFocused;
        Cache.Scale=Scale;Cache.Lift=Lift;Cache.Glow=Glow;
        Cache.Vertices.Reset();Cache.Indices.Reset();Cache.Vertices.Reserve(160);Cache.Indices.Reserve(300);
        const float Cut=FMath::Min(bPanel?10.f:7.f,Size.Y*.22f);
        if(!bEnabled){FillColor.A*=.5f;Edge.A*=.5f;}
        const auto Outer=Outline(Size,0,Cut),Rim=Outline(Size,1.f,Cut-1.f),Inner=Outline(Size,3.f,Cut-2.f);
        const FLinearColor Metal=FLinearColor::LerpUsingHSV(Edge,FLinearColor(.055f,.07f,.12f,Edge.A),bActive?.25f:.6f);
        AppendFill(Cache.Vertices,Cache.Indices,Painted,Outer,Edge.CopyWithNewOpacity(Edge.A*.75f),FLinearColor(.008f,.01f,.025f,FillColor.A),Size.Y);
        AppendFill(Cache.Vertices,Cache.Indices,Painted,Rim,Metal,FLinearColor(.006f,.009f,.02f,FillColor.A),Size.Y);
        FLinearColor Top=FillColor,Bottom=FillColor;
        Top.R*=bPressed?.72f:1.16f;Top.G*=bPressed?.72f:1.16f;Top.B*=bPressed?.72f:1.16f;
        Bottom.R*=.8f;Bottom.G*=.8f;Bottom.B*=.8f;
        AppendFill(Cache.Vertices,Cache.Indices,Painted,Inner,Top,Bottom,Size.Y);
        const FLinearColor Grain(.25f,.31f,.47f,FillColor.A*.025f);
        const int32 Rows=FMath::Clamp(FMath::FloorToInt(Size.Y/12.f),1,bPanel?12:4);
        for(int32 Row=0;Row<Rows;++Row)
        {
            const float Y=7.f+Row*(Size.Y-14.f)/FMath::Max(1,Rows);
            Rectangle(Cache,Painted,FVector2f(Cut+4.f,Y),FVector2f(Size.X-Cut-4.f,Y+1.f),Grain);
        }
        // Depth is painted inside the retained plate, never as layout padding: an
        // always-on lower inner shadow, a thin top light and a theme-accent edge
        // that brightens on pointer/focus. Cards get a wider, softer rim; rows
        // get a crisp focus ring so keyboard and pointer states differ on sight.
        const float GlowAlpha=FMath::Clamp(Glow,0.f,1.f);
        if(bPanel)
        {
            Rectangle(Cache,Painted,FVector2f(4.f,Size.Y-5.f),FVector2f(Size.X-4.f,Size.Y-3.f),
                FLinearColor(0.f,0.f,0.f,.18f*FillColor.A));
            Rectangle(Cache,Painted,FVector2f(Cut+4.f,5.f),FVector2f(Size.X-Cut-4.f,6.f),
                FLinearColor(1.f,1.f,1.f,.045f*FillColor.A));
            const FLinearColor CardAccent=Edge.CopyWithNewOpacity(Edge.A*(.11f+.20f*GlowAlpha));
            Rectangle(Cache,Painted,FVector2f(3.f,9.f),FVector2f(5.f,Size.Y-9.f),CardAccent);
            Rectangle(Cache,Painted,FVector2f(Size.X-5.f,9.f),FVector2f(Size.X-3.f,Size.Y-9.f),CardAccent);
            Rectangle(Cache,Painted,FVector2f(Cut+4.f,3.f),FVector2f(Size.X-Cut-4.f,4.f),CardAccent);
        }
        else
        {
            const FLinearColor RowGlow=Edge.CopyWithNewOpacity(Edge.A*(.06f+.16f*GlowAlpha));
            Rectangle(Cache,Painted,FVector2f(3.f,3.f),FVector2f(Size.X-3.f,4.f),RowGlow);
            Rectangle(Cache,Painted,FVector2f(3.f,Size.Y-4.f),FVector2f(Size.X-3.f,Size.Y-3.f),RowGlow);
            if(bFocused)
            {
                const FLinearColor Focus=Edge.CopyWithNewOpacity(Edge.A*(.55f+.35f*GlowAlpha));
                Rectangle(Cache,Painted,FVector2f(4.f,4.f),FVector2f(Size.X-4.f,5.f),Focus);
                Rectangle(Cache,Painted,FVector2f(4.f,Size.Y-5.f),FVector2f(Size.X-4.f,Size.Y-4.f),Focus);
                Rectangle(Cache,Painted,FVector2f(4.f,5.f),FVector2f(5.f,Size.Y-5.f),Focus);
                Rectangle(Cache,Painted,FVector2f(Size.X-5.f,5.f),FVector2f(Size.X-4.f,Size.Y-5.f),Focus);
            }
        }
        const float Tab=FMath::Min(36.f,Size.X*.2f);
        Rectangle(Cache,Painted,FVector2f(Cut+3.f,2.f),FVector2f(Cut+3.f+Tab,4.f),Edge.CopyWithNewOpacity(Edge.A*(bActive?1.f:.48f)));
        if(bActive&&!bPanel)
        {
            Rectangle(Cache,Painted,FVector2f(4.f,9.f),FVector2f(7.f,Size.Y-9.f),Edge);
            Rectangle(Cache,Painted,FVector2f(Size.X-12.f,Size.Y-9.f),FVector2f(Size.X-8.f,Size.Y-5.f),Edge);
        }
    }
    Submit(Out,Layer+1,Cache.Vertices,Cache.Indices);
    return Layer+2;
}
/** All live accents of one Meshy plate share one custom vertex batch. */
inline void AppendOverlayBar(TArray<FSlateVertex>& Vertices,TArray<SlateIndex>& Indices,
    const FGeometry& Painted,FVector2f Min,FVector2f Max,FLinearColor Color)
{
    if(Max.X<=Min.X||Max.Y<=Min.Y||Color.A<=0.f)return;
    const int32 Base=Vertices.Num();
    for(const FVector2f Point:{Min,FVector2f(Max.X,Min.Y),Max,FVector2f(Min.X,Max.Y)})
        Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Enabled>(Painted.GetAccumulatedRenderTransform(),Point,FVector2f(.5f),Color.ToFColor(true)));
    for(int32 Index:{0,1,2,0,2,3})Indices.Add(Base+Index);
}
/**
 * Paints a Meshy plate and keeps focus, hover, press and value pulse as live
 * vector accents. Labels stay ordinary Slate text in their existing layout slots.
 */
inline int32 MeshyPlate(FSlateWindowElementList& Out,int32 Layer,const FGeometry& Geometry,
    const FSlateBrush& Brush,FLinearColor Tint,FLinearColor Edge,bool bPressed,bool bFocused,
    float Glow,float Pulse,bool bPanel,float Scale=1.f,float Lift=0.f,float FrameInsetX=0.f,float FrameInsetY=0.f,
    bool bFrameMarkers=true)
{
    const FVector2f Size(Geometry.GetLocalSize());
    if(Size.X<4||Size.Y<4)return Layer;
    const FGeometry Painted=(FMath::IsNearlyEqual(Scale,1.f,.0001f)&&FMath::IsNearlyZero(Lift,.0001f))
        ?Geometry
        :Geometry.MakeChild(FSlateRenderTransform(FScale2D(Scale),FVector2f(0.f,Lift)),FVector2f(.5f,.5f));
    FLinearColor PlateTint=Tint;
    if(bPressed){PlateTint.R*=.82f;PlateTint.G*=.82f;PlateTint.B*=.82f;}
    const float GlowAlpha=FMath::Clamp(FMath::Max(Glow,Pulse),0.f,1.f);
    const float Alpha=FMath::Clamp(Tint.A,0.f,1.f);
    // Press darkens the live vector accents too, not only the box tint.
    const FLinearColor AccentEdge=bPressed?Edge.CopyWithNewOpacity(Edge.A*.82f):Edge;
    TArray<FSlateVertex> Vertices;Vertices.Reserve(56);
    TArray<SlateIndex> Indices;Indices.Reserve(84);
    if(FrameInsetX>0.f&&FrameInsetY>0.f)
    {
        // Nine-slice the art into a trim strip inside the plate's padding so the
        // frame line follows the edge instead of scaling with the plate size. The
        // top and bottom edges sample a clean stretch of the art without the tiny
        // centre ornament; panels add a small live marker at the centre instead.
        const float W=float(Size.X),H=float(Size.Y);
        const float SX=FMath::Clamp(FrameInsetX,1.f,W*.5f);
        const float SY=FMath::Clamp(FrameInsetY,1.f,H*.5f);
        // Plate art (256 px; panel frame and button face share this border): 34 px
        // carry bevel, cyan line and inner lip. The top and bottom edges stretch a
        // clean horizontal stretch (42..104 px) without the tiny centre dot notch;
        // panels draw a small live marker there when bFrameMarkers is set.
        constexpr float FrameUv=34.f/256.f;
        constexpr float CleanU0=42.f/256.f,CleanU1=104.f/256.f;
        const float U0=FrameUv,V0=FrameUv;
        const float Xs[4]={0.f,SX,W-SX,W};
        const float Ys[4]={0.f,SY,H-SY,H};
        const float Us[4]={0.f,U0,1.f-U0,1.f};
        const float Vs[4]={0.f,V0,1.f-V0,1.f};
        for(int32 Row=0;Row<3;++Row)
        {
            for(int32 Col=0;Col<3;++Col)
            {
                const float X0=Xs[Col],X1=Xs[Col+1],Y0=Ys[Row],Y1=Ys[Row+1];
                if(X1-X0<=.01f||Y1-Y0<=.01f)continue;
                float L=Us[Col],R=Us[Col+1],T=Vs[Row],B=Vs[Row+1];
                if(Col==1&&(Row==0||Row==2)){L=CleanU0;R=CleanU1;}
                FSlateBrush Tile=Brush;
                Tile.DrawAs=ESlateBrushDrawType::Image;
                Tile.SetUVRegion(FBox2D(FVector2D(L,T),FVector2D(R,B)));
                const FGeometry TileGeometry=Painted.MakeChild(FVector2D(X1-X0,Y1-Y0),FSlateLayoutTransform(FVector2D(X0,Y0)));
                FSlateDrawElement::MakeBox(Out,Layer,TileGeometry.ToPaintGeometry(),&Tile,ESlateDrawEffect::None,PlateTint);
            }
        }
        if(bFrameMarkers&&SY>=3.f)
        {
            // Small amber centre marker on the top and bottom trim (the panel art has a 4 px dot there).
            const float MarkerW=FMath::Clamp(SX*.9f,6.f,14.f);
            const float MarkerH=FMath::Max(1.5f,SY*.28f);
            const FLinearColor Amber(0.985f,0.765f,0.495f,PlateTint.A);
            AppendOverlayBar(Vertices,Indices,Painted,FVector2f(W*.5f-MarkerW*.5f,SY*.66f),FVector2f(W*.5f+MarkerW*.5f,SY*.66f+MarkerH),Amber);
            AppendOverlayBar(Vertices,Indices,Painted,FVector2f(W*.5f-MarkerW*.5f,H-SY*.66f-MarkerH),FVector2f(W*.5f+MarkerW*.5f,H-SY*.66f),Amber);
        }
    }
    else
    {
        FSlateDrawElement::MakeBox(Out,Layer,Painted.ToPaintGeometry(),&Brush,ESlateDrawEffect::None,PlateTint);
    }
    if(bPanel)
    {
        const FLinearColor Side=AccentEdge.CopyWithNewOpacity(AccentEdge.A*(.16f+.30f*GlowAlpha));
        AppendOverlayBar(Vertices,Indices,Painted,FVector2f(3.f,10.f),FVector2f(5.f,Size.Y-10.f),Side);
        AppendOverlayBar(Vertices,Indices,Painted,FVector2f(Size.X-5.f,10.f),FVector2f(Size.X-3.f,Size.Y-10.f),Side);
        AppendOverlayBar(Vertices,Indices,Painted,FVector2f(10.f,3.f),FVector2f(Size.X-10.f,4.5f),AccentEdge.CopyWithNewOpacity(AccentEdge.A*(.20f+.35f*GlowAlpha)));
    }
    else
    {
        const FLinearColor BaseEdge=AccentEdge.CopyWithNewOpacity(AccentEdge.A*(.38f+.42f*GlowAlpha));
        AppendOverlayBar(Vertices,Indices,Painted,FVector2f(4.f,Size.Y-4.f),FVector2f(Size.X-4.f,Size.Y-2.f),BaseEdge);
        AppendOverlayBar(Vertices,Indices,Painted,FVector2f(4.f,6.f),FVector2f(Size.X-4.f,7.f),AccentEdge.CopyWithNewOpacity(BaseEdge.A*.55f));
        if(bFocused)
        {
            // Two active-state brackets (8 vertices) and the four-edge focus ring
            // (16 vertices) mirror the procedural hull exactly.
            AppendOverlayBar(Vertices,Indices,Painted,FVector2f(4.f,9.f),FVector2f(7.f,Size.Y-9.f),AccentEdge);
            AppendOverlayBar(Vertices,Indices,Painted,FVector2f(Size.X-12.f,Size.Y-9.f),FVector2f(Size.X-8.f,Size.Y-5.f),AccentEdge);
            const FLinearColor Focus=AccentEdge.CopyWithNewOpacity(AccentEdge.A*(.55f+.35f*GlowAlpha));
            AppendOverlayBar(Vertices,Indices,Painted,FVector2f(4.f,4.f),FVector2f(Size.X-4.f,5.f),Focus);
            AppendOverlayBar(Vertices,Indices,Painted,FVector2f(4.f,Size.Y-5.f),FVector2f(Size.X-4.f,Size.Y-4.f),Focus);
            AppendOverlayBar(Vertices,Indices,Painted,FVector2f(4.f,5.f),FVector2f(5.f,Size.Y-5.f),Focus);
            AppendOverlayBar(Vertices,Indices,Painted,FVector2f(Size.X-5.f,5.f),FVector2f(Size.X-4.f,Size.Y-5.f),Focus);
        }
        else if(GlowAlpha>.05f)
        {
            AppendOverlayBar(Vertices,Indices,Painted,FVector2f(4.f,8.f),FVector2f(7.f,Size.Y-8.f),
                AccentEdge.CopyWithNewOpacity(AccentEdge.A*(.50f+.45f*GlowAlpha)));
        }
        if(Pulse>.01f)
        {
            AppendOverlayBar(Vertices,Indices,Painted,FVector2f(6.f,8.f),FVector2f(Size.X-6.f,Size.Y-8.f),
                FLinearColor(.224f,.835f,1.f,.14f*Pulse*Alpha));
        }
    }
    Submit(Out,Layer+1,Vertices,Indices);
    return Layer+2;
}
}
