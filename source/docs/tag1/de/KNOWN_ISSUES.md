# Tekken Tag Rollback · Bekannte Probleme in 0.1.0-beta.4

Teste vor dem ersten [Online-Match](ONLINE.md) kurz offline. Lass die ISO an ihrem Platz. Schließe das Spiel und sichere den Ordner `save/`, bevor du auf eine neue Beta wechselst.

## Online-Matches

- **Rollback ist neu.** Bei schlechter Verbindung oder langsamem PC sind kleine Sprünge, Zeitlupe oder kurze Pausen möglich. Tekken Tag braucht dafür einen stärkeren PC als Tekken 5. Läuft ein Match schlecht, wähle **Einstellungen → Online-Netcode → Input-Delay**. Dann spielen beide mit Input-Delay. Lass **Online-Input-Delay** auf **Automatisch**.
- **Die PCs können unterschiedliche Ergebnisse zeigen.** Gleiche Ergebnisse auf allen x64-Prozessoren und über jede Internetverbindung sind nicht nachgewiesen. Vergleicht vorher Version und Build-ID. Spielt bei abweichendem Verlauf, einer Desync-Meldung oder unterschiedlichen Siegern nicht weiter.
- **Die Lobby muss erreichbar sein.** Ranglisten, Turniere und Zuschauerfunktionen hängen von der Unterstützung durch Server und Spiel ab. Falls die direkte Verbindung scheitert, steht möglicherweise kein Relay zur Verfügung.
- **Das Spiel überspringt die üblichen Menüs.** Warte mit Eingaben bis zum Rundenbeginn. Das Laden kann bis zu einer Minute dauern; lass das Fenster offen. Start und Select pausieren den Kampf nicht. Wer das Spielfenster schließt, verlässt das Match. Online wird eine separate Speicherkarte verwendet.

## Tekken Tag Tournament

- Zwei Personen spielen gegeneinander. Jede steuert beide Kämpfer ihres Teams. Vier Personen können nicht am selben Match teilnehmen.
- Unknown lässt sich online nicht auswählen. Panda, Alex, Tetsujin, Tiger Jackson und Angel haben ein eigenes Feld, teilen sich im Spiel aber den Platz mit Kuma, Roger, Mokujin, Eddy und Devil. Diese beiden können kein Team bilden. Reihenfolge, Kostüme und Schauplätze sind noch nicht in allen Kombinationen getestet. Prüft den ersten Kämpfer und wechselt zum Partner. Bei Fehlern notiert alle vier gewählten Kämpfer in der richtigen Reihenfolge und die tatsächlich angezeigten Figuren.
- Offline haben wir jeden Modus im Menü gespielt, Arcade bis zum Abschlussfilm und zum Abspann. Speichern, Freischalten, Theater und Tekken Bowl funktionieren. Nicht gesehen haben wir die Endsequenz jeder Figur und die Gallery mit eigenen Bildern.
- **Direct3D 11 kann langsamer sein.** Besser ist eine Grafikkarte mit Vulkan oder Direct3D 12. Mit einer NVIDIA-Karte laufen Kämpfe in unserem Test jetzt mit 60 Bildern pro Sekunde. Mit der kleinen AMD-Grafikeinheit in einem Prozessor waren es etwa 47. Lass **Einstellungen → Renderer** auf **Automatisch**: Direct3D 11 wird nur genommen, wenn nichts anderes geht.
- Die Mindestanforderungen in der [FAQ](FAQ.md) sind an Stellvertretern gemessen, nicht an echten alten PCs. Falls das Spiel schon offline langsam läuft, probiere **Einstellungen → Interne Auflösung → Nativ**, danach **Niedrig** oder **Niedrigste**. Diese beiden machen nur das 3D-Bild gröber; Lebensbalken, Text und Menüs bleiben scharf. Sie helfen wenig, wenn der Prozessor zu langsam ist.
- **16:9 (mehr Bild)** zeigt in Kämpfen links und rechts mehr von der Arena. Menüs, Videos und Ladebilder bleiben bei 4:3 mit schwarzen Balken. In manchen Arenen fehlen am Rand Stücke vom Boden oder Himmel, weil das Spiel nicht zeichnet, was im 4:3-Bild nicht zu sehen wäre. **16:9 (gestreckt)** streckt das 4:3-Bild.

## Fehler melden

Öffnet vor dem nächsten Spiel auf beiden PCs **Offline spielen → Problem melden...**. Notiert Build-ID, Prozessor, Teams, Schauplatz, Runde und ob der Fehler nach einem Wechsel oder Rematch auftrat. Prüft den Bericht auf private Daten und gebt weder ISO noch Spieldateien, Speicherabbilder oder Spielstände weiter. [Hilfe bei Problemen](TROUBLESHOOTING.md)
