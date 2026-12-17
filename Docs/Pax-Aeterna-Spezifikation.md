# Pax Aeterna: testbare Produkt- und Messspec

**Rahmen:** Dies ist eine Zieldefinition für Umfang, Mechaniken und Abnahmekriterien. Sie behauptet nicht, dass alle Punkte bereits im Build umgesetzt sind. Jede Zahl ohne Vorgabe aus dem Auftrag ist mit **[BESTÄTIGT]** als vom Nutzer bestätigt markiert.

**Bestätigungsstand:** Der Nutzer hat alle in diesem Dokument mit **[BESTÄTIGT]** gekennzeichneten Annahmen bestätigt. Alle Annahmen sind damit verbindlich bestätigt.

## 1. AAA-Definition für dieses Projekt

AAA heißt hier nicht Budget, sondern **Produktionsreife** mit Polish (Feinschliff), Barrierefreiheit, Lokalisierung, Performance und klarer Produktionsrealität:

| Bereich | Messbares Kriterium |
|---|---|
| Polish | Jede Mechanik aus Abschnitt 5 und 6 erfüllt ihr Testkriterium; im Release gibt es keinen offenen Testpunkt mit Priorität P0 oder P1 aus Abschnitt 2 |
| Stabilität | 60 Minuten Dauerlauf auf Windows und Android ohne Absturz und ohne Speicherleck > 5 %/Stunde **[BESTÄTIGT]** |
| Performance | Windows: 60 fps, p95-Frametime ≤ 20 ms; Android: 30 fps auf Referenzgerät, p95 ≤ 40 ms **[BESTÄTIGT]** |
| Eingabe | PC < 80 ms, Android < 100 ms, je p95 über 100 Samples **[BESTÄTIGT]** |
| UI-Reaktion | Auswahl und Order sichtbar bestätigt in < 100 ms p95 |
| Bedienbarkeit | Alle Aktionen per Maus/Tastatur und Touch erreichbar; Android-Ziele ≥ 48 dp |
| Barrierefreiheit | Textskalierung 100/125/150 %; Kontrast ≥ 4,5:1; Status nie nur über Farbe; Shake und Hitstop abschaltbar **[BESTÄTIGT]** |
| Lokalisierung | Deutsch und Englisch vollständig; 0 fehlende UI-Schlüssel; kein fest codierter UI-Text **[BESTÄTIGT]** |
| Speicherstände | Atomisches Speichern; beschädigte oder abgeschnittene Stände werden abgelehnt; alter Stand bleibt erhalten |
| Updates | Signierte Windows-ZIP und Android-APK mit übereinstimmender Version und SHA-256 |
| Produktion | Reproduzierbarer Build aus getaggtem Commit; Testbericht und Prüfsummen je Release |

## 2. Scope: Vision, MVP, Vertical Slice, Release

| Stufe | Inhalt | Nicht enthalten |
|---|---|---|
| **Vision** | Vollständiges 4X: alle primären und sekundären Mechaniken, Kampagnen, kosmetische DLCs | — |
| **MVP** | 1 Galaxiekarte, Erkundung, 1 Kolonie, Wirtschaft, Forschung, einfacher KI-Gegner, Flottenbewegung, einfacher Kampf, Speichern/Laden | Schiffdesign-Tiefe, Spionage, Innenpolitik, Netzwerk |
| **Vertical Slice** | 1 Sektor mit 8–12 Systemen **[BESTÄTIGT]**, kompletter Kernloop, 1 Rivale, Diplomatie-Basis, Schiffdesign-Basis, pausierbarer Kampf, Windows + Android, identischer Spielstand | Spionage, Handelsrouten, Innenpolitik, Events im großen Umfang |
| **Release 1.x** | Alle 8 Muss-Mechaniken: Galaxiekarte, Exploration, Kolonisierung, Wirtschaft, Forschung, Diplomatie, Flottenkampf, Schiffdesign. Zusätzlich KI-Fraktionen, Siegbedingungen, 12 Events **[BESTÄTIGT]** | Spionage, Handelsrouten, Innenpolitik, Multiplayer-Zwang, Pay-to-Win |

**Zielgruppe:** Core-Strategiespieler im Alter von 18–45 Jahren. Windows (PC) ist die Hauptplattform; Android ist eine vollwertige Plattform mit eigener Touch-Bedienung.

**USP:** Modernisierte Pax-Imperia-Formel mit tiefer Empire-Simulation, klarer UI, pausierbarer Echtzeit, touch-optimierter Steuerung und plattformübergreifenden (cross-platform) Spielständen.

**Muss-Features:** 4X-Kernloop, Diplomatie, Forschung, Wirtschaft, Kolonisierung, Schiffdesign und Flottenkampf. Die zugehörigen testbaren Mechaniken stehen in den Abschnitten 5.1–5.8.

**Priorität und Begründung**

- **P0 – Kernloop:** Galaxiekarte, Exploration, Kolonisierung, Wirtschaft, Forschung, Speichern/Laden, UI-Reaktion, Performance. Ohne diese Punkte ist keine spielbare Partie möglich.
- **P1 – Pflicht laut Auftrag:** Diplomatie, Flottenkampf, Schiffdesign. Sie müssen im Release enthalten sein, dürfen aber jeweils mit einer klaren Grundtiefe starten.
- **P2 – Release-Ergänzung:** KI-Fraktionen, Siegbedingungen, Events. Sie machen die Partie abschließbar und abwechslungsreich.
- **P3 – Post-Release:** Spionage, Handelsrouten, Innenpolitik. Sie erweitern die Simulation, sind aber nicht nötig, um den Kernloop zu beweisen. Das verhindert Feature Creep.
- **Streichregel:** Eine Mechanik wird erst gebaut, wenn ihr Testkriterium geschrieben ist. Keine Mechanik ohne messbaren Test.

## 3. Plattformunterschiede Windows und Android

| Bereich | Windows | Android |
|---|---|---|
| Eingabe | Maus, Tastatur, Hotkeys, Tooltips, Gruppen 1–9 | Touch: Tap, Long-Press, Drag, Pinch, Kontextmenü per Long-Press |
| UI | Kompakte Panels, Hover-Tooltips, Kanten-Scrollen optional (Standard: an) | Große Schaltflächen ≥ 48 dp, Abstand ≥ 8 dp **[BESTÄTIGT]**, Tooltips nur per Tap/Long-Press; Kanten-Scrollen aus |
| Kamera | Pan per Maus/Tastatur, Zoom per Rad 0,5×–4× **[BESTÄTIGT]** | Pan per Drag, Pinch-Zoom 1:1, Fokus per Doppel-Tap |
| Leistung | 60 fps Ziel, hohe Sichtweite | 30 fps Ziel auf Mittelklasse; Effektbudget halbiert **[BESTÄTIGT]** |
| Speicher | Schnelles Speichern, große Stände erlaubt | Komprimierte Stände, Autosave asynchron; Speichern ≤ 2 s **[BESTÄTIGT]** |
| Installation | ZIP-Update in neuen Versionsordner | Signierte APK, Systeminstaller, versionCode aufsteigend |
| Barrierefreiheit | Tastaturfokus, Hotkey-Umbelegung | Textskalierung, ausreichende Ziele, Haptik-Schalter |

