# Tekken 5 Rollback · Häufige Fragen

## Was brauche ich?

Windows x64, einen Ordner mit Schreibzugriff und ein ISO-Abbild deiner eigenen Originaldisc von **Tekken 5 USA (SLUS-21059 v1.00)**. Entpacke das Spielerpaket mit allen Werkzeugen. Das Quellcodearchiv ist für die Entwicklung gedacht.

**Mindestens:** ein Prozessor mit 2 Kernen und 4 Threads und eine Grafik mit Vulkan 1.2 oder Direct3D 12 (Funktionsebene 12_0). Auch mit einer Karte, die nur Direct3D 11 (Funktionsebene 11_0) kann, startet das Spiel. Lass **Interne Auflösung** auf **Automatisch**: Das findet die Größe, die deine Karte schafft.

**Empfohlen:** 4 Kerne und 8 Threads, für 1080p oder mehr eine eigene Grafikkarte.

Diese Werte sind an Stellvertretern gemessen: an Teilen eines Ryzen 9 7950X, nicht an echten alten PCs. Mit 4 Threads liefen Offline-Kämpfe in nativer Auflösung mit 60 Bildern pro Sekunde, mit 2 Threads mit 60. Die kleine Grafikeinheit in diesem Prozessor schaffte nativ mit 8 Threads ebenfalls 60, in 1080p aber nur 20. **Automatisch** nimmt dort deshalb ein kleineres Bild. Ältere Prozessoren sind pro Kern langsamer. Teste deshalb zuerst [offline](QUICKSTART.md).

## Passt meine ISO?

Nur die US-Version für PlayStation 2 passt. Dark Resurrection ist ein anderes Spiel. Die ISO muss genau **4.483.547.136 Byte** groß sein. Öffne PowerShell im Ordner der ISO. Ersetze im folgenden Befehl `disc.iso` durch deinen Dateinamen.

Eine BIN/CUE-Kopie geht auch: Wähle die `.cue`- oder `.bin`-Datei, der Launcher macht daraus selbst die ISO.

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath '.\disc.iso'
```

Der Wert in der Spalte **Hash** muss mit `a4bf7db314137b8238578a544fe960221da3040f3f4fd4f493de4bb7ef24d7fc` übereinstimmen. Groß- und Kleinschreibung spielen keine Rolle. Dateiname und Seriennummer allein reichen zur Prüfung nicht aus.

## Weshalb muss ich das Spiel erstellen und die ISO behalten?

Die mitgelieferten Werkzeuge übersetzen den Code deiner Disc und erzeugen die Datei `game/game.dll`. Weitere Daten liest das Spiel direkt aus der ISO. Falls du sie verschiebst, wähle sie unter **Bauen** erneut aus und erstelle das Spiel neu, wenn du dazu aufgefordert wirst. Jeder erstellt seine eigene Kopie. Gib den erzeugten Ordner nicht weiter.

## Brauche ich ein Konto? Wie spiele ich mit Freunden?

Offline brauchst du keine Lobby. Für Freundschaftsspiele kannst du als Gast teilnehmen, wenn der Server es erlaubt. Für Ranglistenspiele brauchst du ein Konto. Nutzt in derselben Lobby **Herausfordern**, um gegeneinander zu spielen. **Quick Match** kann dich jemand anderem zuordnen. Mehr unter [Online spielen](ONLINE.md) und [Datenschutz](PRIVACY.md).

## Was bedeutet Rollback?

Das Spiel zeigt deinen Tastendruck sofort und korrigiert das Bild, wenn der Gegner etwas anderes gemacht hat. Online-Matches laufen so, außer du wählst **Einstellungen → Online-Netcode → Input-Delay**. Dann wartet das Spiel auf die Eingaben beider Spieler. Hat einer der beiden Input-Delay gewählt, spielen beide mit Input-Delay. Eine identische Build-ID garantiert noch keinen identischen Verlauf auf allen x64-Prozessoren. [Meldet Abweichungen](TROUBLESHOOTING.md) mit der ersten betroffenen Runde.

## Wie bekomme ich Updates?

Drücke oben im Launcher auf **Nach Updates suchen**. Der Launcher sucht nur, wenn du darauf drückst. Er lädt das Update herunter, prüft und installiert es und öffnet sich danach neu. Spielstände, Steuerung, Einstellungen, Anmeldung und ISO bleiben erhalten. Manchmal musst du danach noch einmal **SPIEL ERSTELLEN** drücken. Schlägt ein Update fehl, läuft deine bisherige Version weiter: Versuche es später erneut. Kommt der Launcher nicht zurück, öffne das Programm noch einmal. Es schließt das Update ab oder stellt die vorherige Version wieder her.

## Kann ich RecompLauncher verwenden?

Ja. Verwende das eigenständige Paket und wähle bei der Einrichtung deine ISO. **Play** öffnet den Launcher des Spiels. Behalte Installationsordner und ISO. Bei einer verwalteten Installation kann RecompLauncher auch Updates übernehmen.

## Was soll ich sichern?

Schließe Spiel und Launcher. Sichere privat den Ordner `save/` einschließlich `controls.ini`, falls vorhanden, sowie bei einer eigenständigen Installation `launcher/settings.json`. Die Einstellungen können private Pfade enthalten. Nutze pro Spiel und Beta einen eigenen Ordner. Behalte die alte Installation, bis die neue läuft. Kopiere keine erstellte DLL zwischen Versionen. [Änderungen](CHANGELOG.md)
