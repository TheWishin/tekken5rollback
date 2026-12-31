# Tekken 5 Rollback · Historique des versions

## 0.1.0-beta.5

Microsoft Defender ne prend plus les programmes de compilation pour un cheval de Troie, et les matchs en ligne sont plus fluides.

- **Fausse alerte de virus :** Microsoft Defender prenait de petits programmes du paquet pour un cheval de Troie, par simple supposition (`Wacatac…!ml`) : `eerecomp.exe` et `vurecomp.exe`, qui traduisent le jeu sur ton PC. Ils étaient inoffensifs, mais n'indiquaient à Windows ni nom ni version. Maintenant, chacun de nos programmes dit ce qu'il est et ce qu'il fait, et nous vérifions chacun séparément avant une publication.
- **Matchs en ligne plus fluides :** après une correction, le jeu ne dessine plus une image entière en trop. Dans notre match de test à 100 ms de ping, il y a eu environ un cinquième d'images en retard en moins.
- **Il faut 0.1.0-beta.5 aux deux joueurs** pour un match en ligne. Après la mise à jour, compile le jeu encore une fois : **COMPILER LE JEU**. Les sauvegardes et les réglages restent.

## 0.1.0-beta.4

Tekken, Tekken 2 et Tekken 3 se jouent en ligne, Jinpachi arrive et les PC lents ont moins de travail.

- **Tekken, Tekken 2 et Tekken 3 en ligne :** les anciens jeux d'Arcade History fonctionnent maintenant entre deux PC, avec rollback. Pour un défi ou un salon, les deux joueurs choisissent le même jeu dans la liste des stages, par exemple **Tekken 3 (Arcade History)**. Dans le jeu, START fait entrer et chacun y choisit son combattant. Pour quitter, les deux maintiennent START et appuient sur SELECT. Cela ne compte ni comme victoire ni comme défaite. Si un seul l'a choisi, le match est normal. Par un serveur relais, la session se termine au bout de 20 minutes.
- **Jinpachi Mishima** est jouable. En Practice et en VS Battle, il est sur l'image de Heihachi : Rond choisit le vieil homme, Triangle le démon. En ligne, il est dans la liste du launcher pour les matchs amicaux. Les matchs classés ne l'autorisent pas.
- **Eddy Gordo** est sur l'image de Christie : Triangle ou Rond.
- **Plus de costumes en ligne :** Jin, Law, Anna, Xiaoyu, Yoshimitsu, Lee, Asuka, Raven, Bruce et Ganryu ont maintenant leurs costumes supplémentaires dans la liste du launcher aussi.
- **Arcade History :** les fines lignes dans les images et les textes de Tekken, Tekken 2 et Tekken 3 aux résolutions élevées ont disparu.
- **Moins de travail pour les PC lents :** pendant que les anciens jeux attendent l'image suivante, ils n'occupent plus le processeur. Tekken et Tekken 2 demandent environ un tiers du temps d'avant, Tekken 3 environ 60 %.
- **Cartes graphiques faibles et anciennes :** avec **Résolution interne → Auto**, le jeu essaie maintenant ta carte pendant une demi-seconde avant de démarrer et prend la plus grande image qu'elle peut dessiner 60 fois par seconde. Sur les cartes AMD, **Moteur de rendu → Auto** utilise Direct3D 11, bien plus rapide sur ces cartes. Dans notre test, un combat sur la petite puce graphique d'un processeur Ryzen est passé de 14 à 60 images par seconde, avec une image plus petite. Un combat envoie aussi à la carte environ cinq fois moins d'ordres de dessin.
- **Linux :** `play-on-linux.sh` se lance toujours après une mise à jour par le launcher.
- **Il faut 0.1.0-beta.4 aux deux joueurs** pour un match en ligne. Après la mise à jour, compile le jeu encore une fois : **COMPILER LE JEU**. Les sauvegardes et les réglages restent.

## 0.1.0-beta.3

Les combats montrent davantage, les PC lents sont mieux aidés et plusieurs défauts ont disparu.