## 4. Game Feel, Eingabe, Kamera, Feedback

### Eingabe und Kamera

| Punkt | Parameter | Testkriterium |
|---|---|---|
| Eingabelatenz | PC < 80 ms, Android < 100 ms **[BESTÄTIGT]** | 100 Eingaben messen, p95 einhalten |
| UI-Reaktion | < 100 ms für Auswahl und Order | Zeitstempel Eingabe bis sichtbare Bestätigung, p95 < 100 ms |
| Kamera-Pan | 600 px/s bei 1080p, Mausziehen 1:1 **[BESTÄTIGT]** | 1 s Ziehen bewegt Karte um 600 px ± 5 % |
| Kamera-Zoom | 0,5×–4×, Pinch 1:1 **[BESTÄTIGT]** | Zoomgrenzen werden exakt eingehalten |
| Kamera-Fokus | 0,25 s Ease-Out zum Ziel **[BESTÄTIGT]** | Ziel ist nach 0,25 s mittig sichtbar |
| Glättung | 0,12 s Zeitkonstante **[BESTÄTIGT]** | Kein Überschwingen > 2 px |
| Edge-Scrolling | 8 px Randzone, 500 px/s, PC standardmäßig an, auf Android aus **[BESTÄTIGT]** | Maus am Rand bewegt Kamera nach 1 s um 500 px ± 5 %; auf Android löst Edge-Scrolling nie aus |
| Touch-Tap | ≤ 200 ms, Bewegung ≤ 10 px **[BESTÄTIGT]** | Tap wählt aus, ohne Kamera zu verschieben |
| Long-Press | 450 ms ohne Bewegung **[BESTÄTIGT]** | Öffnet Kontextmenü genau einmal |
| Drag | Start nach 12 px Bewegung **[BESTÄTIGT]** | Drag pannt, löst keine Auswahl aus |
| Pinch | 2 Finger, Skalierung 1:1 **[BESTÄTIGT]** | Abstand verdoppeln halbiert Zoomstufe nicht |
| Trefferzonen (Hit-Zonen) | Android ≥ 48 dp, Desktop ≥ 28 px **[BESTÄTIGT]** | Kein primäres Ziel unterschreitet den Wert |
| Maus/Tastatur | Hotkeys 1–9 für Gruppen, Strg+1–9 belegt, Shift+Klick reiht Order in die Queue ein **[BESTÄTIGT]** | Jede Aktion ist ohne Mausklick über Tastatur erreichbar |
| Tooltips | PC Hover 300 ms, Android Long-Press **[BESTÄTIGT]** | Tooltip verschwindet bei Fokusverlust |

### Feedback

| Punkt | Parameter | Testkriterium |
|---|---|---|
| Auswahlring | Dauerhaft sichtbar, Kontrast ≥ 3:1 | Auswahl ändert Ring innerhalb 100 ms |
| Order-Bestätigung | Linie + Pfeilspitze + Zielmarke; Dauer bis Ankunft sichtbar | Jede gültige Order zeigt Kurs und Ziel |
| Ressourcen-Flyout | „+100“/„−50“ für 1,2 s **[BESTÄTIGT]** | Wert entspricht der tatsächlichen Änderung |
| VFX | Auswahl, Treffer, Explosion, Schildflare | Jedes Ereignis hat genau einen sichtbaren Auslöser |
| SFX | Klick, Bestätigung, Warnung, Kampf | Cue startet ≤ 50 ms nach Ereignis **[BESTÄTIGT]** |
| Haptik Android | 20 ms bei Auswahl und Order **[BESTÄTIGT]**, abschaltbar | Impuls nur bei Android und aktivem Schalter |
| Reduzierte Bewegung | Kein Screenshake, kein Hitstop, keine Blitzfolge | Schalter deaktiviert alle drei Effekte vollständig |

### Kampf-Feedback

| Punkt | Parameter | Testkriterium |
|---|---|---|
| Projektilimpact | Blitz ≤ 0,1 s, Trefferpunkt markiert **[BESTÄTIGT]** | Jeder Treffer erzeugt genau ein Impact-Ereignis |
| Explosion | Dauer ≤ 0,8 s, Partikelgrenze 60 Android / 120 PC **[BESTÄTIGT]** | Kein Überschreiten des Budgets im 20-Schiffe-Kampf |
| Schildflare | Sichtbar bei absorbierendem Treffer | Schaden an Schild erzeugt Flare, Schaden an Hülle nicht |
| Hitstop | Nur bei bestätigtem kritischen Treffer, 40–80 ms **[BESTÄTIGT]** | Maximal 1 Hitstop pro 0,5 s; abschaltbar |
| Screenshake | Maximal 2 px Versatz und 0,25° Rotation für 0,2 s **[BESTÄTIGT]** | Über 10 s Kampf nie über Grenzwert |
| Audio | Musik in 3 Intensitätsstufen: ruhig, Warnung, Kampf **[BESTÄTIGT]** | Stufenwechsel innerhalb 0,3 s nach Zustandswechsel |

## 5. Primäre Mechaniken

### 5.1 Galaxiekarte

- **Zweck und Spielerfantasie:** Überblick über das Reich behalten; der Spieler fühlt sich wie ein Admiral am Holotisch.
- **Input und Regeln:** Auswahl per Klick/Tap; Kamera per Drag, Rad oder Pinch; Pause stoppt alle Simulations-Ticks sofort. Bekannte Systeme sind sichtbar, unbekannte bleiben verdeckt. Jede Order wird gegen Spielregeln geprüft und bei Erfolg angenommen oder mit sichtbarem Grund abgelehnt.
- **Feedback und Belohnung:** Auswahlring, Flugkurs mit Zielpfeil, Zielmarke, Ressourcen-Flyout bei Änderungen. Bestätigung per Audio und bei Android per Haptik.
- **Testkriterium:** Auswahl und gültige Order sind in < 100 ms p95 sichtbar. Jede ungültige Order wird abgelehnt und nennt einen Textgrund. Bei 1280×720, 1920×1080 und Android 20:9 ist jede primäre Aktion erreichbar, ohne die Karte zu verlassen. Pause stoppt den Kampagnen-Tick innerhalb eines Ticks.

### 5.2 Exploration

