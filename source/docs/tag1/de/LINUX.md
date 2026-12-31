# Tekken Tag Rollback unter Linux und auf dem Steam Deck

Das ist neu. Getestet haben wir es bisher unter Ubuntu 24.04 mit GE-Proton 11-20 und proton-cachyos 11.0: den Launcher,
das Bauen des Spiels, Kämpfe und ein Online-Match gegen einen Windows-PC. Das war eine virtuelle Maschine ohne echte
Grafikkarte. Grafikkarten, Ton, Controller und das Steam Deck sind noch nicht getestet. Sag uns bitte, wie es läuft, auch
wenn alles geht: **Problem melden** im Launcher packt die Protokolle für dich ein.

Du brauchst Proton, das Steam kostenlos installiert. GE-Proton und proton-cachyos gehen auch. Fehlt Proton, sagt es das
Startskript und bietet die Installation an.

1. Lade die Datei, die auf `Linux-x64.tar.gz` endet, und entpacke sie in einen Ordner in deinem persönlichen Ordner. Die
   Windows-Zip hat denselben Inhalt und geht genauso.
2. Starte `play-on-linux.sh`: Rechtsklick und „Als Programm ausführen“, oder tippe `bash play-on-linux.sh` in ein
   Terminal in diesem Ordner. Der erste Start dauert etwa eine Minute.
3. Wähle im Launcher dein eigenes Disc-Abbild und drücke einmal **SPIEL ERSTELLEN**. Drücke danach **OFFLINE SPIELEN**.

**Steam Deck und Steam:** Wähle im Desktop-Modus in Steam „Steam-fremdes Spiel hinzufügen“ und nimm `play-on-linux.sh`.
Stelle dafür kein Kompatibilitätswerkzeug ein: Das macht das Skript selbst.

**Menüeintrag:** `bash play-on-linux.sh --shortcut`

**Es startet nicht, oder das Bild stimmt nicht:** Versuche ein anderes Proton. `bash play-on-linux.sh --list` zeigt, was
da ist, `bash play-on-linux.sh --use NAME` nimmt es ab jetzt, `--use auto` stellt zurück. `--reset` legt Protons Ordner neu an. `--stop` beendet das Programm, wenn es hängt.
Das Protokoll ist `logs/launcher/linux-start.log`.

Online läuft dasselbe Programm wie unter Windows, du triffst also auch Spieler mit Windows. Updates kommen über den Launcher.
