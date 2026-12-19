#include "PaxStartupGuard.h"
#include "PaxGameUserSettings.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "RHIGlobals.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
    bool GStartupGuardActive = false;
    bool GStartupGuardReady = false;
    bool GStartupIncidentPending = false;
    bool GSafeGraphicsModeActive = false;
    FString GMarkerPath;
    FString GMarkerPathOverride;
    FPaxStartupSnapshot GCurrentSnapshot;
    FPaxStartupDiagnosis GDiagnosis;

    FString CleanMarkerValue(FString Value)
    {
        Value.ReplaceInline(TEXT("\r"), TEXT(" "));
        Value.ReplaceInline(TEXT("\n"), TEXT(" "));
        return Value.TrimStartAndEnd();
    }

    FString WindowModeKey(EWindowMode::Type Mode)
    {
        switch (Mode)
        {
        case EWindowMode::Fullscreen: return TEXT("Fullscreen");
        case EWindowMode::WindowedFullscreen: return TEXT("WindowedFullscreen");
        case EWindowMode::Windowed: return TEXT("Windowed");
        default: return FString();
        }
    }

    bool ParseMarkerText(const FString& Text, FPaxStartupSnapshot& OutSnapshot)
    {
        OutSnapshot = FPaxStartupSnapshot();
        bool bHasVersion = false;
        bool bHasPhase = false;
        TArray<FString> Lines;
        Text.ParseIntoArrayLines(Lines, true);
        for (FString Line : Lines)
        {
            Line.TrimStartAndEndInline();
            if (Line.IsEmpty()) { continue; }
            FString Key;
            FString Value;
            if (!Line.Split(TEXT("="), &Key, &Value)) { continue; }
            Key.TrimStartAndEndInline();
            Value.TrimStartAndEndInline();
            if (Key == TEXT("Version"))
            {
                bHasVersion = Value == TEXT("1");
            }
            else if (Key == TEXT("Phase"))
            {
                OutSnapshot.Phase = Value;
                bHasPhase = !Value.IsEmpty();
            }
            else if (Key == TEXT("StartedAt")) { OutSnapshot.StartedAt = Value; }
            else if (Key == TEXT("Resolution")) { OutSnapshot.Resolution = Value; }
            else if (Key == TEXT("WindowMode")) { OutSnapshot.WindowMode = Value; }
            else if (Key == TEXT("Quality")) { OutSnapshot.Quality = FCString::Atoi(*Value); }
            else if (Key == TEXT("FrameRate")) { OutSnapshot.FrameRate = FCString::Atof(*Value); }
            else if (Key == TEXT("VSync")) { OutSnapshot.bVSync = Value == TEXT("1"); }
            else if (Key == TEXT("RHI")) { OutSnapshot.RHI = Value; }
            else if (Key == TEXT("Adapter")) { OutSnapshot.Adapter = Value; }
            else if (Key == TEXT("Driver")) { OutSnapshot.Driver = Value; }
            else if (Key == TEXT("ConsecutiveAborts"))
            {
                OutSnapshot.ConsecutiveAborts = FMath::Clamp(FCString::Atoi(*Value), 0, 999);
            }
            else if (Key == TEXT("SafeMode")) { OutSnapshot.bSafeMode = Value == TEXT("1"); }
        }
        return bHasVersion && bHasPhase;
    }

    FPaxStartupSnapshot CaptureGraphics()
    {
        FPaxStartupSnapshot Snapshot;
        if (!FString(GRHIAdapterName).IsEmpty()) { Snapshot.Adapter = FString(GRHIAdapterName); }
        const FString Driver = FString(GRHIAdapterInternalDriverVersion);
        if (!Driver.IsEmpty()) { Snapshot.Driver = Driver; }
        if (GDynamicRHI) { Snapshot.RHI = FString(GDynamicRHI->GetName()); }
        if (GEngine)
        {
            if (const UPaxGameUserSettings* Settings = UPaxGameUserSettings::GetPaxSettings())
            {
                const FIntPoint Resolution = Settings->GetScreenResolution();
                if (Resolution.X > 0 && Resolution.Y > 0)
                {
                    Snapshot.Resolution = FString::Printf(TEXT("%dx%d"), Resolution.X, Resolution.Y);
                }
                Snapshot.WindowMode = WindowModeKey(Settings->GetFullscreenMode());
                Snapshot.Quality = Settings->GetOverallScalabilityLevel();
                Snapshot.FrameRate = Settings->GetFrameRateLimit();
                Snapshot.bVSync = Settings->IsVSyncEnabled();
            }
        }
        return Snapshot;
    }

    FPaxStartupDiagnosis AnalyzeMarker(const FString& Path)
    {
        FPaxStartupDiagnosis Diagnosis;
        if (!IFileManager::Get().FileExists(*Path)) { return Diagnosis; }
        Diagnosis.bIncident = true;
        FString Text;
        FPaxStartupSnapshot Previous;
        const bool bParsed = FFileHelper::LoadFileToString(Text, *Path) && ParseMarkerText(Text, Previous);
        if (!bParsed)
        {
            Diagnosis.bIncomplete = true;
            Diagnosis.bAbortedDuringStartup = false;
            Diagnosis.ConsecutiveAborts = 1;
            return Diagnosis;
        }
        Diagnosis.Previous = Previous;
        Diagnosis.bAbortedDuringStartup = Previous.Phase != TEXT("Ready");
        Diagnosis.ConsecutiveAborts = FMath::Clamp(Previous.ConsecutiveAborts, 0, 999) + 1;
        return Diagnosis;
    }

    void ResetRuntimeState()
    {
        GStartupGuardActive = false;
        GStartupGuardReady = false;
        GStartupIncidentPending = false;
        GSafeGraphicsModeActive = false;
        GMarkerPath.Reset();
        GCurrentSnapshot = FPaxStartupSnapshot();
        GDiagnosis = FPaxStartupDiagnosis();
    }

    void BeginInternal()
    {
        ResetRuntimeState();
        GMarkerPath = GMarkerPathOverride.IsEmpty() ? FPaxStartupGuard::DefaultMarkerPath() : GMarkerPathOverride;
        GDiagnosis = AnalyzeMarker(GMarkerPath);
        GStartupGuardActive = true;
        GStartupIncidentPending = GDiagnosis.bIncident;
        GCurrentSnapshot = CaptureGraphics();
        GCurrentSnapshot.Phase = TEXT("Starting");
        GCurrentSnapshot.StartedAt = FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M:%S"));
        GCurrentSnapshot.ConsecutiveAborts = GDiagnosis.bIncident ? GDiagnosis.ConsecutiveAborts : 0;
        GCurrentSnapshot.bSafeMode = false;
        FPaxStartupGuard::WriteMarkerFile(GMarkerPath, GCurrentSnapshot);
    }
}

