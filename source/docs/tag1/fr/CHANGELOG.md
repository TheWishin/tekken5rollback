# Tekken Tag Rollback · Historique des versions

## 0.1.0-beta.2

Une petite mise à jour. Le jeu lui-même n’a pas changé.

- Le lanceur s’ouvre maintenant avec **Start Tekken Tag Rollback.cmd**, un court fichier texte que tout le monde peut lire. Le programme de démarrage `Tekken Tag Rollback.exe` n’existe plus. L’antivirus de Microsoft le signalait à tort comme une menace et pouvait le bloquer.
- **Cartes graphiques AMD :** le jeu pouvait se fermer au premier combat à cause d’un défaut du pilote AMD pour Windows. Le lanceur l’évite maintenant.
- Avec 0.1.0-beta.1 et 0.1.0-beta.2, vous pouvez toujours vous affronter en ligne.
- **Si tu as 0.1.0-beta.1 :** son bouton de mise à jour ne peut pas installer cette version et la dit endommagée ou non authentique, simplement parce qu’il attend le programme de démarrage supprimé. Télécharge le ZIP une fois et extrais-le dans un nouveau dossier. Pour garder tes sauvegardes et réglages, copies-y le dossier `save` et le fichier `launcher\settings.json` de l’ancien dossier. Compile ensuite le jeu à nouveau. Dans OpenRecomp-FGC et RecompLauncher, la mise à jour fonctionne comme d’habitude.

## 0.1.0-beta.1

Première bêta publique pour Windows x64.

- Compilation locale à partir de l’ISO de ton disque original **Tekken Tag Tournament USA (SLUS-20001 v2.00)**.
  Garde l’image sur ton PC pour jouer.
- Jeu hors ligne au clavier ou à la manette, réglages de l’image et du son, carte mémoire locale.
- Essai de matchs en ligne via le lobby. Chaque joueur contrôle une équipe de deux combattants.
  Les deux PC comparent les versions et contrôlent la synchronisation. Les matchs utilisent
  le rollback : le jeu affiche ta touche tout de suite et corrige l’image si l’adversaire a fait autre chose.
  L’input delay peut être choisi dans les paramètres.
- Création d’un rapport local dans le lanceur en cas de problème de compilation ou de match.

Avant de jouer, consulte le [guide de démarrage](QUICKSTART.md) et les [problèmes connus](KNOWN_ISSUES.md).
