#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PaxCombatReadoutWidget.generated.h"

class UTextBlock;

/** One screen-space damage number or kill confirmation. Slate keeps it bright and
 *  depth-free, while the world anchor still comes from the campaign visuals actor. */
UCLASS()
class PAXGAME_API UPaxCombatReadoutWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetReadout(const FString& InText, const FLinearColor& InColor, int32 InFontSize);
	void SetReadoutFontSize(int32 InFontSize);
	void SetReadoutOpacity(float InOpacity);
	// Kills and criticals carry a hotter, wider shadow/outline than ordinary
	// damage numbers; the fill tone still comes from the hit's own colour.
	void SetReadoutEmphasis(bool bInEmphasis);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void Apply();

	UPROPERTY() TObjectPtr<UTextBlock> Label;
	FString PendingText;
	FLinearColor PendingColor = FLinearColor::White;
	int32 PendingFontSize = 28;
	float PendingOpacity = 1.f;
	bool bPendingEmphasis = false;
};
