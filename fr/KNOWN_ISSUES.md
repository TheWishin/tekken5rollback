# Tekken 5 Rollback · Problèmes connus de la version 0.1.0-beta.3

Teste un combat hors ligne avant de [jouer en ligne](ONLINE.md). Garde l’ISO en place.
Ferme le jeu et copie le dossier `save/` en lieu sûr avant de remplacer la bêta.

## Matchs en ligne

- Le rollback est nouveau. Avec une mauvaise connexion ou un PC lent, tu peux voir de petits sauts, un ralenti
  ou de courtes pauses.
  Si un match tourne mal, choisis **Paramètres → Netcode en ligne → Input delay** : les deux joueurs jouent alors
  avec l’input delay. Laisse **Input delay en ligne** sur **Auto**.
- La synchronisation entre tous les processeurs x64 reste à vérifier. Comparez la version et l’ID de compilation.
  Arrêtez la série si les écrans divergent, si une désynchronisation met fin au match ou si les résultats diffèrent.
- Il faut un lobby actif. Le classement, les tournois et les fonctions de spectateur dépendent du serveur et du jeu.
  Si la liaison directe échoue, un relais peut manquer.
- Les menus de préparation défilent automatiquement. Attends le début de la manche avant de jouer.
  Le chargement peut prendre jusqu’à une minute ; laisse la fenêtre ouverte.
  Start et Select ne mettent pas le jeu en pause. Fermer la fenêtre en plein match compte comme un abandon.
  Les sessions en ligne utilisent une carte mémoire distincte.

## Ce qui reste à tester

Chaque joueur choisit un combattant en ligne. Certains costumes manquent. Kuma et Panda n’ont qu’un seul costume
chacun dans le lobby. Si le jeu se trompe de combattant, de costume ou de terrain, note le choix et le résultat.

Hors ligne, nous avons joué à tous les modes du menu : Story Battle, Arcade Battle, Time Attack, VS Battle,
Team Battle, Survival, Practice, Customize, Options et la sauvegarde sur la carte mémoire. Tous fonctionnent.
Nous n’avons pas vu la fin de chaque personnage et, dans Devil Within, seulement le premier niveau.

**Arcade History :** Tekken 1, 2 et 3 fonctionnent. Pour quitter, maintiens Start et appuie sur Select.
La première fois, tu reviens au titre de l’ancien jeu ; la deuxième, à Tekken 5.
StarBlade ne fait pas partie de cette version.

La configuration minimale de la [FAQ](FAQ.md) a été mesurée sur des configurations simulées, pas sur de vrais
vieux PC. Si le jeu ralentit hors ligne, essaie la résolution interne native dans **Paramètres**, puis **Basse**
ou **Minimale**. Ces deux choix ne réduisent que l’image 3D ; les barres de vie, les textes et les menus restent
nets. Ils aident peu si c’est le processeur qui est trop lent.

**16:9 (vue élargie)** montre davantage l’arène des deux côtés pendant les combats. Les menus, les vidéos et les écrans de chargement restent en 4:3 avec des bandes noires. Dans certaines arènes, des morceaux de sol ou de ciel manquent sur les bords, car le jeu ne dessine pas ce qu’une image 4:3 ne montre pas. Là où le sol se brise, il peut paraître plus clair au milieu que sur les côtés. **16:9 (étiré)** étire l’image 4:3. Laissez désactivée l’option écran large du jeu lui-même (**Options** → **Display Settings**) : elle montre moins l’arène et ne convient pas à cette vue.

## En cas de problème

Avant le match suivant, utilisez **Jouer hors ligne → Signaler un problème...** sur les deux PC.
Indiquez les versions, ID de compilation, processeurs, combattants, terrain, manche et dernière action observée
sur chaque écran.
Relisez les rapports avant de les partager. Gardez privés l’ISO, les fichiers du jeu, les copies de mémoire
et les sauvegardes. [Dépannage](TROUBLESHOOTING.md).