- Une copie BIN/CUE convient aussi : choisissez le fichier `.cue` ou `.bin` et le launcher crée l’ISO lui-même.
- **Linux et Steam Deck (nouveau) :** le paquet démarre maintenant aussi sous Linux avec `play-on-linux.sh`. En ligne, tu peux jouer contre des joueurs Windows. Nous l’avons testé sur un Ubuntu sans vraie carte graphique ; dis-nous comment ça se passe chez toi : [Linux et Steam Deck](LINUX.md).
- **Il faut 0.1.0-beta.3 aux deux joueurs** pour un match en ligne. Après la mise à jour, compile le jeu encore une fois : **COMPILER LE JEU**. Les sauvegardes et les réglages restent.
- **16:9 (vue élargie)** montre maintenant davantage l’arène des deux côtés pendant le combat. Dans 0.1.0-beta.1, le 16:9 étirait seulement l’image ; ce choix existe toujours sous le nom **16:9 (étiré)**. **F9** passe de 4:3 à 16:9 dans le jeu. Le 4:3 reste le réglage de départ.
- Pour les PC lents, la résolution interne propose deux nouveaux choix dans **Paramètres** : **Basse** et **Minimale**. La FAQ indique un PC minimal et un PC recommandé.
- **Arcade History :** Tekken 3 tourne à pleine vitesse. Avant, il n’atteignait que quelques images par seconde.
- Le lanceur s’ouvre maintenant avec **Start Tekken 5 Rollback.cmd**, un court fichier texte que tout le monde peut lire. Le programme de démarrage `Tekken 5 Rollback.exe` n’existe plus. L’antivirus de Microsoft le signalait à tort comme une menace et pouvait le bloquer.
- **Cartes graphiques AMD :** le défaut du premier combat est maintenant corrigé dans le jeu lui-même.
- Le jeu te prévient maintenant quand il est déjà ouvert et quand un fichier de carte mémoire endommagé a été mis de côté.
- **Si tu as 0.1.0-beta.1 :** son bouton de mise à jour ne peut pas installer cette version et la dit endommagée ou non authentique, simplement parce qu’il attend le programme de démarrage supprimé. Télécharge le ZIP une fois et extrais-le dans un nouveau dossier. Pour garder tes sauvegardes et réglages, copies-y le dossier `save` et le fichier `launcher\settings.json` de l’ancien dossier. Compile ensuite le jeu à nouveau. Dans OpenRecomp-FGC et RecompLauncher, la mise à jour fonctionne comme d’habitude.
- **Launcher :** sur certains PC, il se fermait tout seul quand une manette était branchée et que tu ouvrais la page en ligne. Une ancienne partie de Windows plantait ; le launcher ne l’utilise plus.

## 0.1.0-beta.2

Une petite mise à jour. Le jeu lui-même n’a pas changé.

- **Cartes graphiques AMD :** le jeu pouvait se fermer au premier combat à cause d’un défaut du pilote AMD pour Windows. Le lanceur l’évite maintenant.
- Avec 0.1.0-beta.1 et 0.1.0-beta.2, vous pouvez toujours vous affronter en ligne.

## 0.1.0-beta.1

Première bêta publique pour Windows x64.

- Compilation locale à partir de l’ISO de ton disque original **Tekken 5 USA (SLUS-21059 v1.00)**.
  Garde l’image sur ton PC pour jouer.
- Jeu hors ligne au clavier ou à la manette, réglages de l’image et du son, carte mémoire locale.
- Essai de matchs en ligne via le lobby. Chaque joueur choisit un combattant.
  Les deux PC comparent les versions et contrôlent la synchronisation. Les matchs utilisent
  le rollback : le jeu affiche ta touche tout de suite et corrige l’image si l’adversaire a fait autre chose.
  L’input delay peut être choisi dans les paramètres.
- Création d’un rapport local dans le lanceur en cas de problème de compilation ou de match.

Avant de jouer, consulte le [guide de démarrage](QUICKSTART.md) et les [problèmes connus](KNOWN_ISSUES.md).
