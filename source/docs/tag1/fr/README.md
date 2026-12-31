# Tekken Tag Rollback

**0.1.0-beta.4 · Windows x64, Linux (nouveau)** · Projet open source de TheWishin.

Joue à la version PlayStation 2 de Tekken Tag Tournament sur PC à partir d’une image ISO
de ton propre disque original **Tekken Tag Tournament USA (SLUS-20001 v2.00)**.
L’archive ne contient ni le jeu, ni l’image du disque, ni le BIOS.

Sous Linux ou sur Steam Deck : commence par [Linux et Steam Deck](LINUX.md).

1. Extrais tout le contenu de `TekkenTag-Rollback-v0.1.0-beta.4-Windows-x64.zip`
   dans un nouveau dossier où tu peux écrire.
   Aucun autre lanceur ni outil n’est nécessaire : Python et le compilateur sont inclus.
2. Ouvre **Start Tekken Tag Rollback.cmd**. Dans **Compiler → Parcourir…**, choisis ton ISO,
   puis clique sur **COMPILER LE JEU**. Laisse l’ISO à sa place.
3. Essaie **Jouer hors ligne**. Pour affronter un ami, ouvrez **Jouer en ligne** sur les deux PC,
   choisissez le même lobby, puis utilisez **Joueurs en ligne → Défier**.
   Il vous faut la même version. Le lobby le vérifie pour vous.

Le jeu en ligne nécessite un lobby actif. Les matchs utilisent le rollback :
le jeu affiche ta touche tout de suite et corrige l’image si l’adversaire a fait autre chose. Tekken Tag demande pour cela un PC plus puissant que Tekken 5.
Si un match tourne mal, choisis **Paramètres → Netcode en ligne → Input delay**.
La synchronisation entre processeurs différents est encore à l’essai.

[Premier match](QUICKSTART.md) · [Commandes](CONTROLS.md) · [Jeu en ligne](ONLINE.md) ·
[Dépannage](TROUBLESHOOTING.md) · [Problèmes connus](KNOWN_ISSUES.md) · [FAQ](FAQ.md) ·
[Confidentialité](PRIVACY.md) · [Historique](CHANGELOG.md) · [Autres langues](../README.md)

## À propos du portage

Les outils de ps2-web-recomp traduisent les instructions du jeu pour ton PC.
Le portage s’appuie aussi sur Tekken5NativeRecomp et IronGS Core.
Le programme du portage est distribué sous licence GNU GPL v3.
Le lanceur, le client du lobby et les autres composants gardent leurs licences respectives.
Ces licences ne couvrent ni le disque ni le code généré à partir de celui-ci. Garde-les pour toi.

Tekken est une marque de Bandai Namco Entertainment. Ce projet indépendant n’est ni parrainé ni approuvé
par Bandai Namco ou Sony Interactive Entertainment.
