# Controller und lokaler Koop

Vom Nutzer am 25.11.2026 beauftragt: vollständige Controllerbedienung aller Spielbereiche, mindestens zwei gleichzeitig nutzbare Controller über USB, Bluetooth oder Empfänger. Auf Nachfrage ausdrücklich bestätigt: zwei eigene Schiffe im lokalen Sector-Survival-Koop; gemeinsame Bedienung desselben Imperiums in der Kampagne. Hardwaretest vorerst ausdrücklich zurückgestellt, zunächst simulierte Geräte testen.

## Bedienung

Zwei physische Geräte werden über `FInputDeviceId` unterschieden, auch bei identischem Plattformnutzer. Das Spiel verändert weder Bluetooth-Kopplung noch Betriebssystemzuordnungen. Maus, Tastatur und Touch bleiben nutzbar. Ein Fokusverlust oder Disconnect neutralisiert die betroffene Gerätesteuerung; die andere Zuordnung bleibt erhalten.

Menüs unterstützen Fokusnavigation, Bestätigen, Zurück und Bereichswechsel. Seed, Forschungssuche, Entwurfsname und LAN-Adresse müssen ohne physische Tastatur bearbeitbar sein. Die Karte erhält einen sichtbaren lokalen Stick-Cursor und benutzt dieselben erlaubten Auswahl- und Kontextbefehlspfade wie die Maus. Der vollständige Forschungsgraph benötigt echte Knotenauswahl und Pan/Zoom.

## Gemeinsame Arena

Ein expliziter Couch-Start erzeugt zwei echte lokale Spieler und Controller. Beide registrieren ihren freigeschalteten Archetyp vor dem Missionsstart. Die Kamera zeigt eine gemeinsame Arena. Es gibt ein primäres HUD mit klarer Kennzeichnung beider Schiffe und einer sichtbaren aktiven Identität für den persönlichen Shop. Käufe und Bereitschaft gehören dem jeweiligen echten Controller, Pause und Verlassen dem gemeinsamen primären Menü. Kein fremder Angebotseinkauf und kein Übernehmen fremder Schiffe.

Der zusätzliche Spieler wird bei Rückkehr ins Hauptmenü entfernt; die vorherige Viewportaufteilung wird wiederhergestellt. Der Gast besitzt eine temporäre Auswahl und schreibt keinen zweiten Abschluss in die primäre Profilstatistik. Bestehende LAN-Protokolle, Simulation Rules2, vier Teilnehmer und gespeicherte Profile bleiben erhalten.

## Freigabe und Nachweis

Native Engine-Tests müssen zwei Geräte desselben Plattformnutzers durch die tatsächliche registrierte Eingabeschicht schicken. Erforderlich sind unabhängige Bewegung/Zielen und Eingabebestätigungen, persönliche Käufe, Ready und Replay-Abwehr, Fokus/Zurück/Texteingabe, getrennte Disconnects und einmalige Profilbuchung. Dazu kommen aktuelle Source-Renderaufnahmen, die fertigen Windows-/Android-Pakete und die gemeinsame Multiplayer-Abnahme. Simulierte Tests belegen keine reale USB-/Bluetooth-Hardwareabnahme.
