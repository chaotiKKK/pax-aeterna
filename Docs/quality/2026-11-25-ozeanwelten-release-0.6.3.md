# Ozeanwelten und gepaarte Ausgabe 0.6.3

25. November 2026

## 1. Ziel der Iteration

Ozeanwelten sollen in der Systemkarte und in der Nahansicht eine eigenständige Geografie zeigen. Der fertig getestete Kampagnenabschluss und die planetare Landung sollen in einem gemeinsamen Windows- und Android-Release verfügbar sein.

## 2. Ausgeliefertes Spiel

Vier im Projekt erzeugte Ozeanwelten haben eigene Küsten, Inselketten, Gebirge und Polregionen. Die Galaxie bestimmt die Variante reproduzierbar. Bei Seed 42 nutzt Sol 2 das Sturmarchipel und Sol 3 das Westplateau. Die Simulation, das Speicherformat und das Netzwerkformat bleiben verwendbar. [Quellmanifest](../../Assets/Planets/OceanWorlds/manifest.json) · [Unreal-Importbeleg](../../Saved/QualityUpgrade/ocean-worlds-20261125/import.json)

Die Version enthält Sieg, Niederlage und Remis, die erneute Kartenansicht nach dem Abschluss und direkte Landung im Planeteninspektor. [Prüfung des Kampagnenabschlusses](2026-11-25-kampagnenabschluss-landung.md)

## 3. Paketmatrix

| Paket | Bytes | SHA-256 |
| --- | ---: | --- |
| Windows ZIP | 294106246 | `47e2abee8d933aa1afee39bd211af5b5807758c086fdb1d3aa865dca718cc684` |
| Android APK | 199615420 | `5dfc52120c0855763742b67ac46a25c5dc59900f9df6678d03720a850de8be2a` |

Beide Pakete stammen aus einer Build-Kopie mit 787 zugelassenen Eingaben und 97 ausgeschlossenen, lokal freigegebenen Unreal-Paketen. Beide Container enthalten je 510 verifizierte Projektpakete. Dazu gehören neun neue Ozeanpakete, 24 Studio-Klänge und 173 Kenney-Audiopakete unter CC0. Die APK hat die Release-Signatur, Versionscode 6003 und beide nativen Laufzeiten `arm64-v8a` und `x86_64`. [Öffentlicher Containerbeleg](<F:/PaxPublicBuilds/build-output-0.6.3/public-cook/PublicCookVerification.json>) · [Prüfung der ausgelieferten Konfiguration](<F:/PaxPublicBuilds/build-output-0.6.3/CookedConfigVerification.json>)

## 4. Windows-Abnahme

Der ausgelieferte Shipping-Build zeigte bei 1280 × 720 den Titel mit Version 0.6.3, Studio-Schriftzug, Titelplanet und Orbitstation. Beide Planetenaufnahmen erreichten die richtigen Materialien und zeigten die Küsten scharf. Windows erkannte einen Bildschirm. Die Renderungen erfolgten ohne sichtbares Fenster. Das gepackte Windows-Spiel spielte 16 geprüfte Soundeffekte über das Audiogerät bei 48 kHz ab. [Audiogeräteprüfung](<F:/PaxPublicBuilds/build-output-0.6.3/windows-audio-device.json>) · [Titel](<F:/PaxPublicBuilds/build-output-0.6.3/windows-title.png>) · [Sol 2](<F:/PaxPublicBuilds/build-output-0.6.3/windows-sol-2.png>) · [Sol 3](<F:/PaxPublicBuilds/build-output-0.6.3/windows-sol-3.png>)

## 5. Android und Crossplay

Auf dem Android-14-Emulator lief die unveränderte signierte Release-APK mit x86-64 und Software-Vulkan. Der Test umfasste Titel, Rassenauswahl, Kampagnenstart ohne virtuelle Sticks, Auswahl und Verschieben im Forschungsgraphen und die Rückkehr aus dem Hintergrund. Sol 2, Sol 3 und die Galaxie ließen sich per Touch öffnen. Die bekannte Software-Darstellung zeigt in einigen Bereichen harte Farbstufen. [Android-Prüfbericht](<F:/PaxPublicBuilds/build-output-0.6.3/android-touch/android-touch.json>)

