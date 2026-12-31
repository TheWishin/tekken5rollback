# Tekken 5 Rollback · Änderungen

## 0.1.0-beta.5

Microsoft Defender hält die Bau-Programme nicht mehr für einen Trojaner, und Online-Matches laufen flüssiger.

- **Falscher Virenalarm:** Microsoft Defender hielt kleine Programme des Pakets für einen Trojaner, nur als Vermutung (`Wacatac…!ml`): `eerecomp.exe` und `vurecomp.exe`, die das Spiel auf deinem PC übersetzen. Sie waren harmlos, zeigten Windows aber keinen Namen und keine Version. Jetzt sagt jedes unserer Programme, was es ist und was es tut, und wir prüfen vor einem Release jedes einzeln.
- **Flüssigere Online-Matches:** Nach einer Korrektur zeichnet das Spiel kein ganzes Bild mehr zusätzlich. In unserem Test-Match mit 100 ms Ping kam etwa ein Fünftel weniger Bilder zu spät.
- **Für ein Online-Match braucht ihr beide 0.1.0-beta.5.** Erstelle das Spiel nach dem Update einmal neu: **Bauen → SPIEL ERSTELLEN**. Spielstände und Einstellungen bleiben.

## 0.1.0-beta.4

Tekken, Tekken 2 und Tekken 3 sind online spielbar, Jinpachi ist dabei, und langsame PCs haben weniger zu tun.

- **Tekken, Tekken 2 und Tekken 3 online:** Die alten Spiele der Arcade History laufen jetzt zwischen zwei PCs, mit Rollback. Für eine Herausforderung oder einen Raum wählen beide dasselbe Spiel in der Stage-Liste, zum Beispiel **Tekken 3 (Arcade History)**. Im Spiel steigt man mit START ein, und jeder wählt dort seinen Kämpfer. Zum Verlassen halten beide START und drücken SELECT. Das zählt weder als Sieg noch als Niederlage. Hat es nur einer ausgewählt, gibt es ein normales Match. Über einen Relay-Server endet so eine Sitzung nach 20 Minuten.
- **Jinpachi Mishima** ist spielbar. In Practice und VS Battle liegt er auf Heihachis Bild: Kreis wählt den alten Mann, Dreieck den Dämon. Online steht er für Casual-Matches in der Liste des Launchers. In Ranglistenmatches ist er nicht erlaubt.
- **Eddy Gordo** liegt auf Christies Bild: Dreieck oder Kreis.
- **Mehr Kostüme online:** Jin, Law, Anna, Xiaoyu, Yoshimitsu, Lee, Asuka, Raven, Bruce und Ganryu haben ihre zusätzlichen Kostüme jetzt auch in der Liste des Launchers.
- **Arcade History:** Die dünnen Linien durch Bilder und Texte von Tekken, Tekken 2 und Tekken 3 bei höheren Auflösungen sind weg.
- **Weniger Arbeit für langsame PCs:** Während die alten Spiele auf das nächste Bild warten, belegen sie den Prozessor nicht mehr. Tekken und Tekken 2 brauchen noch etwa ein Drittel der bisherigen Zeit, Tekken 3 etwa 60 Prozent.
- **Schwache und alte Grafikkarten:** Mit **Interne Auflösung → Automatisch** probiert das Spiel deine Karte jetzt vor dem Start etwa eine halbe Sekunde lang aus und nimmt das größte Bild, das sie 60-mal pro Sekunde schafft. Auf AMD-Karten nutzt **Renderer → Automatisch** jetzt Direct3D 11, das dort viel schneller ist. In unserem Test lief ein Kampf auf der kleinen Grafikeinheit eines Ryzen-Prozessors mit 60 statt 14 Bildern pro Sekunde, bei kleinerem Bild. Ein Kampf schickt außerdem nur noch etwa ein Fünftel der Zeichenaufträge an die Karte.
- **Linux:** `play-on-linux.sh` lässt sich auch nach einem Update durch den Launcher starten.
- **Für ein Online-Match braucht ihr beide 0.1.0-beta.4.** Erstelle das Spiel nach dem Update einmal neu: **Bauen → SPIEL ERSTELLEN**. Spielstände und Einstellungen bleiben.

## 0.1.0-beta.3

Kämpfe zeigen mehr, langsame PCs bekommen mehr Hilfe, und mehrere Fehler sind weg.

