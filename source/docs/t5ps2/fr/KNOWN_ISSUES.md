# Tekken 5 Rollback · Problèmes connus de la version 0.1.0-beta.2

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

De courts essais hors ligne ont atteint des combats dans Story Battle, Arcade Battle, Time Attack, VS Battle,
Survival et Practice. Les parties complètes, les fins et les jeux bonus restent à vérifier.
L’accès aux menus de Devil Within et d’Arcade History ne garantit pas le fonctionnement de leur contenu.

Aucune configuration minimale n’a été confirmée pour des combats fluides. Si le jeu ralentit hors ligne,
essaie la résolution native dans **Paramètres**.

**16:9** étire l’image 4:3. Cette bêta n’a pas encore de vrai format large.

## En cas de problème

Avant le match suivant, utilisez **Jouer hors ligne → Signaler un problème...** sur les deux PC.
Indiquez les versions, ID de compilation, processeurs, combattants, terrain, manche et dernière action observée
sur chaque écran.
Relisez les rapports avant de les partager. Gardez privés l’ISO, les fichiers du jeu, les copies de mémoire
et les sauvegardes. [Dépannage](TROUBLESHOOTING.md).
