# Kampagnenauftakt – Windows-Spieltest

## Beobachteter Ablauf

Am 20. Dezember wurde der lokale Entwicklungsstand vor den Änderungen in einer
separaten Windows-Testinstanz mit eigenem Benutzerverzeichnis gespielt. Die
Kampagne startete mit Seed 42, acht Systemen, Terranern, Schwierigkeit Offizier
und freiem Partieziel. Das Fenster lief auf dem rechten Bildschirm bei nominell
1440 × 810. Zunächst wurde bei 1× gespielt, später bei 4×; Ereignispausen und
manuelle Pausen unterbrachen den Ablauf. Am Ende zeigte der Kampagnenkalender
Tag 147. Der isolierte Autosave enthält Tick 14.659 bei zehn Ticks pro Sekunde,
also 24 Minuten und 26 Sekunden Simulationszeit.

- Das Startziel führte zur besiedelbaren Welt Sol 3; eine eigene Arche gründete
  dort eine Kolonie. Das Startziel wurde als erreicht angezeigt.
- Die vorgeschlagene Forschung „Erste Hilfe“ wurde gestartet und abgeschlossen.
  Anschließend wurden Nuklearer Impulsantrieb und Ionenantrieb erforscht.
- Das Schiffsziel führte nach Sol 2. Nach dem Bau einer planetaren Werft wurde
  dort eine Korvette bestellt und fertiggestellt; die Startziele zeigten 3/3.
- Das Bergungssignal führte zur Karte bei Altair. Eine Korvette wurde dorthin
  entsandt, begegnete einer feindlichen Korvette und ging verloren. Der Fund
  wurde in diesem Durchlauf nicht geborgen.
- Auf Sol 3 wurde ein Forschungslabor gebaut. Die Anzeige stieg von 40 auf 80
  Forschungspunkte pro Spielminute.

## Beobachtete Probleme

1. Das Werftziel öffnete die richtige Welt und markierte das Bauangebot, aber
   das Angebot lag weit unten in der Scrollfläche und erforderte mehrfaches
   manuelles Scrollen.
2. Der Forschungsbanner brach auch kurze Namen in mehrere Zeilen um. Dadurch
   verlor die Spielfläche Höhe; zeitweise verdeckte das Radar einen Teil der
   Startziele.
3. Der Bericht des verlorenen Gefechts nannte den Gegner als Sieger und zugleich
   „Gegenseite ausgeschaltet“. Die Formulierung ist bei einer Niederlage falsch.
4. Die erste Forschung wurde nach niedrigstem Preis vorgeschlagen; ihr Nutzen für
   den Aufbau war im Auftakt nicht erklärt. Dies ist eine Designbeobachtung,
   keine Aussage über die beste Forschung für jede Strategie.

## Änderungen und Nachprüfung

- Links zu einem konkreten Gebäude scrollen das tatsächliche Bauangebot in den
  sichtbaren Bereich. Ein laufender Werftauftrag bleibt weiterhin vorrangig das
  Ziel seiner eigenen Navigation. Die Änderung führt keinen Bau automatisch aus.
- Titel und Metazeile des Forschungsbanners nutzen die explizite verfügbare
  Breite, statt sich bei wiederholtem Layout auf wenige Wörter zu verengen.
- Das Ende eines Gefechts durch Vernichtung heißt neutral „Eine Seite
  ausgeschaltet“; der tatsächliche Sieger wird weiterhin gesondert angezeigt.
- Der Editor-Build `CampaignOpeningPlaytest1` endete mit `Result: Succeeded`.
  `CampaignOpeningPlaytest-Tests1` enthält zehn erfolgreiche gezielte Tests,
  einschließlich echter Scrollgeometrie, Forschungslayout und Gefechtsbericht.
- Im laufenden Windows-Spiel wurde eine neue Kampagne geöffnet: Das Werftziel
  zeigte das markierte Angebot ohne manuelles Scrollen; der aktive Banner für
  „Nuklearer Impulsantrieb“ blieb einzeilig und Startziele und Radar waren frei
  sichtbar. Der ursprüngliche Teststand wurde geladen und der verlorene Kampf
  zeigte die neutrale Formulierung zusammen mit dem gegnerischen Sieger.

## Grenzen

Ein einzelner menschlich bedienter Ablauf mit beschleunigter Spielzeit und einem
Seed. Bergungserfolg, weitere Völker, Android, LAN und Audio wurden nicht
abgenommen. Die Testpartie ist im separaten Benutzerverzeichnis gespeichert.
