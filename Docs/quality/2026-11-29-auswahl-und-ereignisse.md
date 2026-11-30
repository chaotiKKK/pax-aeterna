# Schiffsnamen, Ereignisleiste und Gefechtskamera nach Beta 0.7.4

Die vorige Zielrunde war Fortschritt: Das Paketpaar 0.7.4 wurde tatsächlich gebaut, geprüft und als Vorabversion veröffentlicht. Das übergreifende AAA-/Spielgefühl-Ziel bleibt aktiv.

## Aktueller lokaler Stand nach Review

Der Editor wurde erfolgreich gebaut. Namenskarten und sichtbare Ereignisarten wurden erst nach jeweils präzise beobachteter roter Regression korrigiert. Die drei neuen FreeTravel-Eröffnungsfälle waren schon vorher grün; die normale Kameradistanz wurde deshalb nicht verändert. Ein weiterer nativer Test reproduzierte dagegen die verlorene aktive Gefechtskamera bei unveränderter gecachter Gefechts-ID und wurde durch den gezielten Kamera-/ViewTarget-Abgleich grün.

Der unabhängige read-only Reviewer fand eine Besitzsemantik-Abweichung für feindliche Karten und eine fehlende Sichtbarkeitsprüfung der Elternkette. Beide wurden unabhängig reproduziert: `red-review-r2/index.json` enthält genau die erwarteten drei Fehler für Maus, Touch und verborgenes Elternelement. Der erste Review-Fixture-Lauf hatte noch keinen tatsächlich sichtbaren Feindkontakt und zählt ausdrücklich nicht als gültige rote Produktivregression. Der Test arrangiert nun einen echten Kontakt in aktueller Sensorreichweite statt an einer alten Planetenbindung. Die Korrektur spiegelt die bestehenden jeweiligen Hüllen-Hit-Pfade; Maus-Doppelklick und Touch behalten ihre unterschiedlichen bisherigen Regeln. Der Reviewer hat die Quellkorrekturen danach geprüft und keine weiteren konkreten Befunde gefunden.

**Frischer Endstand nach diesen Korrekturen:** `green-review/index.json` 1/1 und `full-native-review-green/index.json` **352 Success, 0 Warnungen, 0 Failed, 0 NotRun**. Die gewöhnliche Namenskarten-Auswahl wurde zuvor auch mit echter Maus rechts beobachtet (Arche → Korvette → freier Rechtsklick-Flug bis zur Ankunft → Arche); `manual-input/ManualMouseVerification.json` bindet diese Aufnahme an die erste grüne Dev-DLL. Sie wird nicht als Hardwarebeleg für eine spätere geänderte DLL umgedeutet.

Der neue vollständige sichtbare Development-Zuschauerlauf läuft rechts unter Session **61545**, PID **49912**, Belege `live-spectator/`. Er fordert zusätzlich 37 bestätigte CPU-Galaxie- und 37 bestätigte Spieler-Rückkehrzustände bei unveränderten 37 Befehlen und 74 Perspektivwechseln. Die CPU-Aufnahme `perspectives/stage-12-cpu.png` wurde tatsächlich angesehen und zeigt die erkundete Gegenspieler-Galaxie. Gefechtsrückweg und terminaler Abschluss stehen noch aus. Dies sind automatische Autoritätsbefehle, keine manuell geklickte Gesamtpartie.

Alle lokalen Arbeitsbelege liegen unter `D:/PaxAeterna-Work/Usability-20261129`. Es gibt noch kein neues Windows-/Android-Paket dieses geänderten Quellstands. Das veröffentlichte 0.7.4-Paar samt Snapshot bleibt unverändert.

## Tatsächlich reproduzierte Ausgangspunkte

- Echter 0.7.4-Maustest: Der Schiffsmarker wählt einzeln; ein Klick auf die schwebende Namenskarte entfernt die Auswahl. `PaxHoloSystemWidget` zeichnet die Karte, `PaxCampaignOrders` berücksichtigt bisher nur Welt-Hits und den 14-Pixel-Markerbereich.
- Die vermeintlich veraltete Auswahlzeile ist `CampaignEventRail`. Sie zeigt absichtlich historische Ereignisse. `RefreshFeedbackRail` stellt nur den Detailtext dar; „Flotte angekommen“ steht ausschließlich im Tooltip. Eine Auswahländerung darf diese Historie und ihre ursprünglichen Sprungziele nicht überschreiben. Der sichtbare Ereignistyp muss die Mehrdeutigkeit beseitigen.
- Im sichtbaren Development-Zuschauerlauf war das Gefecht nach Perspektivwechsel zeitweise schlecht gerahmt. Die vorhandenen Legibility-Tests prüfen bislang den alten Bewegungsmodus. Ein zusätzlicher Test erfasst zuerst den aktuellen FreeTravel-/Escort-Modus, bevor eine Kamerakorrektur behauptet wird.

## Historischer Teststand vor der ersten Produktivänderung

Neue native Regression `Pax.Campaign.Input.SystemShipCalloutSelection`; die vorhandene Ereignisleisten-Prüfung wurde um sichtbar identifizierbare echte Ankunftsmeldungen ergänzt. Neue drei Rassenfälle `Pax.Campaign.Battle.Legibility.FreeTravelOpeningFraming` prüfen die tatsächlichen gerenderten Hüllen im heutigen Bewegungsprofil.