- **Zweck und Spielerfantasie:** Unbekanntes aufdecken und Systemdaten sammeln; der Spieler entdeckt neue Orte.
- **Input und Regeln:** Späherflotte auswählen und Zielsystem anklicken/antippen. Erreichbar sind nur Systeme innerhalb der aktuellen Reichweite. Bei Ankunft wird das System aufgedeckt und die Umgebung im Radius von 1 Hyperraumkante **[BESTÄTIGT]** sichtbar. Kolonisierung ist erst nach Aufklärung erlaubt.
- **Feedback und Belohnung:** Nebel öffnet sich in ≤ 0,4 s **[BESTÄTIGT]**, Systemkarte wird freigeschaltet, Entdeckungsmeldung erscheint, Ressourcen-Fund wird angezeigt.
- **Testkriterium:** Mit festem Seed wird nach N Ticks ein exakter Satz bekannter Systeme erreicht. Ein neu entdecktes System erscheint innerhalb eines Ticks nach Ankunft. Speichern und Laden stellt die gleiche Sichtmenge wieder her. Späher können keine Systeme außerhalb der Reichweite aufdecken.

### 5.3 Kolonisierung

- **Zweck und Spielerfantasie:** Das Reich ausbauen; der Spieler gründet Kolonien und wählt gute Welten.
- **Input und Regeln:** Geeignete Kolonieeinheit auswählen, Planet wählen, „Kolonisieren“ bestätigen. Voraussetzungen sind Einheit, Kosten, Reichweite und Habitabilität. Jeder Planet kann genau eine Kolonie haben. Kosten werden genau einmal abgezogen.
- **Feedback und Belohnung:** Button zeigt Kosten und Dauer; Fortschrittsbalken mit ETA **[BESTÄTIGT]**; bei Gründung Namensmeldung, Populationsstart und neuer Bauplatz.
- **Testkriterium:** Fehlt eine Voraussetzung, ist die Aktion deaktiviert und der Grund sichtbar. Doppelte Kolonisierung wird abgelehnt. Kosten werden nur einmal abgezogen. Nach Speichern/Laden sind Planet, Gebäude und Timer identisch.

### 5.4 Wirtschaft

- **Zweck und Spielerfantasie:** Ressourcen in Macht umwandeln; der Spieler baut einen funktionierenden Wirtschaftsmotor.
- **Input und Regeln:** Pro Planet Gebäude und Schwerpunkt wählen. Jeder Tick berechnet Einnahmen, Unterhalt und Lagerkapazität. Ressourcen sind ganze Zahlen und fallen nicht unter 0, außer eine Regel erlaubt Schulden ausdrücklich. Jede Ausgabe zeigt ihre Wirkung vor der Bestätigung.
- **Feedback und Belohnung:** Netto-Anzeige mit Vorzeichen, Ledger-Änderung innerhalb eines Ticks, Warnung bei Reserve < 10 % der Kapazität **[BESTÄTIGT]**, Flyout bei jeder Buchung.
- **Testkriterium:** Feste Formel liefert für 1.000 Ticks denselben Kontostand. Kein Kontostand wird negativ. Jede Buchung erscheint genau einmal im Ledger. Nach Laden ist der Kontostand bitgleich.

### 5.5 Forschung

- **Zweck und Spielerfantasie:** Langfristige Richtung wählen; der Spieler entscheidet, welches Reich es wird.
- **Input und Regeln:** Forschungskarte auswählen und in die Warteschlange legen. Maximal 2 Plätze **[BESTÄTIGT]**, nur eine Technologie läuft gleichzeitig. Voraussetzungen sind sichtbar. Jede Technologie schaltet eine konkrete Liste von Gebäuden, Modulen oder Regeln frei.
- **Feedback und Belohnung:** Fortschrittsbalken mit Restzeit, Freischaltungs-Toast mit Liste, Kartenstatus „gesperrt/verfügbar/aktiv/fertig“ mit Text und Symbol, nicht nur Farbe.
- **Testkriterium:** Gesperrte Technologie kann nicht gestartet werden. Fertigstellung erfolgt exakt beim berechneten Tick. Jede Freischaltung ist danach im Zustand nachweisbar. Ungültige Warteschlangen werden abgelehnt. Nach Laden läuft die gleiche Technologie mit demselben Fortschritt.

### 5.6 Diplomatie

- **Zweck und Spielerfantasie:** Beziehungen zu anderen Reichen steuern; der Spieler handelt statt nur zu kämpfen.
- **Input und Regeln:** Reich in der Diplomatie-Liste wählen, Aktion wählen, Vorschau lesen, bestätigen. Beziehungswert liegt sichtbar zwischen −100 und +100. Aktionen sind Frieden, Kriegserklärung, Handelsabkommen und Nichtangriffspakt **[BESTÄTIGT]**. Jede Aktion hat Voraussetzung, Dauer und Wirkung; die KI antwortet nach festen Regeln und mit Seed. Ein Vertrag gilt mindestens 10 Ticks **[BESTÄTIGT]**.
- **Feedback und Belohnung:** Beziehungswert ändert sich mit sichtbarem Grund und Delta. Vertragsbanner, Audio-Bestätigung und Log-Eintrag. Vorschau nennt Kosten, Dauer und Risiko.
- **Testkriterium:** Jede Aktion ändert Zustand und Beziehung deterministisch. Nicht erfüllte Aktionen sind deaktiviert und erklären den Grund. Vertragswirkungen greifen pro Tick genau einmal. Ein Bruch ist erst nach Ablauf der Mindestdauer möglich. Nach Laden sind Verträge und Timer identisch.

### 5.7 Flottenkampf

- **Zweck und Spielerfantasie:** Konflikte entscheiden; der Spieler führt eine Flotte im Gefecht oder löst es automatisch auf.
- **Input und Regeln:** Flotte auswählen, Ziel wählen, Angriff starten. Kampf läuft in Echtzeit und ist pausierbar; automatische Auflösung ist optional **[BESTÄTIGT]**. Schiffe haben Hülle, Schild, Schaden, Reichweite und Abklingzeit. Ein fester Seed bestimmt alle Zufallswerte. Rückzug ist erlaubt, wenn eine Flotte nicht vollständig gebunden ist.
- **Feedback und Belohnung:** Projektiltreffer, Schildflare, Explosion, Hüllenbalken, Sieg-/Niederlage-Banner, Beute- oder Verlustliste. Hitstop nur nach Regel, Screenshake begrenzt.
- **Testkriterium:** Gleicher Seed und gleiche Startflotten liefern dasselbe Ergebnis. Jeder Treffer reduziert genau einen Wert um den berechneten Schaden. Kein Kampf dauert länger als 300 s Spielzeit **[BESTÄTIGT]** oder endet ohne Ergebnis. Auto-Auflösung nutzt dieselben Formeln und bleibt innerhalb von 10 % Hüllenschaden eines skriptgesteuerten taktischen Laufs **[BESTÄTIGT]**. Effektgrenzen werden im 20-Schiffe-Test eingehalten.

### 5.8 Schiffdesign

