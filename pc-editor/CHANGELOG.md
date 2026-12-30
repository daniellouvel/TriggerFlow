# Changelog — éditeur TriggerFlow

Version affichée dans le menu Aide (À propos) : `version` de `package.json`, injectée au build (`__APP_VERSION__`).
Règle : la version éditeur évolue indépendamment de la version firmware (`firmware/protocol/include/tf_version.h`) ; chacune monte quand son composant change. Le versionnement commence à 0.2.0 ; l'historique antérieur est dans `git log`.

## Non publié

### Ajouté
- Bloc Départ : champ « Mode tir » (paramètre `shoot_mode`). En mode tir, la carte coupe son Wi-Fi pendant l'exécution (firmware 0.3.8 requis ; un firmware plus ancien ignore le champ).
- Bloc Départ, en mode tir : « Wi-Fi coupé au plus » (paramètre `shoot_max_min`, 5 minutes par défaut, 0 = sans limite). Passé ce délai, le Wi-Fi revient même si le programme tourne encore, pour que le téléphone puisse l'arrêter.
- Pastille « plan » sur chaque bloc du programme chargé sur la carte : « fixe » (date calculée à l'avance, avec son décalage en µs), « front » (attend une entrée) ou « moteur » (décidé à l'exécution). Elle vient de la commande `GET_PLAN` (firmware 0.3.12 requis ; sans réponse de la carte, aucune pastille). Lue après chaque envoi, téléchargement ou connexion. Vérifié : compilation, `npm run lint` et `npm test` (57 tests) ; **non vérifié à l'écran ni avec une carte**.
- Menu « Éditeur » : case « Afficher les pastilles « fixe / front / moteur » sur les blocs » (cochée par défaut, mémorisée dans le navigateur). Décochée, les pastilles ne s'affichent plus ; la carte est toujours interrogée (`GET_PLAN`).
- Boucle : avertissement si le nombre d'itérations n'est pas un entier de 0 à 65534 (limite du firmware 0.3.16).
- Message « une boucle tourne sans délai suffisant » quand la carte arrête une séquence pour cette raison (firmware 0.3.16).
- Journal et moniteur E/S : une vanne refusée par la limite de vannes de la carte (firmware 0.3.15) est annoncée en clair. La limite se règle sur la page du téléphone, pas dans l'éditeur.
- Information quand un programme en mode tir contient une prise connectée : ses commandes pendant le tir partent à la fin, avec quelques secondes de retard.

### Modifié
- Réglages Wi-Fi : le message après « Enregistrer sur la carte » dit de redémarrer la carte pour que le réseau apparaisse, et comment le faire.

### Corrigé
- Réponse en retard de la carte : après un délai dépassé, elle était donnée à la commande suivante. L'éditeur se recale maintenant avant d'envoyer la suite et jette la réponse en retard (tous firmwares).
- Prises connectées : l'éditeur attend jusqu'à 10 s la réponse d'une prise (3 s avant, moins que ce que la carte peut mettre). À la connexion pendant une séquence, une prise non testée n'est plus annoncée comme muette (firmware 0.3.16).

## 0.2.30 — 2026-11-18

