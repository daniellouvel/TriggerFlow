# Notice utilisateur — TriggerFlow

Cette notice explique comment alimenter et configurer la carte TriggerFlow, utiliser l'éditeur sur l'ordinateur, piloter la séquence depuis un téléphone, et construire un programme bloc par bloc.

Elle est rédigée chapitre par chapitre. Chaque chapitre contient son texte, ses schémas et des captures d'écran de l'éditeur ou de la page web.

> **État : à jour du 2026-12-06** avec l'éditeur 0.2.30 (et ses ajouts non publiés : mode tir, pastilles de plan, avertissement d'événements perdus) et le firmware 0.3.14. Les points marqués **[À CONFIRMER]** restent à vérifier sur la carte. Le PDF est généré à partir de ces fichiers : il faut le régénérer après toute modification.

## Sommaire

| N° | Chapitre | État |
|---|---|---|
| 1 | [Mise en route](01-mise-en-route.md) — alimentation, réseau Wi-Fi de la carte, ouverture de l'éditeur | **Validé** |
| 2 | [Fonctions de l'éditeur](02-fonctions-editeur.md) — Connecter, Envoyer, Démarrer, Arrêter, journal, chronogramme, carnet de séance, mise à jour du firmware | **Validé** |
| 3 | [Configuration](03-configuration.md) — Wi-Fi de la carte, prises connectées, affichage, blocs affichés, valeurs par défaut | **Validé** |
| 4 | [Blocs de contrôle](04-blocs-controle.md) — Départ, Fin, Boucle, Variable, Comparer, Logique, Non, Convergence | **Validé** |
| 5 | [Blocs temporels](05-blocs-temporels.md) — Délai, Délai calculé | **Validé** |
| 6 | [Blocs d'entrée](06-blocs-entree.md) — Entrée, Chronomètre | **Validé** |
| 7 | [Blocs de sortie](07-blocs-sortie.md) — Sortie numérique, Sortie impulsion, PWM | **Validé** |
| 8 | [Blocs spécialisés](08-blocs-specialises.md) — Vanne, Déclencheur flash, Déclencheur caméra, Prise connectée, bibliothèques Flashs et Électrovannes | **Validé** |
| 9 | [Exemples de programmes](09-exemples.md) — les trois exemples de l'éditeur, premier programme à construire | **Validé** |
| — | [Dépannage et glossaire](10-depannage-glossaire.md) | **Validé** |

## Sources

Les textes sont vérifiés contre le comportement réel de l'éditeur (`pc-editor/`) et du firmware (`firmware/`, version 0.3.14). Le catalogue des blocs est dans `pc-editor/src/model/blocks.ts` et dans `docs/11-reference-blocs.md`.

## Conventions

- **[À CONFIRMER]** marque une information qui ne peut pas être vérifiée dans le code et qui doit être contrôlée sur la carte finale.
- **[À FAIRE]** marque une capture ou un schéma qui manque encore.
- Les noms des boutons et des menus sont écrits exactement comme ils apparaissent à l'écran.

## Images

Dossier `img/`, par chapitre.

**Chapitre 1**

- `ch1-schema-mise-en-route.svg` — schéma de la mise en route.
- `editeur-vue-generale.png` — l'éditeur au premier lancement.
- `editeur-menu-configuration.png` — le menu Configuration.
- `editeur-wifi-carte.png` — la fenêtre Wi-Fi de la carte (carte non connectée).
- `page-web-telephone-apercu.png` — la page web à largeur de téléphone, carte non connectée.

**Chapitre 2**

- `ch2-schema-cycle-sequence.svg` — cycle d'une séquence (connexion, envoi, démarrage, pause, arrêt).
- `ch2-illustration-chronogramme.svg` — illustration (données fictives) de la lecture d'un chronogramme. Ce n'est pas une capture.
- `editeur-exemple-declencheur-flash.png` — l'exemple « déclencheur et flash » chargé dans l'éditeur.
- `editeur-panneau-journal.png` — le panneau du journal (commandes), zoom.
- `editeur-panneau-chronogramme-vide.png` — le chronogramme avant la première séquence, zoom.
- `editeur-carnet-vide.png` — le carnet de séance au premier lancement.
- `editeur-firmware-sans-connexion.png` — message affiché si l'on lance la mise à jour sans carte.

**Chapitre 3**

- `editeur-affichage.png` — fenêtre Affichage (mini-carte).
- `editeur-blocs-affiches.png` — fenêtre Blocs affichés.
- `editeur-valeurs-par-defaut.png` — fenêtre Valeurs par défaut des blocs.
- `editeur-prises-connectees.png` — fenêtre Prises connectées, avec une prise d'exemple saisie à la main.

**Chapitre 4**

- `ch4-schema-controle.svg` — schémas de principe : boucle, condition, formule (pas une capture).
- `editeur-chaine-boucle.png`, `editeur-chaine-comparer.png`, `editeur-chaine-logique.png` — chaînes reliées dans l'éditeur (Départ, puis le bloc, puis Fin).

**Chapitre 5**

- `editeur-chaine-delai.png` — un Délai relié entre Départ et Fin.
- `editeur-chaine-delai-calcule.png` — la chaîne Entrée, Chronomètre, Délai calculé, reliée à Fin.
- `ch5-schema-delai-calcule.svg` — principe : cellules, cible, chronomètre, délai calculé, flash (pas une capture).

**Chapitre 6**

- `editeur-bloc-entree.png` — un bloc Entrée posé, réglage Automatique.
- `editeur-bloc-entree-manuel.png` — un bloc Entrée posé, réglage Manuel (gain, seuil, tirage au +).
- `editeur-bloc-chronometre.png` — un bloc Chronomètre posé et sélectionné.

**Chapitre 6 (chaîne)**

- `editeur-chaine-entree.png` — une Entrée reliée au départ.
- `editeur-chaine-chronometre.png` — un Chronomètre relié entre l'Entrée et le Délai calculé.

Les captures `editeur-bloc-*.png` (blocs posés sans fils) sont conservées mais ne sont plus utilisées dans les chapitres.

**Chapitre 7**

- `editeur-chaine-sortie-numerique.png` — chaîne Départ, Sortie numérique, Sortie impulsion, PWM, Fin ; Sortie numérique sélectionnée.
- `editeur-chaine-sortie-impulsion.png` — la même chaîne, Sortie impulsion sélectionnée.
- `editeur-chaine-pwm.png` — la même chaîne, PWM sélectionné.
- `editeur-chaine-sortie-impulsion-mode.png` — Sortie numérique en mode Impulsion (durée et attente visibles).

**Chapitre 8**

- `editeur-chaine-vanne.png` — chaîne Départ, Vanne, Déclencheur flash, Déclencheur caméra, Fin ; Vanne sélectionnée.
- `editeur-chaine-flash.png` — la même chaîne, Déclencheur flash sélectionné (panneau Flash et retard).
- `editeur-chaine-camera.png` — la même chaîne, Déclencheur caméra sélectionné.
- `editeur-chaine-prise.png` — Prise connectée entre Départ et Fin, sans prise définie.
- `editeur-bibliotheque-flashs.png` — fenêtre Flashs, état initial.
- `editeur-bibliotheque-electrovannes.png` — fenêtre Électrovannes, état initial.

**Chapitre 9**

- `editeur-exemple-vanne-temps-reponse.png` — exemple « vanne avec temps de réponse ».
- `editeur-exemple-deux-vannes.png` — exemple « deux vannes synchronisées ».
- `editeur-exemple-declencheur-flash-complet.png` — exemple « déclencheur et flash ».

**Mise à jour (éditeur 0.2.29, firmware 0.3.1)** — captures prises avant le mode tir, les pastilles de plan et les types de servo ; ces écrans n'ont pas de capture, ils sont décrits par le texte

- `v2-vue-generale.png` — l'éditeur avec la nouvelle disposition (zone du bas, colonne de droite).
- `v2-menu-configuration.png` — le menu Configuration, avec « Éditeur… ».
- `v2-editeur-reglages.png` — la fenêtre Éditeur.
- `v2-zone-basse-journal.png`, `v2-zone-basse-chronogramme.png` — la zone du bas.
- `v2-mode-manuel.png` — le moniteur d'E/S, interrupteur Mode manuel grisé sans carte.
- `v2-valeurs-par-defaut.png`, `v2-bibliotheque-flashs.png`, `v2-bibliotheque-electrovannes.png` — fenêtres mises à jour.
- `v2-barre-outils.png` — barre d'outils en icônes.
