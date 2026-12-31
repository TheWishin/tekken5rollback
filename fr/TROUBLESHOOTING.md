# Tekken 5 Rollback · Dépannage

[Premier match](QUICKSTART.md) · [Messages d’erreur détaillés en anglais](../TROUBLESHOOTING.md)

## Le lanceur ne s’ouvre pas ou un fichier manque

Ferme les autres instances du lanceur. Extrais tout le ZIP Windows x64 dans un nouveau dossier
où tu peux écrire, puis lance **Start Tekken 5 Rollback.cmd** depuis ce dossier.
Si un fichier a disparu, consulte l’historique de protection de Sécurité Windows.
Laisse la protection activée et vérifie l’origine de l’archive avant d’autoriser un fichier bloqué.

## L’ISO est refusée ou introuvable

Dans **Compiler → Parcourir…**, choisis l’image de ton disque original **Tekken 5 USA (SLUS-21059 v1.00)**.
Sa taille exacte est de **4 483 547 136 octets**. Vérifie la région et la version du disque.
Le premier contrôle peut réussir même si la vérification complète détecte des données modifiées ou endommagées.
[Compare l’empreinte SHA-256 indiquée dans la FAQ](FAQ.md).
Au besoin, recrée l’image à partir de ton disque. Garde-la accessible pendant le jeu.

Une copie BIN/CUE convient aussi : choisissez le fichier `.cue` ou `.bin` et le launcher crée l’ISO lui-même.

## La compilation s’arrête ou il manque de la place

Libère au moins 1 Gio sur le lecteur d’installation et garde une marge. Ferme le jeu, attends la fin
de toute autre compilation et relance **COMPILER LE JEU** dans le même dossier.
Si le problème persiste, clique sur **Ouvrir le journal de compilation**.
Cherche la première erreur avant `BUILD FAILED` dans `logs/build_game.log`.

## Écran noir, jeu lent ou blocage

Un match peut mettre jusqu’à une minute à charger. La fenêtre l’indique : laisse-la ouverte, sinon
le match compte comme abandonné. Ce n’est une panne que si elle reste noire après une minute.

Dans ce cas, ferme le jeu. Dans **Paramètres**, désactive **Plein écran** et règle **Moteur de rendu** sur **Auto**.
Si nécessaire, essaie **Direct3D 11** si cette option est disponible. Reviens à la résolution native
et teste le jeu hors ligne. Si le jeu s’arrête encore, consulte `logs/launcher/last_run.log` avant de le relancer.

## La manette ne répond pas

Branche-la avant d’ouvrir le lanceur. Dans **Jouer hors ligne → Régler les manettes…**,
vérifie les commandes du joueur 1 avec **Tester**. Appuie sur Échap pour quitter le test,
puis clique sur **Enregistrer**. En ligne, chacun utilise les commandes du joueur 1 sur son PC.
Essaie le clavier pour savoir si le problème vient de la manette.

## Impossible de se retrouver ou de finir le match

- **Compilations différentes** — Comparez la version et l’ID dans **Paramètres → Dossiers**.
  Utilisez la même version de Tekken 5 Rollback et recompilez sur chaque PC. Ne partagez jamais `game.dll`.
- **Liste vide ou connexion refusée** — Vérifiez que le lobby fonctionne. Choisissez le même serveur
  de confiance et des pseudos différents. Si les invités sont désactivés, utilisez un compte.
- **Le chat fonctionne mais le match expire** — Fermez le jeu hors ligne. Autorisez le lanceur et le jeu
  sur votre réseau de confiance sans désactiver le pare-feu. [Ports et relais](ONLINE.md).
- **Désynchronisation ou scores différents** — Arrêtez la série et vérifiez la version et l’ID de compilation.
  Notez la manche, les combattants, le terrain et ce que chacun a vu. Même avec des versions identiques,
  il peut s’agir d’un problème de la bêta.

## Messages de la fenêtre du jeu

- Impossible d’ouvrir la fenêtre du jeu. Dans le lanceur, changez de moteur de rendu ou désactivez le plein écran.
- Impossible de démarrer le jeu. Vérifiez l’image disque dans le lanceur et recompilez le jeu.
- Impossible de lancer le combat. Vérifiez les paramètres du combat et réessayez.
- Le jeu ne répond plus. Redémarrez-le depuis le lanceur.
- Impossible d’enregistrer votre progression. Vérifiez l’espace libre et les droits d’écriture du dossier « save ».
- Le jeu est déjà lancé. Fermez sa fenêtre avant de le relancer.
- Les paramètres de démarrage sont incorrects. Vérifiez-les dans le lanceur et réessayez.
- StarBlade d’Arcade History ne fonctionne pas encore dans cette version. Vos sauvegardes sont intactes. Relancez le jeu depuis le lanceur.
- Le fichier de votre carte mémoire était endommagé. Le jeu utilise la dernière copie ; le fichier endommagé reste dans le dossier « save ».
- Le fichier de votre carte mémoire était endommagé et il n’y avait pas de copie. Le jeu démarre avec une carte vide ; le fichier endommagé reste dans le dossier « save ».

## Signaler un problème sans exposer tes données

Dans **Jouer hors ligne**, commence par **Vérifier mon problème...**. Dans **Signaler un problème...**,
choisis **Enregistrer le rapport** et relis le contenu avant tout envoi.
Précise la version, l’ID de compilation, le message exact, les étapes et le mode de jeu, en ligne ou hors ligne.
Retire les noms, chemins privés, données réseau, mots de passe, jetons de connexion et codes de récupération.
Ne joins jamais l’ISO, le dossier `game/`, tes sauvegardes ou tes fichiers de connexion.

[Problèmes connus](KNOWN_ISSUES.md) · [Confidentialité](PRIVACY.md)

Linux et Steam Deck : voir [LINUX.md](LINUX.md).
