# Tekken Tag Rollback · Confidentialité

Même les matchs en invité laissent des traces. Choisis un pseudo que tu acceptes de rendre public.
Cette page décrit les réglages par défaut de la bêta. Le responsable du lobby contrôle sa configuration,
ses sauvegardes et ses journaux.

## Qui voit quoi ?

- Les autres joueurs voient ton pseudo, ta présence et les informations publiques de ton profil,
  comme le rang, les combattants et les résultats récents. Le chat du lobby, les inscriptions aux tournois,
  les tableaux et les scores peuvent être publics.
- Le lobby reçoit ton adresse réseau, le jeu, la compilation, tes données de connexion, les demandes de match,
  les résultats et les mesures de connexion. Le client peut lui transmettre les adresses et ports du réseau local.
- Ton adversaire peut connaître ton IP publique et ton port dès la tentative de connexion, même si le match passe
  ensuite par un relais. Sur le même réseau, il peut aussi recevoir des adresses locales.
  Le relais voit le trafic qu’il transmet.
- Ton PC exécute le jeu et échange des commandes et des sommes de contrôle. Aucun envoi de l’ISO, du code du jeu
  ou de la sauvegarde hors ligne n’est nécessaire.

Pour un compte, préfère un lobby de confiance avec certificat TLS vérifié. Arrête-toi si ce certificat change
sans explication. Les connexions en clair sont possibles. Le chiffrement TLS du lobby ne chiffre pas de bout en bout
les messages privés ou les paquets de jeu. Le serveur peut lire les échanges et traite ton mot de passe à la connexion.
Utilise un mot de passe unique.

## Données que le lobby peut conserver

| Rubrique | Données |
|---|---|
| Compte | Pseudo et identifiant, dates de création, de dernière connexion et de changement de mot de passe, empreinte salée du mot de passe (scrypt), empreintes des jetons et des codes de récupération, dates d’utilisation ou d’expiration. |
| Profil | Classement, résultats cumulés, badges, amis et invitations, blocages et mises en sourdine. |
| Matchs, y compris en invité | Pseudos et identifiants disponibles, heures, compilation, mode, combattants, terrain, score, vainqueur, trajet réseau, ping, délai, ralentissements, variations du classement, déconnexions et litiges. Les rapports peuvent inclure le nombre d’images, des sommes de contrôle et des données de performance. |
| Tournois | Organisateurs, participants, règles, rencontres, progression et résultats. |
| Sécurité et modération | Heures de connexion, pseudo, compilation, IP, limites de fréquence, compteurs de filtrage, mises en sourdine, exclusions de compte ou de réseau et motifs. |

Si la connexion partagée est active, le service d’identité utilisé par T5DR Online peut aussi conserver tes données
de connexion, de récupération et d’exclusion. Un nouveau mot de passe peut s’appliquer à plusieurs jeux.
Le classement, l’historique, les amitiés, les blocages et les préférences de chat restent propres à ce lobby.

Le lobby filtre et relaie les messages sans conserver normalement de transcription du chat dans sa base.
Le destinataire peut signaler jusqu’à cinq lignes privées à la fois. Le serveur conserve alors les lignes sélectionnées,
les pseudos, le compte à l’origine du signalement si disponible, l’heure et le motif. D’autres joueurs peuvent
aussi enregistrer ce qu’ils voient.

## Sur ton PC

`online.json` conserve tes préférences, notamment le serveur, le pseudo et les combattants.
**Se souvenir de moi** y ajoute un jeton qui permet de se connecter à ta place. Garde ce fichier privé.
Sur un PC partagé, laisse cette case décochée. Pour oublier un compte, choisis **Se déconnecter** et confirme
la suppression locale. Fermer le lanceur peut conserver le jeton. La déconnexion n’efface ni le compte ni les matchs.

Dans **Signaler un problème...**, choisis les journaux et utilise **Enregistrer le rapport** pour examiner le ZIP.
Si tu l’envoies, le serveur de rapports reçoit l’archive, ton commentaire, tes coordonnées éventuelles, la langue,
les versions de Windows, du lanceur et du jeu, l’ID de compilation et les journaux sélectionnés.
Vérifie l’absence de mots de passe, codes de récupération, jetons, chemins personnels et échanges privés.
Le serveur conserve aussi l’heure, la liste des fichiers, la taille et la somme de contrôle. Son responsable
peut activer le transfert vers Discord, y compris du ZIP si sa taille le permet.

Deux connexions démarrent sans autre clic. Avec **Se souvenir de moi**, ouvrir **Jouer en ligne** te connecte au lobby.
Ouvrir **Signaler un problème...** demande au serveur s’il accepte les rapports. Le rapport lui-même ne part que
lorsque tu cliques sur **Envoyer au développeur**.

Le bouton **Rechercher des mises à jour** transmet à GitHub les données de connexion habituelles,
dont ton IP. L’intégration Discord peut partager l’activité du lobby ou du match avec l’application locale.

## Durées de conservation

Par défaut, une connexion mémorisée expire après 30 jours d’inactivité et une demande d’amitié sans réponse
après 14 jours. La modération peut conserver jusqu’à 1 000 signalements de messages privés pendant 30 jours.
Le nettoyage des rapports de problème est réglé sur 120 jours et 2 Gio au total, en supprimant les plus anciens
en premier. Il s’effectue périodiquement ou à l’arrivée de nouveaux rapports. Ces réglages peuvent changer.

Aucun délai unique ne couvre les comptes, historiques, tournois, journaux, sauvegardes et copies transférées.
Pour connaître les durées applicables ou demander l’accès, la correction ou la suppression d’une donnée,
contacte le responsable du lobby. Fournis le minimum nécessaire, par exemple l’heure du match ou l’ID du rapport.

[Jeu en ligne](ONLINE.md) · [Dépannage](TROUBLESHOOTING.md)