- **Zweck und Spielerfantasie:** Eigene Schiffe bauen; der Spieler entwirft eine Flotte für seinen Stil.
- **Input und Regeln:** Rumpf wählen, Module in feste Slots setzen oder entfernen, Werte prüfen, Entwurf speichern. Jeder Rumpf hat feste Slots, Tonnage- und Energiebudget **[BESTÄTIGT]**. Kosten und Statwerte sind die Summe der Teile. Ein ungültiger Entwurf wird mit konkretem Grund abgelehnt. Maximal 10 gespeicherte Entwürfe **[BESTÄTIGT]**.
- **Feedback und Belohnung:** Live-Anzeige von Kosten und Statdeltas, Gültigkeitsstatus mit Text, Speicherbestätigung, Entwurf erscheint sofort in der Werftliste.
- **Testkriterium:** Stat- und Kostenformel stimmen mit der Teilesumme überein. Ungültige Entwürfe werden nicht speicherbar und nennen den Grund. Ein gespeicherter Entwurf produziert genau die angezeigten Werte. Nach Laden sind Slots und Werte identisch. Teile können nicht doppelt in denselben Slot gelegt werden.

## 6. Sekundäre Mechaniken

Die Mechaniken KI-Fraktionen, Siegbedingungen und Events sind **P2** und Teil von Release 1.x. Spionage, Handel und Innenpolitik sind **P3** und erscheinen nach Release 1.0, außer der jeweils genannte Mindestumfang wird bewusst freigegeben. Jede Mechanik hat bereits ein Testkriterium, damit sie nicht als vage Vision bleibt.

| Mechanik | Zweck und Spielerfantasie | Input und Regeln | Feedback und Belohnung | Testkriterium |
|---|---|---|---|---|
| **Spionage** | Geheiminformationen gewinnen; der Spieler agiert im Schatten | Mission auf Zielreich starten; Kosten, Dauer und Entdeckungsrisiko hängen von Aufklärungsstufe ab **[BESTÄTIGT]** | Bericht mit Teilinformationen, Warnsymbol bei Entdeckung, Audio-Hinweis | Erfolgschance folgt fester Seed-Formel; Bericht enthält nur erlaubte Felder; Entdeckung erzeugt Beziehungsmalus genau einmal |
| **Handel** | Wohlstand durch Austausch; der Spieler öffnet Routen | Route zwischen zwei verbundenen Systemen einrichten; Kapazität und Waren pro Tick begrenzt **[BESTÄTIGT]** | Routenlinie auf der Karte, Ledger-Buchung, Abbruchmeldung bei Blockade | Pro Tick wird genau die vereinbarte Menge übertragen; Blockade stoppt Transfer; keine Doppelbuchung nach Laden |
| **Innenpolitik** | Inneren Zusammenhalt steuern; der Spieler hält Fraktionen zufrieden | Fraktionen mit sichtbarem Einfluss; Entscheidung mit Kosten und Wirkung **[BESTÄTIGT]** | Stabilitätsanzeige, Warnung unter Schwelle, Ereignisprotokoll | Wirkung tritt genau einmal ein; Stabilität bleibt in 0–100; Konsequenz ist vor Bestätigung sichtbar |
| **Events** | Überraschungen und Entscheidungen; der Spieler reagiert auf Ereignisse | Ereignis erscheint bei erfüllter Bedingung; 2–3 Antworten mit klarer Wirkung **[BESTÄTIGT]** | Ereigniskarte, Folgenvorschau, Log-Eintrag, Audio-Hinweis | Mit festem Seed erscheint Ereignis im erwarteten Zeitfenster; jede Antwort wirkt genau einmal; Wiederholungssperre 20 Ticks **[BESTÄTIGT]** |
| **KI-Fraktionen** | Gegner wirken wie eigenständige Reiche; der Spieler erkennt Muster | KI nutzt dieselben Aktionen und Kosten wie der Spieler, ohne Nebel-Sichtbetrug **[BESTÄTIGT]** | Sichtbare Flottenbewegungen, Diplomatieänderungen, Kriegserklärungen mit Begründung | KI erteilt nie ungültige Befehle; Entscheidung ≤ 5 ms pro Fraktion **[BESTÄTIGT]**; mit Seed reproduzierbar; 3 Profile zeigen messbar unterschiedliches Verhalten |
| **Siegbedingungen** | Partie hat ein Ziel; der Spieler verfolgt einen klaren Weg | Drei Wege: Eroberung, Forschung, Diplomatie **[BESTÄTIGT]**; Fortschritt sichtbar; Schwellenwerte in Daten | Fortschrittsanzeige, Warnung bei 75/90 %, Endbildschirm mit Statistik | Bedingung löst genau einmal aus; Endbildschirm sperrt weitere Order; Speichern/Laden vor und nach Sieg bleibt konsistent |

## 7. Systeme

### 7.1 KI und Gegnerdesign

- **Zweck:** Drei Gegnertypen erzeugen unterschiedliche Druckmuster: aggressiv, wirtschaftlich, defensiv **[BESTÄTIGT]**.
- **Regeln:** Jede Fraktion bewertet wählbare Ziele nach festen Regeln und Entscheidungsintervallen. Die KI darf nur wissen, was auch der Spieler wissen kann. Schwierigkeitsgrade ändern nur sichtbar dokumentierte Faktoren, nicht heimliche Werte.
- **Testkriterium:** Über 20 Seeds pro Profil werden alle Befehle akzeptiert. Aggressives Profil startet mehr Angriffe als defensives Profil. Kein Profil gewinnt > 70 % der automatisierten Partien gegen sich selbst **[BESTÄTIGT]**. Entscheidungszeit bleibt im Budget.

### 7.2 Balancing

- **Zweck:** Jede Strategie soll eine Chance haben.
- **Regeln:** Alle Kosten, Werte und Schwellen liegen in Daten; Änderungen brauchen keinen Code.
- **Testkriterium:** Automatisierte Simulation mit 200 Partien pro Paarung **[BESTÄTIGT]**. Ziel: Siegquote 45–55 % je Fraktion auf gleicher Schwierigkeit, keine Strategie mit > 60 % Siegquote **[BESTÄTIGT]**, Partienlänge 60–90 Minuten **[BESTÄTIGT]**. Abweichungen werden mit Seed und Messwert dokumentiert.

### 7.3 Wirtschaftssystem

- **Zweck:** Die Wirtschaft ist die gemeinsame Rechenbasis für Bau, Forschung, Unterhalt und Diplomatie.
- **Testkriterium:** Eine einzige Formel liefert alle Buchungen. Rundung ist festgelegt und getestet. 1.000 Ticks ergeben denselben Zustand wie eine Neuberechnung aus dem gespeicherten Startzustand.

### 7.4 Progression

- **Zweck:** Der Spieler wächst vom kleinen Reich zum gestaltenden Faktor.
- **Regeln:** Fortschritt kommt aus Forschung, Kolonien und Infrastruktur. Kosmetische DLCs ändern keine Werte.
- **Testkriterium:** Kein Fortschrittssprung ohne erfüllte Voraussetzung. Jede Freischaltung ist genau einmal möglich. Ein DLC-Kauf setzt 0 Spielwertpunkte **[BESTÄTIGT]** und ist damit nicht Pay-to-Win.

