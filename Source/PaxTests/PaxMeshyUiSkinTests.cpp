#include "Misc/AutomationTest.h"

#include "PaxHullPanel.h"
#include "PaxShellActionButton.h"
#include "PaxUiGlyph.h"
#include "PaxUiTheme.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/ScopeExit.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "SlateGlobals.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SVirtualWindow.h"

namespace
{
const FSlateShaderResourceProxy* TextureProxy(FSlateRenderer& Renderer, const TCHAR* Path)
{
    auto* Texture = LoadObject<UTexture2D>(nullptr, Path);
    if (!Texture) { return nullptr; }
    FSlateBrush Brush;
    Brush.DrawAs = ESlateBrushDrawType::Image;
    Brush.SetResourceObject(Texture);
    return Renderer.GetResourceHandle(Brush).GetResourceProxy();
}

bool ContainsTexture(const FSlateDrawElementMap& Elements, const FSlateShaderResourceProxy* Proxy,
    TOptional<FVector2f> ExpectedCell = {})
{
    if (!Proxy) { return false; }
    for (const auto& Box : Elements.Get<static_cast<uint8>(EElementType::ET_Box)>())
    {
        if (Box.GetResourceProxy() != Proxy) { continue; }
        const auto& UV = Box.GetBrushUVRegion();
        if (!ExpectedCell.IsSet()
            || (UV.bIsValid && UV.Min.Equals(ExpectedCell.GetValue(), .001f)
                && UV.GetSize().Equals(FVector2f(.25f, .25f), .001f)))
        {
            return true;
        }
    }
    return false;
}

bool ContainsUvCell(const FSlateDrawElementMap& Elements, const FSlateShaderResourceProxy* Proxy,
    FVector2f Min, FVector2f Max)
{
    if (!Proxy) { return false; }
    for (const auto& Box : Elements.Get<static_cast<uint8>(EElementType::ET_Box)>())
    {
        if (Box.GetResourceProxy() != Proxy) { continue; }
        const auto& UV = Box.GetBrushUVRegion();
        if (UV.bIsValid && UV.Min.Equals(Min, .001f) && UV.Max.Equals(Max, .001f)) { return true; }
    }
    return false;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxMeshyUiSkinPaintTest, "Pax.Campaign.UI.MeshySkinPaint",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxMeshyUiSkinPaintTest::RunTest(const FString&)
{
    if (!FSlateApplication::IsInitialized()) { return false; }
    auto& Slate = FSlateApplication::Get();
    const auto& Renderer = Slate.GetRenderer();
    if (!TestTrue(TEXT("A Slate renderer is available"), Renderer != nullptr)) { return false; }

    const auto* ButtonAsset = TextureProxy(*Renderer,
        TEXT("/Game/Pax/UI/Meshy/T_MeshyButtonFace.T_MeshyButtonFace"));
    const auto* PanelAsset = TextureProxy(*Renderer,
        TEXT("/Game/Pax/UI/Meshy/T_MeshyPanelFrame.T_MeshyPanelFrame"));
    const auto* NavAsset = TextureProxy(*Renderer,
        TEXT("/Game/Pax/UI/Meshy/T_MeshyNavGlyphs.T_MeshyNavGlyphs"));
    const auto* CommandAsset = TextureProxy(*Renderer,
        TEXT("/Game/Pax/UI/Meshy/T_MeshyCommandGlyphs.T_MeshyCommandGlyphs"));
    if (!TestTrue(TEXT("The four runtime UI art packages provide Slate textures"),
        ButtonAsset && PanelAsset && NavAsset && CommandAsset)) { return false; }

    const bool bOldInvalidation = GSlateEnableGlobalInvalidation;
    Slate.ToggleGlobalInvalidation(false);
    ON_SCOPE_EXIT { Slate.ToggleGlobalInvalidation(bOldInvalidation); };

    TStrongObjectPtr<UPaxShellActionButton> Button(NewObject<UPaxShellActionButton>());
    TStrongObjectPtr<UPaxHullPanel> Panel(NewObject<UPaxHullPanel>());
    TStrongObjectPtr<UPaxUiGlyph> Save(NewObject<UPaxUiGlyph>());
    TStrongObjectPtr<UPaxUiGlyph> Pause(NewObject<UPaxUiGlyph>());
    TStrongObjectPtr<UPaxUiGlyph> Energy(NewObject<UPaxUiGlyph>());
    Button->InitializeAction(TEXT("Save"), 1);
    FPaxUiTheme::ApplyButton(Button.Get(), EPaxUiTone::Action);
    auto* Caption = NewObject<UTextBlock>(Button.Get());
    Caption->SetText(FText::FromString(TEXT("Speichern")));
    Button->SetContent(Caption);
    FPaxUiTheme::ApplyPanel(Panel.Get());
    Save->SetGlyph(EPaxUiGlyph::Save);
    Pause->SetGlyph(EPaxUiGlyph::Pause);
    Energy->SetGlyph(EPaxUiGlyph::Energy);

    const auto Window = SNew(SVirtualWindow).Size(FVector2D(280, 164));
    Window->SetContent(
        SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()
        [SNew(SBox).HeightOverride(36)[Button->TakeWidget()]]
        + SVerticalBox::Slot().AutoHeight()
        [SNew(SBox).HeightOverride(60)[Panel->TakeWidget()]]
        + SVerticalBox::Slot().AutoHeight()[Save->TakeWidget()]
        + SVerticalBox::Slot().AutoHeight()[Pause->TakeWidget()]
        + SVerticalBox::Slot().AutoHeight()[Energy->TakeWidget()]);
    Slate.RegisterVirtualWindow(Window);
    ON_SCOPE_EXIT { Slate.UnregisterVirtualWindow(Window); };
    Window->SlatePrepass(1.f);
    FSlateWindowElementList Elements(Window);
    Window->PaintWindow(Slate.GetCurrentTime(), .016f, Elements, FWidgetStyle(), true);
    const auto& Paint = Elements.GetUncachedDrawElements();
    TestTrue(TEXT("The actual action button paints the imported plate"), ContainsTexture(Paint, ButtonAsset));
    // The button face is nine-sliced into a slim trim: the corner tile keeps the art
    // border, the centre tile stretches clean plate, so the amber frame line stays at
    // the button edge and never crosses a wide row's caption.
    constexpr float FaceUv = 34.f / 256.f;
    TestTrue(TEXT("The action button trims the plate art to its corner cell"),
        ContainsUvCell(Paint, ButtonAsset, FVector2f(0.f, 0.f), FVector2f(FaceUv, FaceUv)));
    TestTrue(TEXT("The action button stretches the clean art centre behind the caption"),
        ContainsUvCell(Paint, ButtonAsset, FVector2f(FaceUv, FaceUv), FVector2f(1.f - FaceUv, 1.f - FaceUv)));
    // Keep the trim inside the caption inset: the ornament ink occupies the outer
    // half of the trim, so it can never reach a caption.
    TestTrue(TEXT("The face trim stays inside the shell caption inset"),
        PaxShellButtonFaceTrimX > 0.f && PaxShellButtonFaceTrimX <= PaxShellButtonCaptionInsetX
        && PaxShellButtonFaceTrimY > 0.f && PaxShellButtonFaceTrimY <= PaxShellButtonCaptionInsetY);
    TestTrue(TEXT("The actual hull panel paints the imported frame"), ContainsTexture(Paint, PanelAsset));
    TestTrue(TEXT("The save glyph uses navigation atlas cell 14"), ContainsTexture(Paint, NavAsset, FVector2f(.5f, .75f)));
    TestTrue(TEXT("The pause glyph uses command atlas cell 5"), ContainsTexture(Paint, CommandAsset, FVector2f(.25f, .25f)));
    // The other two custom draws are the button state accents and the panel edge.
    TestTrue(TEXT("The uncovered energy symbol still emits native geometry"),
        Paint.Get<static_cast<uint8>(EElementType::ET_CustomVerts)>().Num() >= 3);
    TestEqual(TEXT("The live label is still ordinary text"), Caption->GetText().ToString(), FString(TEXT("Speichern")));
    return true;
}
