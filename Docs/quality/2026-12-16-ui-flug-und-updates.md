# Pax Aeterna: Oberfläche, Einstieg und Updates

**Ziel.** Spieler erkennen beim Start die nächste sinnvolle Aktion, sehen nach einem Befehl den Kurs ihrer Einheit und können eine neue Version aus dem Hauptmenü beziehen.

## Oberfläche

Die überarbeitete Oberfläche erinnert an eine Sternwarte auf einem Schiff. Basalt `#101820` und Stahl `#293C48` bilden die Flächen. Eiscyan `#6AE4EF` kennzeichnet Auswahl und Fokus. Warmes Messing `#FFCA7A` kennzeichnet den bestätigten Kurs. Die vorhandenen Rollen für Überschrift und Fließtext bleiben lesbar. Zahlen behalten ihre feste Breite.

- [x] Fünf Meshy-Originale sichern und prüfen. Schaltfläche, Menürahmen und Menüfläche für Unreal aufbereiten. Zwei getrennte Symbolbögen auf einheitliche Raster bringen. Symbolbedeutung und Lesbarkeit bei 24 Pixeln prüfen.
- [x] Gemeinsame Slate-Zeichner für Schaltflächen, Paneele und Symbole umstellen. Den Fokus, gedrückte Zustände und Beschriftungen im Spiel zeichnen. Freie Szenenfläche auf der Galaxie und der Systemkarte erhalten.
- [ ] Radar, Namensschilder, Forschungskarten, Titelmenü, Netzwerkmenü und Speicherplätze auf dieselbe Gestaltung bringen (gemeinsame Zeichner sind umgestellt; Sichtprüfung auf den drei Größen und Touch-Abnahme offen). Beide Paletten bei 960 × 540, 1280 × 720 und 1920 × 1080 prüfen. Android-Version mit Touch abnehmen.

## Einstieg und Flugbefehle

- [x] Nach einem echten Rechtsklick oder Halten auf Touch zeigt die ausgewählte eigene Einheit einen gerichteten Kurs und ihr Ziel. Bei Ankunft benennt sie den Orbit. Der vorhandene Filter für Bewegungsvektoren bleibt wirksam. Die Darstellung liest den autoritativen Spielstand.
- [x] Das Startziel für die zweite Kolonie öffnet die passende Welt. Die Planetenansicht zeigt die einsatzbereite Arche beim Namen und erklärt eine fehlende Voraussetzung. Forschung und erster Schiffsbau erhalten ebenso einen direkten, klar beschrifteten Einstieg.
- [ ] Tatsächliche Maus- und Touch-Aktionen, Einzelwahl und parallele Aufträge prüfen. Eine normale Partie nutzen, um Wege und Bedienabbrüche zu finden.

## Integrierte Aktualisierung

- [x] GitHub-Abfrage auf das offizielle Pax-Repository festlegen. Vollständiges Windows-/Android-Paar mit übereinstimmender neuer Version, Dateigrößen und SHA-256 prüfen. Im Hauptmenü Handlungsziel, Downloadfortschritt und Fehler anzeigen.
- [x] Windows in einen neuen Versionsordner installieren. ZIP-Einträge begrenzen, vor dem Öffnen prüfen und erst nach vollständiger Prüfung des Pakets den neuen Stand starten. Einen funktionsfähigen Vorgänger und die Nutzerdaten erhalten.
- [ ] Android an den Paketinstaller übergeben (im Build enthalten; Abnahme auf Gerät offen). Paketname, Buildnummer und Signatur prüfen. Die Systembestätigung sichtbar und verständlich machen. Das APK 1.0.8 enthält `REQUEST_INSTALL_PACKAGES` und `PaxUpdateInstaller` mit der Führung zu „Unbekannte Apps installieren“; die Abnahme auf Gerät steht noch aus.
- [x] Download nach einem Fehler oder App-Neustart fortsetzen: vorhandene `.part`-Datei wird mit HTTP Range ab ihrer Größe fortgesetzt, ein vollständiger Teil vor der Prüfung übernommen und ein Server ohne Range-Unterstützung startet mit klarer Meldung neu (Unit-, Vertrags- und Live-Test gegen GitHub auf Windows grün; Abnahme auf Android-Gerät offen).
- [ ] Ablehnung falscher oder unvollständiger Releases (Archivprüfungen getestet; Installationsabbruch offen), regulären Installationsabbruch sowie ein reales Upgrade zwischen zwei unterschiedlichen Builds prüfen.
- [ ] Quellcode und freigegebene UI-Ressourcen im Entwicklungszweig gemeinsam committen. Windows und Android aus demselben geprüften Stand bauen, Crossplay prüfen und das Releasepaar gemeinsam veröffentlichen.

Quellbasis ist der veröffentlichte Commit `a4a3e125001e4fbba7438bd205342f189f7faa6b`. Das Hauptprojekt liegt auf F:. Entwicklungs- und Testausgaben liegen wegen des gemeldeten Datenträgerfehlers auf D:. Für 1.0.5 wurden 66 UI-, 23 Eingabe- und 4 Update-Tests grün ausgeführt; Windows- und Android-Shipping wurden aus dem öffentlichen Staging mit den neuen Quellen gebaut und das Releasepaar unter `v1.0.5` veröffentlicht. Der Live-Test `Pax.Update.LivePublishedRelease` prüfte den echten GitHub-Release: 1.0.5 wird aus Sicht von 1.0.4 angeboten, Windows- und Android-Link, Größe und SHA-256 stimmen, und der Download besteht die Digest-Prüfung.
