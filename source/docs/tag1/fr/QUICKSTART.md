# Tekken Tag Rollback · Premier match

**Bêta 0.1.0-beta.4 · Windows x64** · [Dépannage](TROUBLESHOOTING.md)

Chaque joueur suit ces étapes sur son PC avec une image de son propre disque original
**Tekken Tag Tournament USA (SLUS-20001 v2.00)** au format `.iso` non compressé.
Utilise une image de données de 2 048 octets par secteur. Renommer une piste brute ne suffit pas.

Une copie BIN/CUE convient aussi : choisissez le fichier `.cue` ou `.bin` et le launcher crée l’ISO lui-même.

## 1. Ouvre le lanceur

1. Dans l’Explorateur de fichiers, fais un clic droit sur `TekkenTag-Rollback-v0.1.0-beta.4-Windows-x64.zip`
   et choisis **Extraire tout**. Utilise un nouveau dossier vide dans lequel tu peux écrire.
2. Dans le dossier extrait, double-clique sur **Start Tekken Tag Rollback.cmd**. Windows peut demander une confirmation, car le fichier vient d’Internet : choisis **Exécuter** ou **Informations complémentaires → Exécuter quand même**. Laisse tous les fichiers ensemble.
   Python et le compilateur sont déjà inclus.
3. Pour passer au français, va dans **Settings → Language** (**Paramètres → Langue**),
   choisis le français, puis ferme et rouvre le lanceur.

## 2. Prépare le jeu

1. Dans **Compiler**, clique sur **Parcourir…**, sélectionne ton ISO et vérifie le disque affiché.
2. Prévois au moins 1 Gio d’espace libre sur le lecteur du dossier extrait, plus de la place pour les sauvegardes
   et les journaux. Clique sur **COMPILER LE JEU**. Ton PC vérifie toute l’image et prépare le jeu localement.
3. Attends le message « Compilation terminée. Vous pouvez jouer. » Si la compilation s’interrompt,
   clique à nouveau sur **COMPILER LE JEU**. Garde l’ISO au même endroit, car le jeu continue à la lire.

## 3. Essaie les commandes

Dans **Jouer hors ligne → Régler les manettes…**, configure le joueur 1, même si tu joues à droite en ligne.
Clique sur **Enregistrer**, puis sur **JOUER HORS LIGNE** dans le lanceur.
Au clavier, la touche Entrée correspond à Start. Par défaut, les touches W, A, S et D servent à se déplacer.
Adapte-les à ton clavier si nécessaire. [Toutes les commandes](CONTROLS.md).
Ferme la fenêtre du jeu et laisse le lanceur ouvert.

## 4. Retrouve ton adversaire

1. Utilisez la même version sur les deux PC. Le lobby ne réunit que des versions identiques et vous prévient si l’un de vous doit mettre à jour.
2. Dans **Jouer en ligne → Serveur**, choisissez le même lobby de confiance.
   Si la liste est vide, utilisez les coordonnées du serveur fournies pour la bêta.
   Sans lobby actif, le jeu hors ligne reste disponible.
3. Choisissez des pseudos différents. Même en invité, le lobby peut conserver les résultats.
   [Consulte les règles de confidentialité](PRIVACY.md).
   Pour un match amical, choisis **Invité → Jouer en invité** si le serveur le permet.
   Sinon, utilise **Créer un compte** ou **Se connecter**.
4. Dans **Équipe**, choisis deux combattants différents ou laisse les deux sur **Aléatoire**. Tu contrôles toute ton équipe.
   Dans **Joueurs en ligne**, l’un de vous sélectionne l’autre et clique sur **Défier**.
   L’autre clique sur **Accepter**. Confirmez tous les deux si le jeu le demande.
   Pour affronter un adversaire au hasard, utilise **Quick Match**.
5. Le jeu s’ouvre automatiquement. Laissez les lanceurs ouverts. À la fin du match, comparez le vainqueur
   et le nombre de manches gagnées sur les deux PC. En cas de différence, arrêtez et [signalez le problème](TROUBLESHOOTING.md).

[Connexion et pare-feu](ONLINE.md) · [Limites de la bêta](KNOWN_ISSUES.md)
