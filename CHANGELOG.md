# Changelog

## [1.0.12] – 2026-12-24

- Echte Software-Mauszeiger im ganzen Spiel verdrahtet: Schaltflächen zeigen
  Hand oder Sperrkreis, Auswahlfelder Hand, Textfelder `TextEditBeam`, der
  Forschungsgraph die Greifhand (offen/geschlossen), das taktische Radar das
  Zielkreuz und der Holo-Schalter die Hand. Die Optionen zeigen unter „Zeiger“
  alle zwölf Cursor in einem 2×6-Raster ohne Nebenwirkung beim Klick;
  Tooltips messen ihre Mindestbreite an der Schrift und bleiben einzeilig.
- Koloniegründung meldet für unentdeckte Systeme zuerst „Das System muss zuerst
  aufgeklaert werden.“ vor der Grenzprüfung.
- Update-Prüfung: Ein gültiges Release ohne vollständiges Windows/Android-
  Paketpaar (Windows-only) führt bei bereits aktueller Version nicht mehr zum
  Fehlalarm „Die neueste Veröffentlichung konnte nicht geprüft werden“,
  sondern zu „Version 1.0.12 ist aktuell.“ Ursache war das Windows-only-Release
  v1.0.11 ohne Android-APK bei erreichbarer GitHub-API. Für eine neuere Version
  bleibt ein vollständiges Paketpaar Voraussetzung für ein Update-Angebot.
- Tests: vier Oberflächentests an die Planungsphase zu Spielbeginn angepasst;
  neu `Pax.Campaign.FrontEnd.CursorWiring` und `Pax.Update.CurrentWithoutPair`
  (504 Automationstests grün).

## [1.0.11] – 2026-12-23

- Kolonieverwaltung (Profil „Kolonieverwaltung“, Save-Format 22): Kolonien
  führen eine Bauwarteschlange mit bis zu acht bezahlten Aufträgen. Laufende
  Aufträge lassen sich stornieren und erstatten den noch nicht verbauten Anteil
  der bezahlten Kosten. Optional baut eine Kolonie freie Bauplätze selbstständig
  aus.
- Entdeckungssignal (Profil „Entdeckung“, Save-Format 23): In Nachbarsystemen
  beider Heimatwelten liegen einmalige Fundstellen. Erfasst ein eigenes Schiff
  sie mit seinen Sensoren, kann es vor Ort wählen: Sensordaten klären alle
  Schiffe im Zielsystem dauerhaft auf, der Materialvorrat liefert 80 Energie,
  60 Legierungen und 15 Credits. Die Galaxiekarte zeigt Status, Kursoption und
  Entscheidung; Chronik und Hinweise begleiten den Fund.
- Stehende Befehle (Profil „Stehende Befehle“, Save-Format 24): Schiffe können
  dauerhaft das nächste unbekannte System anfliegen, bis alle Systeme bekannt
  sind. Das Ziel bleibt während Flug und Wartezeit reserviert; am Ziel schaltet
  sich der Befehl selbst ab. Save/Load und LAN-Abgleich sind enthalten.
- Autobau-Schwerpunkt (Save-Format 25): Pro Kolonie lässt sich der Schwerpunkt
  Ausgewogen, Energie, Forschung, Industrie oder Wohnen setzen. Der Autobau
  folgt dieser Wahl; die Oberfläche markiert den aktiven Schwerpunkt.
- Sternenkarte logisch neu aufgebaut: deterministische Ringe für 8, 16 und 32
  Systeme; der Sprunggraph ist planar, zusammenhängend, gradbegrenzt und hält
  mindestens zwei Verbindungen pro System. Zusätzliche Kanten verkürzen Wege,
  ohne Routen zu kreuzen; die Heimatwelten liegen getrennt (8 Systeme: ab 3,
  16: ab 4, 32: ab 7 Sprünge). Routen werden als ruhige, leicht gekrümmte Bögen
  gezeichnet.
- Routenabfragen (Nachbarn, Reichweite in Sprüngen) nutzen einen Cache je
  Sternenkonfiguration statt den Graphen pro Abfrage neu zu bauen. Die
  Starttrennung bricht früh ab, wenn die Heimatwelten schon weit genug entfernt
  sind.
- Titelschirm lebt: Erde und Wolken drehen sichtbar (1,15°/s bzw. 1,55°/s),
  zwölf Stationslichter blinken in Rot, Cyan und Amber. Zwei Frachter (Shuttle
  und neuer Meshy-Titel-Frachter) fliegen einen kompletten Zyklus: Warp-in mit
  Blitz, Unterlicht-Anflug, Andocken an einer Bucht mit aktivem Buchtlicht,
  Ablegen, Abflug und Warp-out, bei dem der Blitz das Schiff verdeckt. Kein
  Schiff erscheint oder verschwindet ohne Warp; Sprünge erhalten einen
  gedämpften Sprung-Sound. Reduzierte Bewegung blendet den Verkehr aus und hält
  die Lichter ruhig.
- Planungsphase zu Spielbeginn: Ein interaktiver Start (Neues Spiel oder
  LAN-Host) öffnet pausiert mit einer Planungskarte über der Galaxie.
  „Zeit starten“ (oder Leertaste) setzt die Simulation fort. Forschung und
  erste Befehle lassen sich vorher in Ruhe planen; direkte Subsystem-Starts,
  geladene Partien und manuelle Pausen bleiben unverändert.