### 7.5 UI/UX und Barrierefreiheit

- **Regeln:** Ein gemeinsames UI-System für Windows und Android; Text aus Sprachdateien; jede Aktion hat Fokusreihenfolge, Beschriftung und Fehlertext.
- **Testkriterium:** Alle Aktionen sind per Tastatur erreichbar. Bei 100 %, 125 % und 150 % Textskalierung gibt es keine abgeschnittenen Pflichttexte. Auf 960×540, 1280×720, 1920×1080 und Android 20:9 ist keine Pflichtaktion verdeckt. Statusfarben werden zusätzlich durch Symbol und Text benannt. Kontrast ≥ 4,5:1 bei Fließtext.

### 7.6 Save und Cross-Platform

- **Regeln:** Spielstand enthält Schema-Version, Spielzustand und Prüfsumme. Speichern schreibt zuerst in eine temporäre Datei und benennt sie danach um. Beim Laden werden Version und Prüfsumme geprüft. Windows und Android nutzen dasselbe Format ohne plattformspezifische Pfade.
- **Testkriterium:** Speichern/Laden über 100 Zufallszustände ergibt identischen Zustands-Hash **[BESTÄTIGT]**. Abgeschnittene, beschädigte oder fremde Stände werden abgelehnt, der vorherige Stand bleibt erhalten. Ein Windows-Stand auf Android geladen und umgekehrt ergibt denselben Hash. Speichern dauert ≤ 2 s p95 **[BESTÄTIGT]**. Autosave alle 3 Minuten **[BESTÄTIGT]** blockiert die Eingabe nicht.

### 7.7 Audio

- **Regeln:** Getrennte Lautstärken für Musik, SFX und UI **[BESTÄTIGT]**. Musik wechselt nur zwischen drei Zuständen. Jeder wichtige Zustand hat einen hörbaren Cue und zusätzlich einen sichtbaren Text.
- **Testkriterium:** Jeder UI-Klick und jede Bestätigung hat einen Cue innerhalb 50 ms **[BESTÄTIGT]**. Musikwechsel erfolgt innerhalb von 0,3 s. Bei stummgeschaltetem Ton bleiben alle Informationen per Text oder Symbol sichtbar.

## 8. Abnahmereihenfolge und bestätigte Annahmen

**Reihenfolge bis Release:**

1. Kernloop und Speichern auf Windows und Android stabilisieren.
2. Eingabe- und UI-Latenz messen und auf die Zielwerte bringen.
3. Diplomatie, Kampf und Schiffdesign mit ihren Testkriterien abschließen.
4. KI-Profile, Siegbedingungen und Events ergänzen.
5. Balancing-Simulation und Barrierefreiheitsprüfung durchführen.
6. Release-Pakete bauen, prüfen und mit Updateweg veröffentlichen.

**Vom Nutzer bestätigte Annahmen:**

- [BESTÄTIGT] Tick-Rate der Strategiekarte: 10 Hz; Pause friert Ticks ein.
- [BESTÄTIGT] Partienlänge 60–90 Minuten; 8–12 Systeme im Vertical Slice.
- [BESTÄTIGT] Android-Referenzgerät erreicht 30 fps bei 720p; Effektbudget halbiert.
- [BESTÄTIGT] Deutsch und Englisch sind die Release-Sprachen.
- [BESTÄTIGT] Preis- und DLC-Modell: Premium-Kauf plus rein kosmetische DLCs.
- [BESTÄTIGT] Spionage, Handelsrouten und Innenpolitik erscheinen nach Release 1.0.

## 9. Perspektive und Kamera-Modi

### 9.1 Spielmodus

- **Strategiekarte:** Echtzeit mit Pause **[BESTÄTIGT]**. Die Simulation läuft mit 10 Hz **[BESTÄTIGT]**. Pause friert Tick, Bewegung, Timer und Wirtschaft innerhalb eines Ticks (Tick-Rate 10 Hz **[BESTÄTIGT]**) ein. Kamera, Auswahl und Bedienoberfläche bleiben bedienbar.
- **Taktischer Kampf:** Echtzeit, pausierbar **[BESTÄTIGT]**. Zusätzlich gibt es die Option „Automatisch auflösen“ **[BESTÄTIGT]**. Die Auflösung nutzt dieselben Kampfformeln wie der taktische Kampf.
- **Testkriterium:** Pause stoppt den Kampagnen-Tick innerhalb eines Ticks; nach Fortsetzen läuft die Simulation deterministisch weiter. Während der Pause bleiben Kamera-Bewegung, Auswahl und UI-Aktionen reaktionsfähig. Die automatische Auflösung ist nach Bestätigung innerhalb eines Ticks abgeschlossen und erfüllt das Testkriterium aus Abschnitt 5.7.

### 9.2 Galaxiekarte top-down

| Punkt | Messbarer Parameter | Testkriterium |
|---|---|---|
| Blickwinkel | Top-down-Schrägsicht mit fester Neigung von 60° zur Kartenebene; Rollen 0°, Gier 0° **[BESTÄTIGT]** | Während der gesamten Partie bleiben Neigung, Rollen und Gier innerhalb ± 1° um den Sollwert **[BESTÄTIGT]**; der Horizont ist nie sichtbar |
| Zoombereich | 0,5× bis 4×, Start bei 1,0× **[BESTÄTIGT]**, identisch zu Abschnitt 4 | Zoom endet exakt an 0,5× und 4×; keine Werte außerhalb, keine Sprünge |
| Sichtbar | Bekannte Sternsysteme, Grenzen, eigene und gescannte Flotten, Flugkurse, Ressourcensymbole und HUD; unbekannte Systeme bleiben verdeckt | Kein unbekanntes System wird gezeichnet oder per Tooltip genannt; bekannte Symbole erscheinen innerhalb eines Ticks nach Aufklärung |
| Pan und Glättung | 600 px/s bei 1080p, Zeitkonstante 0,12 s, Karte wird an der Kartengrenze begrenzt; Mausziehen 1:1 **[BESTÄTIGT]** | 1 s **[BESTÄTIGT]** Ziehen bewegt die Karte um 600 px ± 5 % **[BESTÄTIGT]**; kein Überschwingen > 2 px **[BESTÄTIGT]**; die Kamera verlässt die Karte nie |
| Fokus | Fokus auf ein System oder eine Flotte in 0,25 s Ease-Out **[BESTÄTIGT]** | Das Ziel liegt nach 0,25 s innerhalb von 1 % der Bildschirmmitte **[BESTÄTIGT]** |
| Edge-Scrolling | 8 px Randzone, 500 px/s, auf PC standardmäßig aktiv, auf Android aus **[BESTÄTIGT]** | Maus am Rand bewegt die Karte nach 1 s **[BESTÄTIGT]** um 500 px ± 5 % **[BESTÄTIGT]**; auf Android löst Edge-Scrolling nie aus |
| Touch/Pinch | Tap, Drag und Pinch folgen Abschnitt 4; 1:1-Skalierung **[BESTÄTIGT]** | Pinch ändert den Zoom 1:1 zur Fingerbewegung **[BESTÄTIGT]**; Tap und Drag lösen die richtige Aktion aus |
| Latenz und UI | Eingabelatenz PC < 80 ms, Android < 100 ms **[BESTÄTIGT]**; Auswahl und Order < 100 ms (Vorgabe), gemessen als p95 **[BESTÄTIGT]** | Messung über 100 Eingaben **[BESTÄTIGT]** erfüllt beide Latenzgrenzen; Auswahl und Order liegen bei < 100 ms (Vorgabe) im p95 **[BESTÄTIGT]** |

