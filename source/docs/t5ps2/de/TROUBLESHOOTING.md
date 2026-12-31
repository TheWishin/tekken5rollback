# Tekken 5 Rollback · Hilfe bei Problemen

[Zurück zum Schnellstart](QUICKSTART.md) · [Alle Fehlermeldungen auf Englisch](../TROUBLESHOOTING.md)

## Der Launcher öffnet sich nicht oder eine Datei fehlt

Schließe andere Instanzen. Entpacke die ganze ZIP-Datei erneut in einen neuen Ordner mit Schreibzugriff. Öffne dort **Start Tekken 5 Rollback.cmd**. Falls eine Datei verschwunden ist, prüfe den Schutzverlauf in der Windows-Sicherheit. Lass den Virenschutz eingeschaltet und prüfe das Paket, bevor du einer blockierten Datei vertraust.

## Die ISO wird abgelehnt oder nicht gefunden

Wähle unter **Bauen → Durchsuchen…** erneut das Abbild deiner eigenen Originaldisc von **Tekken 5 USA (SLUS-21059 v1.00)**. Die ISO muss genau 4.483.547.136 Byte groß sein. Andere Regionen oder Versionen werden nicht unterstützt. Auch wenn die erste Prüfung erfolgreich war, kann die vollständige Prüfung noch beschädigte Daten erkennen. [Vergleiche den SHA-256-Prüfwert](FAQ.md) und erstelle bei Bedarf ein neues Abbild deiner Originaldisc. Lass die ISO danach am selben Ort.

Eine BIN/CUE-Kopie geht auch: Wähle die `.cue`- oder `.bin`-Datei, der Launcher macht daraus selbst die ISO.

## Das Erstellen wurde abgebrochen oder das Laufwerk ist voll

Schließe das Spiel und warte, bis andere laufende Vorgänge zum Erstellen des Spiels beendet sind. Schaffe auf dem Installationslaufwerk mindestens 1 GiB freien Speicher und etwas Reserve. Klicke im selben Ordner erneut auf **SPIEL ERSTELLEN**. Scheitert der Versuch, wähle **Build-Log öffnen** und suche in `logs/build_game.log` nach dem ersten Fehler vor `BUILD FAILED`.

## Das Bild bleibt schwarz oder das Spiel läuft langsam

Ein Match kann bis zu einer Minute laden. Das Fenster zeigt an, dass es lädt: Schließe es nicht, sonst gilt das Match als verlassen. Erst ein Fenster, das nach einer Minute noch schwarz ist, ist ein Fehler.

Dann schließe das Spiel. Deaktiviere unter **Einstellungen** die Option **Vollbild** und stelle **Renderer** auf **Automatisch**. Versuche bei Bedarf **Direct3D 11**. Stelle die Auflösung auf **Nativ** und teste offline. Falls das Spiel wieder stoppt, sieh vor dem nächsten Start in `logs/launcher/last_run.log` nach.

## Der Controller reagiert nicht

Schließe den Controller vor dem Start an. Teste und speichere die Belegung für Spieler 1 unter **Offline spielen → Controller einstellen…**. Online nutzt ihr beide die Belegung für Spieler 1 auf eurem jeweiligen PC. Probiere zum Vergleich die Tastatur aus.

## Wir finden uns nicht oder das Match startet nicht

- **Build-ID stimmt nicht überein** – Vergleicht die Angaben unter **Einstellungen → Ordner**. Nutzt dieselbe Version von Tekken 5 Rollback und erstellt das Spiel auf beiden PCs neu. Tauscht keine `game.dll` aus.
- **Leere Liste oder Anmeldung fehlgeschlagen** – Prüft, ob die Lobby erreichbar ist, und wählt denselben vertrauenswürdigen Server. Verwendet unterschiedliche Namen. Falls Gäste gesperrt sind, meldet euch mit einem Konto an.
- **Chat funktioniert, aber beim Spiel kommt eine Zeitüberschreitung** – Schließt das Offline-Spiel. Erlaubt Launcher und Spiel im vertrauenswürdigen Netzwerk. Lasst die Firewall eingeschaltet. [Ports und Weiterleitung über einen Relay-Server](ONLINE.md)
- **Desync oder unterschiedliche Ergebnisse** – Spielt die Serie nicht weiter. Vergleicht Version und Build-ID und notiert Runde, Kämpfer, Schauplatz und den Ablauf auf beiden PCs. Auch bei gleicher Build-ID kann ein Fehler in der Beta auftreten.

## Meldungen im Spielfenster

- Das Spielfenster konnte nicht geöffnet werden. Wähle im Launcher einen anderen Renderer oder schalte den Vollbildmodus aus.
- Das Spiel konnte nicht gestartet werden. Prüfe im Launcher das Disc-Abbild und erstelle das Spiel neu.
- Der Kampf konnte nicht gestartet werden. Prüfe die Kampfeinstellungen und versuche es erneut.
- Das Spiel reagiert nicht mehr. Starte es über den Launcher neu.
- Dein Fortschritt konnte nicht gespeichert werden. Prüfe den freien Speicherplatz und die Schreibrechte für den Ordner „save“.
- Das Spiel läuft bereits. Schließe das Spielfenster, bevor du es erneut startest.
- Die Starteinstellungen sind ungültig. Prüfe sie im Launcher und versuche es erneut.
- StarBlade aus Arcade History läuft in dieser Version noch nicht. Deine Spielstände sind sicher. Starte das Spiel über den Launcher neu.
- Deine Memory-Card-Datei war beschädigt. Das Spiel nimmt die letzte Sicherung; die beschädigte Datei liegt weiter im Ordner „save“.
- Deine Memory-Card-Datei war beschädigt und es gab keine Sicherung. Das Spiel startet mit einer leeren Karte; die beschädigte Datei liegt weiter im Ordner „save“.

## Ein Problem melden

Wähle unter **Offline spielen** zuerst **Mein Problem prüfen...**. Über **Problem melden... → Bericht speichern** kannst du den Bericht vor dem Versand prüfen. Nenne Version, Build-ID, genaue Fehlermeldung und die Schritte bis zum Fehler. Gib an, ob du online oder offline gespielt hast.

Entferne Namen, private Dateipfade, Netzwerkdaten, Passwörter, Anmeldeschlüssel und Wiederherstellungscodes. Schicke niemals die ISO, den Ordner `game/`, Spielstände oder Anmeldedateien mit. [Datenschutz](PRIVACY.md)

Linux und Steam Deck: siehe [LINUX.md](LINUX.md).