- Eigene Mauszeiger im Spiel: zwölf abgestimmte Software-Cursor für Standard,
  Hand, Text, Zielkreuz, Greifen, Sperrkreis und Größenänderung, mit ruhigem
  Kontrast, dunkler Kontur und zentriertem Hotspot.
- UI und Töne nachgeschärft: Pausen-Schaltfläche ist im Pausenzustand markiert,
  die Uhr wechselt auf Amber (Ende: Koralle), die Planungskarte nutzt das
  Amber/Cyan-Schema. Hover, Focus und Close wurden auf −8, −9,5 und −4,5 dB
  abgesenkt, damit Klick und Bestätigung klarer führen.

## [1.0.10] – 2026-12-22

- Kampagnenexpansion folgt der Grenze eigener Systeme: Neue Kolonien entstehen im eigenen oder einem direkt benachbarten System. Pro Flug sind maximal drei Systemverbindungen möglich; längere Flüge dauern entsprechend länger. Neue Partien setzen Heimatwelten nach Möglichkeit weiter auseinander. Die KI berücksichtigt dieselben Regeln.
- Der taktische Vorstoß bewegt sich etwas langsamer; Schirm trifft vorstoßende Gegner besser. Dadurch verliert der besonders starke kristalline Vorstoß einen Teil seines Vorsprungs.
- Große Gefechte ordnen gleichzeitige Trefferzahlen nach verfügbarer Bildschirmfläche
  und Bedeutung, damit sich die sichtbaren Anzeigen nicht gegenseitig verdecken.
  Die Gefechtsbalance gleicht Halten, Schirm und Distanz sowie kinetische und
  organische Waffen genauer ab; schwacher Plasma-Nachschaden wird fairer gerundet.
- Große Echtzeitgefechte: Eigene Kampfschiffe lassen sich gemeinsam auswählen
  und als Gruppe auf Ziel, Vorstoß, Schirm, Halten oder Rückzug befehlen. Bei
  großen Flotten häufen sich Trefferzahlen außerhalb des sichtbaren Bereichs
  nicht mehr am Bildschirmrand. „Halten“ sucht einen neuen Feuerpunkt, wenn
  nach Erreichen des bisherigen Punkts kein Ziel mehr in Reichweite ist.
- Der Abschluss der Startziele passt in die Zielkarte; Werftaufträge nennen
  Entwurf, Revision, Planeten und Restzeit statt interner Nummern. Ein dezenter
  Hintergrund hält den Forschungsbanner vor hellen Sternen lesbar.
- Der Bergungshinweis erkennt ein einsatzbereites Schiff vor Ort und erklärt
  den nächsten Schritt. Bei geöffnetem Inspektor bleibt die Kartenmitte frei,
  damit sich ein fokussierter Fundort leichter auswählen lässt.
- Der Forschungsauftakt ergänzt je nach Bauweise Normteile, Sporenkultur oder
  Kristallgitter als eigene Wahl. Bereits erforschte Vorschläge entfallen; der
  Hinweis erklärt auch das Scrollen zum Startknopf im Detailbereich.
- Der Auftakt stellt drei verfügbare Forschungsrichtungen mit ihren Kosten und
  Wirkungen gegenüber. Das Bergungssignal erklärt die einmalige Wahl und den
  sofort beginnenden Forschungsbonus bereits vor dem Anflug; bei mittleren
  Fenstergrößen hält die Radarposition die erweiterten Startziele frei.
- Nach einem Kampagnenspieltest führen Forschungs- und Startziel-Links zu
  Gebäuden direkt zum sichtbaren Bauangebot. Der Forschungsbanner nutzt die
  verfügbare Breite; der Gefechtsbericht beschreibt eine ausgeschaltete Seite
  unabhängig vom Sieger korrekt.
- Sector Survival wurde vollständig entfernt: Modus, Quellcode, Tests, Inhalte,
  Werkzeuge, Build-Ziele und eigene Dokumentation. Die Kampagne ist der einzige
  Spielmodus.
- Gefechtsbild und Trefferfeedback aufgewertet: weichere, getönte Explosionen mit
  Glutwolke, dünnerer Druckring, blauer Schildring mit drei Ablenkstreifen,
  entfernungsabhängige Strahlstärke mit Mündungsblitz, hellere Arena-Beleuchtung
  und ruhigere, kürzere Schadenszahlen. Hülltreffer am Feind erscheinen warm
  statt rosa; kritische, Schild- und Abschusstreffer behalten ihre Farben.
- Das inaktive Forschungsbanner ist kleiner und ruhiger; aktive Forschung bleibt
  groß hervorgehoben. Die Kamera-Schaltflächen „Stern / Draufsicht / 3D“ haben
  sichtbaren Abstand.
- Neue kontextbezogene Hilfe für jede Ansicht: F1 öffnet und schließt sie
  überall, in den Arbeitsansichten zusätzlich über die Schaltfläche „?“ in der
  Fußzeile. Sie nennt die wichtigsten Eingaben, auf Deutsch und Englisch.
- Schiffe erhalten deterministische Rufzeichen (z. B. „Vigil“) und einen aus den
  abgeschlossenen Gefechtsberichten abgeleiteten Veteranenrang (Rekrut, Erprobt,
  Veteran, As) mit Einsätzen, Siegen, Abschüssen und Schaden in Flottenliste,
  Inspektor, Gefechtslisten und Veteranenakte.