Im Mehrspielertest nutzten der Windows-Shipping-Host und die Android-Release-APK den echten Unreal-NetDriver. Der Test prüfte Beitritt, Besitzergrenzen, Spieluhr, Pausieren, Speicherstandwechsel und Trennung mit passenden Zustands-Hashes. [Crossplay-Protokoll](<F:/PaxPublicBuilds/build-output-0.6.3/crossplay-windows-android/crossplay.json>)

## 6. Wiederholbarer Build

Auf F: verzögerte die kalte gemeinsame Unreal-PCH den Dateizugriff. Die geprüfte Build-Kopie lässt sich mit `-NoPCH` bauen. Die betroffenen Module und Testdateien beziehen ihre unmittelbaren Header-Abhängigkeiten ein. Beim Windows-Cook schlug die Anlage des Zen-Speicherprotokolls mit HTTP 507 fehl. Mit `-SkipZenStore` schrieb der Cooker die Inhalte auf das Projektlaufwerk. Die anschließend verpackten IoStore- und PAK-Container bestanden die Prüfung. [Windows-Build](<F:/PaxPublicBuilds/build-output-0.6.3/windows-filesystem-driver.log>)

## 7. Lokaler Folgestand

Zweifinger-Zoom im Forschungsbaum hält die Position unter der Mitte der beiden Finger. Ein Pinch löst keine Projektauswahl aus. Der Folgestand verwendet für Planetenaufnahmen einen Warmlauf nach dem tatsächlichen Szenenaufbau und nach synchronem Shaderladen. Bei den neuen Aufnahmen lagen mehr als 350 Frames und sechs Sekunden zwischen Szenenaufbau und Screenshot. Die Systemraster waren in der Nahansicht ausgeblendet. Beim Wechsel in den Hintergrund verwirft die Kampagnenkarte laufende Eingaben. Der Regressionstest prüft einen verworfenen Haltebefehl und neue Navigation nach Reaktivierung. Der erneute KI-Prüflauf erreichte mit 29 Befehlen wieder den Siegstand bei Tick 3279. [201 Unreal-Tests](../../Saved/QualityUpgrade/ocean-worlds-20261125/all-open-suite/index.json) · [KI-Prüflauf](../../Saved/QualityUpgrade/ocean-worlds-20261125/campaign-final-replay.json) · [Sol-2-Aufnahmedaten](../../Saved/QualityUpgrade/ocean-worlds-20261125/warm-sol-2.json) · [Sol-3-Aufnahmedaten](../../Saved/QualityUpgrade/ocean-worlds-20261125/warm-sol-3.json)

## 8. Performance

In zwei 1080p-Offscreen-Durchläufen mit derselben Kamera und Simulation lag P95 bei 4,92 ms und 4,84 ms. Die Referenzwerte waren 4,64 ms und 5,41 ms. Die Unterschiede liegen innerhalb der Streuung der beiden Referenzläufe. [Messung 1](../../Saved/QualityUpgrade/ocean-worlds-20261125/planet-close-next/run-1.json) · [Messung 2](../../Saved/QualityUpgrade/ocean-worlds-20261125/planet-close-next/run-2.json)

## 9. Veröffentlichung und Geräteabnahme

GitHub veröffentlichte die gepaarte Ausgabe 0.6.3 am 25. November 2026. Die unabhängige Abfrage ohne Anmeldung bestätigte Windows-ZIP, Android-APK und Prüfsummendatei samt passenden SHA-256-Werten. [GitHub-Release](https://github.com/chaotiKKK/pax-aeterna/releases/tag/v0.6.3) · [Veröffentlichungsnachweis](<F:/PaxPublicBuilds/build-output-0.6.3/GitHubReleaseVerification.json>)

 Ein physisches Android-Gerät war in ADB noch nicht sichtbar. Die GPU- und WLAN-Abnahme mit nativer ARM64-Ausführung stehen weiterhin offen.
