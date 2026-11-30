# Pax Aeterna – Kampagnenablauf und Echtzeitspiel

## Nutzerauftrag und Arbeitsentscheidung

Am 16.11.2026 erweitert der Nutzer den bereits freigegebenen Ausbau ausdrücklich
um Titelmenü, Neu/Laden/Speichern/Multiplayer/Optionen/Beenden, Völker und eigene
Völker, planetare Bauverwaltung, erforschbare Schiffsrümpfe/Waffen/Kerne,
eigene Schiffsentwürfe und Ausbau, getrennte Funktionsbildschirme sowie Echtzeit
mit Pause. Die Galaxiekarte bleibt die zentrale Ansicht. Auf Rückfrage bestätigt
er **Flaggschiffe als Kommandoschiffe**. Autopause bei wichtigen Ereignissen
überlässt er der Umsetzung.

Dies ist ein Architekturausbau mit drei zusammenhängenden Arbeitsbereichen:
enginefreie Kampagnenregeln, native Oberfläche und Engine-/Speicher-/Netzanbindung.
Die ausdrücklich beschriebenen Funktionen sind zur Umsetzung beauftragt;
dieselben Funktionen werden nicht erneut zur Freigabe vorgelegt. Keine Commits,
keine externen Nachrichten oder kostenpflichtigen Dienste. Sichtbare Tests
ausschließlich rechts, Hintergrundprozesse erlaubt.

## Verbindlicher Spielablauf

Beim normalen Start erscheint die Titelansicht. Eine Partie wird erst durch
erfolgreiches Neu oder Laden aktiv. Speichern ist ohne aktive Partie deaktiviert;
bei aktiver Partie gibt es Fortsetzen. Ein Startentwurf und ein fehlgeschlagener
Ladeversuch verändern die laufende Kampagne nicht.

Neues Spiel wählt Seed, 8/16/32 Systeme, eine von zwei Vorgabespezies oder eine
eigene Spezies. Eigene Namen und Merkmale besitzen ein geprüftes Punktebudget.
Die Spezies ist von der Spieler-/Fraktionsnummer getrennt. Eine Startkolonie und
Startflotte pro Reich ermöglichen einen vollständigen Spielablauf.

Die Galaxie bleibt im selben Level. Forschung, Planet, Werft/Schiffskonfigurator,
Flotten und Gefecht erhalten eigene große Seiten; die seitlichen alten
Entwicklerpanels werden nicht alle gleichzeitig eingeblendet. Zurück/Galaxie
führt ohne verlorenen Zustand zur Karte. Planetenklick öffnet dessen stabile
Planetenauswahl; Besitzer, Gebäude, Aufträge und Bauangebote gehören diesem
Planeten und Reich.

## Regeln und Freischaltungen

Ein gemeinsam abgefragter Katalog enthält Technologien, Gebäude, Rümpfe, Module,
Kerne und Spezies. Er ist die Quelle für Beschriftungen, Voraussetzungen, Kosten,
Bauzeiten und Ablehnungsgründe. Gesperrte Technologien/Bauteile bleiben sichtbar
mit ihrem Grund und lassen sich weder über die UI noch über Befehle umgehen.

Bestehende IDs bleiben eindeutig: Gebäude1–6, Rümpfe1Arche/2Korvette/3Kreuzer/
4Linienschiff; Rumpf5 wird das Flaggschiff. Visuelle Asset-Indizes sind andere
Nummern und werden ausdrücklich abgebildet. Kern6 ist der anfängliche Reaktor;
Energieerzeugung wird von Modulverbrauch getrennt. Forschung schaltet mindestens
Gebäude, größere Rümpfe, weitere Waffen, Schilde, verbesserte Kerne und
Kommandotechnik tatsächlich frei.

Ein Schiffsentwurf enthält Besitzer, Namen, Rumpf, eigenen Kernplatz,
Modulliste, stabile ID und Revision. Regeln prüfen erforschte Teile, Slots,
Energiebilanz und Kosten. Ein Bauauftrag bindet eine unveränderliche Revision;
späteres Bearbeiten verändert kein bereits bestelltes Schiff. Eine eigene Werft
baut Schiffe aus gespeicherten Entwürfen und rüstet eigene Schiffe desselben
Rumpfes auf eine neue Revision um. Kosten werden einmal angenommen, Laufzeiten
über die Kampagnenuhr abgewickelt. Abgewiesene Aktionen verändern keinen Zustand.