- Neues Spiel mit Schwierigkeit (Rekrut, Offizier, Admiral) für das KI-Verhalten
  und optionalem Partieziel (Frei, Vorherrschaft, Forschung, Wirtschaft). Der
  Fortschritt des Partieziels steht im Reich-Bildschirm.
- Der Reich-Bildschirm scrollt auf kompakten Fenstern und bei großer Schrift
  innerhalb seines Rahmens, statt Chronik und Bedienelemente abzuschneiden.
- In Kampagnengefechten fahren Schiffe den gesetzten Manöverpunkt an und
  halten ihn. Die Doktrin „Halten“ legt bei einem entfernten Kontakt einen
  festen Feuerpunkt an, statt zwischen Ziel und Startposition zu pendeln.
- Die Taktik „Halten“ bleibt mit 48 % im Korridor der Taktikmatrix: Die
  gepanzerte Hülle wiegt den festen Feuerpunkt auf, Durchbruch verliert etwas
  Schadensbonus und Schirm trifft eine stehende Halten-Linie härter.
- Die Taktik-Texte im Spiel, der Balance-Report und sein Generator nennen die
  tatsächlich geltenden Stance- und Konterwerte. Die Spielertexte bauen ihre
  Zahlen aus `FPaxTacticBalance()` statt aus festen Übersetzungszeilen; ein
  Kommentar an den Konstanten hält Text und Code zusammen. Inline-Zeilen in
  Flottendetail und Schiffsinspektor nennen nur die kurzen Stance-Kernwerte;
  die vollständige Konterliste steht im Tooltip und in der HUD-Karte.
- Geschütze können erreichbare Feinde unter Feuer nehmen, während das
  Angriffsziel außer Reichweite liegt. Der Angriffsbefehl bleibt priorisiert.
  Der Gefechtsinspektor zeigt die Reichweite des befohlenen Ziels und den
  letzten sichtbaren Ersatzkontakt.
- Die Kaskadenkanone feuert drei einzelne Schüsse im Abstand von 100 ms mit
  eigener Mündungsreaktion. Jeder Schuss startet an der aktuellen Schiffsposition.
- Bei manuellem Zielen richtet sich das eigene Schiff auch zwischen den
  Salven am Zielvektor aus. So bleibt die Schussrichtung beim Seitwärtsflug lesbar.
- Das Hauptmenü zeigt die Erde mit Wolken und Atmosphärenkante hinter der
  beleuchteten ISS. Eine ruhige Orbitkamera hält die Station im Fokus. Der
  Shuttle-Vorbeiflug und die Kamerastöße des Titelgefechts entfallen.
- Meshy-Kreuzer und Angreifer liefern sich oberhalb und hinter der Station ein
  längeres Gefecht mit lesbaren Salven und getrennten Treffern.
- Hauptmenü und Update-Karte erhalten klarere Schrift, ruhigere Schaltflächen
  und sichtbare Fokuszustände. Die flächige Menütextur verdeckt die Titelszene
  nicht mehr.
- Menükarten und Dialograhmen zeichnen ihre Rahmenlinie als schmalen Rand
  innerhalb des eigenen Abstands; ihr Inhalt liegt frei vom Rahmen. HUD-Flächen
  mit sehr schmalem Abstand behalten die kompakte Plattenform.
- Schaltflächen kacheln ihre Meshy-Fläche wie die Panelrahmen als schmalen Rand in
  den äußeren 7 px seitlich und 4 px oben/unten, die Mitte bleibt ruhige Platte.
  Rahmen- und Zierlinien der Kunst liegen damit außerhalb des Textabstands;
  linksbündige Beschriftungen in Startzielen, Inspektor-Aktionen und Options-Zeilen
  liegen frei vom Rahmen, ebenso Reiter und Tasten, auf 1920×1080 wie auf 960×540.
- Der Capture-Wächter lehnt Läufe mit leeren Readout-Rechtecken ab und nennt
  in einer Meldung alle Fehlschlag-Gründe auf einmal; die Prüfoption
  `-Fault Readout` belegt das in einem echten Fehllauf.
- Die Gefechtsübersicht im Gefechtsbericht setzt Beschriftungen und Werte auf
  der schmalen Berichtsspalte in eigene Zeilen, statt sie übereinander zu
  drucken.

## [1.0.9] – 2026-12-19

### Forschungsziel-Planer

- Neuer reiner Planer `FPaxResearchGoalPlanner` (`PaxSim`, ohne Slate-Abhängigkeit)
  und `FPaxCampaign::PlanResearchGoal`: Er berechnet aus dem aktuellen Spielstand
  deterministisch die vollständige Abfolge bis zum Ziel, überspringt bereits
  erforschte Projekte, führt ein laufendes Projekt des Plans zuerst zu Ende und
  meldet ein anderes laufendes Projekt, Pause sowie unerreichbare Ziele
  nachvollziehbar. `GetResearchGoalPath` nutzt denselben Planer.
- Forschungsziele lassen sich jetzt auch direkt aus dem Schnellzugriff setzen,
  entfernen, zur Warteschlange hinzufügen oder aus ihr entfernen. Abgelehnte
  Aktionen bleiben sichtbar und nennen den Grund im Schnellzugriff. Nicht
  erreichbare Ziele sind in der Forschung mit deaktivierter Aktion und klarer
  Begründung sichtbar.
