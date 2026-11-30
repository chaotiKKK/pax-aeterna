# Freigegebener Ausbau: Gefechte, Schiffsgefühl und Bedienung

Status: vom Benutzer durch Auswahl „2 & 3“ am 17.11.2026 freigegeben. Dieser fokussierte Entwurf konkretisiert ausschließlich die beiden gewählten Teile des vorigen Vorschlags. Zielversion: 0.5.0. Die geprüfte 0.4.0-Lieferung bleibt unverändert erhalten.

## Spielergebnis und Umfang

Eigene Schiffe sollen verständliche Werkzeuge sein: Der Spieler erkennt, welche Ausrüstung er verändert, welchen Auftrag eine Flotte verfolgt, welche Waffe tatsächlich feuert und was ein Gefecht bewirkt hat. Bedienhandlungen führen mit erhaltenem Kontext zur nächsten passenden Aktion.

Umgesetzt werden echte Waffen-/Trefferrückmeldung, klarer Auftrags- und Taktikstatus, bessere Bewegungsdarstellung und Gefechtskamera, eingefrorene Gefechtsberichte, ein tatsächlicher Entwurfsvergleich, direkte Freischaltungswege und kompakte Ereigniskarten. Bestehende RTS-Auswahl, Strg+1–9, Orbitverteidigung, Forschungs-/Rassengates und Autoritätsregeln bleiben Grundlage.

Wirtschafts-/Forschungstempo, KI-Strategie, Entdeckungsmechaniken, Zahl der Reiche und globale Sieg-/Niederlageregeln gehören nicht zu diesem Durchgang. Die entsprechende Vollkonzeptdatei bleibt ein nicht angenommener Vorschlag.

## Wahrheitsgetreue Gefechtsdaten

Die Darstellung liest tatsächliche Schüsse unmittelbar aus der vorhandenen Kampfsimulation. Sie erzeugt keine zusätzlichen Trefferwürfe und verändert weder Schaden noch Reichweite, Feuerrhythmus oder Taktikwirkung.

`FPaxCampaignShotRecord` enthält Sequenz, FireTick, BattleId, Quell-/Zielschiff mit Reich, WeaponModuleId, SlotIndex, SalvoIndex, Quell-/Zielposition, Treffer/Abfangen/Krit sowie tatsächlich begrenzten Schild- und Hüllenschaden. Ein Ring mit höchstens 512 Einträgen begrenzt Arbeit und Speicher. Die sequenzbasierte Verarbeitung verhindert wiederholtes Abspielen nach Refresh, Laden und Reconnect.

`FPaxCampaignBattleReport` hält Start/Ende, System, Sieger und Abschlussgrund sowie eingefrorene Teilnehmer mit damaligem Eigentümer, Designrevision, Start-/Endzustand und Zerstörung/Rückzug. Seitenaggregate bewahren tatsächliche Schüsse, Treffer und Schaden auch nach Verdrängung einzelner Shotrecords. Höchstens 16 Berichte und insgesamt 4.096 Teilnehmerdetails; begrenzte Details werden ausdrücklich gekennzeichnet. Nicht zuordenbarer Dauerwirkungsschaden wird nicht einem erfundenen Schützen gutgeschrieben.

Neue 0.5-Partien optieren mit `Setup.CombatFeedbackVersion=1` ein. Ein ausdrückliches Format 5 transportiert diese begrenzten Daten in Save und LAN. Alte Formate 1–4 und Feedbackversion 0 behalten ihre bisherige Serialisierungs-/Hashsemantik und Spielregeln. Der PhysicalWorld-Hash und die Simulationsregeln ändern sich dadurch nicht. Alte Gefechte ohne Aufzeichnung werden als solche gekennzeichnet.

Feedbackversion 0 behält ausdrücklich ihren bisherigen visuellen Fallback; die neue Journalverarbeitung ersetzt ihn nur bei Version 1. Alte Partien verlieren dadurch ihre vorhandenen Kampfeffekte nicht. Bei ausgelassenen LAN-Snapshots darf zwischen dem letzten Consumercursor und dem ersten noch vorhandenen Ringeintrag eine Sequenzlücke liegen: nur vorhandene neue, noch zeitnahe Einträge werden verarbeitet. Fehlende alte Einträge werden übersprungen, nie erfunden oder unbegrenzt nachgespielt. Innerhalb eines vollständigen Producer-/Savepayloads enthält der Ring hingegen genau die geschlossene letzte Sequenzspanne; innere Löcher werden als beschädigte Daten abgewiesen. Vollständige Berichtsaggregate bleiben vom Aufholen des Renderers unabhängig.

Der Datensatz für neue Bauabschlussmeldungen erhält die echte PlanetId und JobId. Die bisherige Bedeutung von Event.EntityId bleibt erhalten. Die UI darf den Fertigstellungsort bei mehreren Kolonien im System nicht erraten.

## Schiffsgefühl und Waffenwirkung

Slotgenaue vorhandene Mündungen und Katalog-Waffenfamilien treiben die Darstellung: kurze kinetische Projektile, klare Energiestrahlen, langsamere Plasma-/Torpedospuren sowie getrennte Schildtreffer, Hüllentreffer und Explosionen. Nur wirklich abgefeuerte Salven erzeugen Waffen-VFX. Verfehlte oder abgefangene Schüsse erzeugen keinen falschen Trefferblitz.

Der vorhandene globale Pool von 200 Effektplätzen bleibt die Obergrenze. Komponenten und Materialien werden vorbereitet und wiederverwendet; normale Frames erzeugen keine neuen Meshes, SoundWaves oder Komponenten. Schuss-/Treffercues nutzen vorhandene Kenney-Assets, den Effektebus und begrenzte Stimmen mit Debounce. Pause und reduzierte Bewegung werden respektiert.

