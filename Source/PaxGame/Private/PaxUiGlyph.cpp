#include "PaxUiGlyph.h"
#include "PaxUiTheme.h"

#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

namespace
{
// Each row is an original 8-bit drawing. Same silhouettes at every DPI and theme.
constexpr uint8 Symbols[][8]={
    {0,0,0,0,0,0,0,0},
    {0x18,0x42,0xA5,0x5A,0x5A,0xA5,0x42,0x18}, // galaxy
    {0x10,0x54,0x38,0xFE,0x38,0x54,0x10,0x00}, // star
    {0x3C,0x42,0x89,0xB1,0xAD,0x91,0x42,0x3C}, // planet
    {0x18,0x18,0x18,0x24,0x24,0x5A,0x42,0x3C}, // research
    {0x81,0xC3,0xA5,0x99,0xBD,0xBD,0x81,0xFF}, // yard
    {0x18,0x3C,0x18,0x00,0x66,0xFF,0x66,0x00}, // fleet
    {0x81,0xC3,0x66,0x3C,0x3C,0x66,0xC3,0x81}, // battle
    {0x24,0x5A,0xA5,0xFF,0x18,0x3C,0x7E,0xFF}, // empire
    {0x7E,0x42,0x5A,0x5A,0x42,0x7E,0x42,0x7E}, // save
    {0x18,0x18,0x5A,0x3C,0x18,0x81,0x81,0xFF}, // load
    {0x66,0x66,0x00,0x24,0x7E,0xDB,0x99,0x00}, // multiplayer
    {0x24,0x5A,0x7E,0xDB,0xDB,0x7E,0x5A,0x24}, // options
    {0x40,0x60,0x70,0x78,0x78,0x70,0x60,0x40}, // play
    {0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66}, // pause
    {0x78,0x48,0x4A,0x4F,0x4F,0x4A,0x48,0x78}, // exit
    {0x08,0x18,0x38,0x7F,0x7F,0x38,0x18,0x08}, // back
    {0x3C,0x42,0xBD,0xA9,0xA5,0xBD,0x42,0x3C}, // credits
    {0x0C,0x18,0x30,0x7C,0x1C,0x18,0x30,0x20}, // energy
    {0x3C,0x7E,0xFF,0x99,0x99,0xFF,0x7E,0x3C}, // alloys
    {0x18,0x3C,0x3C,0x18,0x7E,0xDB,0x99,0x99}, // population
    {0x18,0x24,0x24,0x24,0x5A,0x5A,0x42,0x3C}, // climate
    {0x7E,0xFF,0xDB,0xBD,0xA5,0x42,0x24,0x18}, // defense
    {0x18,0x3C,0x3C,0x7E,0x66,0x00,0x18,0x18}, // unrest
    {0x24,0x5A,0x7E,0x18,0x7E,0x18,0x18,0x18}, // food
    {0x18,0x18,0x3C,0x3C,0x7E,0x5E,0x42,0x3C}, // water
    {0x03,0x0F,0x3E,0x7A,0x74,0x68,0x50,0x20}, // ecology
    {0x60,0xF0,0x7B,0x1E,0x1C,0x3E,0x67,0xC3}, // work
    {0x7E,0x81,0x99,0x99,0x99,0x42,0x24,0x18}, // shield
    {0x00,0x66,0xFF,0xFF,0x7E,0x3C,0x18,0x00}, // health
    {0x18,0x18,0x7E,0x3C,0x3C,0x7E,0x18,0x18}, // experience
};
static_assert(UE_ARRAY_COUNT(Symbols)==static_cast<int32>(EPaxUiGlyph::Count));
}

const uint8* FPaxUiGlyphCatalog::Rows(EPaxUiGlyph Glyph)
{return Symbols[FMath::Clamp(static_cast<int32>(Glyph),0,UE_ARRAY_COUNT(Symbols)-1)];}