FString FPaxStartupGuard::DefaultMarkerPath()
{
    return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Logs/PaxStartupGuard.ini"));
}

bool FPaxStartupGuard::ShouldGuardRunForCurrentProcess()
{
    if (FApp::IsUnattended()) { return false; }
    const TCHAR* CommandLine = FCommandLine::Get();
    if (GIsEditor && !FParse::Param(CommandLine, TEXT("game"))) { return false; }
    // Automated QA and capture modes own their startup and must not leave markers.
    const FString CommandLineText(CommandLine);
    for (const TCHAR* Token : { TEXT("PaxBenchmark"), TEXT("PaxCampaignBenchmark"), TEXT("PaxCampaignLanTest"),
        TEXT("PaxPresentationCapture"), TEXT("PaxRuntimeAssetAudit"), TEXT("PaxAudioDeviceAudit"),
        TEXT("PaxSurvivalUiTour"), TEXT("PaxSectorSurvivalQa"), TEXT("PaxGamepadHardwareProbe"),
        TEXT("PaxResearchGoalCheck"), TEXT("ExecCmds=") })
    {
        if (CommandLineText.Contains(Token, ESearchCase::IgnoreCase)) { return false; }
    }
    return true;
}

void FPaxStartupGuard::BeginProcessStartup()
{
    if (!ShouldGuardRunForCurrentProcess())
    {
        ResetRuntimeState();
        GMarkerPathOverride.Reset();
        return;
    }
    GMarkerPathOverride.Reset();
    BeginInternal();
}

void FPaxStartupGuard::UpdateCurrentGraphics()
{
    if (!GStartupGuardActive) { return; }
    const FPaxStartupSnapshot Fresh = CaptureGraphics();
    if (!Fresh.Resolution.IsEmpty()) { GCurrentSnapshot.Resolution = Fresh.Resolution; }
    if (!Fresh.WindowMode.IsEmpty()) { GCurrentSnapshot.WindowMode = Fresh.WindowMode; }
    if (Fresh.Quality >= 0) { GCurrentSnapshot.Quality = Fresh.Quality; }
    if (Fresh.FrameRate > 0.f) { GCurrentSnapshot.FrameRate = Fresh.FrameRate; }
    GCurrentSnapshot.bVSync = Fresh.bVSync;
    if (!Fresh.RHI.IsEmpty()) { GCurrentSnapshot.RHI = Fresh.RHI; }
    if (!Fresh.Adapter.IsEmpty()) { GCurrentSnapshot.Adapter = Fresh.Adapter; }
    if (!Fresh.Driver.IsEmpty()) { GCurrentSnapshot.Driver = Fresh.Driver; }
    WriteMarkerFile(GMarkerPath, GCurrentSnapshot);
}