- Die große Forschungsanzeige oben zeigt bei gesetztem Ziel den Planfortschritt
  (`Schritt k/N`) und bei einem anderen laufenden Projekt `wartet auf <Projekt>`.
  Die bestehende Anzeige mit Puls, Fortschrittsbalken, Restzeit und Rückmeldung
  bleibt erhalten.
- Die automatische Kette startet jeden nächsten geplanten Schritt über die
  bestehende Simulations- und Command-Schicht, bis das Ziel erforscht ist; danach
  endet die Planung sauber. Kosten, Verfügbarkeit, Busy-Zustand und das
  bisherige Save-Format bleiben unverändert.
- Neue Tests decken Planerreihenfolge mit transitiven Abhängigkeiten,
  Überspringen erforschter Schritte, laufendes geplantes und fremdes Projekt,
  Pause, automatischen Start, Zielende, unerreichbare Ziele sowie Setzen,
  Abfragen und Zurücksetzen über Forschungsansicht und Schnellzugriff ab.
- Übersetzungen für Deutsch und Englisch ergänzt; das Projekt führt keine dritte
  Sprache.

### Erkundung und Kommandobrücke

- Neue Auto-Erkundung: Ein eigenes Schiff erkundet auf Wunsch selbstständig das
  nächste unbekannte System, bis alle Systeme bekannt sind. Die stehende Order
  ist im Schiffsinspektor der Galaxie und im Flottenkommando schaltbar, nutzt den
  bestehenden Navigationsbefehl und schaltet sich am Ende selbst ab.
- Neuer Lagebericht im Reich: Die dringendsten Lagen stehen zuerst und führen per
  Aktion direkt zu Gefecht, Schiff, Planet, Forschung oder Reich. Dazu zeigt die
  Chronik die neuesten Ereignisse, filterbar nach Alle, Militär, Forschung und
  Reich; abgeschlossene Gefechte öffnen den Gefechtsbericht.

### Musik und Abschluss

- Adaptive Bedrohungsmusik: Die Musikbett-Mischung reagiert auf aktive eigene
  Gefechte, feindliche Schiffe an eigenen Kolonien sowie kurze Frontier- und
  Hafen-Fristen. Es werden nur vorhandene Musikschleifen umgewichtet; die ruhige
  und die statische Mischung bleiben unverändert.
- Erweiterte Abschlussbilanz: Nach Sieg, Niederlage oder Unentschieden zeigt der
  Abschluss zusätzlich Forschung, gegründete Kolonien, gewonnene und verlorene
  Gefechte sowie Schiffverluste.

### Startstabilität und Forschungsziel-Rückmeldung

- Start-Frame-Schutz: Der Echtzeit-Ticker führt pro Frame höchstens vier
  Simulationstakte aus (`UPaxCampaignSubsystem::MaxRealtimeCatchUpTicks`). Ein
  langer Start- oder Aufwach-Frame verwirft den Überschuss, statt ihn synchron
  abzuarbeiten. Der Test `Pax.Campaign.Session.StartupFrameCatchUp` misst den
  echten Tickerpfad in einer Spielwelt gegen die alte unbegrenzte Schleife.
- Forschungsziele melden Abschluss und Abbruch sichtbar: Die große Anzeige oben
  zeigt „Forschungsziel abgeschlossen: …“ bzw. „Forschungsziel abgebrochen: …“,
  und die Statuszeile bestätigt das Entfernen eines Ziels.

### Schnellzugriff und Forschungsanzeige

- Neuer Schnellzugriff: Die Fußzeile bietet „Suchen“ und Strg+K öffnet eine
  Suchleiste über der aktuellen Ansicht. Sie findet Arbeitsbereiche, eigene
  Kolonien und Schiffe, bekannte Systeme sowie alle Forschungsprojekte ein-
  schließlich gesperrter Ziele. Groß-/Kleinschreibung und Umlaute werden
  ignoriert; Enter öffnet den ersten Treffer, Esc oder „Schließen“ schließt,
  ein Klick springt direkt zum Eintrag. Die Suche ist rein lesend, erscheint
  nur in Kampagnen-Arbeitsbereichen und durchsucht das jeweilige Regelprofil
  mit eigenem Erforschungskatalog.
- Die große Forschungsanzeige oben zeigt jetzt einen echten Fortschrittsbalken
  mit dem exakten Anteil der bezahlten Forschungsarbeit, eine Restzeit
  („noch ca. M:SS“) und die verbleibende Wegstrecke zum Ziel („Weg: noch N
  Schritte“). Bei laufender Forschung füllt sich der Balken stufenlos; pausiert
  oder im Leerlauf gelten eigene Zustände. Wechselt Projekt oder Ziel, pulst der
  Titel kurz in Elfenbein und kehrt zur Ruhefarbe zurück; bei reduzierter
  Bewegung entfällt der Puls.
- Forschungsanzeige und Schnellzugriff nutzen vorhandene Klick- und
  Bestätigungstöne; es kommen keine neuen Audiodateien hinzu.

### Kompatibilität

- Kein neuer Befehl und kein neues Save-Format. Die Auto-Erkundung ist eine
  lokale Laufzeit-Markierung des Hosts und wird nicht gespeichert. Der
  Schnellzugriff liest nur den Kampagnenzustand und schreibt weder Spielstand
  noch Netzwerkverkehr.
- Die Übersetzungsvorlagen für Schnellzugriff, Restzeit und Wegstrecke sind
  auch auf Englisch vorhanden.

## [1.0.8] – 2026-12-19

### Forschung und Bedienung

