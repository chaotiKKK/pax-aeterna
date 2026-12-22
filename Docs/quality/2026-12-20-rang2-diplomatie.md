# Rang 2: Diplomatie als Entscheidung

## Ergebnis

- Der Reich-Bildschirm hat eine eigene Diplomatie-Karte als erste Karte der
  Aktionsspalte. Sie zeigt Beziehungswert, Stufe, Balken, letzte Änderung mit
  Delta und Grund, die festen Regeln und sechs Aktionen.
- Jedes Reich hat einen Beziehungswert von 0 bis 100 (Start 20). Jede
  Änderung speichert Delta, Grund und Tick; die Chronik nennt Reich, Wert,
  Stufe, Delta und Grund.
- Ein KI-Reich antwortet nach festen Regeln: Wert ≥ Schwelle heißt Annahme
  (Stufe + Annahme-Delta), sonst Ablehnung (−4 ohne Stufenwechsel). Ein
  menschliches Reich lässt das Angebot offen; es wird mit 8013 angenommen.
- Das Speicherformat 20 sichert Wert, Delta, Grund und Änderungstick. Partien
  mit Standardwerten behalten ihre bisherige Formatversion.
- Prüfung: drei neue Tests, gezielte Läufe und vier Captures mit Sichtprüfung.
  Die Sichtprüfung fand zwei Layoutfehler (Karte bei Chronik-Einträgen
  zusammengedrückt; zu lange Knopftexte in der Kompaktansicht bei großer
  Schrift). Beide sind behoben und nachgeprüft.

## Regeln

### Beziehungswert und Stufen

| Stufe | Schwelle | Annahme-Delta | Ablehnungsgrund |
| --- | --- | --- | --- |
| Krieg (0) | – | – | – |
| Kontakt (1) | 20 | +8 | `ContactDeclined` |
| Handelsvertrag (2) | 35 | +12 | `TradeDeclined` |
| Bündnis (3) | 55 | +15 | `AllianceDeclined` |
| Föderation (4) | 75 | +18 | `FederationDeclined` |

- `DiplomacyThresholdFor(Stufe)` liefert die Schwelle, `DiplomacyStartValue`
  ist 20, `DiplomacyMaxValue` ist 100.
- **Vertragskette:** Man kann nur die nächste Stufe anbieten. Eine bereits
  bestehende Stufe ist gesperrt.
- **Aktionen:** 8009 Kontakt, 8010 Handelsvertrag, 8011 Bündnis, 8012
  Föderation, 8021 Geschenk senden, 8014 Krieg erklären, 8016 Rohstoffhandel,
  8015 Technologieteilung, 8013 offenes Angebot annehmen.
- **Geschenk (8021):** +12, kostet 25 Einfluss, Abklingzeit 240 Ticks (24 s).
  Bei Wert 100 gesperrt.
- **Rohstoffhandel (8016):** +2 (`TradeDeal`). **Technologieteilung (8015):**
  +2 (`TechShare`).
- **Ablehnung:** −4, Untergrenze 0. Gespeichert wird das tatsächliche Delta;
  ein Schritt, der bei 0 landet, speichert 0.
- **Krieg (8014):** −30, setzt die Stufe auf Krieg.
- **KI-Antwort** (Ziel `bAI`): `Wert >= DiplomacyThresholdFor(Angebot)` →
  Stufe wird gesetzt, Annahme-Delta und Grund `ContactAccepted` bis
  `FederationAccepted`. Sonst Ablehnung: −4, kein Stufenwechsel, Grund
  `…Declined`. Eine KI speichert kein offenes Angebot.
- **Menschliches Reich** (`bAI = false`): Das Angebot wird offen gespeichert
  (`PendingFromEmpireId`, `PendingLevel`, `OfferExpiresTick = Tick + 1200`).
  Die Annahme mit 8013 setzt die Stufe und bucht das Annahme-Delta der Stufe
  (`OfferAccepted`). Läuft das Angebot ab, löscht die Simulation es.
- **Forschung:** Die Gates `soz_diplomatie_1..5` bleiben. Ohne Forschung sind
  die Angebote gesperrt; die Karte nennt zuerst die fehlende Forschung
  („Benötigt Forschung: …“), danach den Spielregel-Grund.
- **Format 20:** Wird nur geschrieben, wenn eine Beziehung vom Standard
  abweicht. Die Validierung lehnt Werte außerhalb 0–100, unbekannte Gründe,
  einen Änderungstick in der Zukunft und ungültige Angebotsfelder ab.

## Anzeige

