# Öffentliche Windows- und Android-Ausgabe

Die öffentliche Ausgabe verwendet ein neu gekochtes Unreal-Projekt für beide Plattformen. Die bestehende Windows-Ausgabe enthält Modelle, deren Verwendung nur für das lokale Paket freigegeben wurde. Diese Freigabe und die darin dokumentierten Quellen stehen in [UserConsent.json](../../Assets/UserImports/2026-11-17/UserConsent.json) und [ATTRIBUTION.md](../../Assets/UserImports/2026-11-17/ATTRIBUTION.md).

## Bestandsaufnahme

| Eingabe | Ergebnis für die öffentliche Ausgabe |
| --- | --- |
| Sieben GLBs und `international-space-station.zip` | 9 abgeleitete Meshes, 48 Materialien und 39 Texturen bleiben außerhalb der Build-Kopie. Die Meshes heißen `SM_User_Earth`, `SM_User_ISS`, `SM_User_Jupiter`, `SM_User_Lava`, `SM_User_Mars`, `SM_User_Moon`, `SM_User_Saturn_Core`, `SM_User_Saturn_Rings` und `SM_User_Sun`. |
| Mitgeliefertes Studiologo | Das Asset `T_ChaotiKKK_StudioLogo` bleibt außerhalb der Build-Kopie. Der vorhandene Studio-Schriftzug übernimmt den Intro-Bildschirm. |
| Kenney Interface Sounds und Sci-Fi Sounds | 100 Interface- und 73 Sci-Fi-Audioassets samt der jeweiligen CC0-Lizenztexte bleiben enthalten. |
| Projekteigene Modelle und Texturen | Das Titelbild verwendet den eigenen Ozeanplaneten und die eigene Orbitstation. Die Systemansicht verwendet die eigenen Planeten und den prozedural dargestellten Stern. Das erzeugte Sternenband bleibt enthalten. [Asset-Abnahme](2026-11-16-asset-acceptance.md) |
| Projektkonfiguration | Der öffentliche Export schaltet Android File Server ab, entfernt dessen Token und verpackt Android-Spieldaten in die einzelne APK. Signierschlüssel und lokale Signing-Konfiguration gehören in die Build-Umgebung. |

`stage_public_project.py` protokolliert jeden freigegebenen und ausgeschlossenen Pfad mit SHA-256. Es prüft die freigegebenen Unreal-Dateien auf die bekannten Paketnamen in UTF-8 und UTF-16LE sowie auf exakte Dateiduplikate. Diese Prüfung findet direkte Referenzen und identische Kopien. Die Herkunft eines unabhängig umbenannten und neu exportierten Bildes muss anhand des Asset-Importbelegs geprüft werden.

## Build-Kopie vorbereiten

Der Zielordner muss neu sein und außerhalb des lokalen Projekts liegen. Sein übergeordneter Ordner muss bereits existieren.

```powershell
py -3 Tools/ci/stage_public_project.py --source F:/PaxAeterna --destination F:/PaxPublicBuilds/PaxAeterna-0.6.2
py -3 Tools/ci/stage_public_project.py --source F:/PaxAeterna --destination F:/PaxPublicBuilds/PaxAeterna-0.6.2 --apply
```

Der erste Aufruf schreibt keine Dateien. Der zweite legt die Build-Kopie samt `PublicBuildInputs.json` an. Beide Plattformen verwenden denselben versiegelten Quellstand einschließlich `Config/Android/AndroidEngine.ini`. Der lokale Cook mit den mitgelieferten Modellen ist ein eigenständiges Paket.

## Auslieferungsdateien prüfen

Den vollständigen Windows-Build als ZIP und den signierten Android-Build mit `arm64-v8a` und `x86_64` als eigenständige APK prüfen.

Die Upload-APK lässt sich schon ohne Windows-Build und ohne GitHub-Zugang prüfen.

```powershell
py -3 Tools/ci/verify_release_apk.py --version 1.0.10 --android "<Buildordner>/PaxAeterna-1.0.10-Android.apk"
```