### 9.3 Taktische Flottenansicht

| Punkt | Messbarer Parameter | Testkriterium |
|---|---|---|
| Blickwinkel | Perspektivische Gefechtsansicht mit fester Neigung von 35° zur Horizontalen; Gier 0° **[BESTÄTIGT]** | Neigung bleibt innerhalb ± 1° um 35° **[BESTÄTIGT]**; kein freies Orbital-Kippen der Kamera |
| Zoombereich | 0,5× bis 4×, Start bei 1,0× **[BESTÄTIGT]**, identisch zu Abschnitt 4 | Zoom endet exakt an 0,5× und 4×; taktische Einheiten bleiben bei jedem zulässigen Zoom sichtbar |
| Sichtbar | Schiffe, Hülle- und Schildbalken, Projektile, Ziele, Auswahlringe, Pausenhinweis und Gefechts-HUD; das Strategie-HUD ist ausgeblendet | Jedes Schiff zeigt Hülle und Schild; bei Pause erscheint der Pausenhinweis; Strategie-HUD ist nicht bedienbar, solange die taktische Ansicht offen ist |
| Pan und Glättung | 600 px/s bei 1080p, Zeitkonstante 0,12 s, Zoom per Rad/Pinch 1:1, Touch-Drag gemäß Abschnitt 4; Edge-Scrolling wie auf der Galaxiekarte mit 8 px Randzone, 500 px/s, auf PC standardmäßig an, auf Android aus **[BESTÄTIGT]** | 1 s **[BESTÄTIGT]** Ziehen bewegt die Ansicht um 600 px ± 5 % **[BESTÄTIGT]**; kein Überschwingen > 2 px **[BESTÄTIGT]**; Pinch ändert den Zoom 1:1 zur Fingerbewegung **[BESTÄTIGT]**; Edge-Scrolling bewegt nach 1 s um 500 px ± 5 % **[BESTÄTIGT]** und löst auf Android nie aus |
| Kamera-Fokus | Fokus auf gewählte Flotte oder Ziel in 0,25 s Ease-Out **[BESTÄTIGT]** | Ziel liegt nach 0,25 s innerhalb von 1 % der Bildschirmmitte **[BESTÄTIGT]**; Fokus bricht keine laufende Pause ab |
| Pause | Pause stoppt Schiffsbewegung, Projektile, Schaden, Timer und Abklingzeiten innerhalb eines Ticks (Tick-Rate 10 Hz **[BESTÄTIGT]**); Kamera und UI bleiben bedienbar; Fortsetzen setzt an derselben Stelle fort **[BESTÄTIGT]** | Während 5 s **[BESTÄTIGT]** Pause ändert sich keine Schiffs- oder Projektilposition; nach Fortsetzen läuft derselbe Seed zum selben Ergebnis wie ohne Pause |
| Wechsel Strategiekarte ↔ Gefecht | Wechsel per Gefechtsbeginn, Sieg/Niederlage oder Schaltfläche; Übergang in ≤ 0,4 s **[BESTÄTIGT]**; während der taktischen Ansicht pausiert die Strategiekarte **[BESTÄTIGT]** | Hin- und Rückwechsel dauern jeweils ≤ 0,4 s p95 **[BESTÄTIGT]**; kein Kampagnen-Tick läuft während der taktischen Ansicht; nach Rückkehr sind Kartenposition, Auswahl und Flottenzustand identisch; keine Order oder kein Schaden wird doppelt angewendet |
| Automatische Auflösung | Optional vor oder zu Beginn des Gefechts wählbar **[BESTÄTIGT]** | Ergebnis entspricht Abschnitt 5.7; die Ansicht wechselt nicht in den taktischen Modus und kehrt in ≤ 0,4 s zur Galaxiekarte zurück **[BESTÄTIGT]** |
| Latenz und UI | Eingabelatenz PC < 80 ms, Android < 100 ms **[BESTÄTIGT]**; Auswahl und Order < 100 ms (Vorgabe), gemessen als p95 **[BESTÄTIGT]** | Messung über 100 Eingaben **[BESTÄTIGT]** erfüllt beide Latenzgrenzen; Auswahl und Order liegen bei < 100 ms (Vorgabe) im p95 **[BESTÄTIGT]** |

## 10. Monetarisierung

**Modell:** Premium-Kauf für das Basisspiel; optionale DLCs sind ausschließlich kosmetisch. Kein Pay-to-Win, keine Lootboxen, keine Zufallskäufe und keine käuflich erwerbbaren Spielvorteile **[BESTÄTIGT]**.

### 10.1 Spielwertpunkte und Testdefinition

**Spielwertpunkte** sind alle Werte und Freischaltungen, die Simulation, Wirtschaft, Forschung, Diplomatie, Kampf, Fortschritt, Balancing, Siegbedingungen oder Speicherstand-Inhalte beeinflussen. Dazu zählen mindestens: Hülle, Schild, Schaden, Reichweite, Geschwindigkeit, Abklingzeit, Baukosten, Bauzeit, Forschungskosten, Einkommen, Unterhalt, Lagerkapazität, Bevölkerung, Habitabilität, Beziehungswerte, Siegschwellen, KI-Boni, Zugriff auf Technologien, Gebäude, Module, Schiffe, Karten und Aktionen.

Ein Kauf setzt genau dann **0 Spielwertpunkte**, wenn die Summe der absoluten Änderungen über alle Spielwertfelder und alle Spielwert-Freischaltungen exakt 0 ist. Kosmetische Kennungen wie Besitzvermerk, Skin-Auswahl oder Anzeige-Dekoration zählen nicht zu den Spielwertpunkten.

Damit gilt: Kein Kauf beeinflusst Spielmechanik, Balancing, Siegchancen, Fortschritt oder Speicherstand-Inhalte; die Tests M1–M8 prüfen diese Abgrenzung.

### 10.2 Testkriterien

