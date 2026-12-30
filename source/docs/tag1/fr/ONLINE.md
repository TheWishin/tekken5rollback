# Tekken Tag Rollback · Jouer en ligne

Chacun prépare le jeu sur son PC à partir de son disque. Testez **Jouer hors ligne**, puis fermez les fenêtres de jeu
en laissant les lanceurs ouverts. Comparez la version et l’ID de compilation dans **Paramètres → Dossiers**.
[Guide de démarrage](QUICKSTART.md).

## Affronter un ami

1. Ouvrez **Jouer en ligne**. Le lobby public de la bêta, **Tekken Tag Rollback**, est déjà choisi dans **Serveur**. S’il ne répond pas, réessayez plus tard. Le jeu hors ligne reste toujours possible.
   Si seul ton propre PC apparaît, il te faut les informations du serveur de la bêta. Sans lobby actif, pas de match public.
2. Dans **Nom**, choisissez des pseudos différents. Pour un match amical, essayez **Invité → Jouer en invité**.
   Sinon, utilisez **Créer un compte** et saisissez deux fois le mot de passe. Conservez les codes de récupération en lieu sûr.
   Pour un compte existant, utilisez **Se connecter**. Consulte la page [Confidentialité](PRIVACY.md).
3. Dans **Équipe**, choisis deux combattants différents ou laisse les deux sur **Aléatoire**. Chacun contrôle son équipe.
   Commence avec **Paramètres → Input delay en ligne → Auto**.
4. Dans **Joueurs en ligne**, l’un de vous sélectionne l’autre et clique sur **Défier**.
   L’autre clique sur **Accepter**. Répondez à toute nouvelle demande de confirmation avant la fin du compte à rebours.
   Il est inutile de vous ajouter comme amis.
5. Attendez le démarrage automatique du jeu. Le chargement peut prendre jusqu’à une minute ; ne fermez pas la fenêtre. Laissez le lanceur ouvert. Jouez jusqu’au bout et comparez le vainqueur
   et le nombre de manches gagnées. Si **Rematch** apparaît, choisissez-le tous les deux
   avant la fin du temps indiqué. La fenêtre du jeu se rouvre toute seule.
   Fermer le jeu en plein combat peut compter comme un abandon.

**Quick Match** cherche un adversaire disponible. Acceptez tous les deux à temps. **Match Ranked** demande un compte
et un serveur qui autorise les matchs classés. Une série classée peut imposer les mêmes combattants jusqu’à la fin.
Un résultat contesté ou non vérifié peut être annulé.

## Pendant le combat

Le lobby associe deux versions compatibles et indique le combat à lancer. Chaque PC utilise une carte mémoire
distincte pour la session en ligne. Les PC contrôlent l’état initial du jeu, échangent les commandes et comparent
régulièrement des sommes de contrôle. Un écart peut interrompre le match. La synchronisation
sur tous les processeurs reste à vérifier.

Les matchs utilisent le **rollback** : le jeu affiche ta touche tout de suite et corrige l’image si l’adversaire a fait
autre chose. Un délai de 1 ou 2 frames reste, pour qu’il faille moins de corrections ; sur un PC plus lent, le jeu va
jusqu’à 4. La page du match montre le netcode et le délai que le jeu utilise vraiment. Tekken Tag demande pour cela un PC plus puissant que Tekken 5.

Dans **Paramètres → Netcode en ligne**, tu peux choisir **Input delay**. Le jeu attend alors les deux joueurs : tes
touches agissent plus tard et une commande en retard peut arrêter le combat un instant. Le PC a moins de travail.
Si l’un des deux a choisi l’input delay, les deux jouent avec. Un changement compte dès le match suivant.

## Pare-feu et relais

Les ports de destination par défaut du lobby sont configurables par son responsable.

| Protocole | Port | Usage |
|---|---|---|
| TCP | 7811 | Connexion, chat, recherche de match et résultats |
| UDP | 7811 | Tests de connexion, ping et relais du lobby |
| UDP | 7812 | Deuxième test du comportement du routeur |

Autorise le lanceur, son interpréteur Python et `ps2play.exe` sur ton réseau de confiance. Garde le pare-feu actif.
La connexion au lobby peut fonctionner même si le réseau bloque l’UDP.

Les PC tentent une liaison directe en UDP sur des ports choisis automatiquement. Le trafic vers le port de l’adversaire
et les réponses doivent passer. En général, laisse la redirection de ports telle quelle. Ne place pas ton PC en DMZ.
Si la liaison directe échoue, un relais disponible peut transmettre les paquets. Un relais régional peut utiliser
un autre serveur et un autre port. Il nécessite toujours l’UDP, peut ajouter du délai et ne masque pas forcément
ton adresse à l’adversaire.

Si le match bloque, essaie un câble Ethernet, suspends les gros transferts ou teste un autre réseau de confiance.
Sur un réseau administré, vérifie que l’UDP est autorisé. Si la vérification du certificat échoue, confirme le serveur
auprès de son responsable avant de saisir un mot de passe. Note l’heure et le message sur chaque PC.
[Dépannage](TROUBLESHOOTING.md).