Die Prüfung verwendet `aapt` und `apksigner` aus dem Android SDK und Java. Bei mehreren SDKs lässt sich das Build-Tools-Verzeichnis per `--android-build-tools` angeben. Der Prüfer verlangt die veröffentlichte Paket-ID und das zugehörige Signierzertifikat, passende Versionsdaten, eine startbare Release-App, beide CPU-Architekturen und eingebettete Spieldaten. Der offizielle Publisher `publish_paired_release.py` führt diese Prüfung im Trockenlauf und vor einem Upload an der ausgewählten APK aus. Ein geplanter Signaturschlüsselwechsel braucht einen eigenen Update-Nachweis auf einem Gerät mit der installierten Vorgängerversion.

```powershell
py -3 Tools/ci/verify_public_cook.py `
  --inputs F:/PaxPublicBuilds/PaxAeterna-0.6.2/PublicBuildInputs.json `
  --windows "<Buildordner>/PaxAeterna-0.6.2-Windows.zip" `
  --android "<Buildordner>/PaxAeterna-0.6.2-Android.apk" `
  --unreal-pak "C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealPak.exe" `
  --evidence "<neuer-Nachweisordner>"
```

Der Prüfer liest die tatsächlichen Container aus ZIP und APK einschließlich des eingebetteten Android-Pakets `assets/main.obb.png`. Er verwendet UnrealPaks CSV-Inventare für PAK und IoStore und bindet das Prüfergebnis an die SHA-256 beider Ausgaben. Unlesbare Container, ausgeschlossene oder unerwartete Projektpakete sowie fehlende Karten und Darstellungs-Assets brechen die Abnahme ab.

Vor Veröffentlichung die Signatur der APK und die Ausführung beider Pakete prüfen. Der sichtbare Windows-Test erfolgt ausschließlich auf dem rechten physischen Monitor. Start, Intro, Titelplanet, Station, Stern und Planeten im System müssen im öffentlichen Cook sichtbar sein. Unter Android zusätzlich Berührungseingaben, Start einer neuen Kampagne und Rückkehr aus dem Hintergrund am Gerät prüfen. Fehlende Darstellung oder ein fehlgeschlagener Spielstart blockieren die Freigabe des Paars. `PublicCookVerification.json` bestätigt den Containerinhalt.

## Abnahme für das Veröffentlichungs-Paar

| Prüfung | Vorgehen | Erwartung und Abbruchkriterium |
| --- | --- | --- |
| Android-Paket und Eingabe | Signierte APK mit dem öffentlichen Staging-Projekt erzeugen. APK installieren, Studio und Titel starten, ein eigenes Schiff antippen und einen Zielpunkt halten. Ziehen und Zoom getrennt prüfen. | Projektversion im APK-Manifest, ARM64- und x86-64-Bibliothek, eingebettete Spieldaten und gültige Release-Signatur. Antippen wählt aus, Halten erteilt einmal einen Befehl. Fehler bei Startabbruch, falschem Ziel oder Auftrag während einer Kamerageste. |
| Plattformübergreifendes LAN | `test_crossplay.py` mit dem tatsächlich gepaarten Windows-Shipping-Programm als Host und der unveränderten Release-APK als Client. Das Windows-Programm wird offscreen gestartet. Der eigene Emulator bleibt ohne Fenster. | Beide Peers melden Domainformat 6, Regelversion 2, Forschungstempo 1 und CombatFeedback 1. Momentaufnahmen stimmen bei Beitritt und Pause überein. Eigentümerbefehle, Echtzeit, Save/Load und Trennung werden geprüft. Der Test endet bei Hashabweichung, Fehlerstatus oder Zeitüberschreitung. Der Prüftreiber übermittelt Handshake-Belege über ADB. Spielbefehle und Spielzustand laufen über den echten Unreal-NetDriver. |
| GitHub-Release | `verify_public_cook.py` an den tatsächlichen ZIP- und APK-Dateien ausführen. Version und Build-Manifest mit dem Release-Tag verknüpfen. Anschließend `publish_paired_release.py` ohne `--publish` prüfen. Mit `--publish` Dateien in den Entwurf hochladen und die gemeldeten Digests vor der Freigabe vergleichen. | Die öffentliche Ausgabe enthält beide geprüften Spielpakete und ihre SHA-256-Prüfsummen. Abbruch bei fehlenden Dateien, abweichenden Hashes, falschem Tag-Commit oder unbekannten Paketinhalten. |

Gepaarte Windows- und Android-Releases verwenden dieselbe geprüfte Build-Kopie und geben das erwartete LAN-Profil vor.

## Vorliegende Nachweise für 0.6.2

| Auslieferungsdatei | SHA-256 |
| --- | --- |
| `PaxAeterna-0.6.2-Windows.zip` | `a0060825640a66ebecb1e2f0377d3ecc51647f4027de4cf51a0d3d72df33e2a9` |
| `PaxAeterna-0.6.2-Android.apk` | `ea9f94f93a901367bd28302b99476eb49abebacbdd0dff19fac4d8605c3167c4` |

Die Containerprüfung weist in beiden Ausgaben jeweils 477 Projektpakete, 13 Ersatzpakete und 173 Kenney-Audiopakete nach. Sie prüfte für Windows die PAK- und IoStore-Dateien im ZIP und für Android dieselben Containerarten in den eingebetteten ETC2-Spieldaten der APK. Ihre Hashes gehören zu den Dateien in der Tabelle. [Cook-Nachweis](<F:/PaxPublicBuilds/build-output-0.6.2/public-cook-final/PublicCookVerification.json>)

Komplementäre Startaufnahmen belegen den Windows-Titel mit Ozeanplanet und Orbitstation bei 1920×1080, das entwickelte taktische Windows-System mit drei Oberflächen-, einer Orbital- und einer Systemanlage bei 1280×720 sowie den Android-Start bei 1280×720 im Android-14-Emulator. Der Android-Lauf verwendete den nativen x86-64-Teil der APK mit erlaubtem Software-Rendering. [Windows-Titel](<F:/PaxPublicBuilds/build-output-0.6.2/public-title-recovered.json>), [Windows-System](<F:/PaxPublicBuilds/build-output-0.6.2/public-system-recovered.json>), [Android-Start](<E:/PaxPublicBuildCache/paired-apk-assembly/native-soft-start.png>)

Im selben Emulator gelang der Einstieg per Berührung über Hauptmenü und Rassenauswahl in die laufende Echtzeit-Kampagne. Nach einer kurzen Überlappung in den ersten Bildern waren alle drei Startziele lesbar. In diesem Software-Vulkan-Lauf zeigte die Galaxiekarte starke Kontraste und harte Farbstufen. Das Standard-Joystick-Overlay war sichtbar. [Hauptmenü](<E:/PaxPublicBuildCache/paired-apk-assembly/android-touch/01-title.png>), [Rassenauswahl](<E:/PaxPublicBuildCache/paired-apk-assembly/android-touch/02-new-game.png>), [Kampagnenstart](<E:/PaxPublicBuildCache/paired-apk-assembly/android-touch/03-campaign.png>) Im Flottenkommando wurde die Korvette per Berührung ausgewählt. Halten auf der Systemkarte erteilte den Anflug zu Sol 5. Das Spiel bestätigte den Auftrag für ein Schiff und zeigte „Anflug · Sol 5“. [Auswahl](<E:/PaxPublicBuildCache/paired-apk-assembly/android-touch/07-ship-selected.png>), [Anflug](<E:/PaxPublicBuildCache/paired-apk-assembly/android-touch/08-hold.png>) Anschließend meldete es „Position erreicht · Sol 5“. [Ankunft](<E:/PaxPublicBuildCache/paired-apk-assembly/android-touch/09-arrival.png>)

Der plattformübergreifende Test bestand mit dem gepaarten Windows-Shipping-Programm als Host und der signierten APK als Android-14-Gast. Der Crossplay-Bericht bindet den Lauf an den SHA-256 des Windows-Spielprogramms und den SHA-256 der APK. Host und Gast bestätigten Domainformat 6, Regelversion 2, PhysicalWorld 1, CombatFeedback 1 und Forschungstempo 1. Die Phasen belegen identische Momentaufnahmen beim Beitritt und nach der Pause, Besitzerbefehle, die Ablehnung von Fremdbefehlen ohne Zustandsänderung, Uhrsteuerung, Laden mit neuer Generation und die Pause des Hosts nach der Trennung. ADB übertrug Prüfdateien. Befehle und Momentaufnahmen liefen über den Unreal-NetDriver. [Crossplay-Übersicht](<E:/PaxPublicBuildCache/paired-apk-assembly/crossplay-windows-android/crossplay.json>), [Host-Ergebnis](<E:/PaxPublicBuildCache/paired-apk-assembly/crossplay-windows-android/Host.final.json>), [Client-Ergebnis](<E:/PaxPublicBuildCache/paired-apk-assembly/crossplay-windows-android/Client.final.json>)

Offen bleiben die Android-Abnahme auf einem nativen ARM64-Gerät mit Touch und Rückkehr aus dem Hintergrund sowie Crossplay über ein physisches WLAN.

## Veröffentlichung von 0.6.2

Am 25. November 2026 wurde das öffentliche Release mit Windows-ZIP, Android-APK und SHA-256-Datei freigegeben. Eine unabhängige Abfrage ohne Anmeldung bestätigte alle drei Dateien und deren Prüfsummen. Die in WhatsApp als Dokument zugestellte APK trägt denselben Dateinamen und stammt aus demselben geprüften Build-Artefakt. [GitHub-Release](https://github.com/chaotiKKK/pax-aeterna/releases/tag/v0.6.2) · [Veröffentlichungsnachweis](<F:/PaxPublicBuilds/build-output-0.6.2/GitHubReleaseVerification.json>)

## Ausgabe nach 0.6.9 mit Kommandoschiffen vorbereiten

Für die öffentliche Ausgabe mit den drei neuen Kommandoschiffen das Projekt mit `--include-command-ships` prüfen und anschließend mit derselben Option und `--apply` in einen frischen Ordner kopieren. Dieser Modus setzt `meshyRuntimeProfile` auf `command-ships-v1` und verlangt insgesamt 55 freigegebene Meshy-Laufzeitpakete. Er bindet für die Rümpfe 3008, 3043 und 3035 Originalauftrag, Textur-Task, GLB, Aufbereitung und Unreal-Pakete über ihre Prüfsummen zusammen. [Attribution der Kommandoschiffe](../../Assets/Generated/Meshy/20261127-command-ships/ATTRIBUTION.txt)

- Beide Plattformen aus derselben versiegelten Kopie kochen. Die Containerprüfung erwartet dasselbe Paketverzeichnis mit allen 55 Paketen für Windows und Android.
- Die Meshy-Attribution dieser drei Schiffe als `CREDITS-MESHY-COMMAND-SHIPS.txt` ins Windows-Archiv aufnehmen und in den Release-Notizen angeben. Die publizierten Metadaten müssen das Profil `command-ships-v1` und `commandShipAttributionSha256` aus dem versiegelten Manifest führen. `assetNotice` enthält den vollständigen Text der Attribution.
- Im gepaarten Paket die drei Kommandoschiffe in Werft und Karte laden. Zu den Laufzeitprüfungen gehören Titelstart, Geleitschutz und Einzelbefehle in der Kampagne. Die Release-Prüfung erwartet Nachweise für die tatsächlich veröffentlichten Dateien.

Die aktuellen Trockenläufe ergeben 1.213 Eingaben und 40 Meshy-Pakete für das Standardprofil sowie 1.232 Eingaben und 55 Meshy-Pakete mit Kommandoschiffen. Die gemeinsam enthaltenen 1.213 Dateieinträge wurden bytegleich geprüft. Der lokale Import und Unreal-Test belegen die drei neuen Modelle. Die vollständigen Cooks und Pakettests für eine neue Version stehen aus.

## Ausgabe mit neuen Werften und Gasförderung

`--include-facilities` übernimmt Kommandoschiffe, planetare und orbitale Werften (2106 und 2030) sowie den Gasriesen-Skimmer (2114). Der geprüfte Trockenlauf umfasst 1.251 Eingaben und 70 Meshy-Pakete. Die gemeinsamen 1.232 Einträge des Kommandoschiff-Profils haben dieselben Prüfsummen. Beide Cooks müssen alle 70 Pakete aus demselben Manifest nachweisen. [Trockenlauf](../../Saved/QualityUpgrade/facilities-20261127/public-stage-facilities.json)

Für `meshyRuntimeProfile` mit Wert `facilities-v1` kommt `facilityAttributionSha256` aus dem Manifest zu den Metadaten hinzu. Das Windows-ZIP enthält `CREDITS-MESHY-FACILITIES.txt` und `CREDITS-MESHY-COMMAND-SHIPS.txt` jeweils bytegleich zu den versiegelten Quellen. `assetNotice` und Release-Notizen führen beide Texte. [Attribution der Anlagen](../../Assets/Generated/Meshy/20261127-building-facilities/ATTRIBUTION.txt)
