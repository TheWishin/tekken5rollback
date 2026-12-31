# Tekken Tag Rollback · Änderungen

## 0.1.0-beta.4

Microsoft Defender hält die Bau-Programme nicht mehr für einen Trojaner, und Online-Matches laufen flüssiger.

- **Falscher Virenalarm:** Microsoft Defender hielt kleine Programme des Pakets für einen Trojaner, nur als Vermutung (`Wacatac…!ml`): `eerecomp.exe` und `vurecomp.exe`, die das Spiel auf deinem PC übersetzen. Sie waren harmlos, zeigten Windows aber keinen Namen und keine Version. Jetzt sagt jedes unserer Programme, was es ist und was es tut, und wir prüfen vor einem Release jedes einzeln.
- **Flüssigere Online-Matches:** Nach einer Korrektur zeichnet das Spiel kein ganzes Bild mehr zusätzlich. In unserem Test-Match mit 100 ms Ping kamen statt rund 4 Prozent nur noch rund 1 Prozent der Bilder zu spät.
- **Passende Bildeinstellungen von selbst:** **Auto** bei der internen Auflösung nimmt jetzt die größte Stufe, die deine Grafikkarte 60-mal pro Sekunde zeichnen kann. Auf AMD-Karten zeichnet das Spiel mit Direct3D 11, das ist dort schneller.
- **Linux:** `play-on-linux.sh` lässt sich auch nach einem Update durch den Launcher starten.
- **Für ein Online-Match braucht ihr beide 0.1.0-beta.4.** Erstelle das Spiel nach dem Update einmal neu: **Bauen → SPIEL ERSTELLEN**. Spielstände und Einstellungen bleiben.

## 0.1.0-beta.3

Kämpfe zeigen mehr, langsame PCs bekommen mehr Hilfe, und mehrere Fehler sind weg.

- Eine BIN/CUE-Kopie geht auch: Wähle die `.cue`- oder `.bin`-Datei, der Launcher macht daraus selbst die ISO.
- **Linux und Steam Deck (neu):** Das Paket startet jetzt auch unter Linux: mit `play-on-linux.sh`. Online triffst du auch Spieler mit Windows. Getestet haben wir es auf einem Ubuntu ohne echte Grafikkarte. Sag uns bitte, wie es bei dir läuft: [Linux und Steam Deck](LINUX.md).
- **Für ein Online-Match braucht ihr beide 0.1.0-beta.3.** Erstelle das Spiel nach dem Update einmal neu: **Bauen → SPIEL ERSTELLEN**. Spielstände und Einstellungen bleiben.
- **16:9 (mehr Bild)** zeigt im Kampf jetzt links und rechts mehr von der Arena. In 0.1.0-beta.1 wurde das Bild bei 16:9 nur gestreckt; das gibt es weiterhin als **16:9 (gestreckt)**. Mit **F9** wechselst du im Spiel zwischen 4:3 und 16:9. Voreingestellt bleibt 4:3.
- Für langsame PCs gibt es unter **Einstellungen → Interne Auflösung** zwei neue Stufen: **Niedrig** und **Niedrigste**. Die FAQ nennt einen Mindest-PC und einen empfohlenen PC.
- Kämpfe belasten die Grafikkarte weniger. Mit Direct3D 11 ist das Spiel jetzt viel schneller, Vulkan oder Direct3D 12 bleiben aber die bessere Wahl.
- **Practice:** Die geöffnete Befehlsliste bremst das Spiel nicht mehr.
- **AMD-Grafikkarten:** Der Fehler im ersten Kampf ist jetzt im Spiel selbst behoben.
- Das Spiel sagt dir jetzt, wenn es schon geöffnet ist und wenn eine beschädigte Memory-Card-Datei beiseitegelegt wurde.
- **Launcher:** Auf manchen PCs schloss er sich von selbst, wenn ein Controller angeschlossen war und du die Online-Seite geöffnet hast. Dort stürzte ein alter Teil von Windows ab. Der Launcher benutzt ihn nicht mehr.

## 0.1.0-beta.2

Ein kleines Update. Am Spiel selbst hat sich nichts geändert.

- Den Launcher startest du jetzt mit **Start Tekken Tag Rollback.cmd**. Das ist eine kurze Textdatei, die jeder lesen kann. Das Startprogramm `Tekken Tag Rollback.exe` gibt es nicht mehr. Der Virenscanner von Microsoft hat es zu Unrecht als Bedrohung gemeldet und konnte es blockieren.
- **AMD-Grafikkarten:** Das Spiel konnte sich wegen eines Fehlers im AMD-Treiber für Windows im ersten Kampf schließen. Der Launcher umgeht das jetzt.
- Mit 0.1.0-beta.1 und 0.1.0-beta.2 könnt ihr weiterhin online gegeneinander spielen.
- **Wenn du 0.1.0-beta.1 hast:** Deren Update-Knopf kann diese Version nicht installieren und nennt sie „beschädigt oder nicht echt“, nur weil er das entfernte Startprogramm erwartet. Lade die ZIP-Datei einmal selbst herunter und entpacke sie in einen neuen Ordner. Um Spielstände und Einstellungen zu behalten, kopiere den Ordner `save` und die Datei `launcher\settings.json` aus dem alten Ordner hinein. Erstelle das Spiel dann neu. Updates in OpenRecomp-FGC und RecompLauncher klappen wie gewohnt.

## 0.1.0-beta.1

Erste öffentliche Beta für Windows x64.

- Erstelle das Spiel auf deinem PC aus einer ISO deiner eigenen Originaldisc von **Tekken Tag Tournament USA (SLUS-20001 v2.00)**. Die ISO bleibt zum Spielen nötig.
- Spiele offline mit Tastatur oder Controller. Passe Bild und Ton an und speichere lokal auf einer virtuellen Speicherkarte.
- Teste über die Lobby Teamkämpfe. Jeder steuert ein Team aus zwei Kämpfern. Beide PCs vergleichen die Build-ID und prüfen den Spielverlauf. Gespielt wird mit Rollback: Das Spiel zeigt deinen Tastendruck sofort und korrigiert das Bild, wenn der Gegner etwas anderes gemacht hat. Input-Delay lässt sich in den Einstellungen wählen.
- Erstelle bei Problemen mit der Einrichtung oder einem Match einen lokalen Fehlerbericht im Launcher.

[Schnellstart](QUICKSTART.md) · [Bekannte Probleme](KNOWN_ISSUES.md)
