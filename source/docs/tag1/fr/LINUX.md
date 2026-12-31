# Tekken Tag Rollback sous Linux et sur Steam Deck

C’est nouveau. Pour l’instant, nous l’avons testé sous Ubuntu 24.04 avec GE-Proton 11-20 et proton-cachyos 11.0 : le
launcher, la compilation du jeu, des combats et un match en ligne contre un PC Windows. C’était une machine virtuelle sans
vraie carte graphique. Les cartes graphiques, le son, les manettes et le Steam Deck ne sont pas encore testés. Dis-nous
comment ça se passe, même si tout marche : **Signaler un problème** dans le launcher rassemble les journaux pour toi.

Il te faut Proton, que Steam installe gratuitement. GE-Proton et proton-cachyos conviennent aussi. Si Proton manque, le
script de démarrage le dit et propose de l’installer.

1. Télécharge le fichier qui se termine par `Linux-x64.tar.gz` et extrais-le dans un dossier de ton dossier personnel. Le
   zip Windows a le même contenu et convient aussi.
2. Lance `play-on-linux.sh` : clic droit puis « Exécuter comme un programme », ou tape `bash play-on-linux.sh` dans un
   terminal dans ce dossier. Le premier démarrage prend une minute.
3. Dans le launcher, choisis ta propre image disque et appuie une fois sur **COMPILER LE JEU**. Appuie ensuite sur **JOUER HORS LIGNE**.

**Steam Deck et Steam :** en mode bureau, choisis « Ajouter un jeu non-Steam » dans Steam et prends `play-on-linux.sh`. Ne
règle aucun outil de compatibilité : le script s’en charge.

**Entrée de menu :** `bash play-on-linux.sh --shortcut`

**Il ne démarre pas, ou l’image est mauvaise :** essaie un autre Proton. `bash play-on-linux.sh --list` montre ceux qui sont
là, `bash play-on-linux.sh --use NOM` le prend désormais, `--use auto` revient en arrière. `--reset` recrée le dossier de
Proton. `--stop` arrête le programme s'il est bloqué. Le journal est `logs/launcher/linux-start.log`.

En ligne, c’est le même programme que sous Windows : tu peux donc jouer contre des joueurs Windows. Les mises à jour
passent par le launcher.