- Forschungsziele lassen sich auch für noch nicht erforschte Projekte setzen.
  Eine geordnete Warteschlange arbeitet bis zu 16 Ziele nacheinander ab und
  erforscht alle nötigen Vorarbeiten automatisch.
- Das aktuell erforschte Projekt bleibt groß oben in der Mitte sichtbar; die
  Anzeige nennt Ziel und Warteschlange. Gesperrte Projekte zeigen den konkreten
  fehlenden Grund statt einer allgemeinen Zeile.
- Die Startziele führen mit sichtbarem nächsten Schritt, Fortschritt und
  blockierten Hinweisen durch die erste Kolonie und den ersten Schiffsbau.
- Die Oberfläche zeigt Flugkurs und Ziel einer ausgewählten Einheit, korrigiert
  Schiffsinspektor und Kamera und führt durch Speicherstände und Optionen.

### Stabilität und Start

- Neuer Startwächter: Nach einem abgebrochenen Start erkennt das Spiel die
  vorige Startphase und bietet beim nächsten Start einen sicheren Grafikmodus
  (Fenster 1280×720, DirectX 11, reduzierte Qualität) an. Die Diagnose steht in
  `Saved/Logs/PaxStartup.txt`.
- Die Startdiagnose bleibt bei automatischen Testläufen und Aufnahmen inaktiv.

### Update und Release-Sicherheit

- Das Android-Update fordert die Berechtigung `REQUEST_INSTALL_PACKAGES` an und
  führt zu „Unbekannte Apps installieren“, wenn sie fehlt.
- Unterbrochene Update-Downloads werden per HTTP Range ab der vorhandenen
  `.part`-Datei fortgesetzt; vollständige Teile und bereits geladene Pakete
  werden vor der Nutzung per SHA-256 geprüft und übernommen.
- Die HTTPS-Prüfung des Updates nutzt die mitgelieferten Wurzelzertifikate.

### Kompatibilität

- Bestehende Spielstände bleiben lesbar. Die Forschungsziel-Warteschlange nutzt
  Save-Format 18; ältere Stände behalten ihr bisheriges Verhalten.
- Windows- und Android-Paket entstehen aus demselben Quellstand; das Update im
  Spiel erkennt 1.0.8 von 1.0.7 aus dem GitHub-Release-Feed.

## [1.0.7] – 2026-12-18

### Forschung und Bedienung

- Die Forschungsziel-Vorschau zeigt den vollständigen Weg zum Ziel mit allen
  Schritten und der geschätzten Dauer je Schritt sowie der Gesamtzeit.
- Ohne aktives Forschungsziel erscheinen drei bis vier empfohlene Startziele.
  Ein Klick setzt das Ziel und arbeitet alle nötigen Vorarbeiten automatisch ab.
- Das aktuelle Forschungsthema bleibt groß oben in der Mitte sichtbar; die
  Anzeige ist anklickbar und öffnet die Forschung.
- Bildrate wählbar: 30, 60, 120 oder 144 fps (Standard 60, VSync bleibt aktiv).
- Sprache (Deutsch/Englisch), Textgröße (100/125/150 %), KI-Verhalten und
  weitere Optionen wirken direkt; die Auswahl bleibt beim Wechsel erhalten.
- Autosave alle 3 Minuten in einen eigenen automatischen Speicherstand (Slot 6).
- Plaketten und Banner sind auf Android mindestens 48 dp groß; Android nutzt
  das halbe Effektbudget (100 statt 200 Effekte).

### Stabilität, Start und Gefecht

- Neues sicheres Startskript `Start-PaxAeterna-Sicher.cmd`: Fenster, 1280×720
  und DirectX 11 für Probleme mit Grafiktreiber oder Start.
- Kurze Startdiagnose mit Grafikkarte, Treiber und Startdauer in
  `Saved/Logs/PaxStartup.txt`.
- Schiffsplaketten bleiben reine Beschriftungen ohne Klickfang; der Titel im
  Schiffsinspektor folgt Auswahl und Umbenennung sofort, die Kamera kehrt nach
  dem Zuschauerwechsel zurück und Explosionen werden ohne Überstrahlen
  dargestellt.

### Kompatibilität

- Keine neue Save-Formatversion; bestehende Spielstände, Profile und Berichte
  bleiben lesbar.
- Windows- und Android-Paket entstehen aus demselben Quellstand; das Update im
  Spiel erkennt 1.0.7 von 1.0.6 aus dem GitHub-Release-Feed.

## [1.0.6] – 2026-12-17

### Spielgefühl und Bedienung

- Die Kampagnensimulation läuft mit 10 Hz; Timer, Wirtschaft und Forschung behalten ihre Dauer, Gefechte laufen dadurch sichtbar flüssiger und enden spätestens nach 300 s.
- Kamera und Eingabe folgen festen Normwerten: Zoom 0,5×–4×, Pinch 1:1, Fokus 0,25 s Ease-Out, Drag ab 12 px mit 1:1-Pan, 600 px/s Tastatur-Pan und 500 px/s Kanten-Scrollen. Das Kanten-Scrollen lässt sich in den Optionen abschalten.
- Gefechte lassen sich jetzt im laufenden Gefechtsbildschirm und vorab in der Flottenansicht über „Auto-Auflösung“ mit Bestätigung beenden. Die Auflösung nutzt dieselben Kampfformeln, schließt innerhalb eines Ticks ab, erzeugt einen echten Gefechtsbericht und kehrt zur Galaxiekarte zurück.