EPaxUiGlyph FPaxUiGlyphCatalog::ForAction(FName Action)
{
    const FString Name=Action.ToString();
    if(Name.Contains(TEXT("Research")))return EPaxUiGlyph::Research;
    if(Name.Contains(TEXT("Shipyard"))||Name==TEXT("SaveDesign")||Name==TEXT("BuildShip"))return EPaxUiGlyph::Shipyard;
    if(Name.Contains(TEXT("Fleet"))||Name.Contains(TEXT("Escort")))return EPaxUiGlyph::Fleet;
    if(Name.Contains(TEXT("Battle"))||Name.Contains(TEXT("Attack")))return EPaxUiGlyph::Battle;
    if(Name.Contains(TEXT("Galaxy")))return EPaxUiGlyph::Galaxy;
    if(Name.Contains(TEXT("System")))return EPaxUiGlyph::System;
    if(Name.Contains(TEXT("Planet"))||Name==TEXT("Colonize"))return EPaxUiGlyph::Planet;
    if(Name.Contains(TEXT("Empire")))return EPaxUiGlyph::Empire;
    if(Name.Contains(TEXT("Save")))return EPaxUiGlyph::Save;
    if(Name.Contains(TEXT("Load")))return EPaxUiGlyph::Load;
    if(Name.Contains(TEXT("Multiplayer"))||Name.Contains(TEXT("Host"))||Name.Contains(TEXT("Join")))return EPaxUiGlyph::Multiplayer;
    if(Name.Contains(TEXT("Options"))||Name.Contains(TEXT("Settings")))return EPaxUiGlyph::Options;
    if(Name.Contains(TEXT("Quit"))||Name==TEXT("Leave"))return EPaxUiGlyph::Exit;
    if(Name.Contains(TEXT("Back"))||Name==TEXT("Cancel"))return EPaxUiGlyph::Back;
    if(Name.Contains(TEXT("Pause")))return EPaxUiGlyph::Pause;
    if(Name.Contains(TEXT("Start"))||Name==TEXT("NewGame")||Name==TEXT("Resume")||Name==TEXT("Ready"))return EPaxUiGlyph::Play;
    if(Name.Contains(TEXT("Build"))||Name==TEXT("Buy")||Name==TEXT("Repair"))return EPaxUiGlyph::Work;
    return EPaxUiGlyph::None;
}

int32 FPaxUiGlyphCatalog::Paint(FSlateWindowElementList& Out,int32 Layer,const FGeometry& Geometry,
    EPaxUiGlyph Glyph,FLinearColor Tint,FVector2f Offset,float Side)
{
    if(Glyph==EPaxUiGlyph::None||Side<8.f||Tint.A<=0.f)return Layer;
    const uint8* Bits=Rows(Glyph);
    const float Unit=FMath::Max(1.f,FMath::FloorToFloat(Side/8.f));
    Offset+=FVector2f((Side-Unit*8.f)*.5f);
    TArray<FSlateVertex> Vertices;Vertices.Reserve(160);
    TArray<SlateIndex> Indices;Indices.Reserve(240);
    for(int32 Y=0;Y<8;++Y)for(int32 X=0;X<8;++X)if(Bits[Y]&(0x80>>X))
    {
        const int32 Base=Vertices.Num();
        const FVector2f P=Offset+FVector2f(X*Unit,Y*Unit);
        for(const FVector2f Point:{P,P+FVector2f(Unit,0),P+FVector2f(Unit,Unit),P+FVector2f(0,Unit)})
            Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Enabled>(Geometry.GetAccumulatedRenderTransform(),Point,FVector2f(.5f),Tint.ToFColor(true)));
        for(int32 Index:{0,1,2,0,2,3})Indices.Add(Base+Index);
    }
    if(!Vertices.IsEmpty())
    {
        const auto Resource=FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")));
        FSlateDrawElement::MakeCustomVerts(Out,Layer,Resource,Vertices,Indices,nullptr,0,0);
    }
    return Layer+1;
}