Es wurde noch keine Produktivdatei geändert. Die separierte Validierungskopie `D:/PaxAeterna-Usability-20261129` basiert auf den 1.388 R5-Eingaben und genau drei überlagerten Testdateien. Die veröffentlichte 0.7.4, ihr Quellsnapshot und ihre gemeinsame Build-Kopie bleiben erhalten. Lauf `Stage-And-Test-Red.ps1`, Session 9259, baut zunächst den Editor und beobachtet dann die drei Filter. Arbeitsbelege: `D:/PaxAeterna-Work/Usability-20261129`.

## Meshy-Kontingent

Die freie Konto-/Nutzungsabfrage ist erfolgt; es wurde keine neue kostenpflichtige Aufgabe eingereicht. Der zugehörige Audit liegt unter `Assets/Generated/Meshy/budget-audit-20261129.json`. Kontoguthaben und genehmigtes Projektbudget werden getrennt geführt. Nicht zugeordnete Kosten bleiben bis zur Klärung vorsorglich reserviert.

Nach Provider-Task-ID zugeordnet: 820 Credits aus 70 Aufgaben, einschließlich verworfener hochdichter Trümmerentwürfe. 24 weitere Credits bleiben konservativ reserviert; 1.156 sind damit sicher im 2.000-Credit-Rahmen verfügbar. Der beobachtete Kontostand beträgt 5.641. Zwei Quellen für spätere Gameplay-Integration sind bereits vorhanden: planetarer Forschungslabor-Bau 2065 (2.933 Dreiecke) und kristalliner Kohärenzlaser 21208 (2.566 Dreiecke), jeweils mit tatsächlicher 8K-Farb- und 4K-Normal-/MR-Textur. Die vorhandene Vieransicht-Vorschau wurde angesehen: Das Labor hat eine erkennbare helle achteckige Silhouette; der Laser ist in dieser Vorschau sehr dunkel und braucht eine eigene Material-/Lichtprüfung. Eine Quelle und eine Vorschau sind noch kein Unreal-Integrationsnachweis.

## Vorgabe für weitere Gestaltung

Der vom Nutzer ausdrücklich als Anfrage gelieferte Anhang `216a1ea3-3e8a-4633-b709-fee1ccd16f4a/Eingefügter Text.txt` wurde erneut gelesen. Er fordert tiefe Anthrazit-/Marineflächen, sparsame cyanfarbene Auswahlakzente, Gold für Wirtschaft, Rot für Feindkontakt und Grün für fertig/stabil, gut lesbare Schrift-/Zahlenhierarchie, dünne Lichtkanten, abgeschrägte Metallrahmen und einen kompakten HUD-Aufbau. Weitere visuelle Änderungen müssen gegen diese konkrete Vorgabe sowie die späteren Zielkorrekturen geprüft werden; die vorhandene große Oberfläche wird nicht allein anhand grüner Funktionstests als gestalterisch fertig bezeichnet.

## Abgeschlossener Zuschauerlauf und Paketkandidat 0.7.5

`live-spectator/spectator.json` und `runner.json`: pass=true, Exit0, 37 Orders, 74 Wechsel, cpuOverviewReadyCount=37, playerViewReadyCount=37, Fog, Victory/Defeat, SaveLoadVerified, clockStopped und lateCommandRejected. Endhash12176868452957503790. Prozess49912 beendet. Tatsächlich betrachtet: CPU-stage12/24, Spieler-stage24/27/29 und Schlussbild. Der Kamerarückweg liefert wieder eine echte Spielszene; auf stage24 ist ein Schiff sichtbar. Das ist kein Nachweis optimaler Rahmung aller Beteiligten und keine manuelle Gesamtpartie.

Für 0.7.5 sind exakt die zehn nach Review geprüften Dateien plus ProjectVersion eingefroren; alle anderen 1.377 Eingaben identisch zu 0.7.4. Manifest ada9a3f964fdf35380e9166ad96b3edd72d12e29fa75fe83e06d145864b511c2, Snapshot D:/PaxAeterna-0.7.5-20261129/Inputs, Buildsession14560. Frische Paketabnahme folgt.

Paketbau 0.7.5 fertig: beide Architekturen und Shipping, gleicher Signer, gemeinsame Eingaben unverändert. APK-SHA256 01a117ddb69aa3570c17b0dce7c3346674c580db37787a183c590bccf035715a. Paket-QA Session15206 läuft. Erster AVD-Start scheiterte wegen fehlendem shelllokalen ANDROID_AVD_HOME, nicht wegen APK; vor erneutem Start Prozess/ADB geprüft, vorhandenen AVD-Helper eingebunden, Fehlbelege als failed-start-1 erhalten. Kein Data-Wipe und keine globale Umgebungsänderung. Zusätzliche native Android-Battle-Serie mit acht Bildern vorgesehen.

Survival-QA-Versuch1 unvollständig: read-only `adb shell ls` scheiterte lokal5037 mit10060/daemon-not-running; der ADB-Server war danach als lang laufender Prozess erreichbar, ein Fremdeingriff ist nicht belegt. Host.wave belegt vorhandene Verbindung, kein vollständiges Spielergebnis. Nach Cleanup UID2000 und19geschützte Dateien unverändert. Drei getrennte stabile UID-Proben grün; keine globale ADB-Neustartaktion, keine Spielregel-/Assertionänderung. Frischer identischer Retry in Session68620, Belege SurvivalCrossplayRetry; danach Performance. Fehler und ursprüngliche Belege bleiben erhalten.
