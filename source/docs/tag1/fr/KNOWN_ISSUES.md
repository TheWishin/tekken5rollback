# Tekken Tag Rollback · Problèmes connus de la version 0.1.0-beta.3

Teste un combat hors ligne avant de [jouer en ligne](ONLINE.md). Garde l’ISO en place.
Ferme le jeu et copie le dossier `save/` en lieu sûr avant de remplacer la bêta.

## Matchs en ligne

- Le rollback est nouveau. Avec une mauvaise connexion ou un PC lent, tu peux voir de petits sauts, un ralenti
  ou de courtes pauses. Tekken Tag demande pour cela un PC plus puissant que Tekken 5.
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

En ligne, deux joueurs contrôlent chacun deux combattants. Il est impossible de jouer à quatre dans un même combat.
Unknown ne peut pas être choisi en ligne. Panda, Alex, Tetsujin, Tiger Jackson et Angel ont leur propre case,
mais partagent dans le jeu la place de Kuma, Roger, Mokujin, Eddy et Devil : ces deux-là ne peuvent pas former
une équipe.
Vérifie le premier combattant et fais entrer son partenaire. En cas d’erreur, note les quatre choix dans l’ordre,
les costumes, le terrain et ce qui est apparu à l’écran.

Hors ligne, nous avons joué à tous les modes du menu, et à Arcade jusqu’à la vidéo de fin et au générique.
La sauvegarde, le déblocage de contenu, Theater et Tekken Bowl fonctionnent. Nous n’avons pas vu la fin de chaque
personnage, ni la Gallery avec tes propres images.

**Direct3D 11 peut être plus lent.** Mieux vaut une carte graphique avec Vulkan ou Direct3D 12.
Avec une carte NVIDIA, les combats tournent maintenant à 60 images par
seconde dans notre test. Avec la petite puce graphique AMD d’un processeur, c’était environ 47.
Laisse **Paramètres → Moteur de rendu** sur **Auto** : Direct3D 11 ne sert que si rien d’autre ne marche.

La configuration minimale de la [FAQ](FAQ.md) a été mesurée sur des configurations simulées, pas sur de vrais
vieux PC. Si le jeu ralentit hors ligne, essaie la résolution interne native dans **Paramètres**, puis **Basse**
ou **Minimale**. Ces deux choix ne réduisent que l’image 3D ; les barres de vie, les textes et les menus restent
nets. Ils aident peu si c’est le processeur qui est trop lent.

**16:9 (vue élargie)** montre davantage l’arène des deux côtés pendant les combats. Les menus, les vidéos et les écrans de chargement restent en 4:3 avec des bandes noires. Dans certaines arènes, des morceaux de sol ou de ciel manquent sur les bords, car le jeu ne dessine pas ce qu’une image 4:3 ne montre pas. **16:9 (étiré)** étire l’image 4:3.

## En cas de problème

Avant le match suivant, utilisez **Jouer hors ligne → Signaler un problème...** sur les deux PC.
Indiquez les versions, ID de compilation, processeurs, combattants, terrain, manche et dernière action observée
en précisant si l’erreur suit un changement de combattant ou une revanche.
Relisez les rapports avant de les partager. Gardez privés l’ISO, les fichiers du jeu, les copies de mémoire
et les sauvegardes. [Dépannage](TROUBLESHOOTING.md).
