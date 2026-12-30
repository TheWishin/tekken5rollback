# Tekken Tag Rollback · Questions fréquentes

## De quoi ai-je besoin ?

Il te faut Windows x64, un dossier où tu peux écrire et une ISO de ton disque original
**Tekken Tag Tournament USA (SLUS-20001 v2.00)**. Utilise le ZIP pour les joueurs, qui contient les outils.
L’archive des sources sert au développement. La configuration minimale pour jouer sans ralentissement
reste à déterminer. [Fais un essai hors ligne](QUICKSTART.md).

## Comment vérifier mon ISO ?

Utilise une image de données à 2 048 octets par secteur. Une piste brute de CD a un format différent.
La taille exacte est de **634 030 080 octets**. Ouvre PowerShell dans le dossier de l’image
et remplace `disc.iso` par le nom de ton fichier dans cette commande de lecture.

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath '.\disc.iso'
```

La colonne Hash doit afficher `b6b7286de3f23f67659f25c42a681a0681ee988b35bbd139356f8ac0d9398956`.
Les majuscules n’ont pas d’importance. Le nom du fichier et le numéro du disque ne suffisent pas.

## Pourquoi compiler le jeu et conserver l’ISO ?

Le lanceur traduit le code de ton disque et le compile dans `game/game.dll` sur ton PC.
Le jeu lit ses autres données dans l’ISO. Si tu la déplaces, sélectionne-la à nouveau dans **Compiler**
et recompile si le lanceur le demande. Chacun prépare sa copie sur son PC. Ne partage jamais le dossier généré.

## Faut-il un compte pour jouer avec un ami ?

Hors ligne, aucun compte n’est nécessaire. Certains lobbys permettent de jouer en invité pour un match amical.
Utilise **Défier** pour retrouver ton ami. **Quick Match** peut choisir un autre adversaire.
Le classement demande un compte. Consulte les guides [Jeu en ligne](ONLINE.md) et [Confidentialité](PRIVACY.md).

## Que signifie « rollback » ?

Le jeu affiche ta touche tout de suite et corrige l’image si l’adversaire a fait autre chose.
Les matchs en ligne marchent ainsi, sauf si tu choisis **Paramètres → Netcode en ligne → Input delay**.
Le jeu attend alors les commandes des deux joueurs. Si l’un des deux a choisi l’input delay, les deux jouent avec. Le rollback demande un PC plus puissant dans Tekken Tag que dans Tekken 5.
Un ID de compilation identique ne garantit pas la synchronisation sur tous les processeurs x64.
[Signale les écarts](TROUBLESHOOTING.md) en précisant la première manche concernée.

## Comment recevoir les mises à jour ?

Clique sur **Rechercher des mises à jour** en haut du lanceur. La recherche ne part que si tu cliques.
La mise à jour est téléchargée, vérifiée et installée, puis le lanceur se rouvre. Les sauvegardes, les commandes,
les réglages, la connexion et l’ISO sont conservés. Il faut parfois cliquer encore une fois sur **BUILD GAME**.
Si une mise à jour échoue, ta version continue de fonctionner : réessaie plus tard. Si le lanceur ne revient pas,
ouvre de nouveau le programme. Il termine la mise à jour ou remet la version précédente.

## Puis-je utiliser RecompLauncher ?

Oui, avec le ZIP autonome. Sélectionne l’ISO pendant la configuration. **Play** ouvre le lanceur du jeu.
Garde le dossier d’installation et l’ISO. RecompLauncher peut gérer les mises à jour séparément.

## Que faut-il sauvegarder ?

Ferme le jeu et le lanceur. Garde une copie privée du dossier `save/`, y compris `controls.ini` s’il existe,
et de `launcher/settings.json` pour le lanceur autonome. Ce fichier peut contenir des chemins personnels.
Utilise un dossier par jeu et par version. Conserve l’ancienne installation jusqu’à ce que la nouvelle fonctionne.
Ne transfère jamais une DLL compilée d’une version à l’autre. [Historique](CHANGELOG.md).