| Nr. | Prüfung | Bestehenskriterium |
|---|---|---|
| M1 | **DLC-Kauf ohne Spielwertänderung** | Für jeden verkauften DLC-Schlüssel wird ein Profil mit identischem Ausgangsstand vor und nach dem Kauf verglichen. Alle Spielwertfelder sind bitgleich. Die Summe der absoluten Änderungen in Spielwertpunkten ist exakt 0. Die einzigen erlaubten Änderungen sind kosmetische Besitz- und Auswahlfelder. |
| M2 | **Simulation bleibt unverändert** | Mit demselben Seed und denselben Eingaben werden 1.000 Ticks **[BESTÄTIGT]** einmal mit und einmal ohne gekauften DLC simuliert. Zustands-Hash und Ereignisprotokoll sind identisch. Über 200 Partien **[BESTÄTIGT]** gibt es 0 abweichende Sieger oder Siegzeitpunkte. |
| M3 | **Kein Einfluss auf Balancing, Siegchancen und Fortschritt** | Der Daten-Audit prüft, dass kein Eintrag in Balancing-, Forschungs-, Wirtschafts-, Diplomatie-, Kampf- oder Siegbedingungstabellen eine DLC-Kennung referenziert. Jede DLC-Definition hat ausschließlich kosmetische Felder; jedes Spielwert-Delta ist leer oder 0. |
| M4 | **Kein Einfluss auf Speicherstände** | Der Vergleich eines Stands vor und nach einem DLC-Kauf enthält nur Unterschiede in kosmetischen Besitz- und Auswahlfeldern sowie der Kaufquittung. Spielzustand, Einheiten, Gebäude, Forschung, Timer, Beziehungen und Siegbedingungen sind identisch. Ein Stand mit DLC lädt ohne DLC mit demselben Simulations-Hash; ein Stand ohne DLC lädt mit DLC unverändert. |
| M5 | **Alle spielrelevanten Inhalte im Basiskauf** | Der Release-Test prüft, dass 100 % der Spielwert-Inhalte im Basispaket liegen: alle 8 primären Mechaniken, alle Technologien, Gebäude, Schiffsrümpfe, Module mit Spielwerten, Karten, Siegbedingungen und Balancing-Daten. Kein Spielwert-Inhalt hat ein anderes Herkunftspaket als das Basisspiel. Eine Basiskopie läuft ohne Netzwerk und ohne DLC durch eine vollständige Partie. |
| M6 | **Keine Pay-to-Win- oder Lootbox-Mechanik** | Der Store-Katalog enthält 0 zufällige Kaufpakete, 0 Schlüssel, 0 Lootboxen, 0 Verbrauchsgüter mit Spielwirkung, 0 Zeitverkürzer, 0 Ressourcenpakete und 0 Boosts. Jeder Kauf ist ein fest benanntes kosmetisches Produkt mit festem Preis **[BESTÄTIGT]**. Kein Kaufdialog verspricht Spielvorteile. |
| M7 | **Plattformgleichheit** | Windows und Android haben denselben Basisinhalt und dieselben kosmetischen DLC-Kennungen. Ein auf einer Plattform gekaufter DLC ändert auf der anderen Plattform ebenfalls nur kosmetische Felder und keinen Spielwert. |
| M8 | **Keine versteckte Steuerung über Berechtigungen** | Kein Spielwert-Check fragt einen Store-, Konto- oder Kaufstatus ab. Entfernt man alle Kaufkennungen aus einem Spielstand, bleibt die Partie vollständig spielbar und gewinnbar. |

### 10.3 Nicht belegbare Aussagen und Abgrenzung

- **Nicht im Spieltest belegbar [BESTÄTIGT]:** Preisgestaltung, Zahlungsabwicklung, Erstattungsregeln, Store-Freigabe und reale Kaufabwicklung hängen vom Store und vom Anbieter ab. Sie werden vor Veröffentlichung manuell im Store und im Käuferfluss geprüft.
- **Nicht durch Code beweisbar [BESTÄTIGT]:** Dass die Außendarstellung des Stores keine Pay-to-Win-Formulierungen enthält, wird als manuelle Store-Prüfung dokumentiert.
- **Umfang:** Kosmetische DLCs ergänzen nur Darstellung und Komfort ohne Spielwert, zum Beispiel Schiffsskins, Embleme, UI-Farbmotive und Porträts **[BESTÄTIGT]**. Sie schalten keine Mechaniken, Karten, Technologien, Missionen oder Schwierigkeitsvorteile frei.
- **Kein Abo, kein Pay-to-Progress:** Das Basisspiel ist vollständig; es gibt keinen Fortschrittskauf und keinen Vorteil gegen Echtgeld **[BESTÄTIGT]**.

## 11. Abgleich Auftrag → Dokument

Die folgende Tabelle ordnet jede Forderung des Auftrags einer vorhandenen Abschnittsnummer in diesem Dokument zu. Es gibt keine offene Zeile.