- **Diplomatie-Karte** (`DiplomacyCard`, `PaxCampaignDiplomacy.h/.cpp`):
  Überschrift, „Reich · Beziehung: X / 100 · Stufe“, Balken (Wert / 100),
  „Letzte Änderung: ±D · Grund“ (grün bei Gewinn, korall bei Verlust, grau
  ohne Änderung), Regelzeile „Feste Regeln: Kontakt ab 20, Handelsvertrag ab
  35, Bündnis ab 55, Föderation ab 75. Ablehnung -4, Krieg -30.“ und sechs
  Aktionsknöpfe mit sichtbarem Sperrgrund.
- **Raster:** Am Desktop 2 × 3 nebeneinander in einem 820 px breiten Feld. In
  der Kompaktansicht stehen die sechs Aktionen in einer Spalte, damit die
  Beschriftungen auch bei Textstufe 1 und 2 nicht abgeschnitten werden.
- **Offenes Angebot:** Die Karte zeigt Zeile „Offenes Angebot von … · läuft in
  N s ab.“ und den Knopf „Angebot annehmen“.
- **Chronik:** Ein Eintrag `DiplomacyChanged` je Änderung; der Detailtext nennt
  Reich, Wert, Stufe, Delta und Grund.
- **Aktualisierung im Spiel:** Der Workspace-Schlüssel des Reich-Bildschirms
  enthält jetzt die Beziehungen (Stufe, Wert, Angebot, Änderungstick). Nach
  einer Diplomatie-Aktion baut der nächste Aktualisierungstick (≤ 0,6 s) Karte
  und Chronik neu auf, statt nur die Knopf-Sperren zu prüfen.
- **Seitenlayout:** Die Reich-Übersicht scrollt auf allen Größen als eine
  Seite (`EmpireScroll`). Am Desktop hat die Spaltenzeile eine feste Höhe von
  420 px (`Columns(Parent, Height)`), damit die Diplomatie-Karte innerhalb der
  Aktionsspalte ganz sichtbar bleibt. Die Chronik beginnt direkt darunter und
  ist über den Seiten-Scroll erreichbar.

## Tests

- Neue Tests in `PaxTests/PaxCampaignDiplomacyTests.cpp`:
  - `Pax.Campaign.Rules.Diplomacy`: Startwert, Schwellen, Regelzeile,
    Forschungs-Gates, Vertragskette, Annahme (Kontakt +8), Ablehnung (−4),
    Geschenk (+12, 25 Einfluss, Abklingzeit, Sperre bei 100), Handelsvertrag
    (+12), Rohstoffhandel (+2), Krieg (−30), Untergrenze 0 mit echtem Delta,
    Hotseat-Angebot mit Annahme über 8013, Texte auf Deutsch und Englisch.
  - `Pax.Campaign.Rules.DiplomacyCodec`: Format 20 bei geänderter Beziehung,
    Roundtrip aller Felder und gleicher State-Hash, altes Format bei
    Standardwerten, Validierung.
  - `Pax.Campaign.UI.DiplomacyCard`: Karte und Startwerte, Klick auf Kontakt
    (+8, grün), Klick auf Handelsvertrag unter 35 (Ablehnung, korall, „nötig
    35“), Geschenk, Handelsvertrag ab 36. Der letzte Klick prüft den echten
    Aktualisierungspfad: zwölf Ticks rufen `NativeTick` auf, ohne `Refresh()`
    von Hand. Danach prüft der Test Chronik-Detail und Layout (Seiten-Scroll
    vorhanden, Karte passt in die feste Zeile).
- Zwischenläufe: `Rang2-Pointer` (7/7, vor dem Layout-Fix) und `Rang2-Layout`
  (12/14: neue Layout-Prüfung und Kompakt-Beschriftungen schlugen fehl),
  `Rang2-Layout2` (13/14: Kompakt-Raster behoben, Kartenhöhe 380 px gemessen),
  `Rang2-Layout4` (14/14 nach der Erhöhung der Zeile auf 420 px).
  `Rang2-Layout4` enthält Regeln, Codec, Diplomatie-Karte, Wirtschafts-
  Übersicht, Layout-Matrix, Kompakt-Tests, Pointer-Tests für Freihafen und
  Grenzsektor, InstrumentLayout und die UiMotion-Tests.
- Volle Suite `Rang2-Full2/index.json` (aktueller Build): **467 Tests, 0
  Fehler, 0 nicht ausgeführt** (Kopfzeile: 459 erfolgreich, 8 mit Warnungen).
