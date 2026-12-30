# Tekken Tag Rollback · Bekannte Probleme in 0.1.0-beta.2

Teste vor dem ersten [Online-Match](ONLINE.md) kurz offline. Lass die ISO an ihrem Platz. Schließe das Spiel und sichere den Ordner `save/`, bevor du auf eine neue Beta wechselst.

## Online-Matches

- **Rollback ist neu.** Bei schlechter Verbindung oder langsamem PC sind kleine Sprünge, Zeitlupe oder kurze Pausen möglich. Tekken Tag braucht dafür einen stärkeren PC als Tekken 5. Läuft ein Match schlecht, wähle **Einstellungen → Online-Netcode → Input-Delay**. Dann spielen beide mit Input-Delay. Lass **Online-Input-Delay** auf **Automatisch**.
- **Die PCs können unterschiedliche Ergebnisse zeigen.** Gleiche Ergebnisse auf allen x64-Prozessoren und über jede Internetverbindung sind nicht nachgewiesen. Vergleicht vorher Version und Build-ID. Spielt bei abweichendem Verlauf, einer Desync-Meldung oder unterschiedlichen Siegern nicht weiter.
- **Die Lobby muss erreichbar sein.** Ranglisten, Turniere und Zuschauerfunktionen hängen von der Unterstützung durch Server und Spiel ab. Falls die direkte Verbindung scheitert, steht möglicherweise kein Relay zur Verfügung.
- **Das Spiel überspringt die üblichen Menüs.** Warte mit Eingaben bis zum Rundenbeginn. Das Laden kann bis zu einer Minute dauern; lass das Fenster offen. Start und Select pausieren den Kampf nicht. Wer das Spielfenster schließt, verlässt das Match. Online wird eine separate Speicherkarte verwendet.

## Tekken Tag Tournament

- Zwei Personen spielen gegeneinander. Jede steuert beide Kämpfer ihres Teams. Vier Personen können nicht am selben Match teilnehmen.
- Unknown lässt sich online nicht auswählen. Panda, Alex, Tetsujin, Tiger Jackson und Angel haben ein eigenes Feld, teilen sich im Spiel aber den Platz mit Kuma, Roger, Mokujin, Eddy und Devil. Diese beiden können kein Team bilden. Reihenfolge, Kostüme und Schauplätze sind noch nicht in allen Kombinationen getestet. Prüft den ersten Kämpfer und wechselt zum Partner. Bei Fehlern notiert alle vier gewählten Kämpfer in der richtigen Reihenfolge und die tatsächlich angezeigten Figuren.
- Vollständige Offline-Durchläufe, Freischaltungen und Filme sind noch nicht bestätigt.
- **Nur Direct3D 11 ist zu langsam.** Du brauchst eine Grafikkarte mit Vulkan oder Direct3D 12. Mit Direct3D 11 dauerte ein Bild in unserem Test 42 bis 72 Millisekunden, viel zu langsam für einen Kampf. Lass **Einstellungen → Renderer** auf **Automatisch**: Direct3D 11 wird nur genommen, wenn nichts anderes geht.
- Es gibt noch keine bestätigten Mindestanforderungen für flüssige Kämpfe. Falls das Spiel schon offline langsam läuft, probiere **Einstellungen → Interne Auflösung → Nativ**.
- **16:9** streckt das 4:3-Bild. Echtes Breitbild hat diese Beta noch nicht.

## Fehler melden

Öffnet vor dem nächsten Spiel auf beiden PCs **Offline spielen → Problem melden...**. Notiert Build-ID, Prozessor, Teams, Schauplatz, Runde und ob der Fehler nach einem Wechsel oder Rematch auftrat. Prüft den Bericht auf private Daten und gebt weder ISO noch Spieldateien, Speicherabbilder oder Spielstände weiter. [Hilfe bei Problemen](TROUBLESHOOTING.md)
