# Tekken Tag Rollback · Datenschutz

**Auch als Gast hinterlässt du Daten.** Wähle einen Spitznamen, den andere sehen dürfen. Hier stehen die Voreinstellungen der Beta. Der Betreiber der jeweiligen Lobby bestimmt Konfiguration, Sicherungskopien und Protokollierung.

## Wer sieht welche Daten?

- Andere Spieler sehen deinen Namen, deine Anwesenheit und öffentliche Profildaten wie Rang, Kämpfer und letzte Ergebnisse. Der Lobby-Chat ist für andere Teilnehmer sichtbar. Turnierlisten, Paarungen und Ergebnisse können öffentlich sein.
- Die Lobby erhält Netzwerkadresse, Spiel und Build-ID, Namen, Anmeldedaten, Match-Anfragen und Ergebnisse. Sie nutzt Verbindungstests und Zeitmessungen. Für Verbindungen im selben Netzwerk kann der Client auch lokale Netzwerkadressen und Ports übermitteln.
- Dein Gegner kann schon beim Verbindungsaufbau deine öffentliche IP-Adresse und deinen Port erfahren, auch wenn später ein Relay zum Einsatz kommt. Hinter derselben öffentlichen Adresse können auch lokale Adressen ausgetauscht werden. Das Relay sieht den weitergeleiteten Verkehr und garantiert keine Anonymität.
- Das Spiel läuft auf deinem PC. Online werden Eingaben und Prüfsummen ausgetauscht. Die ISO, erzeugte Spieldateien und Offline-Spielstände müssen nicht hochgeladen werden.

Nutze für ein Konto eine vertrauenswürdige Lobby mit geprüftem TLS-Zertifikat. Brich bei einem unerwarteten Zertifikatswechsel ab. Auch unverschlüsselte Verbindungen sind möglich. TLS zur Lobby verschlüsselt Spielpakete und Privatnachrichten nicht automatisch Ende zu Ende. Der Server kann Chats lesen und verarbeitet beim Anmelden dein Passwort. Verwende ein eigenes Passwort nur für diesen Zweck.

## Was kann die Lobby speichern?

| Bereich | Daten |
|---|---|
| Konto | Name, Konto-ID, Erstellung und letzte Aktivität, Passwort-Prüfwert mit individuellem Salt (scrypt), Zeitpunkt des Passwortwechsels, Prüfwerte von Anmeldeschlüsseln und Wiederherstellungscodes sowie Nutzungs- oder Ablaufzeiten |
| Profil | Wertung, Ränge, Siege, Niederlagen, Unentschieden, Abzeichen, Freundschaften und Anfragen, Blockierungen und Stummschaltungen |
| Matches und Serien einschließlich Gastspielen | Namen, verfügbare Konto-IDs, Zeitpunkte, Build, Modus, Kämpfer, Schauplatz, Ergebnis, Sieger, Verbindungsweg, Ping, Verzögerung, Verbindungsprüfungen, Ergebnisberichte, Wertungsänderungen, Abbrüche und Einsprüche. Berichte können Bildanzahl, Prüfsummen und Leistungsdaten enthalten. |
| Turniere | Veranstalter, Teilnehmer, Regeln, Paarungen, Fortschritt und Ergebnisse |
| Sicherheit und Moderation | Anmeldezeit, Name, Build und IP-Adresse in Protokollen, Verbindungs- und Anfragelimits, Filterzähler, Stummschaltungen, Sperren von Konten, Adressen oder Netzwerken und ihre Gründe |

Bei gemeinsamer Anmeldung kann der Kontodienst von T5DR Online auch Anmelde- und Wiederherstellungsdaten sowie Kontosperren verwalten. Ein Passwortwechsel kann andere Spiele betreffen. Ränge, Verlauf, Freundschaften, Blockierungen und Chat-Einstellungen gehören zu dieser Lobby.

Die Lobby filtert und übermittelt Chatnachrichten. Die normale Datenbank führt kein vollständiges Chatprotokoll. Empfänger können bis zu fünf private Nachrichtenzeilen pro Meldung einreichen. Für die Moderation werden diese Zeilen, Namen, gegebenenfalls das meldende Konto, Uhrzeit und Grund gespeichert. Andere Teilnehmer können selbst Kopien anlegen.

## Was kannst du selbst beeinflussen?

`online.json` enthält unter anderem Server, Namen und Kämpferwahl. **Angemeldet bleiben** speichert dort zusätzlich einen Anmeldeschlüssel. Wer ihn hat, kann sich unter Umständen als du anmelden. Halte die Datei privat und lass die Option auf gemeinsam genutzten PCs aus. Wähle **Abmelden** und bestätige, dass die Anmeldung auf diesem PC vergessen werden soll. Bloßes Schließen reicht dafür nicht. Konto und Match-Verlauf bleiben erhalten.

Unter **Problem melden...** wählst du Protokolle aus. **Bericht speichern** erzeugt eine lokale ZIP-Datei zum Prüfen. **An Entwickler senden** überträgt, sofern verfügbar, das Archiv und Angaben an den eingerichteten Berichtsserver. Dazu zählen Beschreibung, optionale Kontaktangaben, Sprache, Windows-, Launcher- und Spielversion, Build-ID sowie ausgewählte Protokolle zu Spielerstellung, Spielablauf und Netzwerk. Prüfe trotz automatischer Bereinigung auf Passwörter, Wiederherstellungscodes, Anmeldeschlüssel, private Pfade und Chats. Der Server speichert auch Zeitpunkt, Dateiliste, Größe und Prüfsumme. Der Betreiber kann eine Weiterleitung an Discord einrichten, bei passender Größe auch mit ZIP-Datei.

Zwei Verbindungen starten ohne weiteren Klick. Mit **Angemeldet bleiben** meldet dich die Seite **Online spielen** beim Öffnen in der Lobby an. **Problem melden...** fragt beim Öffnen den Berichtsserver, ob er Berichte annimmt. Der Bericht selbst wird erst mit **An Entwickler senden** verschickt.

**Nach Updates suchen** sendet übliche Verbindungsdaten wie die IP-Adresse an GitHub. Eine aktivierte Discord-Integration kann Lobby- oder Spielaktivitäten mit der lokalen Discord-App teilen.

## Wie lange bleiben Daten gespeichert?

Standardmäßig verfällt eine gespeicherte Anmeldung nach 30 Tagen ohne Aktivität, eine unbeantwortete Freundschaftsanfrage nach 14 Tagen. Für Moderatoren bleiben standardmäßig bis zu 1.000 Meldungen privater Nachrichten bis zu 30 Tage gespeichert. Für Fehlerberichte gelten normalerweise 120 Tage und insgesamt 2 GiB. Ältere Berichte werden zuerst entfernt. Die Bereinigung erfolgt regelmäßig oder beim Eingang neuer Berichte. Die Einstellungen können abweichen.

Für Konten, Spielverlauf, Turniere, Serverprotokolle, Sicherungen und weitergeleitete Kopien gibt es keine einheitliche automatische Löschfrist. Wende dich für Auskunft, Berichtigung oder Löschung an den Lobby-Betreiber. Teile nur die nötigen Angaben mit, etwa den Match-Zeitpunkt oder die Berichts-ID.
