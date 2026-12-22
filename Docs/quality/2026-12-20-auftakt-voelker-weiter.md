# Weiterer Kampagnenauftakt: organisch und kristallin

## Beobachtungen im Windows-Spiel

- Organisch, Seed 42, 1440 × 810: Sol 3 über das Startziel mit der Arche
  besiedelt, Hydroponikfarm beauftragt, Sporenkultur abgeschlossen, planetare
  Werft auf Sol 2 gebaut und eine Korvette fertiggestellt. Die Startzielkarte
  wechselte auf 3/3. Die Partie pausierte bei Kolonie und Forschungsabschluss;
  sie wurde jeweils über „Fortsetzen“ weitergespielt.
- Kristallin, gleicher Seed und Bildschirm: Sol 3 besiedelt und Kristallgitter
  abgeschlossen. Nach erneutem Laden des isolierten automatischen Teststands
  wurde die Werft auf Sol 2 fertiggestellt und eine kristalline Korvette
  gebaut. Das Spiel meldete den Neubau und die Zielkarte zeigte 3/3.
- Der abgeschlossene Zielkopf ragte über die Karte hinaus; die Werft zeigte
  bei laufenden Aufträgen interne Planet- und Entwurfsnummern. Ein heller
  Stern konnte den transparenten Forschungsbanner überstrahlen.

## Änderungen und automatisierte Prüfung

- Der abgeschlossene Zielkopf wurde gekürzt, behält 3/3 und zeigt die
  ausführliche Abschlussmeldung im Tooltip. Bau- und Umrüstungsaufträge nennen
  jetzt ihren Namen, Standort, gegebenenfalls Revision und laufende Restzeit.
  Der Forschungsbanner besitzt einen dunklen Hintergrund und bleibt klickbar.
- Die bestehende vollständige Startzielprüfung durchläuft nun alle drei
  Bauweisen einschließlich Speichern und Laden. Sie prüft auch den Namen und
  die fortlaufende Zeit des tatsächlichen Schiffbauauftrags.
- `Editor-ExtendedRaceOpening4.log`: Build erfolgreich. Die erneute,
  ungestörte Ausführung `ExtendedRaceOpening-Final2` bestand alle neun
  gezielten Unreal-Tests. Im neuen Windows-Build wurden die kompakte
  Abschlusskarte und der aktive Forschungsbanner angesehen; bei der
  kristallinen Korvette zeigte der laufende Auftrag „Korvette I · R1 ·
  Sol 2“ und die sinkende Restzeit. Eine exakte Wiederholung der früheren
  Sonnenposition hinter dem Banner erfolgte nicht.

## Grenzen

Die manuelle Prüfung verwendete einen Seed unter Windows. Android, Touch,
Gamepad und LAN wurden in diesem Durchlauf nicht abgenommen.