## [1.0.5] – 2026-12-17

### Meshy-Oberfläche

- Schaltflächen, Paneelrahmen, Symbole und Menühintergrund nutzen die fünf am
  16.12. erzeugten Meshy-Originale unter `/Game/Pax/UI/Meshy`. Beschriftungen,
  Fokus, Hover, Druck und Wertimpuls bleiben live in Slate gezeichnet.
- Fehlt eine Textur, fällt jede Rolle auf die bisherige Vektorzeichnung zurück.
- Symbolbögen werden als 4×4-Raster angesprochen; nicht belegte Zellen bleiben
  beim nativen Symbol.

### Einstieg und Flugbefehle

- Ausgewählte eigene Schiffe zeigen nach einem Navigationsbefehl einen
  gerichteten Flugkurs mit Zielpfeil; die Schiffskarte nennt Ziel und Ankunft
  im Orbit. Der Filter für Bewegungsvektoren bleibt wirksam.

### Update im Spiel

- Das Hauptmenü prüft automatisch die neueste GitHub-Veröffentlichung und zeigt
  Status, Fortschritt und Fehler. Nur ein vollständiges Windows-/Android-Paar
  mit gültiger Größe und SHA-256 wird angeboten.
- Windows lädt in den geschützten Downloadordner, prüft das ZIP vor dem
  Entpacken (Pfade, Größen, Kompression, CRC32) und installiert in einen neuen
  Versionsordner. Die laufende Installation und die Nutzerdaten bleiben erhalten.
- Android prüft Paketname, Buildnummer und Signatur vor der Übergabe an den
  Systeminstaller. Der Systemdialog bestätigt die Installation sichtbar. Die
  JNI-Klasse bleibt trotz R8-Verkleinerung erhalten (`ProguardAdditions.txt`).
- Neue Tests: `Pax.Update.VersionOrdering`, `Pax.Update.PublishedPair`,
  `Pax.Update.Archive`, `Pax.Campaign.UI.MeshySkinPaint`.

### Kompatibilität

- Keine neue Save-Formatversion; bestehende Spielstände bleiben lesbar.

## [1.0.4] – 2026-12-02

### Frontier-Startpfad

- Der Format-14-Playthrough aktiviert die Frontier-Krise jetzt über denselben
  sichtbaren New-Game-Schalter, den auch Spieler bedienen. Die Logik liegt in
  `UPaxAppShellWidget::EnsureFrontierScenarioEnabled`; Playthrough und
  Automationstest rufen dieselbe Funktion auf.
- Der neue Automationstest `Pax.Campaign.UI.RaceSetup.FrontierReplayToggle`
  prüft den Ausgangszustand, den tatsächlichen Klick, die Idempotenz und den
  daraus entstehenden Start mit Frontier=1, einer Frontier-Site und zwei
  eigenen Kolonien.
- Gegenprobe im Testlauf: Ohne den Klick bleibt Frontier=0, es entstehen keine
  Frontier-Site und nur eine Kolonie; der Test schlägt dann fehl. Anschließend
  wurde der Klick wiederhergestellt und der Test erneut grün ausgeführt.

### Kompatibilität

- Keine neue Save-Formatversion; bestehende Spielstände, Profile und Berichte
  bleiben lesbar. 1.0.4 enthält alle Korrekturen aus 1.0.3.

## [1.0.3] – 2026-12-02

### Startklarheit

- Ein normales neues Spiel beginnt nur noch mit **Sol** und genau einer
  Heimatkolonie. Die Grenzsektor-Krise ist keine aufgezwungene zweite Kolonie
  mehr, sondern ein sichtbarer Schalter im New-Game-Setup.
- Der Schalter **„Grenzsektor-Krise · Aus/An“** erklärt beide Startlagen. Nur
  bei „An“ entsteht zusätzlich eine Frontier-Kolonie in einem Nachbarsystem;
  die Krise öffnet weiterhin nach 2:30 Spielzeit.
- Die Frontier-Welt heißt im Planetenverzeichnis **„Grenzsektor-Kolonie“**.
  Das Startziel lautet bei aktiver Krise „Eine weitere Welt besiedeln“ und
  sonst „Eine zweite Welt besiedeln“.
- Der bisherige Sol/Altair-Start ist damit erklärt: Altair war bei Seed 42 der
  erste Nachbar von Sol und wurde durch die standardmäßig aktive Frontier-
  Kolonie sofort zum zweiten aufgedeckten System.

### Weitere behobene Punkte

- Gefechtsrahmung reserviert jetzt auch die linke Navigationsleiste; die
  Kamera zentriert zwischen beiden Leisten statt unter dem rechten Inspector.
- Feste Gefechts-Zustandsleiste mit absoluten Hüllen-/Schildwerten und zwei
  getrennten Metern.
- Werftfilter als feste Werkzeugleiste mit echten Katalogzahlen, Seitenangabe
  und Rücksprung auf Seite 1; ein Forschungslink setzt den Filter zurück.
- Leere Nachbarschaftsliste im erweiterten Gefecht wird ohne Schleifen-
  Fehlzugriff behandelt.
- `Rest` in der Spielstandliste ist initialisiert; die C4701-Warnung ist
  beseitigt.
- Audio-Geräteprüfung robuster gegen gleichzeitig laufende Spiel-Cues.

### Kompatibilität

