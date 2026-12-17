#include "Misc/AutomationTest.h"
#include "PaxUpdateRelease.h"

namespace
{
    FString Asset(const TCHAR* Target, int64 Size, const TCHAR* Digest, const TCHAR* State = TEXT("uploaded"))
    {
        return FString::Printf(TEXT("{\"name\":\"PaxAeterna-1.10.2-%s\",\"size\":%lld,\"digest\":\"%s\",\"state\":\"%s\","
            "\"browser_download_url\":\"https://github.com/chaotiKKK/pax-aeterna/releases/download/v1.10.2/PaxAeterna-1.10.2-%s\"}"),
            Target, Size, Digest, State, Target);
    }

    FString Feed(const FString& Assets, bool bDraft = false, bool bPreview = false)
    {
        return FString::Printf(TEXT("{\"tag_name\":\"v1.10.2\",\"html_url\":\"https://github.com/chaotiKKK/pax-aeterna/releases/tag/v1.10.2\","
            "\"draft\":%s,\"prerelease\":%s,\"published_at\":\"2026-12-17T11:00:00Z\",\"assets\":[%s]}"),
            bDraft ? TEXT("true") : TEXT("false"), bPreview ? TEXT("true") : TEXT("false"), *Assets);
    }

    constexpr const TCHAR* TestDigest = TEXT("sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUpdateVersionTest, "Pax.Update.VersionOrdering",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxUpdateVersionTest::RunTest(const FString&)
{
    FPaxUpdateVersion Old;
    FPaxUpdateVersion New;
    if (!TestTrue(TEXT("A local numeric version parses"), FPaxUpdateVersion::TryParse(TEXT("1.9.19"), Old))
        || !TestTrue(TEXT("A release numeric version parses"), FPaxUpdateVersion::TryParse(TEXT("1.10.2"), New)))
    {
        return false;
    }
    TestTrue(TEXT("Versions compare by numeric components"), New.IsNewerThan(Old));
    TestEqual(TEXT("Version code matches Android StoreVersion"), New.GetVersionCode(), 1010002);
    TestFalse(TEXT("Equal versions are not upgrade offers"), New.IsNewerThan(New));
    TestFalse(TEXT("Older versions are not upgrade offers"), Old.IsNewerThan(New));
    for (const TCHAR* Invalid : {TEXT("1.0"), TEXT("1.0.4-beta"), TEXT("1.0.4+test"), TEXT("1.0.04"),
        TEXT(" 1.0.4"), TEXT("1.0.-4"), TEXT("1.1000.0"), TEXT("1.0.1000"), TEXT("2100.0.1"), TEXT("4294967296.0.1")})
    {
        TestFalse(FString::Printf(TEXT("Reject unsupported version %s"), Invalid), FPaxUpdateVersion::TryParse(Invalid, New));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUpdateReleaseTest, "Pax.Update.PublishedPair",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxUpdateReleaseTest::RunTest(const FString&)
{
    const FString Windows = Asset(TEXT("Windows.zip"), 610000000, TestDigest);
    const FString Android = Asset(TEXT("Android.apk"), 390000000, TestDigest);
    const FString Valid = Feed(Windows + TEXT(",") + Android);
    FPaxUpdateRelease Release;
    if (!TestTrue(TEXT("A published Windows and Android pair is accepted"), PaxUpdate::TryParseLatestRelease(Valid, Release)))
    {
        return false;
    }
    TestEqual(TEXT("Exact Android artifact"), Release.Android.Name, FString(TEXT("PaxAeterna-1.10.2-Android.apk")));
    TestEqual(TEXT("Exact Windows artifact size"), Release.Windows.Size, int64(610000000));
    TestEqual(TEXT("Unprefixed digest for file verification"), Release.Windows.Sha256,
        FString(TEXT("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef")));
    TestEqual(TEXT("Release page is kept for the browser fallback"), Release.HtmlUrl,
        FString(TEXT("https://github.com/chaotiKKK/pax-aeterna/releases/tag/v1.10.2")));
    TestEqual(TEXT("Parsed version keeps the Android code mapping"), Release.Version.GetVersionCode(), 1010002);

    const TArray<FString> Invalid = {
        Feed(Windows), Feed(Android), Feed(Windows + TEXT(",") + Android + TEXT(",") + Android),
        Feed(Windows + TEXT(",") + Android, true), Feed(Windows + TEXT(",") + Android, false, true),
        Feed(Windows + TEXT(",") + Asset(TEXT("Android.apk"), 390000000, TEXT("sha1:1234"))),
        Feed(Windows + TEXT(",") + Asset(TEXT("Android.apk"), 390000000, TestDigest, TEXT("new"))),
        Feed(Windows + TEXT(",") + Asset(TEXT("Android.apk"), 0, TestDigest)),
        Valid.Replace(TEXT("390000000"), TEXT("390000000.5")),
        Valid.Replace(TEXT("https://github.com/"), TEXT("https://github.com.example.invalid/")),
        Valid.Replace(TEXT("download/v1.10.2/"), TEXT("download/v2.0.0/")),
        Valid.Replace(TEXT("Android.apk\"}"), TEXT("Android.apk?download=1\"}")),
        Valid.Replace(TEXT("\"published_at\":\"2026-12-17T11:00:00Z\""), TEXT("\"published_at\":null")),
        TEXT("[{}]"), TEXT("{"),
    };
    for (int32 Index = 0; Index < Invalid.Num(); ++Index)
    {
        TestFalse(FString::Printf(TEXT("Reject incomplete or untrusted feed %d"), Index),
            PaxUpdate::TryParseLatestRelease(Invalid[Index], Release));
        TestTrue(TEXT("A failed check never leaves an installable package behind"), Release.Windows.Name.IsEmpty());
    }
    return true;
}