void FPaxStartupGuard::MarkReady()
{
    if (!GStartupGuardActive || GStartupGuardReady) { return; }
    GCurrentSnapshot.Phase = TEXT("Ready");
    WriteMarkerFile(GMarkerPath, GCurrentSnapshot);
    GStartupGuardReady = true;
}

void FPaxStartupGuard::MarkCleanExit()
{
    if (GStartupGuardActive && !GMarkerPath.IsEmpty())
    {
        IFileManager::Get().Delete(*GMarkerPath, false, true, true);
    }
    ResetRuntimeState();
}

bool FPaxStartupGuard::IsActive() { return GStartupGuardActive; }
bool FPaxStartupGuard::HasPendingIncident() { return GStartupIncidentPending; }
const FPaxStartupDiagnosis& FPaxStartupGuard::GetDiagnosis() { return GDiagnosis; }
bool FPaxStartupGuard::IsSafeGraphicsModeActive() { return GSafeGraphicsModeActive; }

bool FPaxStartupGuard::AcceptSafeGraphicsMode(FString* OutError)
{
    UPaxGameUserSettings* Settings = UPaxGameUserSettings::GetPaxSettings();
    if (!Settings)
    {
        if (OutError) { *OutError = TEXT("Die Grafik-Einstellungen sind nicht verfügbar."); }
        return false;
    }
    Settings->ApplySafeGraphicsMode();
    GSafeGraphicsModeActive = true;
    GStartupIncidentPending = false;
    if (GStartupGuardActive)
    {
        GCurrentSnapshot.Resolution = TEXT("1280x720");
        GCurrentSnapshot.WindowMode = TEXT("Windowed");
        GCurrentSnapshot.Quality = 0;
        GCurrentSnapshot.FrameRate = 60.f;
        GCurrentSnapshot.bVSync = true;
        GCurrentSnapshot.bSafeMode = true;
        WriteMarkerFile(GMarkerPath, GCurrentSnapshot);
    }
    return true;
}

void FPaxStartupGuard::DismissIncident()
{
    GStartupIncidentPending = false;
}

bool FPaxStartupGuard::WriteMarkerFile(const FString& Path, const FPaxStartupSnapshot& Snapshot)
{
    if (Path.IsEmpty()) { return false; }
    const FString Text = FString::Printf(
        TEXT("Version=1\nPhase=%s\nStartedAt=%s\nResolution=%s\nWindowMode=%s\nQuality=%d\nFrameRate=%.2f\nVSync=%d\nRHI=%s\nAdapter=%s\nDriver=%s\nConsecutiveAborts=%d\nSafeMode=%d\n"),
        *CleanMarkerValue(Snapshot.Phase), *CleanMarkerValue(Snapshot.StartedAt),
        *CleanMarkerValue(Snapshot.Resolution), *CleanMarkerValue(Snapshot.WindowMode),
        Snapshot.Quality, Snapshot.FrameRate, Snapshot.bVSync ? 1 : 0,
        *CleanMarkerValue(Snapshot.RHI), *CleanMarkerValue(Snapshot.Adapter), *CleanMarkerValue(Snapshot.Driver),
        FMath::Clamp(Snapshot.ConsecutiveAborts, 0, 999), Snapshot.bSafeMode ? 1 : 0);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
    return FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

bool FPaxStartupGuard::ReadMarkerFile(const FString& Path, FPaxStartupSnapshot& OutSnapshot)
{
    OutSnapshot = FPaxStartupSnapshot();
    FString Text;
    if (!IFileManager::Get().FileExists(*Path) || !FFileHelper::LoadFileToString(Text, *Path)) { return false; }
    return ParseMarkerText(Text, OutSnapshot);
}

void FPaxStartupGuard::BeginStartupForTesting(const FString& MarkerPath)
{
    GMarkerPathOverride = MarkerPath;
    BeginInternal();
}

void FPaxStartupGuard::ResetForTesting()
{
    ResetRuntimeState();
    GMarkerPathOverride.Reset();
}