- Erster Volllauf `Rang2-Full/index.json`: 464 erfolgreich, 1 mit Warnung,
  1 Fehlschlag in `Pax.Campaign.UI.BriefingAndChronicle` („The Lagebericht
  offers a colony chance action“). Der Test war allein und in Teilmengen grün.
  Parallel änderten eine andere Sitzung `PaxCampaignBriefing.cpp`,
  `PaxTacticalHudWidget.cpp` und die Briefing-Tests (nicht Teil dieses Rangs);
  der zweite Volllauf auf dem neuen Build ist grün.
- `Editor-Rang2.log`: `Result: Succeeded` (UE 5.8, Win64 Development).

## Sichtprüfung

Captures in `Rang2-Diplomacy-Captures/` (Theme 0, Skript
`Development/Tools/ci/capture_presentation.ps1`, Erweiterung um
`-DiplomacySteps`):

| Datei | Ansicht | JSON-Nachweis |
| --- | --- | --- |
| `Empire-Diplomacy-Start-1920.png` | Reich, Start | `diplomacyValueText` „Organisch gewachsen · Beziehung: 20 / 100 · Krieg“, „Noch keine diplomatische Änderung.“, `relationValue=20`, `relationDelta=0`, `relationReason=0` |
| `Empire-Diplomacy-Trade-1920.png` | Reich, Handel angenommen | „52 / 100 · Handelsvertrag“, „Letzte Änderung: +12 · Handelsvertrag angenommen“ (grün), `relationLevel=2`, `relationValue=52`, `relationDelta=12`, `relationReason=2` |
| `Empire-Diplomacy-Decline-1920.png` | Reich, Bündnis abgelehnt | „48 / 100 · Handelsvertrag“, „Letzte Änderung: -4 · Bündnis abgelehnt (nötig 55)“ (korall), `relationLevel=2`, `relationValue=48`, `relationDelta=-4`, `relationReason=7` |
| `Empire-Diplomacy-Contact-960.png` | Reich kompakt, Kontakt angenommen | „28 / 100 · Kontakt“, „Letzte Änderung: +8 · Kontakt angenommen“ (grün), `relationLevel=1`, `relationValue=28`, `relationDelta=8`, `relationReason=1` |

- Alle vier Läufe: `valid=true`, `captureGuard.valid=true`,
  `diplomacyCardVisible=true`, keine schwarzen Bilder.
- Sichtprüfung mit Bildbetrachtung: Karte, Balken, Delta-Farbe, Regelzeile,
  Raster und Sperrgründe passen in 1920 × 1080 und 960 × 540. In der
  Kompaktansicht liegt die Karte unter der Wirtschaft und ist über den
  Seiten-Scroll erreichbar.
- **Gefunden und behoben (Fixture):** `FParse::Value` für `FString` trennt am
  Komma. `-PaxCaptureDiplomacy=8009,8021,8010` lief daher nur mit Schritt
  8009. Der Aufruf in `PaxPresentationCapture.cpp` übergibt jetzt
  `bShouldStopOnSeparator = false`; die Captures zeigen alle drei Schritte.
- **Gefunden und behoben (Layout, Desktop):** Sobald die Chronik Einträge
  hatte, wuchs der Chronik-Block und die Zeile `Ziele | Diplomatie` schrumpfte
  als Fill-Slot auf etwa 20 px; die Karte war abgeschnitten oder unsichtbar.
  Jetzt scrollt die Übersicht als Seite, und die Zeile hat am Desktop eine
  feste Höhe von 420 px. In Start, Handel und Ablehnung ist die Karte ganz
  sichtbar, darunter folgt die Überschrift „Chronik“.
- **Gefunden und behoben (Layout, Kompakt):** `Pax.Campaign.UI.LayoutMatrix`
  meldete bei 960 × 540 und 1280 × 720 mit Textstufe 1 und 2 abgeschnittene
  Knopftexte („Handelsvertrag anbieten (ab 35)“, „Geschenk senden …“, auch
  englisch). In der Kompaktansicht stehen die sechs Aktionen jetzt untereinander
  in einer Spalte; die Layout-Matrix läuft danach ohne Fehler durch.

## Audit und Nachbesserungen

Der unabhängige Audit des Rangs 2 wertete: Spec 7/10, Design 5/10,
Correctness 6/10, Quality 6/10. Die fünf wichtigsten Lücken und ihr Stand:

