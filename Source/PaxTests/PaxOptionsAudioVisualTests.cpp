#include "Misc/AutomationTest.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Components/Overlay.h"
#include "Components/PanelWidget.h"
#include "Components/ScrollBox.h"
#include "Components/WidgetSwitcher.h"
#include "Components/SizeBox.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/WrapBox.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/UserInterfaceSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/Geometry.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"
#include "Slate/WidgetRenderer.h"
#include "Widgets/SVirtualWindow.h"

#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxGameUserSettings.h"
#include "PaxHullPanel.h"
#include "PaxResearchGraphWidget.h"
#include "PaxShellActionButton.h"
#include "PaxUiMotion.h"
#include "PaxUiTestSettings.h"
#include "PaxUiTheme.h"

namespace
{
    /** A transient preference object so the capture never writes the player's config. */
    struct FScopedOptionsAudioSettings
    {
        TStrongObjectPtr<UGameUserSettings> Previous;
        TStrongObjectPtr<UPaxUiTestSettings> Settings;
        FScopedOptionsAudioSettings()
            : Previous(GEngine ? UGameUserSettings::GetGameUserSettings() : nullptr)
            , Settings(NewObject<UPaxUiTestSettings>())
        {
            Settings->SetToDefaults();
            Settings->IsolatedFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()
                / TEXT("QualityUpgrade") / (TEXT("options-audio-") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".ini")));
            if (GEngine) { GEngine->GameUserSettings = Settings.Get(); }
        }
        ~FScopedOptionsAudioSettings()
        {
            if (GEngine) { GEngine->GameUserSettings = Previous.Get(); }
            IFileManager::Get().Delete(*Settings->IsolatedFile, false, true);
        }
    };

    /** Paints the arranged widget tree into a render target and writes it as a real PNG. */
    bool SaveWidgetFrame(UUserWidget& Shell, int32 Width, int32 Height, const FString& Path, FString& OutError)
    {
        if (!FSlateApplication::IsInitialized())
        {
            OutError = TEXT("Slate is not initialized");
            return false;
        }
        UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>();
        Target->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA8;
        Target->ClearColor = FLinearColor::Black;
        Target->bForceLinearGamma = false;
        Target->InitAutoFormat(Width, Height);
        Target->UpdateResourceImmediate(true);

        FWidgetRenderer Renderer(false);
        Renderer.SetIsPrepassNeeded(true);
        // Two frames: the first settles wrapped text at its final width, the second is
        // the picture. A single draw can keep a pre-wrap measurement and paint a second
        // line over the widget below it.
        for (int32 Frame = 0; Frame < 2; ++Frame)
        {
            Renderer.DrawWidget(Target, Shell.TakeWidget(),
                FVector2D(static_cast<float>(Width), static_cast<float>(Height)), 0.f, false);
        }
        FlushRenderingCommands();

        TArray<FColor> Pixels;
        if (!Target->GameThread_GetRenderTargetResource()
            || !Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels)
            || Pixels.Num() != Width * Height)
        {
            OutError = TEXT("The render target produced no pixels");
            return false;
        }
        TArray64<uint8> Png;
        FImageUtils::PNGCompressImageArray(Width, Height, Pixels, Png);
        if (Png.Num() == 0)
        {
            OutError = TEXT("PNG compression failed");
            return false;
        }
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
        if (!FFileHelper::SaveArrayToFile(Png, *Path))
        {
            OutError = FString::Printf(TEXT("Cannot write %s"), *Path);
            return false;
        }
        return true;
    }

    bool ContractShown(const UWidget* Widget)
    {
        for (const UWidget* Branch = Widget; Branch; Branch = Branch->GetParent())
        {
            if (Branch->GetVisibility() == ESlateVisibility::Collapsed
                || Branch->GetVisibility() == ESlateVisibility::Hidden) { return false; }
            if (const auto* Switch = Cast<UWidgetSwitcher>(Branch->GetParent()))
            { if (Switch->GetActiveWidget() != Branch) { return false; } }
        }
        return true;
    }

    bool IsUnder(const UWidget* Child, const UWidget* Ancestor)
    {
        for (const UWidget* Branch = Child; Branch; Branch = Branch->GetParent())
        { if (Branch == Ancestor) { return true; } }
        return false;
    }

    /**
     * Hosts the real widget in a Slate window of the given size and runs its own tick with
     * the geometry Slate actually measured. UMG would normally receive that tick from Slate
     * itself, but it only enables widget ticking when the widget owns a world
     * (UUserWidget::UpdateCanTick needs GetWorld); this editor harness has none. Feeding
     * NativeTick the measured geometry uses the same entry point with the same numbers -
     * nothing here shrinks a widget or hand-sets a layout size. AfterTick observes each of
     * the four frames; the overload below passes a no-op.
     */
    bool TickShellAtMeasuredGeometryWithFrames(UPaxAppShellWidget& Shell, const FVector2D& Size,
        FVector2D& OutGeometry, bool& bOutInWindow, TFunctionRef<void(int32)> AfterTick,
        TFunctionRef<void()> WhileArranged)
    {
        if (!FSlateApplication::IsInitialized()) { return false; }
        auto& Slate = FSlateApplication::Get();
        const TSharedRef<SWidget> Root = Shell.TakeWidget();
        const TSharedPtr<SVirtualWindow> Window = SNew(SVirtualWindow).Size(Size);
        Window->SetContent(Root);
        Window->SetAllowFastUpdate(true);
        Slate.RegisterVirtualWindow(Window.ToSharedRef());
        ON_SCOPE_EXIT { Slate.UnregisterVirtualWindow(Window.ToSharedRef()); };
        auto Arrange = [&]()
        {
            Slate.Tick(ESlateTickType::Widgets);
            Window->ProcessWindowInvalidation();
            Window->SlatePrepass(1.f);
            FSlateWindowElementList Elements(Window);
            Window->PaintWindow(FSlateApplicationBase::Get().GetCurrentTime(), .016f, Elements, FWidgetStyle(), true);
        };
        Arrange();
        bOutInWindow = FSlateApplicationBase::Get().FindWidgetWindow(Root).IsValid();
        for (int32 Frame = 0; Frame < 4; ++Frame)
        {
            Shell.NativeTick(Root->GetCachedGeometry(), .016f);
            AfterTick(Frame);
            Arrange();
        }
        OutGeometry = FVector2D(Root->GetCachedGeometry().GetLocalSize());
        bOutInWindow = bOutInWindow && FSlateApplicationBase::Get().FindWidgetWindow(Root).IsValid();
        WhileArranged();
        return true;
    }

    bool TickShellAtMeasuredGeometry(UPaxAppShellWidget& Shell, const FVector2D& Size,
        FVector2D& OutGeometry, bool& bOutInWindow, TFunctionRef<void()> WhileArranged)
    {
        const auto NoFrame = [](int32) {};
        return TickShellAtMeasuredGeometryWithFrames(Shell, Size, OutGeometry, bOutInWindow,
            NoFrame, WhileArranged);
    }

    template <typename TWidget>
    TWidget* AncestorOf(const UWidget* Widget)
    {
        for (UWidget* Parent = Widget ? Widget->GetParent() : nullptr; Parent; Parent = Parent->GetParent())
        {
            if (TWidget* Match = Cast<TWidget>(Parent)) { return Match; }
        }
        return nullptr;
    }

    /** Slate-space rectangle of a widget that is currently arranged. */
    bool WidgetRect(const UWidget* Widget, FVector2D& OutMin, FVector2D& OutMax)
    {
        if (!Widget) { return false; }
        const FGeometry& Geometry = Widget->GetCachedGeometry();
        const FVector2D Size(Geometry.GetLocalSize());
        if (Size.IsNearlyZero()) { return false; }
        OutMin = Geometry.GetAbsolutePosition();
        OutMax = OutMin + Size;
        return true;
    }

    /** The deck's explicit wrap width: it follows the last geometry the shell ticked at. */
    float MenuDeckWrapWidth(const UPaxAppShellWidget& Shell)
    {
        float Width = 0.f;
        TArray<UWidget*> Widgets;
        Shell.WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            if (const auto* Deck = Cast<UWrapBox>(Widget))
            {
                if (Deck->UseExplicitWrapSize()) { Width = FMath::Max(Width, Deck->GetWrapSize()); }
            }
        }
        return Width;
    }

    TArray<UPaxShellActionButton*> AudioRows(UPaxAppShellWidget& Shell)
    {
        TArray<UPaxShellActionButton*> Rows;
        TArray<UWidget*> Widgets;
        Shell.WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            if (auto* Control = Cast<UPaxShellActionButton>(Widget))
            {
                if (Control->Action == TEXT("AudioVolume")) { Rows.Add(Control); }
            }
        }
        Rows.Sort([](const UPaxShellActionButton& A, const UPaxShellActionButton& B) { return A.Id < B.Id; });
        return Rows;
    }

    FString RowLabel(const UPaxShellActionButton& Row)
    {
        const auto* Label = Cast<UTextBlock>(Row.GetContent());
        return Label ? Label->GetText().ToString() : FString();
    }

    UPaxAppShellWidget* MakeMenuShell(UGameInstance& Instance, EPaxAppScreen Screen)
    {
        UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(&Instance);
        UPaxAppShellWidget* Shell = CreateWidget<UPaxAppShellWidget>(&Instance, UPaxAppShellWidget::StaticClass());
        if (!Shell) { return nullptr; }
        Shell->BindCampaign(Session);
        Shell->SkipStudioIntro();
        Shell->ShowScreen(Screen);
        return Shell;
    }

    UPaxAppShellWidget* MakeOptionsShell(UGameInstance& Instance)
    {
        return MakeMenuShell(Instance, EPaxAppScreen::Options);
    }

    UPaxShellActionButton* FindMenuAction(UPaxAppShellWidget& Shell, FName Action, int32 Id)
    {
        TArray<UWidget*> Widgets;
        Shell.WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            auto* Control = Cast<UPaxShellActionButton>(Widget);
            if (Control && Control->Action == Action && Control->Id == Id) { return Control; }
        }
        return nullptr;
    }
}