namespace
{
struct FMeshyGlyphCell { const TCHAR* Asset; int32 Cell; };
// Atlas cells follow the two Meshy sheets: row-major, four columns, four rows.
// A missing cell keeps the original vector glyph so no symbol becomes blank.
bool MeshyGlyphCell(EPaxUiGlyph Glyph,const TCHAR*& OutAsset,int32& OutCell)
{
    const TCHAR* Nav=TEXT("T_MeshyNavGlyphs");
    const TCHAR* Cmd=TEXT("T_MeshyCommandGlyphs");
    switch(Glyph)
    {
    case EPaxUiGlyph::Galaxy:{OutAsset=Nav;OutCell=1;return true;}
    case EPaxUiGlyph::System:{OutAsset=Nav;OutCell=2;return true;}
    case EPaxUiGlyph::Planet:{OutAsset=Nav;OutCell=3;return true;}
    case EPaxUiGlyph::Research:{OutAsset=Nav;OutCell=4;return true;}
    case EPaxUiGlyph::Shipyard:{OutAsset=Nav;OutCell=5;return true;}
    case EPaxUiGlyph::Fleet:{OutAsset=Nav;OutCell=6;return true;}
    case EPaxUiGlyph::Battle:{OutAsset=Nav;OutCell=7;return true;}
    case EPaxUiGlyph::Empire:{OutAsset=Nav;OutCell=8;return true;}
    case EPaxUiGlyph::Save:{OutAsset=Nav;OutCell=14;return true;}
    case EPaxUiGlyph::Load:{OutAsset=Nav;OutCell=13;return true;}
    case EPaxUiGlyph::Multiplayer:{OutAsset=Nav;OutCell=10;return true;}
    case EPaxUiGlyph::Options:{OutAsset=Nav;OutCell=9;return true;}
    case EPaxUiGlyph::Back:{OutAsset=Nav;OutCell=15;return true;}
    case EPaxUiGlyph::Pause:{OutAsset=Cmd;OutCell=5;return true;}
    case EPaxUiGlyph::Exit:{OutAsset=Cmd;OutCell=13;return true;}
    case EPaxUiGlyph::Shield:
    case EPaxUiGlyph::Defense:{OutAsset=Cmd;OutCell=3;return true;}
    default:return false;
    }
}
}

class SPaxUiGlyph final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SPaxUiGlyph){} SLATE_END_ARGS()
    void Construct(const FArguments&){SetCanTick(false);}
    void SetValues(EPaxUiGlyph InGlyph,FLinearColor InTint)
    {if(Glyph!=InGlyph||!Tint.Equals(InTint)){Glyph=InGlyph;Tint=InTint;Invalidate(EInvalidateWidgetReason::Paint);}}
    virtual FVector2D ComputeDesiredSize(float) const override{return FVector2D(20,20);}
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,FSlateWindowElementList& Out,
        int32 Layer,const FWidgetStyle& Style,bool bEnabled) const override
    {
        FLinearColor Color=Tint*Style.GetColorAndOpacityTint();if(!bEnabled)Color.A*=.4f;
        const FVector2f Size(Geometry.GetLocalSize());const float Side=FMath::Min(Size.X,Size.Y);
        const TCHAR* Asset=nullptr;int32 Cell=0;FSlateBrush Atlas;
        if(MeshyGlyphCell(Glyph,Asset,Cell)&&FPaxUiTheme::MeshyArt(Asset,Atlas,Cell,4))
        {
            const FPaintGeometry IconGeometry=Geometry.ToPaintGeometry(FVector2D(Side,Side),
                FSlateLayoutTransform((Size-FVector2f(Side))*.5f));
            FSlateDrawElement::MakeBox(Out,Layer,IconGeometry,&Atlas,ESlateDrawEffect::None,Color);
            return Layer+1;
        }
        return FPaxUiGlyphCatalog::Paint(Out,Layer,Geometry,Glyph,Color,(Size-FVector2f(Side))*.5f,Side);
    }
private:
    EPaxUiGlyph Glyph=EPaxUiGlyph::None;
    FLinearColor Tint=FLinearColor::White;
};

TSharedRef<SWidget> UPaxUiGlyph::RebuildWidget()
{SAssignNew(GlyphWidget,SPaxUiGlyph);GlyphWidget->SetValues(Glyph,Tint);return GlyphWidget.ToSharedRef();}
void UPaxUiGlyph::SetGlyph(EPaxUiGlyph Value)
{Glyph=Value;if(GlyphWidget)GlyphWidget->SetValues(Glyph,Tint);}
void UPaxUiGlyph::SetTint(FLinearColor Value)
{Tint=Value;if(GlyphWidget)GlyphWidget->SetValues(Glyph,Tint);}
void UPaxUiGlyph::SynchronizeProperties()
{Super::SynchronizeProperties();if(GlyphWidget)GlyphWidget->SetValues(Glyph,Tint);}
void UPaxUiGlyph::ReleaseSlateResources(bool bReleaseChildren)
{Super::ReleaseSlateResources(bReleaseChildren);GlyphWidget.Reset();}