- Keine neue Save-Formatversion; bestehende Spielstände, Profile und Berichte
  bleiben lesbar.

## [1.0.2] – 2026-12-01

### Gefechtsbericht und Nachbesprechung

- Vergleichs-Scorecard im Gefechtsbericht: Überlebensrate, Trefferquote und
  Schadensanteil beider Seiten als lesbare Balken, mit absoluten Werten für
  Schiffe, Treffer und Schaden.
- Regelbasiertes **Actionable Debrief** mit vier getrennten Beobachtungen zu
  Munitionsmangel, Crewverlusten, Moralkollaps und Schildadaption. Jede Zeile
  nennt Beobachtung und Testhinweis; neutrale Fälle bleiben sichtbar. Es werden
  keine KI-Texte erzeugt und keine Kampf-, Moral-, Crew- oder Schildregel
  automatisch verändert.
- Die Berichtsübersicht lässt sich separat aufklappen und besitzt einen eigenen
  Report-Cue, damit sie nicht als generischer Klick doppelt klingt.
- Kompakte Bereitschaftsanzeige mit Zustandsstufen für Moral, Crew, Munition
  und Schildadaption sowie verbleibender Schild-Offline-Zeit. Die Anzeige folgt
  der Auswahlreihenfolge und dem ersten lebenden Schiff; das Tooltip erklärt
  alle Schwellen.

### Audio und Präsentation

- Drei neue In-Gefechts-Cues: `Miss`, `ShieldAdaptation` und `AmmoLow`. Der
  Studio-Bestand wächst damit auf **66 Cues / 21.184.680 Bytes**.
- Zentrale Ereignis-zu-Cue-Tabelle (`EPaxCombatAudioEvent`) für Waffenfeuer,
  Treffer, Fehlschüsse, Schildbruch, Telemetrie, Ausgänge und UI. Die
  Präsentation fragt Ereignisse ab, keine frei gewählten Cue-Namen.
- Der Combat-Conductor dedupliziert identische Cue/Action/Schiff-Anfragen im
  selben Batch und zählt sie als `Deduplicated`; unterschiedliche Schiffe
  bleiben getrennte Anfragen und unterliegen weiterhin den Dichte-Obergrenzen.
- Hörbare Schwellen für niedrige Munition, Schildadaption und Moralbrüche,
  ohne jede kleine Wertänderung zu einem Dauerton zu machen.

### Taktik-Balance

- Finaler kontrollierter Lauf über **259.200 Kämpfe** mit echten Rassenpaketen,
  drei Profilen und drei unabhängigen Replikaten. Der Harness prüft die
  aggregierten Bänder, Rassen-/Doktrin-Achsen, Determinismus und
  Near-Lock-Grenzen.
- Die sechs verbleibenden Detail-Randzellen liegen höchstens 1,17
  Prozentpunkte außerhalb des 33–67-%-Ziels, alle 95-%-CIs schneiden das Band
  und keine Zelle liegt außerhalb der 5–95-%-Near-Lock-Grenze. 18 von 432
  Profilzellen liegen außerhalb des Ziels, keine außerhalb der Near-Lock-Grenze.
- Der Organisch-Kokon behält mit 135 ‰ eine robuste Nahkampfidentität und
  erhält als Schildformation +1 % Schaden; der Laser erhält +14 %
  Trefferbonus, Plasma liegt bei 980 ‰, das Kristallin-Prisma bei 11 %
  Ausweichen. Die Schild-/Halten-, Schild-/Durchbruch- und
  Durchbruch-/Distanz-Konter bleiben als lesbare Antworten erhalten.
- Die produktionsnahe Kampagnenmatrix besteht mit **2.304 Kämpfen**,
  `pass=true`, 0 ungültigen Ergebnissen, 0 Determinismusfehlern und ohne
  Pathologie. Der fokussierte Taktikmatrixtest bestätigt die Formations-
  korridore: Halten 52 %, Durchbruch 45 %, Schild 45 %, Distanz 48 %.

### Kompatibilität

- Keine neue Save-Formatversion und keine geänderte Campaign-Serialisierung.
  Bestehende Spielstände, Profile und abgeschlossene Gefechtsberichte bleiben
  lesbar.

### Qualität

- Editor-Build: **Succeeded** (`Saved/Automation/EditorBuild-Release-1.0.2b.log`).
- Vollständige Unreal-Automation-Suite: **402 succeeded, 0 failed, 0 not run**
  (`Saved/Automation/FullSuite-Release-1.0.2b/index.json`).
- Balance-Harness: **259.200 Kämpfe**, 3 Replikate, deterministisch,
  `pass=True`; 6/144 Matrix-Randzellen, 18/432 Profil-Randzellen, 0 Near-Locks.
- Produktionsmatrix: **2.304 Kämpfe**, `pass=True`, keine Pathologien.
- Python-Werkzeuge: **265 Tests OK**; CI-Werkzeuge: **12 Tests OK**.

## [1.0.1] – 2026-12-01

### Gefechtstiefe und Bericht

- Kompakte Bereitschaftsanzeige im Gefechts-HUD: Moral, Crew, Munition,
  Schildausfall und Schildadaption des ausgewählten Verbands auf einen Blick.
- Gefechtsbericht mit vier Seiten: Übersicht, Teilnehmer, Analyse und Verlauf.
- Reproduzierbares Gefechtsurteil (0–100, Note A–D) aus Sieg, Überlebenden,
  Trefferquote, Schadensanteil, Moral, Munition und Schildadaption.
