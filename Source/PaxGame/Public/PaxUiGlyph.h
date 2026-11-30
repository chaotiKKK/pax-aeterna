#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "PaxUiGlyph.generated.h"

class FSlateWindowElementList;

/** Original, readable eight-pixel instrument symbols; no font or texture dependency. */
UENUM()
enum class EPaxUiGlyph : uint8
{
    None, Galaxy, System, Planet, Research, Shipyard, Fleet, Battle, Empire,
    Save, Load, Multiplayer, Options, Play, Pause, Exit, Back, Credits, Energy,
    Alloys, Population, Climate, Defense, Unrest, Food, Water, Ecology, Work,
    Shield, Health, Experience, Count
};

struct PAXGAME_API FPaxUiGlyphCatalog
{
    static EPaxUiGlyph ForAction(FName Action);
    static const uint8* Rows(EPaxUiGlyph Glyph);
    static int32 Paint(FSlateWindowElementList& Out,int32 Layer,const FGeometry& Geometry,
        EPaxUiGlyph Glyph,FLinearColor Tint,FVector2f Offset=FVector2f::ZeroVector,float Side=20.f);
};

UCLASS()
class PAXGAME_API UPaxUiGlyph : public UWidget
{
    GENERATED_BODY()
public:
    void SetGlyph(EPaxUiGlyph Value);
    void SetTint(FLinearColor Value);
    virtual void SynchronizeProperties() override;
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
private:
    UPROPERTY() EPaxUiGlyph Glyph=EPaxUiGlyph::None;
    UPROPERTY() FLinearColor Tint=FLinearColor::White;
    TSharedPtr<class SPaxUiGlyph> GlyphWidget;
};