| Nr. | Forderung aus dem Auftrag | Abschnitt | Nachweis im Dokument |
|---|---|---|---|
| 1 | Keine vagen Buzzwords; jede Mechanik testbar | 4, 5, 6, 9, 10 | Das gesamte Dokument sowie besonders 4, 5, 6, 9, 10: Jede Mechanik in 5.1–5.8 und 6 hat ein Testkriterium; Game Feel und Kamera haben Messwerte |
| 2 | Game-Feel-Aussagen mit konkreten Parametern oder Messkriterien | 4, 9 | Tabellen zu Eingabe, Kamera, Feedback, Kampf-Feedback und beiden Kameramodi |
| 3 | AAA als Polish, Accessibility, Lokalisierung, Performance, Produktionsrealität, nicht Budget | 1 | Definitionstabelle mit Messkriterien je Bereich einschließlich Polish, Barrierefreiheit, Lokalisierung, Performance und Produktionsrealität |
| 4 | Feature Creep vermeiden, priorisieren, begründen | 2 | Prioritäten P0–P3, Streichregel und Scope-Trennung |
| 5 | Vision, MVP, Vertical Slice und Release-Scope unterscheiden | 2 | Scope-Tabelle mit vier Stufen und Abgrenzung |
| 6 | Windows-/Android-Unterschiede bei UI, Input, Performance, Speicher | 3, 4, 7.5, 7.6, 9 | Plattformmatrix und plattformspezifische Bedien- und Speicherregeln |
| 7 | Annahmen markieren und den bestätigten Stand kennzeichnen | 8, 9, 10 | Annahmen in 8; alle neuen, nicht aus dem Auftrag stammenden Werte in 9 und 10 sowie die übrigen früheren Annahmen sind mit [BESTÄTIGT] als vom Nutzer bestätigt markiert; alle Annahmen sind bestätigt |
| 8 | Eingabelatenz PC < 80 ms, Android < 100 ms [BESTÄTIGT] | 4, 9.2, 9.3 | Messkriterium über 100 Eingaben, p95 |
| 9 | UI-Reaktionszeit < 100 ms für Auswahl und Order | 4, 5.1, 9.2, 9.3 | Eingabezeit bis sichtbare Bestätigung, p95 < 100 ms |
| 10 | Kamera: Pan, Zoom, Fokus, Smoothing, Edge-Scrolling, Touch-Pinch | 4, 9.2, 9.3 | Eigene Tabellen mit Parametern und Testkriterien: Pan 600 px/s, Glättung 0,12 s, Zoom 0,5×–4×, Fokus 0,25 s, Edge-Scrolling 8 px/500 px/s, Pinch 1:1 |
| 11 | Touch: Tap, Long-Press, Drag, Pinch, Kontextmenüs, große Hit-Zonen | 4 | Parameterzeilen zu Tap, Long-Press, Drag, Pinch, Trefferzonen (Hit-Zonen) und Kontextmenü |
| 12 | Maus/Tastatur: Hotkeys, Gruppen, Queues, Tooltips | 4 | Zeilen zu Hotkeys/Gruppen, Shift+Klick für die Order-Queue und Tooltips |
| 13 | Feedback: Auswahlring, Order-Bestätigung, Ressourcen-Flyout, VFX, SFX, Haptik Android | 4, 5.1 | Feedback-Tabellen und Mechaniktest der Galaxiekarte |
| 14 | Kampf-Feedback: Projektilimpact, Explosionen, Schildflares, Hitstop, begrenzter Screenshake | 4, 5.7 | Kampf-Feedback-Tabelle mit Effektgrenzen und Testkriterien |
| 15 | Audio-Feedback: UI-Klicks, Bestätigungen, Warnungen, Musikdynamik | 4, 7.7 | Feedback-Tabelle und Audio-Regeln mit Cue-Zeiten und Musikstufen |
| 16 | Primäre Mechanik Galaxiekarte mit Zweck und Spielerfantasie, Input/Regeln, Feedback/Belohnung, Test | 5.1 | Vier Punkte in 5.1 |
| 17 | Primäre Mechanik Exploration mit Zweck und Spielerfantasie, Input/Regeln, Feedback/Belohnung, Test | 5.2 | Vier Punkte in 5.2 |
| 18 | Primäre Mechanik Kolonisierung mit Zweck und Spielerfantasie, Input/Regeln, Feedback/Belohnung, Test | 5.3 | Vier Punkte in 5.3 |
| 19 | Primäre Mechanik Wirtschaft mit Zweck und Spielerfantasie, Input/Regeln, Feedback/Belohnung, Test | 5.4, 7.3 | Vier Punkte in 5.4; gemeinsame Rechenbasis in 7.3 |
| 20 | Primäre Mechanik Forschung mit Zweck und Spielerfantasie, Input/Regeln, Feedback/Belohnung, Test | 5.5 | Vier Punkte in 5.5 |
| 21 | Primäre Mechanik Diplomatie mit Zweck und Spielerfantasie, Input/Regeln, Feedback/Belohnung, Test | 5.6 | Vier Punkte in 5.6 |
| 22 | Primäre Mechanik Flottenkampf mit Zweck und Spielerfantasie, Input/Regeln, Feedback/Belohnung, Test | 5.7 | Vier Punkte in 5.7 |
| 23 | Primäre Mechanik Schiffdesign mit Zweck und Spielerfantasie, Input/Regeln, Feedback/Belohnung, Test | 5.8 | Vier Punkte in 5.8 |
| 24 | Sekundäre Mechanik Spionage | 6 | Tabellenzeile mit Zweck und Spielerfantasie, Input/Regeln, Feedback/Belohnung und Testkriterium |
| 25 | Sekundäre Mechanik Handel | 6 | Tabellenzeile mit Zweck und Spielerfantasie, Input/Regeln, Feedback/Belohnung und Testkriterium |
| 26 | Sekundäre Mechanik Innenpolitik | 6 | Tabellenzeile mit Zweck und Spielerfantasie, Input/Regeln, Feedback/Belohnung und Testkriterium |
| 27 | Sekundäre Mechanik Events | 6 | Tabellenzeile mit Zweck und Spielerfantasie, Input/Regeln, Feedback/Belohnung und Testkriterium |
| 28 | Sekundäre Mechanik KI-Fraktionen | 6, 7.1 | Tabellenzeile mit Zweck und Spielerfantasie, Input/Regeln, Feedback/Belohnung und Testkriterium sowie KI-Systemregeln |
| 29 | Sekundäre Mechanik Siegbedingungen | 6 | Tabellenzeile mit Zweck und Spielerfantasie, Input/Regeln, Feedback/Belohnung und Testkriterium |
| 30 | System KI | 7.1 | Regeln und Testkriterien für KI-Entscheidungen |
| 31 | System Gegnerdesign | 7.1 | Drei Gegnertypen mit Verhaltens- und Messtests |
| 32 | System Balancing | 7.2 | Simulationsumfang und Siegquoten-Ziele |
| 33 | System Wirtschaft | 7.3 | Zentrale Rechenformel und Zustandsvergleich |
| 34 | System Progression | 7.4 | Freischaltungsregeln und DLC-Neutralität |
| 35 | System UI/UX | 3, 4, 7.5 | Plattformregeln, Bedienparameter und Barrierefreiheitstests |
| 36 | System Save/Cross-Platform | 3, 7.6 | Atomisches Speichern, Versions- und Prüfsummenprüfung sowie plattformübergreifender Hash-Vergleich |
| 37 | Perspektive: Galaxiekarte top-down + taktische Flottenansicht | 9.2, 9.3 | Getrennte Kameramodi-Tabellen mit Blickwinkel, Zoom, Sichtbarkeit, Fokus und Test |
| 38 | Spielmodus: Echtzeit mit Pause; taktischer Kampf pausierbar oder optional automatisch [BESTÄTIGT] | 9.1, 9.3, 5.7 | Spielmodus-Regeln, Pausentests, Wechselregeln und Auflösungsvergleich |
| 39 | Zielgruppe: Core-Strategiespieler 18–45, PC primär, Android vollwertig | 2 | Abschnitt „Zielgruppe“ in Abschnitt 2 |
| 40 | USP: Modernisierte Pax-Imperia-Formel mit tiefer Empire-Simulation, klarer UI, pausierbarer Echtzeit, touch-optimierter Steuerung und cross-platform Spielständen | 2, 3, 7.6 | Abschnitt „USP“ in Abschnitt 2, Plattformmatrix und Save/Cross-Platform |
| 41 | Monetarisierung: Premium-Kauf, optional kosmetische DLCs; kein Pay-to-Win, keine Lootboxen [BESTÄTIGT] | 10, 7.4 | Modell, Testkriterien M1–M8 und Abgrenzung nicht belegbarer Aussagen |
| 42 | Muss-Features: 4X-Kernloop, Diplomatie, Forschung, Wirtschaft, Kolonisierung, Schiffdesign, Flottenkampf | 2, 5.1–5.8 | Abschnitt „Muss-Features“ in Abschnitt 2 und Mechaniken in Abschnitt 5 |
| 43 | Antwortsprache Deutsch | 1–11 | Das gesamte Dokument und die Abgleichstabelle sind auf Deutsch verfasst |