Modelle wenden sich lesbar in ihre tatsächliche Bewegungsrichtung und zeigen Bewegung durch eine begrenzte Triebwerksrückmeldung. Visuelle Dreh-/Interpolationshilfen versetzen kein Schiff in der Simulation, verändern keine Hitboxen und verlängern keine Feuerreichweite. Die Gefechtskamera behält frei bedienbare Übersicht, Zoom und Manöverraum; keine erzwungene Kamerafahrt mitten im Befehl.

## Bedienung und Rückmeldung

Eine flache Ereignisleiste unter dem vorhandenen Header zeigt bei Full HD höchstens drei Karten, bei 1280 Pixeln zwei plus Zugriff auf weitere. Es gibt kein zusätzliches Außenpanel. Karten verdrängen berechenbar etwas Höhe und verdecken keine Karte, keinen Inspektor und keine unteren Werkzeuge. Ohne relevante Meldungen bleibt der Platz frei.

Jede Karte bindet sich an Kampagnengeneration, Sequenz und echte Objekt-ID. Beispiele: Forschung → konkrete Freischaltung einsetzen; Gebäude → echter Standort; Schiff → auswählen; Gefecht → Ort oder Bericht. Sichtbarkeit folgt eigener Relevanz und tatsächlicher Beteiligung. Beim Laden/Reconnect werden keine alten Erfolge als neue Meldungen präsentiert. Nur tatsächliche Bedienflächen blockieren Weltbefehle.

Ein gemeinsamer Freischaltungsweg hält Definition und Bereich fest: Gebäude führt zu geeigneter eigener Welt, Planet/Orbit/System-Filter, Angebotsseite und markierter Zeile. Modul/Kern/Rumpf führt zur passenden Auswahl und markiert das Teil. Navigation verändert keinen Entwurf und baut nichts automatisch. „Übernehmen“ prüft einen Kandidaten; bei Fehlern bleibt der bisherige Entwurf erhalten. Ein Rumpfwechsel löscht keine Module stillschweigend.

Der Entwurfsvergleich zeigt reale Hülle, Schild, Geschwindigkeit, Energie, Slots, Masse, Kosten und Unterhalt gegenüber der Ausgangsvorlage. Ein Domain-Waffenprofil benennt nominale Salvenwerte und Reichweiten. Es wird weder endgültige DPS noch eine erfundene Siegchance versprochen. Die Rolle des gewählten Rumpfs und die tatsächliche Ausrüstung bleiben sichtbar.

Ausgewählte Flotten zeigen ihren aktuellen Auftrag mit Ziel und tatsächlichem Transit-/Anflugstatus dauerhaft. Taktiken haben eine kurze korrekte Wirkungserklärung und einen sichtbaren aktiven Zustand. Befehle laufen weiterhin durch den bestehenden Campaign-Commandpfad. Ein abgeschlossenes Gefecht öffnet seinen Bericht und aktiviert nicht versehentlich erneut die Live-Gefechtskamera.

## Visuelle Richtung

Die zwei vorhandenen Stile bleiben erhalten. Flottenkonsole: Graphit `#090D12`, Stahl `#151D26`, lesbarer Text `#DCE7EF`, eigene Aktionen `#63D9EC`, Ziele `#E1B76E`, Gefahr `#D47C76`. Imperiale Kartografie verwendet ihre vorhandenen Marineblau-/Elfenbein-/Messingtokens. Textrollen bleiben die vorhandenen Core-Fonts mit klarer Hierarchie; keine neue externe Schriftabhängigkeit.

Die charakteristische neue Darstellung ist ein zusammenhängender Auftrags-/Ereignisstreifen: tatsächlicher Befehl, Fortschritt und Folgeaktion sind direkt lesbar. Waffenfarben und Bewegungsfeedback unterstützen das Spielgeschehen. Beide Stile müssen bei 1280×720 und 1920×1080 dieselben Aktionen ohne abgeschnittene Texte anbieten.

## Abnahme

Reale Tests prüfen Feuerentscheidung/Slot/Salve/Hit/Miss/Abfangen, Schadensdeckelung, alle Gefechtsabschlusswege, unveränderliche Berichte, Ringlimits, Format-5-Fortsetzung und echte Legacy-1–4-Fixtures. Ein identischer Kampf mit und ohne Feedback muss dieselben Gameplay-Ergebnisse liefern.

Native UI-Tests prüfen erhaltene Entwürfe, konkrete Freischaltungsziele, fehlgeschlagene Übernahme ohne Datenverlust, richtige Ereigniskarten einschließlich Bauort, keine Wiederholung nach Ersatz/Laden, sichere GC-Lebensdauer sowie Control-Bounds in beiden Größen und Stilen. Visualtests prüfen tatsächliche statt aus Cooldowns erratene Waffenereignisse, Poollimit, Pause/Reset und getrennte Trefferarten.

Danach folgen frischer Editor-/Shipping-Build, vollständiger Assetaudit, Lebensdauertest, Speichern/Laden, lokaler Host-/Client-Test, neue Captures und Leistungsmessungen. Sichtbare Tests ausschließlich auf dem rechten physischen Monitor. Die laufende Benutzerpartie wird nicht ungefragt beendet. Das neue Paket erhält eigene Belege und ZIP-/Entpackprüfung; 0.4.0-Nachweise werden nicht als Prüfung des neuen Codes ausgegeben.
