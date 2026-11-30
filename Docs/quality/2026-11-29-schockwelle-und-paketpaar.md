# Schockwelle, Nebel-Navigation und gemeinsames Paketpaar

<!-- current-r5-start -->
## Abnahme 0.7.4 vom 29.11.2026 — maßgeblich R5

Als Beta/Vorabversion öffentlich und ohne Anmeldung nachgeprüft: [GitHub 0.7.4](https://github.com/chaotiKKK/pax-aeterna/releases/tag/v0.7.4). GitHub-Größen und vollständige SHA-256-Werte stimmen; je Binärdatei drei öffentliche Bytebereiche und die komplette Prüfsummenliste zurückgelesen.

- Windows-ZIP: 613.555.357 Bytes, SHA-256 `ceb33343663b487fb8d38cfef63cb7a7d30fbdee380f79e63a47addb9b3007d3`.
- Signierte Universal-APK ARM64/x64: 397.845.436 Bytes, SHA-256 `bfaac159bdd1e976aece604216f64e42733adaafcd4234760b2d0f2581cea44e`.
- Gemeinsame 1.388 versiegelte Eingaben unverändert; Manifest `ff0f07d4cfcc623668212741587dc9a6fa59e2cbd40acf7cb615b8f3f55e3b9f`.
- Isolierter GitHub-Metadatencommit und Tag `v0.7.4`: `ce23b0c3011d4df2f0ccf898f9e07edba6cc1b49`. Die Vorabversion ist ausdrücklich nicht als „latest stable“ markiert; der stabile Latest-Link kann weiter 0.7.3 liefern. Für dieses Paket den direkten 0.7.4-Link verwenden; bei einer Folgeversion diesen Metadatencommit als Basis berücksichtigen.
- Frischer Editor gebaut; 347 native Tests ohne Warnung, Fehler oder NotRun; portable 247/247, Release-CI 12/12.
- Tatsächliche Shipping-Pakete: Windows und Android je 490/490 Assets geladen, kein Fehler. Vollständige ZIP-/APK-CRC, Cook-Inventare, Version, Startkarte, GameMode und Ausschluss privater Einstellungen geprüft. 150 Meshy-Pakete und alle 19 Titel-/Kampagnen-VFX enthalten.
- Kampagnen-Crossplay exakt dieser EXE/APK mit Format 15 bestanden: Fog of War, Forschung, freie Reise, Reichweitentaktik, positiver Geleitschutz, individueller Rechtsklick-Bewegungsbefehl überschreibt Geleitschutz, Restore/Save/Load und Besitzgrenzen.
- Sector-Survival-Crossplay zweimal vollständig bestanden: zwei eigene Schiffe, 600-Tick-Welle, persönlicher positiver Einkauf, Bereitschaft und Folgewelle. Alle 19 geschützten Android-Dateien unverändert, App-ID 10216 erhalten, ADB-UID auf 2000 zurückgesetzt.
- Zwei frische vollständige Development-CPU-Replays mit Abstandhalten und Schildtaktik gewonnen; je 37 Befehle, Fog of War aktiv, Save/Load des Endzustands geprüft. Replay-Auswahlfeld 14 ist ein historischer Treiberselektor; tatsächlicher Start hat Fog-Profil 1 und aktuelles Kampagnenformat 15.
- Echter Windows-Maustest auf DISPLAY3: normaler Titel-/Menüstart, drei Basisrassen plus Eigenkreation ohne separaten Hüllenstil, einzelne Korvette am Marker gewählt, freier Rechtsklick-Kurs und tatsächliche Ankunft, Arche separat gewählt, Pause/Fortsetzen sowie Galaxie → System geprüft. Eigene Shipping-Testinstanz per Alt+F4 regulär beendet, PID 46900 danach abwesend. Auch die ursprüngliche Nutzer-Beta wurde vorher regulär geschlossen.
- R5-Gefechtsframe6 und Titelbild tatsächlich visuell geprüft: geschlossener ausblendender Ring, getrennte Trümmer, komplette NASA-ISS und Erde. Aufnahme mit dokumentierter kontrollierter Belichtung; früher Blitz weiter kräftig. Android-Titelaufnahme tatsächlich angesehen, keine reine schwarze Fläche.
- Je drei 30-Sekunden-Messungen: ruhiges System 232,11–233,98 FPS / Frame-P95 4,826–4,863 ms; Planetennähe 223,30–225,23 FPS / P95 5,042–5,129 ms. Vier Schiffe insgesamt, zwei im Fokus. Keine Messung großer aktiver Schlachten und kein kontrollierter Vorher-/Nachher-Leistungsgewinn behauptet.

Zusätzlich sichtbare vollständige Development-Zuschauerpartie rechts bestanden: 37 Befehle, 74 Perspektivwechsel, Spieler Victory, Gegner Defeat, Fog of War, terminaler Save/Load, angehaltene Endzeit und abgelehnter später Befehl. Automatische Autoritätsbefehle, keine manuell geklickte Gesamtpartie.

**Belege:** [Gesamtnachweis](<D:/PaxAeterna-0.7.4-20261129/Release-r5/FinalPackageVerification.json>), [Mausprobe](<D:/PaxAeterna-0.7.4-20261129/Release-r5/QA/LiveMouseVerification.json>), [Crossplay](<D:/PaxAeterna-0.7.4-20261129/Release-r5/QA/CampaignCrossplayFog/crossplay.json>), [Performance](<D:/PaxAeterna-0.7.4-20261129/Release-r5/QA/PerformanceOverview.json>). Pakete: `D:/PaxAeterna-0.7.4-20261129/Release-r5/release-files`.

**Offen:** Physische ARM64-/WLAN- und Zwei-Controller-Abnahme; vollständige künstlerische Matrix aller Ansichten/Paletten/Fenstergrößen; vollständige manuell geklickte CPU-Partie. Die Namensplakette eines Schiffs ist noch keine Auswahlfläche; der eigentliche Marker funktioniert. Die obere Auswahlzeile kann den vorigen Schiffsnamen behalten, der Inspektor ist korrekt. Beim automatischen Zuschauer-Perspektivwechsel war die Gefechtskamera zeitweise ungünstig gerahmt (u.a. `perspectives/stage-24-player.png`); der funktionale Replay-Erfolg ist keine visuelle Endabnahme dieses Kamerarückwegs. Das übergreifende UI-/Spielziel bleibt aktiv. Keine neuen Meshy-Credits in diesem Abschluss verbraucht. Kein WhatsApp-Versand.

**Eigentum:** Der sehr schmutzige C-Checkout wurde nicht bereinigt oder pauschal gestaged. Die GitHub-Publikation umfasst isoliert `release/v0.7.4.json` und das Paketpaar mit Prüfsummen; kein Commit des ganzen Arbeitsbaums. Ältere R2/R3/R4-Pakete sind verworfene Vorläufe. Die frühere rekursive C-Bereinigung wurde von Auto-Review abgelehnt und nicht erneut versucht.

## Historischer Arbeitsverlauf — folgende Statusangaben sind überholt

<!-- current-r5-end -->
## Maßgeblicher neuer Kandidat r5: belastbarer Koop-Testpilot

Die erneute R4-Abnahme bestand Gefechts-/Titelbilder und Kampagnen-Crossplay,
aber der vereinfachte Survival-Testpilot verlor erneut vor dem ersten Shop.
Ein Versuch mit GPU-host-Emulation führte zu einem Windows-Renderthread-Timeout
in `nvwgf2umx.dll`/D3D11. Dieser Backendversuch ist verworfen; der dedizierte AVD
läuft wieder fensterlos mit lavapipe. Alle 19 geschützten Dateien und UID 2000
blieben erhalten. Keine Treiber- oder Systemeinstellungen wurden geändert.

Ein unabhängiges C++-Modell extrahiert die tatsächliche native Pilotfunktion und
führt sie in der echten Survival-Domain aus. Erst die Abbildung des tatsächlichen
250-ms-Input-Timeouts reproduziert zwei Niederlagen in acht Timingfällen. Der
Testpilot verwendet jetzt die bereits in den portablen 24-Wellen-Tests enthaltene
Hazard-/Loot-Ausweichsteuerung. Danach bestehen dieselben acht sowie zwanzig
erweiterte Fälle mit 1 bis 30 Ticks Eingabeintervall und 0 bis 15 Ticks Snapshot-
Verzögerung bis zum unveränderten Shop bei Tick 600. Gegner, Lebenspunkte,
Eingabe-Timeout, normale Spielersteuerung und Spielregeln wurden nicht geändert.
Belege: `pilot-model-timeout-red.log`, `pilot-model-green.log`,
`pilot-model-lag-green.log`, `pilot-model-regression.json`.

Der Editor wurde neu gebaut; der frische vollständige native Lauf besteht mit
347 Success, 0 Warnungen, 0 Failed, 0 NotRun (`full-native-pilot-green/index.json`).
R5 ändert gegenüber r4 ausschließlich `PaxSectorSurvivalLanTest.cpp`.
Gemeinsames Manifest: `ff0f07d4cfcc623668212741587dc9a6fa59e2cbd40acf7cb615b8f3f55e3b9f`,
1388 Dateien. WindowsArchive-r5 / Release-r5 sind fertig; AndroidArchive-r5
läuft in Session 48901. Frische R5-Paketprüfungen einschließlich Survival,
Performance, Android-Asset-Audit, Mausprobe und GitHub-Veröffentlichung folgen.
R4-Belege werden nicht als Abnahme der geänderten R5-Pakete ausgegeben.

Die folgenden Abschnitte dokumentieren verworfene Vorläufe.

## Maßgeblicher neuer Kandidat r4: Windows-Grafikpfad

R3 enthält alle erforderlichen VFX, scheiterte aber bei einer tatsächlichen
Windows-Shipping-Aufnahme mit Exit 3. Der CrashContext zeigt eine Access Violation
bei Adresse 8 im Stack `dxilconv.dll` / `D3D12Core`. Ein neuer Lauf derselben EXE
und Paketinhalte mit ausschließlich `-d3d11` als Rendering-Variation besteht:
`valid=true`, `combatValid=true`, acht Frames, ein Abschuss, eine aktive Explosion.
Frame3 wurde tatsächlich angesehen; der Ring ist geschlossen und Trümmer sind
sichtbar. Das ist ein gezielter A/B-Nachweis, keine pauschale Treiberdiagnose.

Microsoft beschreibt den DXBC-zu-DXIL-Konvertierungspfad hier:
[D3D12 Shader Cache](https://github.com/microsoft/DirectX-Specs/blob/master/d3d/ShaderCache.md).
Die Zuordnung des hiesigen Absturzes zu diesem Pfad ist durch den Crash-Stack
gestützt; eine allgemeine Aussage über andere Rechner oder Treiberversionen folgt
daraus nicht. Es wurden keine Treiber oder Systemeinstellungen geändert.

`Config/DefaultEngine.ini` legt DX11 jetzt ausdrücklich als Windows-Standard fest.
Gegenüber r3 wurde ausschließlich diese Konfiguration geändert; alle 1388
Dateinamen und die übrigen Hashes bleiben gleich. Neues gemeinsames Manifest:
`2b364342d419bc20e45c7afc448bc865e5539dfe57ca93c5b9104cf213db4ff8`.
Snapshot `Inputs-r4`, gemeinsame private Build-Kopie bleibt dieselbe.
WindowsArchive-r4 und Release-r4 sind fertig. AndroidArchive-r4 läuft in Session
59605. `Validate-Package-Pair-R4.ps1` ist vorbereitet und prüft nach Abschluss
zuerst die tatsächlichen Gefechts-/Titelbilder ohne erzwungenen RHI-Flag.
Android-Asset-Audit und Engine-CPU-Fog-Wiederholungen stehen ebenfalls noch aus.

Die folgenden r3/r2-Abschnitte sind historische Vorläufe.

## Maßgeblicher neuer Kandidat r3

Die tatsächliche Shipping-Gefechtsaufnahme fand einen öffentlichen Paketfehler:
Die bisherige Asset-Liste enthielt den Titeleffekt, aber nicht die vollständigen
Kampagnen-Niagara-Systeme. Der Editor-Nachweis durfte diese Lücke nicht verdecken.
WindowsArchive-r2 und AndroidArchive bleiben als verworfener Vorlauf erhalten.

Das neue ausdrückliche Profil `campaign-and-title-v1` umfasst die vollständigen
19 Titel-/Kampagnen-VFX-Pakete. Genau 13 neue Dateien ergänzen die bisherigen
1375 bytegleichen Eingaben. 150 Meshy-Pakete und alle bisherigen Ausschlüsse
bleiben erhalten. Die ursprünglichen Titelprofile bleiben unverändert gültig.
Drei neue Prüfungen wurden zunächst rot ausgeführt; danach 247 portable Tests
grün. Der native Metadaten-/Abhängigkeitsscan bestätigt für alle 13 Ergänzungen
die Projekt-Rezeptmarkierung und ausschließlich zugelassene Paketabhängigkeiten.
Autor: `Tools/unreal/Import/pax_campaign_niagara.py`; keine neuen Provider-Ausgaben.

Neues Manifest: `6d327b61f0e2e95ca577f1a457a9ec192fad1cf7b4d6592a825256838da771a6`.
Snapshot `D:/PaxAeterna-0.7.4-20261129/Inputs-r3`, private gemeinsame Build-Kopie
`D:/PaxAeterna-Paired-0.7.4-20261129`. Runner `Rebuild-Public-Pair-R3.ps1`,
Session 65131. WindowsArchive-r3 und das ZIP unter Release-r3 sind fertig;
AndroidArchive-r3 läuft. Alle r3-Laufzeitprüfungen stehen danach noch aus.

Der erste native Development-CPU-Replay gewann bei Tick 3728 nach 37 Befehlen,
aber sein historischer Tabellenhash passte nicht mehr zum aktuellen Start.
Ein separater MSVC-C++-Replay derselben echten Domain-Commands liefert unabhängig
denselben aktuellen KeepRange-Hash wie der Engine-Lauf sowie den Shield-Hash:
`12176868452957503790` / `13552253079209200375`.
Neue zusätzliche Fog-Fixtures verwenden diese Goldens bei identischen Befehlen;
die historischen Fixtures wurden nicht geändert. Die Replay-Auswahl 14 bezeichnet
den vorhandenen Dev-Treiber; der tatsächliche Menüstart hat Fog-Profil 1.
Die erneuten vollständigen Engine-Nachweise einschließlich Save/Load sind offen.

Survival-Tooling verlangt für 0.7.4 exakt Regelrevision 4, für ältere Releases
weiterhin exakt 2. Der r2-LAN-Vorlauf umfasst einen besiegten Botlauf und zwei
native Erfolge, davon einen mit nachfolgendem ADB-Dateiabfragefehler. Keiner wird
als vollständiger grüner Release-Beleg ausgegeben. Die separate Nachprüfung der
19 geschützten Dateien bestätigt unveränderte Inhalte und Metadaten. R3 benötigt
einen vollständigen frischen Ablauf samt unveränderter Daten und UID-Rücksetzung.

Die folgenden Abschnitte dokumentieren den historischen r2-Vorlauf.

## Aktueller Kandidat r2

Der erste Windows-Cook war technisch erfolgreich, veränderte aber die versiegelte
`Config/DefaultEngine.ini`: Das standardmäßig aktivierte Unreal-Plugin
AndroidFileServer erzeugt in `PostInitProperties` einen Token und speichert ihn
auch bei `bEnablePlugin=False`. Die Android-Vorprüfung hat diese Abweichung
erkannt, bevor sie Signierdaten angelegt oder einen Android-Build gestartet hat.
`WindowsArchive` ist deshalb ein **verworfener lokaler Kandidat**.

Der öffentliche Descriptor deaktiviert das Entwicklungs-Plugin nun ausdrücklich;
Gameplay-Plugins bleiben erhalten, die lokale Rodin-Editor-Bridge bleibt im
kanonischen Projekt installiert. Zwei neue Descriptor-Tests wurden rot
ausgeführt; danach besteht die vollständige portable Suite mit **242 Tests**.
Die zwölf Crossplay-/Release-Prüfungen bestehen ebenfalls.

Der neue gemeinsame Eingang liegt unter
`D:/PaxAeterna-0.7.4-20261129/Inputs-r2`. Manifest-SHA-256:
`df17b0dcafca9217d9ac398112a0b890ab2a381ef37dcc45f3edc562dd86b837`.
Die versiegelte Dateiliste umfasst weiterhin 1375 Einträge. Nur der öffentliche
Projekt-Descriptor wurde gegenüber dem ersten Siegel geändert. Die automatisch
veränderte Build-Konfiguration wurde aus dem geprüften Eingang wiederhergestellt.
Die vorhandene private Build-Kopie unter
`D:/PaxAeterna-Paired-0.7.4-20261129` wurde kontrolliert auf dieses neue Siegel
aktualisiert; beide Manifeste und die Änderungsliste bleiben erhalten.

Der native Editor-Start mit dem korrigierten Descriptor lässt alle 1375 Dateien
unverändert. Beleg: `config-stability-green.json`. Der erneute Windows-Cook
meldet 0 Fehler und 0 Warnungen. Das Shipping-Paket ist unter
`D:/PaxAeterna-0.7.4-20261129/WindowsArchive-r2` vollständig abgeschlossen;
die anschließende Hashprüfung bestätigt alle 1375 Eingaben unverändert.
Das vollständig geprüfte ZIP liegt unter
`D:/PaxAeterna-0.7.4-20261129/Release/release-files/PaxAeterna-0.7.4-Windows.zip`.
ZIP-SHA-256: `4fd084c4de7ed2dfff30af211776951cc703a712822c5529f369ac4dfed4cd40`.
Shipping-EXE-SHA-256:
`a4f9fd0e97def593ddb61a79ead4d81cb526293e104dcc1f63b34ad46c892ac5`.
Archivbericht: `D:/PaxAeterna-0.7.4-20261129/Release/WindowsArchiveVerification.json`.
Die Android-Distribution ist am 29.11. um 11:59 Uhr mit demselben r2-Siegel
erfolgreich abgeschlossen. ARM64 und x64 sind enthalten, alle 1375 Eingaben
danach unverändert. APK-SHA-256:
`18ec045ef3c84caf94bf7b7a0b7be173f0975d7e3cd223e89529c84caf166536`.
Das Zertifikat stimmt mit 0.7.3 überein. Beleg: `AndroidBuild.json` im Arbeitsordner.

Abgeschlossene Android-Exec-Session: 82797. Öffentlicher Runnerlog:
`D:/PaxAeterna-Work/Shockwave-20261129/android-distribution-r2-runner.log`.
Privater nativer Buildlog (kann Signierparameter enthalten, nicht ausgeben oder
veröffentlichen):
`D:/PaxAeterna-Paired-0.7.4-20261129/Saved/AndroidSigning/71127474723542fdb24f12cd43ce4899/console.log`.
Die echte Paketprüfung läuft in Exec-Session 78815 mit
`Validate-Package-Pair.ps1`. Cook-Inhalte, bereinigte Konfiguration beider
Archive und der native Windows-Asset-Audit sind bestanden. CPU-Kampagnen,
Crossplay, Benchmarks, finale Bild-/Mausabnahme und Veröffentlichung sind offen.
Fortschritt: `D:/PaxAeterna-0.7.4-20261129/Release/QA/qa-progress.jsonl`.
Der dedizierte Emulator wurde mit seinem bestehenden Datenstand wieder gestartet.
Sein AVD liegt unter `C:/PaxBuilds/AndroidAVD`; zum Start nur für den eigenen
Prozess `ANDROID_AVD_HOME` darauf setzen. Keine globalen Einstellungen ändern.

Die nachfolgenden Angaben zum ersten Build-Eingang dokumentieren den Vorlauf.

## Paket-QA: korrigierter Ablauf

Der vorbereitete QA-Runner enthielt einen ungeeigneten Schritt: Die automatische
CPU-Kampagnenwiedergabe ist per `PLATFORM_WINDOWS && !UE_BUILD_SHIPPING` aus
Shipping ausgeschlossen. Der aufgerufene Shipping-Prozess erzeugte deshalb
keinen Partienachweis. Ein reguläres Beendigungssignal für diesen ausschließlich
eigenen fensterlosen Test blieb wirkungslos; nur dieser Testprozess wurde danach
gestoppt. Das betrifft nicht die zuvor regulär geschlossene Nutzer-Beta.
`unsupported-shipping-replay.json` dokumentiert den Fehlversuch. Er zählt weder
als bestandene CPU-Partie noch als Spielfehler.

Der fortgesetzte Runner ist `Validate-Package-Pair-Continue.ps1`, Session 96548.
Der tatsächliche Format-15-Kampagnen-Crossplay-Lauf mit exakt den Release-Dateien
hat bestanden, einschließlich positiver Geleitschutz-/Einzelschiffbefehle und
Speichern/Laden. Survival und Performance laufen im selben Paketpaar weiter.
CPU-Wiedergaben müssen mit dem dafür kompilierten Entwicklungsbuild geprüft
und ausdrücklich von der manuellen Shipping-Eingabeabnahme getrennt werden.
Zusätzlich ist ein echter Android-Shipping-Asset-Audit für alle 490 Assets
vorbereitet (`audit-android-package.py`), noch nicht ausgeführt.

## Geprüfter Entwicklungsstand

Die an den Nutzer übergebene Beta wurde auf dessen ausdrücklichen Auftrag
regulär über das Spielfenster beendet. Der frühere Prozess 42272 ist beendet;
sein Log bestätigt den regulären Engine-Shutdown. Das Beta2-ZIP ist unverändert.

Die Druckwelle liegt vollständig innerhalb ihrer Sprite-Fläche: UV-Radius 0,40,
Halbbreite 0,035, Gain 1,6. Die Weltskalierung kompensiert den kleineren UV-Radius
mit 1,25. Druck- und Schildringe besitzen RGB und einen eigenen Fade-Kanal pro
Instanz. Die Sichtbarkeit sinkt quadratisch, wird beim Verwerfen auf null gesetzt
und bei Wiederverwendung zurückgesetzt. Gleichzeitige Schildringe behalten ihre
eigene Waffenfarbe; ein späterer Treffer färbt frühere Ringe nicht mehr um.

Die neuen nativen Tests waren vor der Änderung rot. Nach dem Authoring des
gesicherten Material-UAssets und dem Kompilieren der Laufzeit bestehen die
14 gezielten Ring-, Feedback- und Trümmerprüfungen ohne Warnung.

Vier echte Gefechtsserien bei 700, 6000, 12000 und 45000 cm sind technisch gültig.
Jeweils acht Frames mit einem tatsächlichen Abschuss wurden aufgezeichnet.
Geprüfte Bilder zeigen einen geschlossenen Ring ohne quadratische Kanten und
eine deutlich schwächere, ausblendende Front. Die Bruchstücke werden nach dem
anfänglichen Blitz sichtbar. Der zentrale Explosionsblitz bleibt kräftig; diese
Abnahme betrifft die Ringkorrektur, nicht eine umfassende optische Abnahme des
gesamten Spiels. Einzelne geprüfte Bilder und ihre Grenzen sind in
`shockwave-visual-review.json` festgehalten.

## Im Gesamtlauf gefundene Regressionen

Der erste vollständige native Lauf ergab 341 Erfolge und sechs Fehler:

- Das ausdrücklich auf Speicherformat 12 gerichtete Report-Fixture erhielt durch
  den neuen Standard unabsichtlich Format 15. Es setzt jetzt das historische
  Fog-Profil 0 ausdrücklich; die Format-12-Assertions bleiben erhalten.
- Sternisolation und planetare Angriffsvisualisierung stellten Schiffe direkt in
  ein fremdes System, führten aber dessen Entdeckung nicht aus. Ein realer
  Simulationstick erzeugt jetzt die benötigte Entdeckung; die bisherigen
  Raycast-, Orbit-, Oberflächen- und Wiederaufnahme-Assertions bleiben erhalten.
- Die Bergungsprüfung öffnete ein unbekanntes System wie einen bereits
  erkundeten Fundort. Eine tatsächliche Hin- und Rückreise über die Kampagnen-
  Commands erzeugt jetzt diesen Ausgangszustand. Alle bisherigen Prüfungen für
  fehlendes Schiff, Ankunft, Forschungswahl und veraltete Klicks bleiben bestehen.
- Ein echter Navigationsfehler blieb dadurch sichtbar: Bei einem unerforschten
  Radarziel konnte die lokale Ansicht des vorherigen Systems bestehen bleiben.
  `FocusSelectedSystem` verlässt nun die alte Systemansicht und richtet die
  Galaxiekamera auf die unbekannte Koordinate. Der verstärkte Radar-Test prüft
  diesen Fall und danach den direkten Wechsel in das erkundete Heimatsystem.

Der erneute native Gesamtlauf besteht mit **347 Success, 0 Warnungen, 0 Failed,
0 NotRun**. Die vollständige portable Werkzeugsuite besteht mit **240 Tests**.

Der Crossplay-Prüfer besaß außerdem nur das historische Kampagnenprofil 14.
Er unterscheidet jetzt ausdrücklich Format 14 und das neue Fog-of-War-Format 15
(`--fog-of-war-campaign`). Für Releases ab 0.7.4 verlangen beide Kampagnen-
Publikationsprüfungen genau Format 15 einschließlich aller bestehenden positiven
Geleitschutz-, Einzelbewegungs-, Bergungs-, KeepRange- und Speicher-/Ladebelege.
Die bisherigen Format-14-Prüfungen für ältere Releases bleiben erhalten. Drei
neue Tests wurden rot ausgeführt; der CI-Python-Lauf besteht danach mit 12 Tests.
Die Werkzeuge gehören nicht zu den 1375 versiegelten Build-Dateien; der gemeinsame
Paketstand bleibt dadurch unverändert. Dies ist noch kein tatsächlicher LAN-Lauf.

## Gemeinsame Pakete: laufender Bau

Der angewendete öffentliche Build-Stand liegt unter
`D:/PaxAeterna-Paired-0.7.4-20261129` und umfasst 1375 versiegelte Dateien,
150 Meshy-Laufzeitpakete und das zusätzliche Trümmerprofil. Alle 1375 Dateien
wurden nach dem Kopieren erneut gehasht. SHA-256 des gemeinsamen Manifests:
`3727680e81811756acf3026de2289749682b8dacce9afb268d5e0ad61b635092`.

Der öffentliche Editor-Build mit anschließendem Windows-Shipping-Paket läuft.
Ausgabe: `D:/PaxAeterna-0.7.4-20261129/WindowsArchive`.
Android ist noch nicht gebaut. Der vorhandene geschützte Signierschlüssel ist
verfügbar und besitzt dasselbe Zertifikat wie 0.7.3. Seine privaten Werte gehören
ausschließlich in die private Build-Umgebung, nicht in das Manifest oder Pakete.

ADB erkennt ausschließlich den dedizierten, fensterlosen x64-Emulator
`pax-aeterna-crossplay-api36` auf Port 5576. Ein physisches ARM64-Gerät ist nicht
vorhanden. Sichtbare Windows-Tests bleiben auf DISPLAY3 bei (1920,101).

## Aktuelle Nachweise

Verzeichnis: `D:/PaxAeterna-Work/Shockwave-20261129/`.

- `native-red/index.json`, `isolation-red/index.json`, `native-green/index.json`
- `material-backup.json`, `material-author.log`, `editor-build-green.log`
- `battle-700.json`, `battle-6000.json`, `battle-12000.json`, `battle-45000.json`
- `shockwave-visual-review.json`
- `full-native/index.json`: der erste, absichtlich nicht als grün gemeldete Gesamtlauf
- `fog-fixture-red/index.json`: fünf reparierte Fixtures, ein verbleibender Navigationsfehler
- `fog-navigation-build.log`, `full-native-green/index.json`: 347/347 ohne Warnung
- `portable-full.log`: 240 Tests
- `crossplay-format-red.log`, `crossplay-format-green.log`: neuer Format-15-Prüfpfad
- `paired-inputs-applied.json`, `paired-stage-integrity.json`, `signer-preflight.json`
- `public-editor-build.log`: aktuell laufender öffentlicher Editor-Build

Keine neuen kostenpflichtigen Meshy-Aufträge. Kein Commit, Push oder neuer
öffentlicher Release. Windows-ZIP, signierte APK, Laufzeitprüfungen, Crossplay und
Performance dieses Kandidaten sind noch abzuschließen.
