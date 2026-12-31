# Tekken 5 Rollback · Dein erstes Online-Match

**0.1.0-beta.4 · Windows x64** · [Hilfe bei Problemen](TROUBLESHOOTING.md)

Führt die folgenden Schritte jeweils auf eurem eigenen PC aus. Du brauchst eine unkomprimierte `.iso`-Datei deiner eigenen Originaldisc von **Tekken 5 USA (SLUS-21059 v1.00)**. Du brauchst das Originalspiel für die PlayStation 2. Dark Resurrection ist ein anderes Spiel.

Eine BIN/CUE-Kopie geht auch: Wähle die `.cue`- oder `.bin`-Datei, der Launcher macht daraus selbst die ISO.

## 1. Entpacken und starten

1. Klicke im Windows-Explorer mit der rechten Maustaste auf `Tekken5-Rollback-v0.1.0-beta.4-Windows-x64.zip`. Wähle **Alle extrahieren** und einen neuen, leeren Ordner, in dem du Dateien speichern kannst.
2. Öffne den entpackten Ordner und starte **Start Tekken 5 Rollback.cmd** per Doppelklick. Windows fragt eventuell nach, weil die Datei aus dem Internet stammt: Wähle **Ausführen** oder **Weitere Informationen → Trotzdem ausführen**. Lass alle Dateien zusammen. Python und der Compiler sind schon dabei.
3. Falls der Launcher auf Englisch startet, wähle unter **Settings → Language** die Sprache **Deutsch** und starte den Launcher neu.

## 2. Spiel erstellen

1. Öffne **Bauen**, klicke auf **Durchsuchen…** und wähle deine ISO. Prüfe, ob die richtige Disc angezeigt wird.
2. Auf dem Laufwerk mit dem entpackten Ordner brauchst du mindestens 1 GiB freien Speicher und zusätzlich Platz für Spielstände und Protokolle.
3. Klicke auf **SPIEL ERSTELLEN**. Dein PC prüft die gesamte ISO und erstellt daraus lokal das PC-Spiel. Das kann beim ersten Mal etwas dauern.
4. Warte auf die Meldung **Spiel erstellt. Du kannst jetzt spielen.** Nach einer Unterbrechung kannst du erneut auf **SPIEL ERSTELLEN** klicken. Lass die ISO an ihrem Platz, denn das Spiel liest weiterhin Daten daraus.

## 3. Steuerung ausprobieren

Öffne **Offline spielen → Controller einstellen…** und speichere deine Belegung für Spieler 1. Sie gilt online auch dann, wenn du rechts kämpfst. Klicke auf **OFFLINE SPIELEN**. Auf der Tastatur drückst du standardmäßig die Eingabetaste für Start und bewegst dich mit W, A, S und D. Schließe anschließend das Spielfenster und lass den Launcher geöffnet.

## 4. In der Lobby treffen

1. Nutzt auf beiden PCs dieselbe Version. Die Lobby bringt nur gleiche Versionen zusammen und sagt Bescheid, wenn jemand aktualisieren muss.
2. Lest vor der Anmeldung die [Datenschutzhinweise](PRIVACY.md). Öffnet **Online spielen** und wählt denselben vertrauenswürdigen Server. Falls er fehlt, braucht ihr die Serverdaten für diese Beta. Ohne aktive Lobby könnt ihr weiterhin offline spielen.
3. Gebt unterschiedliche Namen ein. Für ein Casual-Match genügt **Gast → Als Gast spielen**, sofern der Server Gäste zulässt. Alternativ könnt ihr **Konto erstellen** oder **Anmelden** wählen.
4. Wählt jeweils einen Kämpfer oder lasst die Auswahl auf **Zufall**. Einer von euch markiert unter **Spieler online** den anderen und klickt auf **Herausfordern**. Der andere klickt auf **Annehmen**. Bestätigt beide rechtzeitig, falls eine weitere Abfrage erscheint. Für einen beliebigen Gegner wählst du **Quick Match**.
5. Das Spiel startet automatisch. Lasst die Launcher geöffnet und vergleicht am Ende auf beiden PCs den Sieger und den Rundenstand. Bei Abweichungen brecht die Serie ab und [meldet das Problem](TROUBLESHOOTING.md).

Weiterführende Informationen auf Englisch · [Steuerung](CONTROLS.md) · [Verbindung und Firewall](ONLINE.md) · [Bekannte Probleme](KNOWN_ISSUES.md)
