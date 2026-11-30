# Sector Survival

Der Nutzerentwurf vom 25. November ist der verbindliche Auftrag. Die Erweiterung erscheint als nächste gepaarte Version nach dem bereits versiegelten Release 0.6.8. Der Modus ergänzt die Kampagne in einer eigenen World mit eigenem Listen-Server-GameMode.

## Spielschleife

24 endliche Wellen dauern 20 bis 90 Sekunden. Während einer Welle bewegen sich Spieler mit WASD, Controller oder Touch. Automatisches Zielen ist Standard. Ein manueller Zielvektor ermöglicht Twin-Stick-Steuerung. Zwischen den Wellen liegen persönliche Shop-Angebote, Verkauf, Reparatur und Bereitschaft. Erst die Bereitschaft aller verbundenen Spieler startet die nächste Welle. Gegnerzahl und Lebenspunkte skalieren mit der Spielerzahl, die Wellenzeit bleibt identisch.

30 Archetypen aus Terranern, organischen und kristallinen Rassen besitzen unterschiedliche Startwerte, Vorteile und Nachteile. Drei sind sofort verfügbar. 15 Waffenmuster und 210 Ausrüstungsdefinitionen aus 30 Familien bieten spezialisierte Synergien. Höchstens sechs Waffen sind gleichzeitig ausgerüstet. Ein Lauf endet mit Sieg nach Welle 24 oder Niederlage aller Spieler. Ausrüstung bleibt ausschließlich im Lauf.

## Zuständigkeiten

`FPaxSectorSurvival` besitzt die autoritative, deterministische Simulation mit festen 30 Schritten pro Sekunde. Sie bleibt ohne Engine testbar. Gegner, Projektile, Beute und Ereignisse besitzen feste Obergrenzen. Der Unreal-GameMode übersetzt Eingaben in Domänenbefehle. Der GameState repliziert Spieler, Gegner, Projektile, Beute, Angebote und Timer. Clients verändern keine Kampfdaten. Jeder Controller darf ausschließlich seinen zugeteilten Spieler steuern und dessen Shop bedienen.

Ein Listen-Host öffnet zunächst die Lobby. Verbundene Spieler wählen ihren lokal freigeschalteten Archetyp. Der Host startet die Mission ausdrücklich. Im Einzelspieler startet die Arena nach der Registrierung direkt. Später verbundene Spieler warten bis zum nächsten Shop. Getrennte Spieler blockieren keine Bereitschaft. Das gemeinsame Profil speichert neue Startoptionen und Kampagnenforschungs-Meilensteine, keine dauerhaften Kampfboni.

## Darstellung und Bedienung

Eigene Blender-Modelle umfassen drei Spielfiguren mit unterschiedlichen Rigs und Idle-/Bewegungsanimationen, sieben Gegnertypen, fünfzehn Waffen und Arena-Requisiten. Eine feste schräge Draufsicht zeigt die gesamte spielbare Fläche. Das HUD verwendet die vorhandenen UI-Themen mit stabilen Widget-Identitäten. Lebenspunkte, Schild, Erfahrung, Welle und Zeit bleiben sichtbar. Der Shop zeigt Preis, Wirkung, verfügbare Mittel und sechs Waffenslots. Rückkehr zur Kampagne und erneuter Lauf sind ausdrücklich beschriftet.

Niagara stellt kurze Mündungs-, Treffer- und Schildeffekte mit begrenzter Instanzzahl dar. Schwere Treffer dürfen lokale Kameraimpulse und zwei bis vier visuelle Stoppframes auslösen. Netzwerkzeit und autoritative Simulation laufen weiter. Eigene Feuer-/Trefferklänge besitzen unterscheidbare Klangfarben und zurückhaltende Mischung.

## Prüfung

Portable Tests prüfen Katalogvollständigkeit, echte Welle-Shop-Welle-Schleife, Shop-Validierung, sechs Slots, unterschiedliche Waffenmuster, Determinismus, Kooperation und getrennte Spieler. Native Tests prüfen Controller-Zuordnung, Sequenzen, Lobby, festen Takt, Profil und stabile UI. Paketprüfungen müssen aus den tatsächlich verteilten Windows-/Android-Dateien erfolgen. Zwei Teilnehmer müssen eine volle Welle, Käufe und den nächsten synchronen Wellenstart absolvieren. Offscreen-Bilder werden visuell geprüft. Sichtbare Tests werden ausschließlich am rechten Monitor durchgeführt.

Die subjektive Vorgabe eines besseren Spielgefühls wird über einen echten Spieltest beurteilt. Ein bestandener technischer Test allein bestätigt diesen Vergleich nicht.