- Automatische Nachbesprechung mit priorisierten, umsetzbaren Hinweisen statt
  einer reinen Textwand.
- Waffenwirkung aus dem tatsächlichen Schussjournal: Schüsse, Treffer,
  abgefangene Salven sowie gedeckter Schild- und Hüllenschaden je Modul.
- Veteranenakte je überlebendem Schiff aus den vorhandenen abgeschlossenen
  Berichten: Einsätze, Siege, Überlebensrate, Abschüsse und Schadensbilanz.
- Gefechtsverlauf als Vier-Sekunden-Schadenspuls mit Treffer- und
  Schadenssummen; ältere, nicht mehr im Journal vorhandene Pulse werden nicht
  geschätzt.
- Schnellaktionen vom Bericht direkt zu Flotte und Werft; der Bericht bleibt
  schreibgeschützt und verändert keinen Kampagnenzustand.

### Kompatibilität

- Keine neue Save-Formatversion: alle Auswertungen lesen bestehende
  Telemetrie, Berichte und das vorhandene Schussjournal.
- Bestehende Spielstände und Profile bleiben unverändert lesbar.

### Qualität

- Editor-Build: erfolgreich.
- Fokussierte Berichtsrouting- und Bereitschaftstests: erfolgreich.
- Vollständige Unreal-Automation-Suite: **397 succeeded, 0 failed, 0 not run**.
- Python-Werkzeuge: **265 Tests OK**, CI-Werkzeuge: **12 Tests OK**.

### Release-Artefakte 1.0.1

- Windows-ZIP `PaxAeterna-1.0.1-Windows.zip`: 681.475.037 Bytes,
  SHA-256 `90c7142a26c65ef5d8c944784e376b451380d0ec9ebdf01780bce9606e028333`.
  39 Mitglieder, vollständige CRC-/Größen-/SHA-256-Prüfung aus dem
  Shipping-Layout, inklusive GameInput-Redistributable und Credits.
- Public Build Inputs: SHA-256
  `48a587de434b0946a8ab81eaaee746dcb80a6c4118953726519caeacabe4f3fc`
  (1.430 Dateien, Profil `cruisers-and-raid-smart-factory-v1`).
- Windows-Patchrelease. Die Android-SDK-Umgebung ist auf diesem Host weiterhin
  ungültig; für 1.0.1 wird daher kein Android-Paket behauptet.

## [1.0.0] – 2026-11-30

### Balance und Taktik

- Rassenbewusster Taktik-Balance-Harness über alle Rassen aus
  `FPaxCampaignCatalog::ExpandedRaces()`.
- 3 Rassen × 3 Gegnerrassen × 16 Doktrinpaarungen × 3 Profile × 200 Seeds.
- 86.400 Kämpfe pro Lauf, reproduzierbare Seed-Ableitung, Same-Seed-Determinismus.
- Wilson-95-%-CIs, Doktrinbänder und Rassen-/Profil-Achse in JSON und CSV.
- Guardrail `Tools/ci/run_tactic_balance.ps1` mit Exit-Code 0.
- Frontier-Verteidigung: Räuberhülle auf 75 % reduziert, damit die bestehende
  Gate-Defence-Pipeline innerhalb des Frontier-Fensters auflöst.

### Qualität

- Volle Unreal-Automation-Suite: **370 succeeded, 0 failed, 0 skipped**.
- Harness-Lauf: **pass=yes**, **deterministic=yes**, 0 Draws, 55 Sekunden.
- Capture `Saved/Captures/TacticHold-Balance-20261130.json`: `valid=true`.

### Release-Artefakte 1.0.0

- Windows-ZIP `PaxAeterna-1.0.0-Windows.zip`: 613.597.442 Bytes,
  SHA-256 `6dbb2d1f867166ff437ef9716e5670eb7fb77fecd3d79887cfa10d1c5ea944ab`.
  Das ZIP wurde mit vollständiger Mitglieder-/CRC-Prüfung aus dem
  Shipping-Layout erzeugt.
- Android-APK `PaxAeterna-1.0.0-Android.apk`: 397.931.452 Bytes,
  SHA-256 `5abb59d0ef1aa53440d89b7e28143c4f89f7c3f9dcd1208a898a645d01141c2b`.
  Version 1.0.0, VersionCode 1000000, Universal-ABI arm64-v8a + x86_64,
  v2/v3-signiert mit dem bestehenden Distributionsschlüssel.
- Öffentliche Build-Inputs: SHA-256
  `92219bbffa1840e810cc1256a2e3dcae067fd8063aceb2f86907afba0078b4e8`
  (1.388 Dateien, 97 ausgeschlossene lokale Dateien).
- Quell-Automation: 370 succeeded, 0 failed, 0 skipped. Der paketierte
  Stagen-Lauf meldete 355 erfolgreiche Tests und einen UI-Flake
  (`SystemPlanetCalloutOrders`); der isolierte Wiederholungslauf war grün.

### Offene Punkte

- Crossplay-, Cook-Inventar- und Performance-Abnahme wurden für dieses
  Paketpaar nicht erneut vollständig durchgeführt.
- Die Balance-Matrix ist stark um 50 % zentriert; die statistisch sichtbare
  Rassendifferenz ist derzeit auf das Schirm-Spiegelduell begrenzt.
- Physische ARM64-/WLAN- und Zwei-Controller-Abnahme bleiben offen.