Flaggschiffe sind erforschbare Kommandoschiffe mit sichtbarer Kommandoausrüstung
und einem begrenzten, nicht mehrfach stapelbaren Führungsbonus. Das Gefecht
verwendet die tatsächlich gebauten Rümpfe, Waffen, Kerne und Verteidigungen.

## Zeit, Bewegung und Gefecht

Die Simulation verwendet feste Schritte von0,25Simulationssekunden. 1x/2x/4x
verändert die Anzahl der Schritte, nicht die Regeln. Wirtschaft, Forschung und
Aufträge laufen aus derselben Uhr. Flottenbefehle bewegen eigene Schiffe zwischen
Systemen; aufeinander treffende verfeindete Flotten erzeugen ein tatsächliches
laufendes Gefecht. Taktik, Zielwahl, Bewegung, Waffenabklingzeit, Schilde und
Rückzug verändern dessen weiteren Verlauf; es ist keine bloße Wiedergabe eines
vorab fertig entschiedenen Ergebnisses.

Benutzerpause, Menüpause und Ereignispause sind getrennte Gründe. UI und Kamera
bleiben bedienbar. Pause sammelt keine nachzuholende Zeit. Forschung fertig,
Gefecht beginnt/endet und wichtige Kolonie-/Kommandoschiffereignisse pausieren
standardmäßig; die Optionen erlauben die Änderung. Das Schließen eines Menüs
hebt eine manuell gesetzte Pause nicht auf.

## Speicherung und Multiplayer

Fünf Slots besitzen Metadaten und versionierte vollständige Kampagnendaten:
Setup, Spezies, Seed, Reichsbestände, Technologien/Fortschritt, Planeten, Aufträge,
Designrevisionen, Schiffe, laufende Gefechte, IDs, Spielzeit und Uhrrest. Laden
liest in einen temporären Zustand, validiert Grenzen und Verweise und ersetzt
erst danach atomar die aktive Kampagne. Fremde/defekte Versionen liefern einen
lesbaren Fehler. Bisher existiert kein Dateispielstand; der unvollständige
Netzwerksnapshotv1 wird nicht als angeblich vollständiger Spielstand verwendet.

Der Mehrspielerbildschirm bietet tatsächliches LAN-Hosten und Beitreten mit
Host-Autorität. Befehle laufen über einen vom Client besessenen PlayerController,
nicht über RPCs auf einem nur serverseitigen GameMode. Der Host prüft die
zugewiesene Fraktion; Clients übernehmen versionierte Kampagnensnapshots und
rechnen keine zweite Wirtschaft. Der erste getestete Umfang sind zwei Spieler;
Cloud-Lobby, Matchmaking und Internet-NAT-Vermittlung gehören nicht zu diesem
lokalen Ausbau.

## Architektur und Abnahme

Der neue Kampagnenkern bleibt enginefrei in PaxSim. Eine Session-Fassade hält
die einzige aktive Kampagne, Uhr und Speicherdienst. Der bisherige kleine
Regelkern bleibt ausdrücklich im Demo-/Benchmark-/Kompatibilitätspfad, damit
die ursprünglichen Nachweise reproduzierbar bleiben; die normale neue UI
verändert ausschließlich den Kampagnenkern.

Native UMG-Seiten benutzen einen gemeinsamen Rahmen/Router. Spielzustand wird
nicht in Widgets dupliziert. Listen scrollen; Beschreibungen umbrechen in fester
Breite; kurze Kopfzeilentexte umbrechen nicht. Die 1080p-Bedienprüfung umfasst
tatsächliche Inhalte und Klickaktionen, nicht allein Rahmenrechtecke.

Abnahmen: deterministische Zeitaufteilung; unveränderte Zustände nach ungültigen
Befehlen; Besitzer-/Forschungsgates; korrekte Kernleistung; immutable Bauentwürfe;
vollständiger Save/Load mit identischer Fortsetzung; echte Pause/Autopause;
Spieldurchlauf Titel→Rasse→Galaxie→Planet→Forschung→Entwurf→Bau/Refit→Gefecht→
Speichern→Titel→Laden. Zwei kontrollierte lokale Prozesse prüfen LAN-Transport,
Befehlsrechte und Zustandsabgleich. Anschließend Windows-Paket, sichtbare
Paketprüfung und finale Performance-Messung mit ausgewiesenen Grenzen.