### Ajouté
- Types de servo (menu « Types de servo… ») : plage d'impulsion et angle de chaque type ; deux types fournis (SG90, TD-8120MG).
- Bloc PWM : champ « Type de servo », qui borne le rapport cyclique à la plage du type choisi (à la sortie du champ et à l'envoi).
- La liste des types est enregistrée avec le programme (clé `servos`, ignorée par le firmware) et fusionnée à l'import sans écraser les types existants.

### Modifié
- Bloc PWM : fréquence par défaut 50 Hz (1000 Hz auparavant), rapport cyclique par défaut 7 %.

## 0.2.29 — 2026-11-15

### Ajouté
- Moniteur E/S : tableau unique des entrées et sorties, avec leur état. Rafraîchissement réglable dans Éditeur (jamais, 1 s, 2 s), suspendu pendant une séquence par défaut.
- Moniteur E/S : les prises du programme s'allument ou s'éteignent à la main en mode manuel (commande `SET_PLUG`, firmware 0.3.1 requis).
- Palette et canevas : une icône devant le nom de chaque bloc.
- Barre d'outils : icônes ou libellés au choix (Éditeur). Prise de connexion en icône.
- Thème clair, sombre ou automatique (Éditeur), et bouton de bascule dans la barre.
- Configuration de l'éditeur regroupée dans « Éditeur… » (onglet du bas, thème, barre, mini-carte, E/S).

### Modifié
- Impulsion par défaut par flash, et tableau de la bibliothèque des flashs.
- Valeurs par défaut des blocs réglables par type, dans un tableau (durée, unité, rapport cyclique, fréquence).
- Valeurs des sorties : la colonne État n'affiche une valeur que si elle vient d'une lecture.

## 0.2.28 — 2026-11-15

### Modifié
- Réorganiser recentre le canevas sur le programme une fois les blocs replacés.
- Réglage de l'électrovanne (Vanne) dans le bloc de programmation à droite, avec les propriétés ; le journal reprend sa place d'avant.

## 0.2.27 — 2026-11-15

### Modifié
- Refonte graphique (premier écran) : tailles de police augmentées d'un cran dans toute l'application ; barre d'outils et groupes de boutons qui passent à la ligne au lieu de se couper.
- Refonte : voyant de connexion dans la barre d'outils ; bandeau du chronogramme au-dessus du canevas, pendant une séquence seulement ; propriétés et journal regroupés dans un même bloc à droite.

## 0.2.26 — 2026-11-13

### Corrigé
- Les points verts (blocs exécutés) ne se réarmaient pas quand la séquence était lancée depuis la page web de la carte : l'éditeur ne les effaçait qu'à son propre START. Il les efface maintenant dès que la carte passe de l'arrêt à « en cours » (une reprise après pause ne compte pas).

## 0.2.25 — 2026-11-13

### Modifié
- « Prises connectées » : la fenêtre ne montre que la liste (nom, adresse, Configurer, Supprimer). Les réglages d'une prise (type, voyants, état au démarrage, état au STOP, Appliquer) s'ouvrent dans une fenêtre « Configuration : <nom> », par le bouton Configurer.

## 0.2.24 — 2026-11-13

### Ajouté
- L'indicateur « programme modifié » tient compte des prises utilisées par les blocs (adresse, état au STOP). Changer l'état au STOP d'une prise signale donc qu'il faut renvoyer le programme.
- Le journal affiche les commandes de prise non acquittées, avec l'adresse de la prise (firmware 0.3.10 requis).

## 0.2.23 — 2026-11-13

### Ajouté
- Prises connectées : état au STOP par prise (aucun, allumer, éteindre), appliqué par la carte au STOP (firmware 0.3.9 requis).
- La liste des prises part dans le fichier du programme (`plugs`) : un autre PC la retrouve à l'ouverture, et les prises manquantes sont ajoutées à la liste locale.
- À la connexion, chaque prise est interrogée et le résultat (répond ou non) apparaît dans le journal.

## 0.2.22 — 2026-11-13

### Ajouté
- « Prises connectées » : chaque prise a un type (Shelly Plug S Gen1 pour l'instant), et ses réglages : voyant Wi-Fi éteint, voyant d'alimentation éteint, état au démarrage. Le bouton « Appliquer à la prise » envoie ces réglages par la carte (firmware 0.3.7 requis).

## 0.2.21 — 2026-11-13

### Modifié
- « Nom sur le canevas » est partagé comme la couleur : nommer un bloc nomme tous les blocs du même canal (vannes, flashs, caméra…) ou de la même prise. La couleur et le nom restent indépendants l'un de l'autre.

### Corrigé
- Deux prises avec le même nom : renommer l'une ne renommait pas les blocs, car ils se retrouvaient par nom. « Ajouter une prise » propose maintenant le premier numéro libre, et la fenêtre signale un nom vide ou déjà utilisé.
- Renommer une prise : la correspondance avec les blocs est calculée au moment de la frappe.

## 0.2.20 — 2026-11-13

### Corrigé
- Renommer une prise dans « Prises connectées » ne renommait pas toujours les blocs qui la pointent. La correspondance se calcule maintenant au moment de la frappe, et non plus au moment où React applique la mise à jour.

## 0.2.19 — 2026-11-13

### Corrigé
- À la connexion, l'éditeur retient le programme que la carte exécute. Avant, après une ouverture de l'éditeur, les blocs ne s'allumaient pas pendant une séquence et le journal affichait « Bloc #? ». Le journal décrit aussi les commandes de prise (« Prise connectée #3 (Lumière) : allumer »).

## 0.2.18 — 2026-11-13

### Ajouté
- À la connexion, l'éditeur compare le programme de l'écran à celui de la carte (sans les positions ni les noms des blocs). Si les deux sont identiques, l'indicateur de synchro passe au vert. Sinon, un message le signale et propose Télécharger ou Envoyer. L'écran n'est jamais remplacé automatiquement.

## 0.2.17 — 2026-11-13

### Ajouté
- « Wi-Fi de la carte » : bouton OK pour fermer la fenêtre, en bas à côté d'Enregistrer.

## 0.2.16 — 2026-11-13

### Ajouté
- « Wi-Fi de la carte » : section « État du réseau » (réseau actif, appareils connectés, accusés et échecs des prises) et bouton Actualiser (firmware 0.3.6 requis).

## 0.2.15 — 2026-11-13

### Modifié
- Bloc Prise connectée : affiche le nom de la prise et son action (ON / OFF), comme une Vanne affiche son canal et son état.

## 0.2.14 — 2026-11-13

### Ajouté
- « Wi-Fi de la carte » : le nom du réseau et l'adresse actuels sont lus sur la carte à l'ouverture (firmware 0.3.5 requis).
- « Prises connectées » : bouton OK pour fermer la fenêtre.
- Chronogramme : une ligne par prise connectée, avec un rond plein pour « allumer » et un rond creux pour « éteindre » à l'instant de chaque commande (firmware 0.3.5 requis).

### Corrigé
- Blocs Prise connectée : choisir une couleur sur un bloc la donne aux autres blocs de la même prise (ON et OFF).

## 0.2.13 — 2026-11-13

### Corrigé
- Bloc Prise connectée : une prise non choisie s'affichait comme la première de la liste, et la choisir ne l'enregistrait pas (adresse vide, « adresse manquante » à l'envoi). Le champ commence maintenant par « Choisir une prise… ».

## 0.2.12 — 2026-11-13

### Ajouté
- Fenêtre « Prises connectées » (Configuration) : nom et adresse de chaque prise, réglées une fois. Un bloc Prise connectée choisit sa prise par son nom ; l'adresse est recopiée dans le programme, donc la carte la connaît sans l'éditeur. Renommer une prise ou changer son adresse met à jour les blocs qui la pointent.
- « Wi-Fi de la carte » : adresse IP et masque de la carte sur son réseau.

### Modifié
- Le bloc Prise connectée est dans la catégorie des électrovannes et flashs (même couleur).

## 0.2.11 — 2026-11-13

### Corrigé
- Mise à jour du firmware : chaque trame de mise à jour attend 30 s (au lieu de 3 s). L'effacement de la partition de destination dépassait le délai pour une image de près de 1 Mo, d'où « Le contrôleur n'a pas répondu ».

## 0.2.10 — 2026-11-13

### Ajouté
- Configuration → « Wi-Fi de la carte… » : saisie du réseau et du mot de passe, envoyés à la carte par `SET_WIFI` (carte connectée requise). Firmware 0.3.1.

### Vérification
- `npm test` (42), `npm run build`, `npm run lint` : verts.
- Dans le navigateur : non vérifié à l'écran.

## 0.2.9 — 2026-11-13

### Ajouté
- Bloc « Prise connectée » (`SMART_PLUG`) : adresse de la prise et action (allumer / éteindre). Nécessite le firmware 0.3.0, dont la commande Wi-Fi n'est pas encore active sur la carte.

### Vérification
- `npm test` (42), `npm run build`, `npm run lint` : verts.

## 0.2.8 — 2026-11-12

### Ajouté
- Reconnexion automatique au démarrage : si la session précédente était connectée, l'éditeur rouvre le port déjà autorisé (sans geste). Silencieux en cas d'échec.
- Configuration → Affichage : case pour afficher ou masquer la mini-carte (affichée par défaut).

### Changé
- Carnet de séance : la séance est gardée 1,5 s après la fin de la séquence, pour que le dernier relevé du journal soit inclus.
- Le bouton « Ranger » s'appelle « Réorganiser ».
- Menu Configuration regroupé par thème : connexion et firmware, bibliothèques (flashs, électrovannes), préférences des blocs, affichage et carnet.

### Vérification
- `npm test` (42), `npm run build`, `npm run lint` : verts.
- Dans le navigateur : non vérifié à l'écran.

## 0.2.7 — 2026-11-12

### Ajouté
- Étiquettes des prises capteur : chaque entrée affiche sa prise RJ45 et sa broche (« Entrée 2 — RJ45 2 · IO5 »).
- Noms personnels des canaux, enregistrés avec le programme (champ « Nom personnel » sous le canal). Le firmware les ignore.
- Programmes types, dans Fichier : vanne avec temps de réponse, deux vannes synchronisées, déclencheur et flash.
- Carnet de séance (Configuration) : une séance par séquence terminée, avec son journal et une note ; export Markdown.
- Avertissements pour les temps de réponse au-delà de 5 s (vannes et flashs).
- Bandeau « Une séquence attend une entrée » avec un bouton Arrêter.
- Infobulle des noms de canaux du chronogramme : début et fin.

### Vérification
- `npm test` (42 tests), `npm run build`, `npm run lint` : verts.
- Programmes types compilés par le firmware (`tools/validate.sh`).
- Dans le navigateur : non vérifié à l'écran.

## 0.2.6 — 2026-11-12

### Corrigé
- Électrovannes et flashs : le modèle ou le flash choisi entre dans le programme dès qu'il est affiché. Avant, le temps de réponse n'était envoyé à la carte qu'après un clic sur « Enregistrer dans la configuration », si bien qu'une vanne pouvait partir sans temps de réponse. Le bouton ne sert plus qu'à retirer un modèle ou à enregistrer un temps modifié à la main.

### Vérification
- `npm test` (39 tests), `npm run build`, `npm run lint` : verts.
- Dans le navigateur : non vérifié à l'écran.

## 0.2.5 — 2026-11-12

### Ajouté
- Le programme envoie le temps de réponse de chaque vanne et de chaque flash (depuis les bibliothèques) : la carte avance la commande pour que l'ouverture tombe à l'heure programmée (firmware 0.2.6).
- Paramètres : fenêtres séparées « Blocs affichés » et « Valeurs par défaut des blocs ».
- Chronogramme : unité de temps (µs, ms, s), noms des blocs dans les infobulles, délais affichés, couleurs des blocs, fenêtre agrandie redimensionnable et déplaçable (position et taille mémorisées).

### Vérification
- `npm test` (39 tests), `npm run build`, `npm run lint` : verts.
- Firmware requis : 0.2.6 (temps de réponse), 0.2.5 (impulsions parallèles simultanées).

## 0.2.4 — 2026-11-12

### Ajouté
- Chronogramme de la dernière séquence (onglet « Chronogramme » du journal) : une ligne par canal, impulsions en barres, niveaux en traits, entrées en triangles. Construit à partir du journal de la carte, sans nouvelle commande firmware.
- Bouton « Envoyer et lancer » : envoie le programme puis démarre la séquence. Raccourcis : F5 (envoyer et lancer), Maj+F5 (arrêter), actifs aussi depuis un champ de saisie.
- Les refus du contrôleur sont affichés en français (`src/protocol/deviceErrors.ts`). Un message inconnu reste affiché tel quel.
- Avertissement quand une durée est négative ou dépasse 30 minutes (le firmware 0.2.4 refuse ce programme).
- Arrêt décidé par le contrôleur (plus de 16 branches en parallèle) : la raison s'affiche dans la pastille d'état.

### Corrigé
- Délai calculé compensé par une électrovanne : le temps de réponse (en ms) était envoyé comme des microsecondes, donc presque sans effet. Il est maintenant converti.
- Journal : quand le contrôleur a plus de 32 événements en attente, l'éditeur les lit à la suite au lieu d'en prendre 32 par seconde.

### Interne
- `buildProgram` sorti de `App.tsx` vers `src/model/buildProgram.ts`.
- Tests : `tests/model.test.ts` (validation, aller-retour programme/canevas, programme envoyé, traduction des refus) et `tests/contract.test.ts` (catalogue de blocs comparé au registre du firmware, programmes de l'éditeur compilés par le vrai compilateur du firmware ; ce dernier point demande gcc, sauté sinon).

### Vérification
- `npm run build`, `npm run lint`, `npm test` (29 tests).
- Dans le navigateur, sans carte : le bouton s'affiche, F5 ne recharge plus la page, aucune erreur en console. Envoi, démarrage et messages de refus : non essayés contre une carte.

## 0.2.3 — 2026-11-07

### Ajouté
- Prise de vue : une sortie en impulsion (Vanne ou Flash) a sa propre ligne, réglée comme un Délai : « Plus tôt », « Plus tard », « Annuler », « Garder ». La correction agit sur la durée de l'impulsion.
- Délai calculé : la compensation peut être une vanne, avec son temps d'ouverture.

- Électrovanne et Déclencheur flash : un seul bouton « Enregistrer dans la configuration » enregistre le choix, le temps de réponse ou le retard modifié.
- Électrovanne et Déclencheur flash : le champ « Réglable en prise de vue » fonctionne comme pour le Délai.

### Changé
- Téléchargement depuis la carte : les blocs sont mis en disposition Ranger.
- Le bouton « Envoyer au contrôleur » ne réagit plus aux déplacements de blocs.
- Colonne de droite : Propriétés du bloc, Prise de vue, panneau propre au bloc, Journal, Mode manuel.
- Fenêtre Électrovannes : le temps de réponse des modèles est visible et modifiable depuis le bloc.

### Vérification
- `npm run build`, `npm run lint` (0 avertissement), `npm test` (15 tests) : verts.
- Firmware requis : 0.2.2 (la correction de durée d'impulsion).

## 0.2.2 — 2026-11-07

### Ajouté
- Déclencheur flash : panneau « Flash et retard » sur le bloc (flash et puissance de la bibliothèque, « Sans configuration », retard affiché). Le bouton « Enregistrer dans la configuration » recopie le choix dans la table des flashs du programme ; « Retirer » efface la sortie.
- Canal par défaut : changer la sortie d'un Déclencheur flash reprend son réglage depuis la table ; un nouveau bloc prend la première sortie déjà configurée.
- Flashs : saisie manuelle du retard (µs) pour une puissance, marquée « saisi » ; suppression d'un flash de la bibliothèque (avec confirmation).
- Électrovannes : fenêtre Configuration → Électrovannes, disposée comme la fenêtre Flashs. Modèles (nom, temps de réponse à l'ouverture, sortie par défaut), modification, suppression, import et export de la bibliothèque.
- Table « Vannes du programme » (sortie → modèle), enregistrée avec le programme comme la table des flashs. Une vanne n'est branchée qu'à une sortie : enregistrer un modèle sur une autre sortie libère l'ancienne.
- Bloc Vanne : choix du modèle et temps de réponse, avec « Enregistrer dans la configuration » et « Enregistrer le temps ».

### Changé
- Le temps de réponse d'une vanne est saisi et enregistré, mais n'est pas encore utilisé pour corriger le déclenchement.

### Vérification
- `npm run build`, `npm run lint` (0 avertissement), `npm test` (15 tests) : verts.
- Navigateur : fenêtres Flashs et Électrovannes, panneaux des blocs Déclencheur flash et Vanne.
- Non testé sur la carte : ces réglages ne changent rien au firmware, qui reste en 0.2.1.

## 0.2.1 — 2026-11-06

### Corrigé
- Page blanche après « Télécharger depuis le contrôleur » : la carte ne renvoie pas les positions des blocs. Un programme sans position est maintenant disposé automatiquement, comme avec Ranger.
- Un bloc `PHOTOGATE` (ancien firmware) s'affiche comme bloc inconnu, sans faire planter l'éditeur.

### Changé
- Le point orange « non enregistré » compare le contenu à la dernière sauvegarde. Déplacer un bloc ou lancer Ranger ne le fait plus apparaître.
- Code découpé : menus (`src/ui/appMenus.tsx`), mise à jour firmware (`src/ui/useFirmwareUpdate.ts`, `src/components/FirmwareOverlay.tsx`), raccourcis (`src/ui/useEditorShortcuts.ts`).

### Vérification
- `npm run build`, `npm run lint` (0 avertissement), `npm test` (15 tests) : verts.
- Navigateur : import du programme renvoyé par la carte, menus Fichier / Configuration / Aide, point « non enregistré ».

## 0.2.0 — 2026-11-06

### Ajouté
- Barre de menus Fichier / Édition / Configuration / Aide, avec icônes et raccourcis.
- Dialogues intégrés à l'application, à la place des alertes natives.
- Mise à jour du firmware depuis Configuration, avec anneau de progression (protocole docs/04 §4.8).
- Logo, icônes, et version éditeur + firmware affichées dans À propos.
- Insertion d'un bloc sur une liaison (en cliquant sur le point d'insertion) et menu de choix de bloc (clic droit sur le « + »).
- Enregistrer / Ouvrir avec les fenêtres du système (Chrome et Edge), sinon téléchargement classique.
- Paquetage bureau Tauri (`src-tauri/`).
- Journal relatif à la séquence ; attente de fin d'impulsion pour les sorties impulsion.

### Inclus avant le versionnement
- Nom et couleur de repérage par bloc, mini-carte, jauge de taille de programme, étalonnage des flashs, chronomètre, délai calculé.

### Vérification
- Build, lint et tests node (insertion, mise à jour firmware) : verts.
- Pas de test automatique de l'interface ; vérifications faites à la main dans le navigateur.