1. **Geschenk-Label „Credits“ statt „Einfluss“** (Karte, Katalogtext, Englisch).
   Behoben: Karte (`PaxEmpireScreen.cpp`), Katalogtext
   (`FPaxCampaignAbilities.cpp`) und EN-Wörterbuch (`PaxUiTheme.cpp`) nennen
   jetzt Einfluss. Der UI-Test prüft Knopftext (DE), Übersetzung (EN) und
   Katalogtext gegen „Einfluss“ und gegen „Credits“.
2. **Kartenknöpfe waren nur beim Seitenaufbau live.** Die Zeilen hingen am
   allgemeinen Fähigkeitswähler statt am festen Rivalenziel; Sperrgrund und
   Hinweiszeile blieben bis zum Neuaufbau stehen. Behoben: `FWorkspaceGate`
   kennt `bFixedTarget` und `bHintWhenLocked`. Jede Kartenzeile bindet an das
   feste Ziel `X = Rivale` und an eine benannte Hinweiszeile
   (`DiplomacyHint<Id>`). Der Live-Refresh setzt Sperre, Hinweis, Sichtbarkeit
   (sichtbar bei Sperre, eingeklappt bei Freiheit) und Knopffarbe neu, ohne
   die Karte neu zu bauen; die Hinweiszeile nennt weiter zuerst die fehlende
   Forschung. Test: Abkühlzeit endet, Einfluss fehlt, Einfluss kehrt zurück,
   Ziel bleibt `Aux = 1`.
3. **Countdown des offenen Angebots blieb stehen.** Behoben: Member
   `DiplomacyPendingText` in `PaxAppShellWidget.h`; `RefreshDiplomacyCountdown`
   aktualisiert die Zeile bei jedem Live-Refresh (etwa alle 0,5 s, solange die
   Partie läuft). `OfferExpiresTick` bleibt bewusst außerhalb des
   Workspace-Schlüssels. Test: offenes Angebot zeigt 60 s, nach 150 Ticks 45 s
   ohne Neuaufbau.
4. **Capture-Prüfung war zu schwach** (prüfte nur `relationReason > 0`).
   Behoben: `capture_presentation.ps1` leitet aus `-DiplomacySteps` den
   erwarteten Endstand ab (Stufe, Wert, Delta, Grund) und vergleicht ihn mit
   `relationLevel`, `relationValue`, `relationDelta`, `relationReason`, dem
   Anzeigewert (`… / 100`) und dem vorzeichenbehafteten Delta im Delta-Text.
   Ein unbekannter oder unzulässiger Schritt bricht die Prüfung ab.
5. **Audit-Abschnitt im Bericht fehlte.** Behoben: dieser Abschnitt.

Offene Audit-Punkte, die nicht Teil dieses Auftrags sind:

- Ein Bündnis und eine Föderation haben keine eigene Spielwirkung; modelliert
  sind nur Beziehungswert, Schwelle und Vertragsstufe.
- Die Karte zeigt nur das erste fremde Reich.
- Es gibt keine von einem Menschen gespielte Partie bis zur Föderation
  (siehe Grenzen der Annahme).

## Grenzen der Annahme

- Keine von einem Menschen gespielte Partie mit Diplomatie-Aktionen bis zum
  Bündnis oder zur Föderation. Die Annahme stützt sich auf Regel-, Codec- und
  UI-Tests, den Hotseat-Pfad für offene Angebote und die vier Captures.
- Die Föderation (+18, Schwelle 75) ist durch Regeltests und die Karte belegt,
  nicht durch eine eigene Capture.
- Die KI-Antwort ist für das gegnerische Reich mit `bAI = true` getestet.
  Mehr als zwei Reiche oder andere Vertragspartner als das erste fremde Reich
  zeigt die Karte nicht.

## Geänderte Dateien (Auszug)

- Simulation: `PaxSim/FPaxCampaign.h`, `FPaxCampaign.cpp`,
  `FPaxCampaignAbilities.h`, `FPaxCampaignAbilities.cpp`,
  `FPaxCampaignFleets.cpp`, `FPaxCampaignCodec.cpp`.
- Spiel/UI: `PaxGame/Public/PaxCampaignDiplomacy.h`,
  `Private/PaxCampaignDiplomacy.cpp` (neu), `PaxEmpireScreen.cpp`,
  `PaxAppShellWidget.h/.cpp`, `PaxCampaignWorkspaceRefresh.cpp`,
  `PaxCampaignBriefing.cpp`, `PaxUiTheme.cpp`, `PaxPresentationCapture.cpp`.
- Tests: `PaxTests/PaxCampaignDiplomacyTests.cpp` (neu).
- Werkzeuge: `Tools/ci/capture_presentation.ps1` (`-DiplomacySteps`).