- Eine BIN/CUE-Kopie geht auch: Wähle die `.cue`- oder `.bin`-Datei, der Launcher macht daraus selbst die ISO.
- **Linux und Steam Deck (neu):** Das Paket startet jetzt auch unter Linux: mit `play-on-linux.sh`. Online triffst du auch Spieler mit Windows. Getestet haben wir es auf einem Ubuntu ohne echte Grafikkarte. Sag uns bitte, wie es bei dir läuft: [Linux und Steam Deck](LINUX.md).
- **Für ein Online-Match braucht ihr beide 0.1.0-beta.3.** Erstelle das Spiel nach dem Update einmal neu: **Bauen → SPIEL ERSTELLEN**. Spielstände und Einstellungen bleiben.
- **16:9 (mehr Bild)** zeigt im Kampf jetzt links und rechts mehr von der Arena. In 0.1.0-beta.1 wurde das Bild bei 16:9 nur gestreckt; das gibt es weiterhin als **16:9 (gestreckt)**. Mit **F9** wechselst du im Spiel zwischen 4:3 und 16:9. Voreingestellt bleibt 4:3.
- Für langsame PCs gibt es unter **Einstellungen → Interne Auflösung** zwei neue Stufen: **Niedrig** und **Niedrigste**. Die FAQ nennt einen Mindest-PC und einen empfohlenen PC.
- **Arcade History:** Tekken 3 läuft mit voller Geschwindigkeit. Vorher waren es nur wenige Bilder pro Sekunde.
- Den Launcher startest du jetzt mit **Start Tekken 5 Rollback.cmd**. Das ist eine kurze Textdatei, die jeder lesen kann. Das Startprogramm `Tekken 5 Rollback.exe` gibt es nicht mehr. Der Virenscanner von Microsoft hat es zu Unrecht als Bedrohung gemeldet und konnte es blockieren.
- **AMD-Grafikkarten:** Der Fehler im ersten Kampf ist jetzt im Spiel selbst behoben.
- Das Spiel sagt dir jetzt, wenn es schon geöffnet ist und wenn eine beschädigte Memory-Card-Datei beiseitegelegt wurde.
- **Wenn du 0.1.0-beta.1 hast:** Deren Update-Knopf kann diese Version nicht installieren und nennt sie „beschädigt oder nicht echt“, nur weil er das entfernte Startprogramm erwartet. Lade die ZIP-Datei einmal selbst herunter und entpacke sie in einen neuen Ordner. Um Spielstände und Einstellungen zu behalten, kopiere den Ordner `save` und die Datei `launcher\settings.json` aus dem alten Ordner hinein. Erstelle das Spiel dann neu. Updates in OpenRecomp-FGC und RecompLauncher klappen wie gewohnt.
- **Launcher:** Auf manchen PCs schloss er sich von selbst, wenn ein Controller angeschlossen war und du die Online-Seite geöffnet hast. Dort stürzte ein alter Teil von Windows ab. Der Launcher benutzt ihn nicht mehr.

## 0.1.0-beta.2

Ein kleines Update. Am Spiel selbst hat sich nichts geändert.

- **AMD-Grafikkarten:** Das Spiel konnte sich wegen eines Fehlers im AMD-Treiber für Windows im ersten Kampf schließen. Der Launcher umgeht das jetzt.
- Mit 0.1.0-beta.1 und 0.1.0-beta.2 könnt ihr weiterhin online gegeneinander spielen.

## 0.1.0-beta.1

Erste öffentliche Beta für Windows x64.

- Erstelle das Spiel auf deinem PC aus einer ISO deiner eigenen Originaldisc von **Tekken 5 USA (SLUS-21059 v1.00)**. Die ISO bleibt zum Spielen nötig.
- Spiele offline mit Tastatur oder Controller. Passe Bild und Ton an und speichere lokal auf einer virtuellen Speicherkarte.
- Teste über die Lobby Einzelkämpfe mit einem Kämpfer pro Person. Beide PCs vergleichen die Build-ID und prüfen den Spielverlauf. Gespielt wird mit Rollback: Das Spiel zeigt deinen Tastendruck sofort und korrigiert das Bild, wenn der Gegner etwas anderes gemacht hat. Input-Delay lässt sich in den Einstellungen wählen.
- Erstelle bei Problemen mit der Einrichtung oder einem Match einen lokalen Fehlerbericht im Launcher.

[Schnellstart](QUICKSTART.md) · [Bekannte Probleme](KNOWN_ISSUES.md)