/**
 * The audio section of the real options screen: six rows, each fully readable and
 * focusable, with a level cycle that wraps from "aus" to 0 dB and back. The test also
 * writes rendered PNG evidence, because a widget can only be judged as a picture.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxOptionsAudioSectionTest, "Pax.Campaign.UI.OptionsAudioSection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxOptionsAudioSectionTest::RunTest(const FString&)
{
    FScopedOptionsAudioSettings Environment;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(MakeOptionsShell(*Instance));
    if (!TestNotNull(TEXT("Actual options shell"), Shell.Get())) { return false; }

    const TArray<UPaxShellActionButton*> Rows = AudioRows(*Shell);
    if (!TestEqual(TEXT("The audio section has six rows"), Rows.Num(), static_cast<int32>(EPaxAudioBus::Count))) { return false; }

    const TCHAR* Expected[] = {TEXT("Gesamt"), TEXT("Oberfläche"), TEXT("Effekte & Atmosphäre"), TEXT("Meldungen"), TEXT("Musik"), TEXT("Bericht")};
    for (int32 Index = 0; Index < Rows.Num(); ++Index)
    {
        UPaxShellActionButton* Row = Rows[Index];
        if (!TestNotNull(TEXT("Audio row exists"), Row)) { return false; }
        TestEqual(TEXT("Audio row keeps its bus index"), Row->Id, Index);
        const FString Label = RowLabel(*Row);
        TestTrue(TEXT("Audio row shows its group name"), Label.StartsWith(FString(Expected[Index]) + TEXT(" · ")));
        TestTrue(TEXT("Audio row shows its level"), Label.Contains(TEXT("dB")) || Label.EndsWith(TEXT("aus")));
        // Same construction path as the other five rows: enabled, focusable, one label line.
        TestTrue(TEXT("Audio row is enabled"), Row->GetIsEnabled());
        TestTrue(TEXT("Audio row takes keyboard focus like its neighbours"), Row->TakeWidget()->SupportsKeyboardFocus());
        const auto* LabelWidget = Cast<UTextBlock>(Row->GetContent());
        if (TestNotNull(TEXT("Audio row owns one text line"), LabelWidget))
        {
            TestFalse(TEXT("Audio row never wraps its label"), LabelWidget->GetAutoWrapText());
        }
    }
    TestEqual(TEXT("The report row is the last row"), RowLabel(*Rows[5]).StartsWith(TEXT("Bericht")), true);

    // The level cycle wraps at both ends on every row, including the sixth.
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::Music, 0.f);
    Rows[4]->OnClicked.Broadcast();
    TestEqual(TEXT("Music wraps from full level to muted"), Environment.Settings->GetAudioGainDb(EPaxAudioBus::Music), -60.f);
    TestTrue(TEXT("The muted music row says so"), RowLabel(*Rows[4]).EndsWith(TEXT("aus")));
    Rows[4]->OnClicked.Broadcast();
    TestEqual(TEXT("Music wraps from muted to the first audible step"), Environment.Settings->GetAudioGainDb(EPaxAudioBus::Music), -36.f);

    // Changing music leaves the combat group untouched and is persisted on purpose.
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::SFX, -12.f);
    Rows[4]->OnClicked.Broadcast();
    TestEqual(TEXT("Music moves one step further"), Environment.Settings->GetAudioGainDb(EPaxAudioBus::Music), -24.f);
    TestEqual(TEXT("Regulating music never touches the effects group"), Environment.Settings->GetAudioGainDb(EPaxAudioBus::SFX), -12.f);
    const int32 SavesBefore = Environment.Settings->SaveCount;
    TestEqual(TEXT("Each explicit audio action persists its own preference"), SavesBefore, 3);

    // Leaving the options and reading them again keeps the chosen music level.
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::Music, -24.f);
    Environment.Settings->SaveConfig(CPF_Config, *Environment.Settings->IsolatedFile);
    TStrongObjectPtr<UPaxUiTestSettings> Reloaded(NewObject<UPaxUiTestSettings>());
    Reloaded->SetToDefaults();
    Reloaded->LoadConfig(nullptr, *Environment.Settings->IsolatedFile);
    TestEqual(TEXT("Reopening the options keeps the chosen music level"),
        Reloaded->GetAudioGainDb(EPaxAudioBus::Music), -24.f);
    TestEqual(TEXT("Reopening the options keeps the effects level apart from it"),
        Reloaded->GetAudioGainDb(EPaxAudioBus::SFX), -12.f);

    // The level cycle wraps at both ends on every row, the sixth included.
    for (int32 Index = 0; Index < Rows.Num(); ++Index)
    {
        const auto Bus = static_cast<EPaxAudioBus>(Index);
        Environment.Settings->SetAudioGainDb(Bus, 0.f);
        Rows[Index]->OnClicked.Broadcast();
        if (!TestEqual(TEXT("A full level wraps to mute on every row"), Environment.Settings->GetAudioGainDb(Bus), -60.f)) { continue; }
        Rows[Index]->OnClicked.Broadcast();
        TestEqual(TEXT("A muted level wraps to the first audible step on every row"),
            Environment.Settings->GetAudioGainDb(Bus), -36.f);
        TestTrue(TEXT("The row paints its wrapped level"),
            RowLabel(*Rows[Index]).Contains(TEXT("-36 dB")));
    }

    // The compact path at 960x540: the widget is hosted in a window and really ticked,
    // so its own geometry drives the layout switch instead of a smaller draw size.
    {
        TStrongObjectPtr<UPaxAppShellWidget> Narrow(MakeOptionsShell(*Instance));
        if (!TestNotNull(TEXT("Compact options shell"), Narrow.Get())) { return false; }
        const float DesktopWrap = MenuDeckWrapWidth(*Narrow);
        const TArray<UPaxShellActionButton*> NarrowRows = AudioRows(*Narrow);
        if (TestEqual(TEXT("The compact shell still carries six audio rows"), NarrowRows.Num(), 6))
        {
            for (int32 Index = 0; Index < NarrowRows.Num(); ++Index)
            {
                TestTrue(TEXT("A compact audio row keeps its full label"),
                    RowLabel(*NarrowRows[Index]).StartsWith(FString(Expected[Index])));
            }
        }
        FVector2D Geometry = FVector2D::ZeroVector;
        bool bInWindow = false;
        if (!TestTrue(TEXT("The real geometry tick ran"),
            TickShellAtMeasuredGeometry(*Narrow, FVector2D(960.f, 540.f), Geometry, bInWindow,
            [&]()
            {
                // Measured placement instead of eyeballing: one column, inside the section
                // panel, above the scroll fold the taller neighbour column defines.
                if (NarrowRows.Num() != 5) { return; }
                const UVerticalBox* Interior = AncestorOf<UVerticalBox>(NarrowRows[0]);
                const UScrollBox* Viewport = AncestorOf<UScrollBox>(NarrowRows[0]);
                const UPaxHullPanel* AudioCard = AncestorOf<UPaxHullPanel>(NarrowRows[0]);
                FVector2D InteriorMin(0.f, 0.f), InteriorMax(0.f, 0.f);
                FVector2D ViewportMin(0.f, 0.f), ViewportMax(0.f, 0.f);
                FVector2D CardMin(0.f, 0.f), CardMax(0.f, 0.f);
                const bool bMeasured = Interior != nullptr && Viewport != nullptr
                    && WidgetRect(Interior, InteriorMin, InteriorMax)
                    && WidgetRect(Viewport, ViewportMin, ViewportMax);
                const bool bCardMeasured = AudioCard != nullptr && WidgetRect(AudioCard, CardMin, CardMax);
                TestTrue(TEXT("The compact audio section has a measured interior and viewport"), bMeasured);
                TestTrue(TEXT("The compact audio card has a measured frame"), bCardMeasured);
                TestTrue(TEXT("The audio card closes at least 24px above the scroll fold"),
                    bCardMeasured && bMeasured && CardMax.Y <= ViewportMax.Y - 23.5f);
                float Left = 0.f, Width = 0.f, Bottom = 0.f;
                bool bColumn = true, bInside = true, bAboveFold = true;
                for (int32 Index = 0; Index < NarrowRows.Num(); ++Index)
                {
                    FVector2D Min, Max;
                    if (!WidgetRect(NarrowRows[Index], Min, Max)) { bColumn = bInside = bAboveFold = false; continue; }
                    if (Index == 0) { Left = static_cast<float>(Min.X); Width = static_cast<float>(Max.X - Min.X); }
                    bColumn &= FMath::IsNearlyEqual(static_cast<float>(Min.X), Left, 1.f)
                        && FMath::IsNearlyEqual(static_cast<float>(Max.X - Min.X), Width, 1.f);
                    bInside &= bMeasured && Min.X >= InteriorMin.X - 1.f && Max.X <= InteriorMax.X + 1.f
                        && Max.Y <= InteriorMax.Y + 1.f;
                    bAboveFold &= bMeasured && Max.Y <= ViewportMax.Y - 1.f && Min.Y >= ViewportMin.Y + 1.f;
                    Bottom = FMath::Max(Bottom, static_cast<float>(Max.Y));
                }
                TestTrue(TEXT("All six audio rows share one column width and left edge"), bColumn);
                TestTrue(TEXT("Every audio row sits inside the audio section panel"), bInside);
                TestTrue(TEXT("The last audio row stays above the scroll fold"), bAboveFold);
                AddInfo(FString::Printf(TEXT("Compact audio rows: left %.0f, width %.0f, last row bottom %.0f, card bottom %.0f, fold %.0f, row-to-fold gap %.0f, card-to-fold gap %.0f"),
                    Left, Width, Bottom, static_cast<float>(CardMax.Y), static_cast<float>(ViewportMax.Y),
                    static_cast<float>(ViewportMax.Y - Bottom), static_cast<float>(ViewportMax.Y - CardMax.Y)));
            }))) { return false; }
        AddInfo(FString::Printf(TEXT("Compact shell measured %.1fx%.1f in its window"), Geometry.X, Geometry.Y));
        TestTrue(TEXT("The shell measured the compact viewport"), Geometry.Equals(FVector2D(960.f, 540.f), 1.f));
        TestTrue(TEXT("The shell is hosted in an actual Slate window while it ticks"), bInWindow);
        const float CompactWrap = MenuDeckWrapWidth(*Narrow);
        TestEqual(TEXT("The deck wraps at the 1920 default before the tick"), DesktopWrap, 1856.f);
        TestEqual(TEXT("The deck follows the compact geometry after the tick"), CompactWrap, 896.f);
        const FString Path = FPaths::ProjectSavedDir() / TEXT("Screenshots/OptionsAudio-960x540.png");
        IFileManager::Get().Delete(*Path, false, true);
        FString Error;
        const bool bSaved = SaveWidgetFrame(*Narrow, 960, 540, Path, Error);
        TestTrue(*FString::Printf(TEXT("Rendered compact evidence (%s)"), *Error), bSaved);
        TestTrue(TEXT("Compact evidence file exists"), IFileManager::Get().FileExists(*Path));
        AddInfo(FString::Printf(TEXT("Rendered compact options capture: %s"), *Path));
    }

    // Rendered evidence: one fresh shell per view size, so every frame is a first layout
    // and not a re-arranged cache of the larger one. Defaults plus one independent music
    // level, so the picture shows the real row values.
    Environment.Settings->SetToDefaults();
    Environment.Settings->SetAudioGainDb(EPaxAudioBus::Music, -18.f);
    const FString ScreenshotDir = FPaths::ProjectSavedDir() / TEXT("Screenshots");
    for (const FIntPoint Size : {FIntPoint(1920, 1080), FIntPoint(1280, 720)})
    {
        const FString Path = ScreenshotDir / FString::Printf(TEXT("OptionsAudio-%dx%d.png"), Size.X, Size.Y);
        IFileManager::Get().Delete(*Path, false, true);
        TStrongObjectPtr<UPaxAppShellWidget> Fresh(MakeOptionsShell(*Instance));
        FString Error;
        const bool bSaved = Fresh.IsValid() && SaveWidgetFrame(*Fresh, Size.X, Size.Y, Path, Error);
        TestTrue(*FString::Printf(TEXT("Rendered evidence at %dx%d (%s)"), Size.X, Size.Y, *Error), bSaved);
        TestTrue(*FString::Printf(TEXT("Evidence file exists at %dx%d"), Size.X, Size.Y), IFileManager::Get().FileExists(*Path));
        AddInfo(FString::Printf(TEXT("Rendered options capture: %s"), *Path));
    }
    return true;
}

/**
 * The 960x540 options page in both shipped palettes. Each frame is a fresh shell so
 * the theme is applied during construction rather than by repainting the old colours.
 * The row mask sits on the audio card's lower edge in both pictures; this is the
 * evidence for judging whether it reads as a black stripe on the warmer Retro panel.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxOptionsAudioThemeCaptureTest,"Pax.Campaign.UI.OptionsAudioThemeMasks",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxOptionsAudioThemeCaptureTest::RunTest(const FString&)
{
    FScopedOptionsAudioSettings Environment;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    struct FThemeCase { int32 Id; const TCHAR* Name; };
    const FThemeCase Themes[] = {{0, TEXT("Neon")}, {1, TEXT("Retro")}};
    for (const FThemeCase& Theme : Themes)
    {
        Environment.Settings->SetInterfaceTheme(Theme.Id);
        TStrongObjectPtr<UPaxAppShellWidget> Shell(MakeOptionsShell(*Instance));
        if (!TestNotNull(*FString::Printf(TEXT("%s options shell"), Theme.Name), Shell.Get())) { continue; }
        FVector2D Geometry = FVector2D::ZeroVector;
        bool bInWindow = false;
        const bool bTicked = TickShellAtMeasuredGeometry(*Shell, FVector2D(960.f, 540.f),
            Geometry, bInWindow, []() {});
        TestTrue(*FString::Printf(TEXT("%s options shell ticks at 960x540"), Theme.Name), bTicked);
        TestTrue(*FString::Printf(TEXT("%s options shell is hosted in Slate"), Theme.Name), bInWindow);
        const FString Path = FPaths::ProjectSavedDir() / TEXT("Screenshots")
            / FString::Printf(TEXT("OptionsAudio-960x540-%s.png"), Theme.Name);
        IFileManager::Get().Delete(*Path, false, true);
        FString Error;
        const bool bSaved = SaveWidgetFrame(*Shell, 960, 540, Path, Error);
        TestTrue(*FString::Printf(TEXT("%s options capture rendered (%s)"), Theme.Name, *Error), bSaved);
        TestTrue(*FString::Printf(TEXT("%s options capture exists"), Theme.Name),
            IFileManager::Get().FileExists(*Path));
        AddInfo(FString::Printf(TEXT("Rendered %s options capture: %s"), Theme.Name, *Path));

        if (Theme.Id == 0)
        {
            auto* MaskBorder = Shell->GetMenuScrollMask()
                ? Cast<UBorder>(Shell->GetMenuScrollMask()->GetContent()) : nullptr;
            if (TestNotNull(TEXT("Live theme switch has the compact row-stop mask"), MaskBorder))
            {
                PRAGMA_DISABLE_DEPRECATION_WARNINGS
                const FLinearColor NeonMask = MaskBorder->Background.TintColor.GetSpecifiedColor();
                PRAGMA_ENABLE_DEPRECATION_WARNINGS
                TestTrue(TEXT("The Neon mask uses the themed row-stop tone"),
                    NeonMask.Equals(FPaxUiTheme::MenuRowMaskColor(), .002f));
                auto* RetroButton = FindMenuAction(*Shell, TEXT("InterfaceTheme"), 1);
                if (TestNotNull(TEXT("The live Retro theme action is present"), RetroButton))
                {
                    RetroButton->OnClicked.Broadcast();
                    PRAGMA_DISABLE_DEPRECATION_WARNINGS
                    const FLinearColor RetroMask = MaskBorder->Background.TintColor.GetSpecifiedColor();
                    PRAGMA_ENABLE_DEPRECATION_WARNINGS
                    TestEqual(TEXT("The live action switches to the Retro palette"),
                        static_cast<int32>(FPaxUiTheme::Current()), static_cast<int32>(EPaxUiTheme::ImperialAtlas));
                    TestTrue(TEXT("A live theme switch re-inks the row-stop mask"),
                        RetroMask.Equals(FPaxUiTheme::MenuRowMaskColor(), .002f));
                    TestFalse(TEXT("The row-stop does not retain the previous palette"),
                        RetroMask.Equals(NeonMask, .002f));
                }
            }
        }
    }
    Environment.Settings->SetInterfaceTheme(0);
    return true;
}

/**
 * Compact menu fold contract as a real, testable promise: every front-end page is
 * hosted in a Slate window at five resolutions and ticked with its own measured
 * geometry. The report carries wrap width, the last visible content row, the fold and
 * the buffer per page. Evidence is rendered only for a failing case.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCompactMenuContractTest, "Pax.Campaign.UI.CompactMenuContract",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCompactMenuContractTest::RunTest(const FString&)
{
    FScopedOptionsAudioSettings Environment;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));

    struct FPageCase
    {
        const TCHAR* Label;
        EPaxAppScreen Screen;
        FName DeckName;
    };
    const FPageCase Pages[] =
    {
        {TEXT("NewGame"), EPaxAppScreen::NewGame, TEXT("NewGameMenuScroll")},
        {TEXT("Save"), EPaxAppScreen::Save, TEXT("SaveSlotList")},
        {TEXT("Load"), EPaxAppScreen::Load, TEXT("LoadSlotList")},
        {TEXT("Multiplayer"), EPaxAppScreen::Multiplayer, TEXT("LanMenuScroll")},
        {TEXT("Options"), EPaxAppScreen::Options, TEXT("OptionsMenuScroll")},
        {TEXT("Title"), EPaxAppScreen::Title, NAME_None}
    };
    const FIntPoint Sizes[] =
    {
        FIntPoint(960, 540), FIntPoint(1280, 800), FIntPoint(1366, 768),
        FIntPoint(1280, 720), FIntPoint(1920, 1080)
    };
    constexpr float FoldBuffer = 24.f;

    struct FMetrics
    {
        float Wrap = 0.f;
        float LastRow = 0.f;
        float Fold = 0.f;
        float Buffer = 0.f;
        float MinHit = 0.f;
        float OwnerBottom = 0.f;
        bool bOwner = false;
        bool bDeckInert = true;
        bool bOneInner = true;
        bool bFadeMatches = true;
        bool bMaskMatches = true;
        float MaskHeight = 0.f;
        int32 CardScrolls = 0;
    };

    auto Measure = [&](UPaxAppShellWidget& Shell, const FPageCase& Page, const FVector2D& Size, FMetrics& M)
    {
        M = FMetrics();
        TArray<UWidget*> Widgets;
        Shell.WidgetTree->GetAllWidgets(Widgets);
        if (Page.DeckName.IsNone())
        {
            M.Fold = static_cast<float>(Size.Y);
            FVector2D QuitMin, QuitMax;
            if (WidgetRect(Shell.WidgetTree->FindWidget(TEXT("TitleQuit")), QuitMin, QuitMax))
            { M.LastRow = static_cast<float>(QuitMax.Y); }
            M.Buffer = M.Fold - M.LastRow;
            float MinHit = 9999.f;
            int32 HitCount = 0;
            for (UWidget* Widget : Widgets)
            {
                auto* Control = Cast<UPaxShellActionButton>(Widget);
                FVector2D Min, Max;
                if (!Control || !ContractShown(Control) || !WidgetRect(Control, Min, Max)) { continue; }
                MinHit = FMath::Min(MinHit, static_cast<float>(Max.Y - Min.Y));
                ++HitCount;
            }
            M.MinHit = HitCount ? MinHit : 0.f;
            return;
        }

        auto* Deck = Cast<UScrollBox>(Shell.WidgetTree->FindWidget(Page.DeckName));
        FVector2D DeckMin, DeckMax;
        if (!Deck || !WidgetRect(Deck, DeckMin, DeckMax)) { return; }
        M.Fold = static_cast<float>(DeckMax.Y);
        M.bDeckInert = Deck->GetScrollOffset() <= .5f && Deck->GetScrollOffsetOfEnd() <= .5f;
        UScrollBox* Owner = Shell.GetMenuScrollOwner();
        const UWidget* PageBody = Deck->GetParent();
        auto* Wrap = Cast<UWrapBox>(Deck->GetChildAt(0));
        if (!Wrap) { return; }
        M.Wrap = Wrap->GetWrapSize();

        for (int32 Index = 0; Index < Wrap->GetChildrenCount(); ++Index)
        {
            auto* CardSize = Cast<USizeBox>(Wrap->GetChildAt(Index));
            FVector2D CardMin, CardMax;
            if (!CardSize || !WidgetRect(CardSize, CardMin, CardMax)) { continue; }
            const bool bOwnerCard = Owner && IsUnder(Owner, CardSize);
            // The hull panel hosts the card content directly, or an overlay holding the
            // inner scroll viewport for the one scrolling card on the page.
            UWidget* CardContent = CardSize->GetContent();
            if (auto* Panel = Cast<UPaxHullPanel>(CardContent)) { CardContent = Panel->GetContent(); }
            UWidget* ContentWidget = CardContent;
            UWidget* FadeWidget = nullptr;
            if (auto* Overlay = Cast<UOverlay>(CardContent))
            {
                ContentWidget = nullptr;
                for (int32 Child = 0; Child < Overlay->GetChildrenCount(); ++Child)
                {
                    if (auto* Scroll = Cast<UScrollBox>(Overlay->GetChildAt(Child)))
                    {
                        if (!ContentWidget) { ContentWidget = Scroll->GetChildAt(0); }
                    }
                    else if (auto* Fade = Cast<UVerticalBox>(Overlay->GetChildAt(Child)))
                    { FadeWidget = Fade; }
                }
            }

            float Last = 0.f;
            if (auto* Content = Cast<UVerticalBox>(ContentWidget))
            {
                for (int32 Row = 0; Row < Content->GetChildrenCount(); ++Row)
                {
                    UWidget* Child = Content->GetChildAt(Row);
                    FVector2D Min, Max;
                    if (!ContractShown(Child) || !WidgetRect(Child, Min, Max)) { continue; }
                    if (bOwnerCard && Owner)
                    {
                        FVector2D OwnerMin, OwnerMax;
                        if (WidgetRect(Owner, OwnerMin, OwnerMax) && Max.Y > OwnerMax.Y + .5f) { continue; }
                    }
                    Last = FMath::Max(Last, static_cast<float>(Max.Y));
                }
            }
            if (bOwnerCard)
            {
                M.bOwner = true;
                FVector2D OwnerMin, OwnerMax;
                if (WidgetRect(Owner, OwnerMin, OwnerMax))
                {
                    M.OwnerBottom = static_cast<float>(OwnerMax.Y);
                    if (Last <= 0.f) { Last = M.OwnerBottom; }
                }
                if (FadeWidget)
                {
                    const bool bOverflow = Owner->GetScrollOffsetOfEnd() > 1.f;
                    M.bFadeMatches = M.bFadeMatches
                        && (FadeWidget->GetVisibility() != ESlateVisibility::Collapsed) == bOverflow;
                    if (const auto* Fade = Cast<UVerticalBox>(FadeWidget); Fade && Fade->GetChildrenCount() > 0)
                    {
                        if (const auto* Mask = Cast<USizeBox>(Fade->GetChildAt(Fade->GetChildrenCount() - 1)))
                        { M.MaskHeight = Mask->GetHeightOverride(); }
                    }
                    // The mask is a compact-only row stop: active exactly when a capped
                    // card overflows, never on the 1920 desktop layout.
                    M.bMaskMatches = M.bMaskMatches
                        && ((M.MaskHeight > .5f) == (bOverflow && Size.X < 1550.f));
                }
                else { M.bFadeMatches = false; M.bMaskMatches = false; }
            }
            M.LastRow = FMath::Max(M.LastRow, Last);
        }

        // A page may contain the deck and at most one card scroll - and that scroll must
        // be the named owner. No other scrolling surface may compete with it.
        for (UWidget* Widget : Widgets)
        {
            auto* Scroll = Cast<UScrollBox>(Widget);
            if (!Scroll || Scroll == Deck || !IsUnder(Scroll, PageBody)) { continue; }
            ++M.CardScrolls;
            if (Scroll != Owner) { M.bOneInner = false; }
        }
        M.bOneInner = M.bOneInner && M.CardScrolls <= 1;

        float MinHit = 9999.f;
        int32 HitCount = 0;
        for (UWidget* Widget : Widgets)
        {
            auto* Control = Cast<UPaxShellActionButton>(Widget);
            FVector2D Min, Max;
            if (!Control || !ContractShown(Control) || !WidgetRect(Control, Min, Max)
                || !IsUnder(Control, Deck)) { continue; }
            MinHit = FMath::Min(MinHit, static_cast<float>(Max.Y - Min.Y));
            ++HitCount;
        }
        M.MinHit = HitCount ? MinHit : 0.f;
        M.Buffer = M.Fold - M.LastRow;
    };

    const TCHAR* Canvas = TEXT("CompactContract");
    for (const FPageCase& Page : Pages)
    {
        for (const FIntPoint Size : Sizes)
        {
            TStrongObjectPtr<UPaxAppShellWidget> Shell(MakeMenuShell(*Instance, Page.Screen));
            if (!TestNotNull(*FString::Printf(TEXT("%s shell exists"), Page.Label), Shell.Get())) { continue; }
            if (Page.Screen == EPaxAppScreen::NewGame)
            {
                // The custom-race card is the tallest legal section on this page.
                if (auto* Custom = FindMenuAction(*Shell, TEXT("Race"), -1)) { Custom->OnClicked.Broadcast(); }
            }
            const FVector2D Target(static_cast<float>(Size.X), static_cast<float>(Size.Y));
            FVector2D Geometry = FVector2D::ZeroVector;
            bool bInWindow = false;
            FMetrics M;
            const bool bTick = TickShellAtMeasuredGeometry(*Shell, Target, Geometry, bInWindow, [&]()
            {
                Measure(*Shell, Page, Target, M);
            });

            bool bCaseOk = true;
            auto Check = [&](bool b, const FString& What)
            {
                if (!TestTrue(*What, b)) { bCaseOk = false; }
            };
            Check(bTick, FString::Printf(TEXT("%s %dx%d was ticked"), Page.Label, Size.X, Size.Y));
            Check(M.LastRow > 0.f, FString::Printf(TEXT("%s %dx%d has a content row"), Page.Label, Size.X, Size.Y));
            Check(M.LastRow <= M.Fold - FoldBuffer + .5f,
                FString::Printf(TEXT("%s %dx%d last row %.1f keeps the %.0fpx fold buffer above %.1f"),
                    Page.Label, Size.X, Size.Y, M.LastRow, FoldBuffer, M.Fold));
            if (!Page.DeckName.IsNone())
            {
                auto* Deck = Cast<UScrollBox>(Shell->WidgetTree->FindWidget(Page.DeckName));
                Check(M.bDeckInert,
                    FString::Printf(TEXT("%s %dx%d deck is a clip viewport (offset %.1f)"),
                        Page.Label, Size.X, Size.Y, Deck ? Deck->GetScrollOffset() : -1.f));
                Check(M.Wrap == FMath::Max(216.f, static_cast<float>(Size.X) - 64.f),
                    FString::Printf(TEXT("%s %dx%d wrap %.1f"), Page.Label, Size.X, Size.Y, M.Wrap));
                Check(M.bOneInner,
                    FString::Printf(TEXT("%s %dx%d has one scroll owner (card scrolls %d)"),
                        Page.Label, Size.X, Size.Y, M.CardScrolls));
            }
            const bool bExpectOwner = Page.Screen == EPaxAppScreen::NewGame || Page.Screen == EPaxAppScreen::Options;
            Check(bExpectOwner == M.bOwner,
                FString::Printf(TEXT("%s %dx%d scroll owner %d (expected %d)"),
                    Page.Label, Size.X, Size.Y, M.bOwner ? 1 : 0, bExpectOwner ? 1 : 0));
            if (M.bOwner)
            {
                Check(M.OwnerBottom <= M.Fold - FoldBuffer + .5f,
                    FString::Printf(TEXT("%s %dx%d owner viewport %.1f stays above fold %.1f"),
                        Page.Label, Size.X, Size.Y, M.OwnerBottom, M.Fold));
                Check(M.bFadeMatches,
                    FString::Printf(TEXT("%s %dx%d card fade matches overflow"), Page.Label, Size.X, Size.Y));
                Check(M.bMaskMatches,
                    FString::Printf(TEXT("%s %dx%d card row mask matches compact overflow (mask %.0f)"),
                        Page.Label, Size.X, Size.Y, M.MaskHeight));
            }
            Check(M.MinHit >= 31.5f,
                FString::Printf(TEXT("%s %dx%d min hit height %.1f"), Page.Label, Size.X, Size.Y, M.MinHit));

            AddInfo(FString::Printf(
                TEXT("CONTRACT %s %dx%d wrap %.0f lastRow %.1f fold %.1f buffer %.1f owner %d ownerBottom %.1f cardScrolls %d mask %.0f minHit %.0f"),
                Page.Label, Size.X, Size.Y, M.Wrap, M.LastRow, M.Fold, M.Buffer,
                M.bOwner ? 1 : 0, M.OwnerBottom, M.CardScrolls, M.MaskHeight, M.MinHit));

            if (!bCaseOk)
            {
                const FString Path = FPaths::ProjectSavedDir() / TEXT("Screenshots")
                    / FString::Printf(TEXT("%s-%s-%dx%d.png"), Canvas, Page.Label, Size.X, Size.Y);
                FString Error;
                SaveWidgetFrame(*Shell, Size.X, Size.Y, Path, Error);
                AddInfo(FString::Printf(TEXT("FAILURE EVIDENCE %s (%s)"), *Path, *Error));
            }
        }
    }

    // Live reflow: the same shell and widget tree crosses the compact threshold in
    // place. The wrap must already be the compact width on the first tick - no stale
    // desktop frame - and the fold contract must hold after the transition.
    {
        TStrongObjectPtr<UPaxAppShellWidget> Shell(MakeMenuShell(*Instance, EPaxAppScreen::Options));
        if (TestNotNull(TEXT("reflow shell exists"), Shell.Get()))
        {
            const FPageCase Reflow = {TEXT("OptionsReflow"), EPaxAppScreen::Options, TEXT("OptionsMenuScroll")};
            FVector2D Geometry = FVector2D::ZeroVector;
            bool bInWindow = false;
            float DesktopWrap = 0.f, FirstCompactWrap = 0.f, SettledWrap = 0.f;
            const bool bDesktop = TickShellAtMeasuredGeometry(*Shell, FVector2D(1920.f, 1080.f), Geometry, bInWindow,
                [&]() { DesktopWrap = MenuDeckWrapWidth(*Shell); });
            FMetrics M;
            const FVector2D Compact(960.f, 540.f);
            const bool bCompact = TickShellAtMeasuredGeometryWithFrames(*Shell, Compact, Geometry, bInWindow,
                [&](int32 Frame) { if (Frame == 0) { FirstCompactWrap = MenuDeckWrapWidth(*Shell); } },
                [&]() { SettledWrap = MenuDeckWrapWidth(*Shell); Measure(*Shell, Reflow, Compact, M); });
            bool bCaseOk = true;
            auto Check = [&](bool b, const FString& What) { if (!TestTrue(*What, b)) { bCaseOk = false; } };
            Check(bDesktop && bCompact, TEXT("reflow ticked at 1920x1080 then 960x540"));
            Check(DesktopWrap == 1856.f, FString::Printf(TEXT("reflow desktop wrap %.0f"), DesktopWrap));
            Check(FirstCompactWrap == 896.f, FString::Printf(TEXT("reflow first compact tick wrap %.0f"), FirstCompactWrap));
            Check(SettledWrap == 896.f, FString::Printf(TEXT("reflow settled wrap %.0f"), SettledWrap));
            Check(M.Buffer >= FoldBuffer - .5f, FString::Printf(TEXT("reflow buffer %.1f"), M.Buffer));
            Check(M.bDeckInert, TEXT("reflow deck stays a clip viewport"));
            Check(M.bOwner, TEXT("reflow keeps the options card scroll owner"));
            Check(M.bOneInner, FString::Printf(TEXT("reflow one scroll owner (card scrolls %d)"), M.CardScrolls));
            Check(M.OwnerBottom <= M.Fold - FoldBuffer + .5f, FString::Printf(
                TEXT("reflow owner viewport %.1f stays above fold %.1f"), M.OwnerBottom, M.Fold));
            Check(M.bFadeMatches, TEXT("reflow card fade matches overflow"));
            Check(M.bMaskMatches, FString::Printf(TEXT("reflow card row mask %.0f"), M.MaskHeight));
            AddInfo(FString::Printf(
                TEXT("REFLOW Options 1920->960 wrap %.0f -> %.0f first %.0f, lastRow %.1f fold %.1f buffer %.1f ownerBottom %.1f"),
                DesktopWrap, SettledWrap, FirstCompactWrap, M.LastRow, M.Fold, M.Buffer, M.OwnerBottom));
            if (!bCaseOk)
            {
                const FString Path = FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("CompactContract-OptionsReflow-960x540.png");
                FString Error;
                SaveWidgetFrame(*Shell, Compact.X, Compact.Y, Path, Error);
                AddInfo(FString::Printf(TEXT("FAILURE EVIDENCE %s (%s)"), *Path, *Error));
            }
        }
    }
    return true;
}

namespace
{
    bool MatrixFindGeometry(const TSharedRef<SWidget>& Branch, const FGeometry& Geometry,
        const SWidget* Target, FGeometry& Out, int32 Depth = 0)
    {
        if (&Branch.Get() == Target) { Out = Geometry; return true; }
        if (Depth > 100) { return false; }
        FArrangedChildren Children(EVisibility::Visible);
        Branch->ArrangeChildren(Geometry, Children);
        for (int32 Index = 0; Index < Children.Num(); ++Index)
        {
            const FArrangedWidget& Child = Children[Index];
            if (MatrixFindGeometry(Child.Widget, Child.Geometry, Target, Out, Depth + 1)) { return true; }
        }
        return false;
    }

    bool MatrixBounds(const TSharedRef<SWidget>& Root, const FGeometry& Geometry, const UWidget* Widget, FBox2D& Out)
    {
        if (!Widget || !Widget->GetCachedWidget().IsValid()) { return false; }
        FGeometry Arranged;
        if (!MatrixFindGeometry(Root, Geometry, Widget->GetCachedWidget().Get(), Arranged)) { return false; }
        if (Arranged.GetLocalSize().IsNearlyZero()) { return false; }
        Out = FBox2D(Arranged.LocalToAbsolute(FVector2D::ZeroVector),
            Arranged.LocalToAbsolute(FVector2D(Arranged.GetLocalSize())));
        return true;
    }

    bool MatrixScrollAncestor(const UWidget* Widget)
    {
        for (const UWidget* Parent = Widget ? Widget->GetParent() : nullptr; Parent; Parent = Parent->GetParent())
        {
            if (Parent->IsA<UScrollBox>()) { return true; }
        }
        return false;
    }

    bool MatrixBoxesOverlap(const FBox2D& A, const FBox2D& B, double Tolerance = .5)
    {
        return A.Min.X < B.Max.X - Tolerance && A.Max.X > B.Min.X + Tolerance
            && A.Min.Y < B.Max.Y - Tolerance && A.Max.Y > B.Min.Y + Tolerance;
    }
}

/**
 * 1.0.7 responsive layout coverage: 960x540 and 1280x720 in German and English
 * at 100 %, 125 % and 150 % text size. Every screen is arranged at the real DPI
 * logical size and measured against its actual widget bounds.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxLayoutMatrixTest, "Pax.Campaign.UI.LayoutMatrix",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxLayoutMatrixTest::RunTest(const FString&)
{
    if (!GEngine || !FSlateApplication::IsInitialized()) { return false; }
    FScopedOptionsAudioSettings Environment;
    Environment.Settings->SetReducedMenuMotion(true);
    PaxUiMotion::SetIntensityOverrideForTesting(0.f);
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT
    {
        PaxUiMotion::SetIntensityOverrideForTesting(-1.f);
        PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1);
    };
    const bool bCapture = !FPlatformMisc::GetEnvironmentVariable(TEXT("PAX_LAYOUT_CAPTURES")).IsEmpty();
    const FString CaptureDir = FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("LayoutMatrix");
    const TCHAR* LangNames[] = {TEXT("DE"), TEXT("EN")};
    const FIntPoint Sizes[] = {FIntPoint(960, 540), FIntPoint(1280, 720)};

    struct FCaseStats { int32 Screens = 0; int32 TextChecks = 0; int32 ButtonChecks = 0; };
    FCaseStats Stats;
    int32 Failures = 0;

    for (int32 Language = 0; Language <= 1; ++Language)
    {
        for (int32 ScaleIndex = 0; ScaleIndex <= 2; ++ScaleIndex)
        {
            Environment.Settings->SetLanguage(Language);
            Environment.Settings->SetTextScaleIndex(ScaleIndex);
            for (const FIntPoint Pixels : Sizes)
            {
                const float Dpi = GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(Pixels);
                const FVector2D Logical = FVector2D(Pixels.X, Pixels.Y) / Dpi;
                const FGeometry RootGeometry = FGeometry::MakeRoot(Logical, FSlateLayoutTransform(Dpi));
                const FBox2D Viewport(FVector2D::ZeroVector, FVector2D(Pixels));

                TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
                TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
                TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
                if (!TestNotNull(TEXT("Layout matrix shell"), Shell.Get())) { return false; }
                Shell->BindCampaign(Session.Get());
                Shell->SkipStudioIntro();
                FPaxCampaignSetup Setup;
                Setup.Seed = 42;
                Setup.bExpandedCatalog = true;
                Setup.PhysicalWorldVersion = 1;
                Setup.CombatFeedbackVersion = 1;
                Setup.ResearchPacingVersion = 1;
                Setup.SalvageVersion = 1;
                Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
                if (!TestTrue(*Session->GetLastError(), Session->NewCampaign(Setup))) { return false; }
                Session->SetAutoPauseMaskForTesting(0);
                Session->SetEmpireAIForTesting(1, false);
                Session->SetUserPaused(true);
                int32 HomePlanet = 0, PlayerShip = 0;
                for (const auto& Planet : Session->GetCampaign()->GetState().Planets)
                {
                    if (HomePlanet == 0 && Planet.OwnerEmpireId == 0 && !Planet.bDestroyed) { HomePlanet = Planet.Id; }
                }
                for (const auto& Ship : Session->GetCampaign()->GetState().Ships)
                {
                    if (PlayerShip == 0 && Ship.OwnerEmpireId == 0 && Ship.Hull > 0) { PlayerShip = Ship.Id; }
                }
                const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();

                const auto CheckScreen = [&](const TCHAR* ScreenLabel)
                {
                    ++Stats.Screens;
                    Shell->NativeTick(RootGeometry, .6f);
                    SlateRoot->SlatePrepass(Dpi);
                    const FString Context = FString::Printf(TEXT("%s %dx%d %s scale%d"), ScreenLabel,
                        Pixels.X, Pixels.Y, LangNames[Language], ScaleIndex);
                    const auto Fail = [&](const FString& What)
                    {
                        ++Failures;
                        AddError(FString::Printf(TEXT("%s: %s"), *Context, *What));
                    };
                    const auto Rect = [&](const TCHAR* Name, FBox2D& Out) -> bool
                    {
                        return MatrixBounds(SlateRoot, RootGeometry, Shell->WidgetTree->FindWidget(FName(Name)), Out);
                    };
                    FBox2D HeaderRect, BannerRect, PagesRect, FooterRect;
                    const bool bHeader = Rect(TEXT("ShellHeader"), HeaderRect);
                    const auto* BannerWidget = Shell->WidgetTree->FindWidget(TEXT("CurrentResearchBanner"));
                    const bool bBanner = BannerWidget && ContractShown(BannerWidget) && Rect(TEXT("CurrentResearchBanner"), BannerRect);
                    const bool bPages = Rect(TEXT("ShellPages"), PagesRect);
                    const bool bFooter = Rect(TEXT("CampaignFooterRow"), FooterRect);
                    if (bHeader && !Viewport.IsInside(HeaderRect)) { Fail(FString::Printf(TEXT("Header leaves the viewport (%.1f,%.1f)-(%.1f,%.1f)"), HeaderRect.Min.X, HeaderRect.Min.Y, HeaderRect.Max.X, HeaderRect.Max.Y)); }
                    if (bBanner && (MatrixBoxesOverlap(HeaderRect, BannerRect) || !Viewport.IsInside(BannerRect)))
                    { Fail(FString::Printf(TEXT("Banner overlaps the header or leaves the viewport (%.1f,%.1f)-(%.1f,%.1f) headerBottom %.1f)"), BannerRect.Min.X, BannerRect.Min.Y, BannerRect.Max.X, BannerRect.Max.Y, HeaderRect.Max.Y)); }
                    if (bBanner && bPages && MatrixBoxesOverlap(BannerRect, PagesRect))
                    { Fail(FString::Printf(TEXT("Banner overlaps the workspace pages (banner bottom %.1f pages top %.1f)"), BannerRect.Max.Y, PagesRect.Min.Y)); }
                    if (bPages && bFooter && MatrixBoxesOverlap(PagesRect, FooterRect))
                    { Fail(FString::Printf(TEXT("Pages overlap the footer (pages bottom %.1f footer top %.1f)"), PagesRect.Max.Y, FooterRect.Min.Y)); }
                    if (bFooter && !Viewport.IsInside(FooterRect)) { Fail(TEXT("Footer leaves the viewport")); }

                    if (const auto* Title = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchTitle"))); Title && ContractShown(Title))
                    {
                        if (Title->GetTextOverflowPolicy() == ETextOverflowPolicy::Ellipsis && !Title->GetAutoWrapText())
                        { Fail(TEXT("Current research banner title is configured to ellipsize")); }
                    }
                    if (const auto* Meta = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchMeta"))); Meta && ContractShown(Meta))
                    {
                        if (Meta->GetTextOverflowPolicy() == ETextOverflowPolicy::Ellipsis && !Meta->GetAutoWrapText())
                        { Fail(TEXT("Current research banner meta is configured to ellipsize")); }
                    }

                    if (FCString::Strcmp(ScreenLabel, TEXT("Title")) == 0)
                    {
                        FBox2D MenuRect, NameRect, StudioRect, VersionRect, UpdateRect;
                        if (Rect(TEXT("TitleMenu"), MenuRect) && Rect(TEXT("TitleName"), NameRect) && Rect(TEXT("TitleStudio"), StudioRect)
                            && Rect(TEXT("TitleVersion"), VersionRect) && Rect(TEXT("TitleUpdatePanel"), UpdateRect))
                        {
                            if (!Viewport.IsInside(MenuRect)) { Fail(FString::Printf(TEXT("Title menu leaves the viewport (%.1f,%.1f)-(%.1f,%.1f)"), MenuRect.Min.X, MenuRect.Min.Y, MenuRect.Max.X, MenuRect.Max.Y)); }
                            if (MatrixBoxesOverlap(MenuRect, NameRect) || MatrixBoxesOverlap(MenuRect, StudioRect)) { Fail(TEXT("Title menu overlaps the studio branding")); }
                            if (MatrixBoxesOverlap(MenuRect, VersionRect)) { Fail(TEXT("Title menu overlaps the version label")); }
                            if (MatrixBoxesOverlap(MenuRect, UpdateRect)) { Fail(TEXT("Title menu overlaps the update panel")); }
                        }
                    }

                    if (bHeader)
                    {
                        TArray<UWidget*> HeaderWidgets;
                        UWidgetTree::ForWidgetAndChildren(Shell->WidgetTree->FindWidget(TEXT("ShellHeader")), [&](UWidget* Widget) { HeaderWidgets.Add(Widget); });
                        for (UWidget* Widget : HeaderWidgets)
                        {
                            auto* Label = Cast<UTextBlock>(Widget);
                            if (!Label || !ContractShown(Label) || Label->GetText().ToString().IsEmpty()) { continue; }
                            FBox2D LabelRect;
                            if (!MatrixBounds(SlateRoot, RootGeometry, Label, LabelRect)) { continue; }
                            if (LabelRect.Min.X < HeaderRect.Min.X - 1. || LabelRect.Max.X > HeaderRect.Max.X + 1.
                                || LabelRect.Min.Y < HeaderRect.Min.Y - 1. || LabelRect.Max.Y > HeaderRect.Max.Y + 1.)
                            {
                                Fail(FString::Printf(TEXT("Header text '%s' leaves the header frame"), *Label->GetText().ToString()));
                            }
                        }
                    }

                    if (FCString::Strcmp(ScreenLabel, TEXT("Research")) == 0)
                    {
                        FBox2D TitleRect, ToolbarRect;
                        auto* ProjectTitle = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("ResearchProjectTitle")));
                        if (ProjectTitle && ContractShown(ProjectTitle))
                        {
                            if (MatrixBounds(SlateRoot, RootGeometry, ProjectTitle, TitleRect) && !Viewport.IsInside(TitleRect.GetCenter()))
                            { Fail(TEXT("Research project title is outside the viewport")); }
                        }
                        if (Rect(TEXT("ResearchFilterToolbar"), ToolbarRect) && !Viewport.IsInside(ToolbarRect))
                        { Fail(FString::Printf(TEXT("Research filter toolbar leaves the viewport (maxX %.1f)"), ToolbarRect.Max.X)); }
                        TArray<UWidget*> ResearchWidgets;
                        Shell->WidgetTree->GetAllWidgets(ResearchWidgets);
                        for (UWidget* Widget : ResearchWidgets)
                        {
                            auto* Choice = Cast<UComboBoxString>(Widget);
                            auto* Search = Cast<UEditableTextBox>(Widget);
                            if ((!Choice && !Search) || !ContractShown(Widget) || !Widget->GetCachedWidget().IsValid()) { continue; }
                            if (Search && Search->GetName() != TEXT("ResearchSearch")) { continue; }
                            FBox2D ControlRect;
                            if (MatrixBounds(SlateRoot, RootGeometry, Widget, ControlRect)
                                && MatrixBounds(SlateRoot, RootGeometry, Shell->WidgetTree->FindWidget(TEXT("ResearchFilterToolbar")), ToolbarRect))
                            {
                                if (ControlRect.Min.X < ToolbarRect.Min.X - 1. || ControlRect.Max.X > ToolbarRect.Max.X + 1.
                                    || ControlRect.Min.Y < ToolbarRect.Min.Y - 1. || ControlRect.Max.Y > ToolbarRect.Max.Y + 1.)
                                { Fail(FString::Printf(TEXT("Research filter '%s' leaves its toolbar"), *Widget->GetName())); }
                            }
                        }
                    }

                    TArray<UWidget*> Widgets;
                    Shell->WidgetTree->GetAllWidgets(Widgets);
                    for (UWidget* Widget : Widgets)
                    {
                        if (auto* Label = Cast<UTextBlock>(Widget))
                        {
                            if (!ContractShown(Label) || Label->GetText().ToString().IsEmpty()) { continue; }
                            if (!Label->GetCachedWidget().IsValid()) { continue; }
                            FGeometry LabelGeometry;
                            if (!MatrixFindGeometry(SlateRoot, RootGeometry, Label->GetCachedWidget().Get(), LabelGeometry)) { continue; }
                            ++Stats.TextChecks;
                            const FVector2D Local = LabelGeometry.GetLocalSize();
                            const FVector2D Desired = Label->GetCachedWidget()->GetDesiredSize();
                            const FBox2D Absolute(LabelGeometry.LocalToAbsolute(FVector2D::ZeroVector),
                                LabelGeometry.LocalToAbsolute(Local));
                            const FString Name = Label->GetName();
                            const bool bAutoWrap = Label->GetAutoWrapText() && Label->GetWrapTextAt() <= 0.f;
                            if (!bAutoWrap && (Desired.X > Local.X + 1.5 || Desired.Y > Local.Y + 1.5))
                            {
                                Fail(FString::Printf(TEXT("Text '%s' (%s) is clipped: desired %.1fx%.1f in %.1fx%.1f"), *Label->GetText().ToString().Left(60), *Name, Desired.X, Desired.Y, Local.X, Local.Y));
                            }
                            if (Absolute.Min.X < -1. || Absolute.Max.X > Pixels.X + 1.)
                            {
                                Fail(FString::Printf(TEXT("Text '%s' (%s) leaves the viewport horizontally (%.1f..%.1f)"), *Label->GetText().ToString().Left(60), *Name, Absolute.Min.X, Absolute.Max.X));
                            }
                            if (!MatrixScrollAncestor(Label) && (Absolute.Min.Y < -1. || Absolute.Max.Y > Pixels.Y + 1.))
                            {
                                Fail(FString::Printf(TEXT("Text '%s' (%s) leaves the viewport vertically (%.1f..%.1f)"), *Label->GetText().ToString().Left(60), *Name, Absolute.Min.Y, Absolute.Max.Y));
                            }
                        }
                        else if (auto* Action = Cast<UPaxShellActionButton>(Widget))
                        {
                            if (!ContractShown(Action) || !Action->GetCachedWidget().IsValid()) { continue; }
                            FBox2D ActionRect;
                            if (!MatrixBounds(SlateRoot, RootGeometry, Action, ActionRect)) { continue; }
                            ++Stats.ButtonChecks;
                            if (ActionRect.GetSize().X < 1. || ActionRect.GetSize().Y < 1.) { continue; }
                            if (ActionRect.Min.X < -1. || ActionRect.Max.X > Pixels.X + 1.)
                            {
                                Fail(FString::Printf(TEXT("Action '%s' leaves the viewport horizontally (%.1f..%.1f)"), *Action->Action.ToString(), ActionRect.Min.X, ActionRect.Max.X));
                            }
                            if (!MatrixScrollAncestor(Action) && (ActionRect.Min.Y < -1. || ActionRect.Max.Y > Pixels.Y + 1.))
                            {
                                Fail(FString::Printf(TEXT("Action '%s' leaves the viewport vertically (%.1f..%.1f)"), *Action->Action.ToString(), ActionRect.Min.Y, ActionRect.Max.Y));
                            }
                            if (ActionRect.GetSize().Y / Dpi < 31.)
                            {
                                Fail(FString::Printf(TEXT("Action '%s' is only %.1f logical px high"), *Action->Action.ToString(), ActionRect.GetSize().Y / Dpi));
                            }
                        }
                    }

                    if (bCapture && (ScaleIndex == 0 || ScaleIndex == 2))
                    {
                        FString Error;
                        const FString Path = CaptureDir / FString::Printf(TEXT("%dx%d-%s-S%d-%s.png"),
                            Pixels.X, Pixels.Y, LangNames[Language], ScaleIndex, ScreenLabel);
                        if (!SaveWidgetFrame(*Shell, FMath::RoundToInt(Logical.X), FMath::RoundToInt(Logical.Y), Path, Error))
                        { AddInfo(FString::Printf(TEXT("CAPTURE FAILED %s: %s"), *Path, *Error)); }
                    }
                };

                Shell->ShowScreen(EPaxAppScreen::Title);
                CheckScreen(TEXT("Title"));

                Shell->ShowScreen(EPaxAppScreen::NewGame);
                {
                    TArray<UWidget*> Widgets; Shell->WidgetTree->GetAllWidgets(Widgets);
                    for (UWidget* Widget : Widgets)
                    {
                        auto* Action = Cast<UPaxShellActionButton>(Widget);
                        if (Action && Action->Action == TEXT("Race") && Action->Id == -1) { Action->OnClicked.Broadcast(); break; }
                    }
                }
                Shell->ShowScreen(EPaxAppScreen::NewGame);
                CheckScreen(TEXT("NewGame"));

                Shell->ShowScreen(EPaxAppScreen::Load);
                CheckScreen(TEXT("Load"));
                Shell->ShowScreen(EPaxAppScreen::Save);
                CheckScreen(TEXT("Save"));
                Shell->ShowScreen(EPaxAppScreen::Multiplayer);
                CheckScreen(TEXT("Multiplayer"));
                Shell->ShowScreen(EPaxAppScreen::Options);
                CheckScreen(TEXT("Options"));

                Shell->ShowScreen(EPaxAppScreen::Research);
                Shell->NativeTick(RootGeometry, .6f);
                SlateRoot->SlatePrepass(Dpi);
                if (auto* Graph = Cast<UPaxResearchGraphWidget>(Shell->WidgetTree->FindWidget(TEXT("ResearchTechTree"))))
                {
                    const FPaxResearchTechDefinition* Compound = nullptr;
                    for (const auto& Tech : FPaxResearchCatalog::Technologies())
                    {
                        if (Tech.Name.find(' ') == std::string::npos && (!Compound || Tech.Name.size() > Compound->Name.size()))
                        { Compound = &Tech; }
                    }
                    if (Compound)
                    {
                        Graph->OnProjectSelected.ExecuteIfBound(Compound->Id);
                        Shell->Refresh();
                        Shell->NativeTick(RootGeometry, .6f);
                        SlateRoot->SlatePrepass(Dpi);
                        TArray<UWidget*> Widgets; Shell->WidgetTree->GetAllWidgets(Widgets);
                        for (UWidget* Widget : Widgets)
                        {
                            auto* Action = Cast<UPaxShellActionButton>(Widget);
                            if (Action && Action->Action == TEXT("ResearchGoal") && Action->Id == Compound->Id && Action->GetIsEnabled())
                            {
                                Action->OnClicked.Broadcast();
                                Shell->Refresh();
                                break;
                            }
                        }
                    }
                }
                CheckScreen(TEXT("Research"));

                if (HomePlanet > 0)
                {
                    Shell->ShowPlanet(HomePlanet);
                    CheckScreen(TEXT("Planet"));
                }
                Shell->ShowScreen(EPaxAppScreen::Shipyard);
                CheckScreen(TEXT("Shipyard"));
                Shell->ShowScreen(EPaxAppScreen::Fleet);
                CheckScreen(TEXT("Fleet"));
                Shell->ShowScreen(EPaxAppScreen::Empire);
                CheckScreen(TEXT("Empire"));
                if (PlayerShip > 0) { Shell->SetSelectedShipContext(PlayerShip); }
                Shell->ShowScreen(EPaxAppScreen::Galaxy);
                CheckScreen(TEXT("Galaxy"));

                AddInfo(FString::Printf(TEXT("LAYOUT_MATRIX %dx%d %s scale%d complete (total screens %d, labels %d, actions %d, failures so far %d)"),
                    Pixels.X, Pixels.Y, LangNames[Language], ScaleIndex, Stats.Screens, Stats.TextChecks, Stats.ButtonChecks, Failures));
            }
        }
    }
    AddInfo(FString::Printf(TEXT("LAYOUT_MATRIX TOTAL screens=%d labels=%d actions=%d failures=%d"),
        Stats.Screens, Stats.TextChecks, Stats.ButtonChecks, Failures));
    return Failures == 0;
}
