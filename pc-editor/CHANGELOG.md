# Changelog — éditeur TriggerFlow

Version affichée dans le menu Aide (À propos) : `version` de `package.json`, injectée au build (`__APP_VERSION__`).
Règle : la version éditeur évolue indépendamment de la version firmware (`firmware/protocol/include/tf_version.h`) ; chacune monte quand son composant change. Le versionnement commence à 0.2.0 ; l'historique antérieur est dans `git log`.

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
