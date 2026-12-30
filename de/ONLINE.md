# Tekken 5 Rollback · Online spielen

Erstellt auf beiden PCs dieselbe Beta und vergleicht Version und Build-ID. Probiert **Offline spielen** aus, schließt die Spielfenster und lasst die Launcher geöffnet. [Schnellstart](QUICKSTART.md)

## Gezielt gegeneinander spielen

1. Öffnet **Online spielen**. Unter **Server** ist die öffentliche Beta-Lobby **Tekken 5 Rollback** schon ausgewählt. Wenn sie nicht erreichbar ist, versucht es später noch einmal. Offline könnt ihr immer spielen.
2. Gebt unter **Name** unterschiedliche Spitznamen ein. Für ein Freundschaftsspiel wählt **Gast → Als Gast spielen**, sofern erlaubt. Unter **Konto erstellen** gebt ihr das Passwort zweimal ein und verwahrt die Wiederherstellungscodes sicher. Für bestehende Konten wählt ihr **Anmelden**. Lest vor dem Speichern einer Anmeldung die [Datenschutzhinweise](PRIVACY.md).
3. Wählt unter **Charakter** je einen Kämpfer oder lasst die Auswahl auf **Zufall**. Für den ersten Versuch empfiehlt sich **Einstellungen → Online-Input-Delay → Automatisch**.
4. Einer von euch markiert in der **Lobby** unter **Spieler online** den anderen und klickt auf **Herausfordern**. Der andere klickt auf **Annehmen**. Bestätigt rechtzeitig auch alle weiteren Anfragen. Ihr müsst euch dafür nicht als Freunde hinzufügen.
5. Wartet, bis das Spiel automatisch startet. Das Laden kann bis zu einer halben Minute dauern; schließt das Fenster nicht. Lasst die Launcher geöffnet. Vergleicht nach dem Kampf Sieger und Rundenstand. Für eine Wiederholung wählt ihr beide **Rematch**, sofern angeboten, solange die Zeit läuft. Das Spielfenster öffnet sich von selbst wieder. Das Schließen des Fensters mitten im Spiel kann als Aufgabe zählen.

**Quick Match** sucht einen beliebigen Gegner. Beide müssen rechtzeitig annehmen. Für **Ranked-Match** brauchst du ein Konto und einen Server, der Ranglistenspiele zulässt. Die Kämpfer können für die ganze Serie feststehen. Strittige oder ungeprüfte Ergebnisse können ungültig sein. Nach den Standardeinstellungen reicht eine manuelle Bestätigung allein für die Wertung nicht aus.

## Spielablauf

Die Lobby bringt kompatible Versionen zusammen und gibt die Startbedingungen vor. Jeder PC führt sein eigenes Spiel aus. Beide prüfen den Startzustand, tauschen Eingaben aus und vergleichen Prüfsummen des Spielzustands. Online wird eine separate Speicherkarte verwendet. Gib weder Spielstände noch ISO weiter.

Eine Eingabeverzögerung lässt zwischen Tastendruck und Aktion etwas Zeit. Sie kann über die Lobby oder die Herausforderung vorgegeben sein. Im Lockstep-Modus wartet das Spiel auf verspätete Eingaben. Rollback kann Eingaben vorhersagen und Bilder bei Bedarf neu berechnen. Verlass dich in dieser Beta noch nicht auf aktives Rollback oder identische Ergebnisse auf jeder CPU. Bei Abweichungen kann ein Desync das Match beenden.

## Netzwerk und Firewall

Die folgenden Zielports sind voreingestellt. Der Betreiber kann sie ändern.

| Protokoll | Zielport | Zweck |
|---|---|---|
| TCP | 7801 | Anmeldung, Chat, Spielersuche und Ergebnisse |
| UDP | 7801 | Verbindungstest, Ping und Relay der Lobby |
| UDP | 7802 | Zweite Prüfung der Portzuordnung des Routers |

Erlaube Launcher, mitgeliefertem Python und `ps2play.exe` die Kommunikation im vertrauenswürdigen Netzwerk. Lass die Firewall eingeschaltet. Eine erfolgreiche Anmeldung prüft nur die Verbindung zur Lobby.

Die PCs versuchen, sich direkt über automatisch gewählte UDP-Ports zu erreichen. Verkehr zum jeweiligen Gegenüber und Antworten müssen möglich sein. Im Normalfall brauchst du keine manuelle Portweiterleitung. Stelle den PC nicht in die DMZ des Routers.

Scheitert die direkte Verbindung, kann ein verfügbarer Relay-Server Pakete weiterleiten. Regionale Relays können andere Zielports verwenden. Auch über ein Relay brauchst du UDP. Die Verbindung kann langsamer sein oder weiterhin scheitern. Schon beim direkten Versuch können beide Seiten die Netzwerkdaten des Gegenübers erfahren.

Bei Aussetzern versuche ein Netzwerkkabel, pausiere große Übertragungen und prüfe, ob das Netzwerk UDP erlaubt. Bei Zertifikatsfehlern kläre die Serverdaten vor der Passworteingabe mit dem Betreiber. Notiere bei Fehlern Uhrzeit, Verbindungsart und Meldungen beider PCs. [Hilfe bei Problemen](TROUBLESHOOTING.md)
