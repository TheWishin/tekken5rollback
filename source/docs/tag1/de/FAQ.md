# Tekken Tag Rollback · Häufige Fragen

## Was brauche ich?

Windows x64, einen Ordner mit Schreibzugriff und ein ISO-Abbild deiner eigenen Originaldisc von **Tekken Tag Tournament USA (SLUS-20001 v2.00)**. Entpacke das Spielerpaket mit allen Werkzeugen. Das Quellcodearchiv ist für die Entwicklung gedacht. Für CPU und Grafikkarte gibt es noch keine bestätigten Mindestanforderungen. Teste zuerst [offline](QUICKSTART.md).

## Passt meine ISO?

Die ISO muss pro Sektor 2.048 Byte Nutzdaten enthalten. Eine rohe CD-Spur hat ein anderes Format. Die ISO muss genau **634.030.080 Byte** groß sein. Öffne PowerShell im Ordner der ISO. Ersetze im folgenden Befehl `disc.iso` durch deinen Dateinamen.

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath '.\disc.iso'
```

Der Wert in der Spalte **Hash** muss mit `b6b7286de3f23f67659f25c42a681a0681ee988b35bbd139356f8ac0d9398956` übereinstimmen. Groß- und Kleinschreibung spielen keine Rolle. Dateiname und Seriennummer allein reichen zur Prüfung nicht aus.

## Weshalb muss ich das Spiel erstellen und die ISO behalten?

Die mitgelieferten Werkzeuge übersetzen den Code deiner Disc und erzeugen die Datei `game/game.dll`. Weitere Daten liest das Spiel direkt aus der ISO. Falls du sie verschiebst, wähle sie unter **Bauen** erneut aus und erstelle das Spiel neu, wenn du dazu aufgefordert wirst. Jeder erstellt seine eigene Kopie. Gib den erzeugten Ordner nicht weiter.

## Brauche ich ein Konto? Wie spiele ich mit Freunden?

Offline brauchst du keine Lobby. Für Freundschaftsspiele kannst du als Gast teilnehmen, wenn der Server es erlaubt. Für Ranglistenspiele brauchst du ein Konto. Nutzt in derselben Lobby **Herausfordern**, um gegeneinander zu spielen. **Quick Match** kann dich jemand anderem zuordnen. Mehr unter [Online spielen](ONLINE.md) und [Datenschutz](PRIVACY.md).

## Was bedeutet Rollback?

Das Spiel zeigt deinen Tastendruck sofort und korrigiert das Bild, wenn der Gegner etwas anderes gemacht hat. Online-Matches laufen so, außer du wählst **Einstellungen → Online-Netcode → Input-Delay**. Dann wartet das Spiel auf die Eingaben beider Spieler. Hat einer der beiden Input-Delay gewählt, spielen beide mit Input-Delay. Rollback braucht bei Tekken Tag einen stärkeren PC als bei Tekken 5. Eine identische Build-ID garantiert noch keinen identischen Verlauf auf allen x64-Prozessoren. [Meldet Abweichungen](TROUBLESHOOTING.md) mit der ersten betroffenen Runde.

## Wie bekomme ich Updates?

Drücke oben im Launcher auf **Nach Updates suchen**. Der Launcher sucht nur, wenn du darauf drückst. Er lädt das Update herunter, prüft und installiert es und öffnet sich danach neu. Spielstände, Steuerung, Einstellungen, Anmeldung und ISO bleiben erhalten. Manchmal musst du danach noch einmal **BUILD GAME** drücken. Schlägt ein Update fehl, läuft deine bisherige Version weiter: Versuche es später erneut. Kommt der Launcher nicht zurück, öffne das Programm noch einmal. Es schließt das Update ab oder stellt die vorherige Version wieder her.

## Kann ich RecompLauncher verwenden?

Ja. Verwende das eigenständige Paket und wähle bei der Einrichtung deine ISO. **Play** öffnet den Launcher des Spiels. Behalte Installationsordner und ISO. Bei einer verwalteten Installation kann RecompLauncher auch Updates übernehmen.

## Was soll ich sichern?

Schließe Spiel und Launcher. Sichere privat den Ordner `save/` einschließlich `controls.ini`, falls vorhanden, sowie bei einer eigenständigen Installation `launcher/settings.json`. Die Einstellungen können private Pfade enthalten. Nutze pro Spiel und Beta einen eigenen Ordner. Behalte die alte Installation, bis die neue läuft. Kopiere keine erstellte DLL zwischen Versionen. [Änderungen](CHANGELOG.md)
