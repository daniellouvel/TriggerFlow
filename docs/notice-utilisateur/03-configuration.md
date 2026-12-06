# Chapitre 3 — Configuration

Le menu **Configuration** regroupe ce qui ne fait pas partie d'un programme : la connexion à la carte, son réseau Wi-Fi, les prises connectées, les réglages de l'éditeur et les valeurs par défaut des blocs. Ce chapitre décrit chacun de ces réglages.

> **Brouillon à valider.** Les points marqués **[À CONFIRMER]** n'ont pas été vérifiés sur la carte.

![Menu Configuration](img/editeur-menu-configuration.png)

*Figure 1 — Le menu Configuration (carte non connectée). Les entrées se regroupent en quatre blocs : connexion et firmware, bibliothèques de matériel, préférences de l'éditeur, séances.*

---

## 3.1 Ce qui se règle où

Il y a deux familles de réglages, et il est important de savoir laquelle est en jeu.

| Réglage | Où il est enregistré | Effet sur le programme |
|---|---|---|
| **Wi-Fi de la carte** | Dans la carte | Aucun. Le réseau appartient à la carte. |
| **Prises connectées** (liste) | Dans ce navigateur, et copiées dans le programme à l'enregistrement | Oui : les prises du programme sont celles de la liste. |
| **Configuration d'une prise** (type, voyants, état au démarrage) | Envoyée à la prise par la carte | Non, sauf l'état au STOP, qui est dans le programme. |
| **Éditeur…** (mini-carte, thème, rafraîchissement, barre d'outils, pastilles de plan) | Dans ce navigateur | Aucun. |
| **Types de servo** | Dans ce navigateur, et copiés dans le programme à l'enregistrement | Oui, pour un bloc PWM : la plage du type borne son rapport cyclique. |
| **Blocs affichés** | Dans ce navigateur | Aucun. |
| **Valeurs par défaut des blocs** | Dans ce navigateur | Aucun sur les programmes déjà enregistrés. |

Règle à retenir : **seuls les réglages qui sont dans le programme suivent le programme.** Les autres restent sur cet ordinateur, ou sur la carte.

---

## 3.2 Wi-Fi de la carte

Ce réglage crée le réseau sur lequel les prises et le téléphone se connectent. Il est décrit en détail au **chapitre 1, section 1.3** : nom du réseau, mot de passe, adresse IP, redémarrage de la carte, vérification de l'état.

Rappel des points à ne pas oublier :

- le mot de passe n'est jamais relu : il faut le retaper à chaque enregistrement ;
- après un enregistrement, **redémarrez la carte** ;
- la fenêtre **État du réseau** affiche si le réseau est actif, combien d'appareils y sont connectés, et les accusés et échecs des prises.

---

## 3.3 Prises connectées

Une prise connectée (Shelly Plug S) est une prise Wi-Fi qui allume ou éteint un appareil à distance. La séquence peut donc commander une lumière ou un appareil qui n'est pas branché sur la carte.

![Fenêtre Prises connectées](img/editeur-prises-connectees.png)

*Figure 2 — La liste des prises. Ici, une prise d'exemple est saisie à la main ; elle n'est pas connectée à une vraie prise.*

### Ajouter une prise

1. Ouvrez **Configuration › Prises connectées**.
2. Cliquez sur **Ajouter une prise**. Une ligne apparaît avec un nom par défaut (« Prise 1 », « Prise 2 »…).
3. Renseignez deux champs :
   - **Nom de la prise** : par exemple « Lumière studio ». Il doit être **unique** dans la liste. Le bloc **Prise connectée** choisit la prise par ce nom.
   - **Adresse IP de la prise** : par exemple `192.168.4.50`, sur le même sous-réseau que le réseau de la carte (chapitre 1). Un nom local sans espace est aussi accepté.
4. Cliquez sur **OK** pour fermer la fenêtre.

> Un nom vide, un nom en double ou une adresse invalide est signalé en rouge sous la ligne. Une prise dans ce cas **n'entre pas dans le programme** : le bloc qui la cite ne la commandera pas. Vérifiez qu'il n'y a aucun message rouge avant d'envoyer.

Pour supprimer une prise, cliquez sur **Supprimer** sur sa ligne. Un bloc qui la citait devra être reconfiguré.

### Configurer une prise

Le bouton **Configurer** ouvre une fenêtre propre à la prise :

| Réglage | Ce qu'il fait |
|---|---|
| **Type de prise** | Pour l'instant, seul **Shelly Plug S Gen1** est pris en charge. |
| **Voyant Wi-Fi éteint** | Éteint le voyant Wi-Fi de la prise. |
| **Voyant d'alimentation éteint** | Éteint le voyant de puissance de la prise. |
| **État au démarrage** | Éteinte, Allumée, ou Dernier état : ce que la prise fait quand elle s'allume elle-même. |
| **Au STOP de la séquence** | Ne pas toucher, Allumer, ou Éteindre : ce que la prise fait quand on arrête la séquence. Ce réglage fait partie du programme. |

**Appliquer à la prise** envoie les réglages de type, de voyants et d'état au démarrage à la prise, en passant par la carte. Ce bouton n'est actif que lorsque la carte est connectée et que l'adresse est valide. Le message « Réglages appliqués à la prise » confirme l'envoi.

> L'état **au STOP** n'est pas envoyé par ce bouton : il part avec le programme, à l'envoi, et la carte l'applique à l'arrêt de la séquence.

### Commander une prise à la main

Une prise du programme peut aussi être allumée ou éteinte à la main, **hors séquence**, depuis le moniteur d'E/S (chapitre 2, section 2.10). Cette commande demande le firmware **0.3.1** ou plus, et la carte connectée.

### Ce qui entre dans le programme

- Jusqu'à **quatre prises** peuvent figurer dans un programme. Au-delà, les suivantes ne sont pas envoyées.
- Seules les prises avec un nom et une adresse valides sont envoyées.
- À l'ouverture d'un programme qui contient des prises, celles qui manquent dans la liste de votre ordinateur sont ajoutées automatiquement, sans toucher aux prises déjà présentes.

---

## 3.4 Éditeur… (réglages de l'éditeur)

**Configuration › Éditeur…** regroupe les réglages de l'éditeur.

![Fenêtre Éditeur](img/v2-editeur-reglages.png)

*Figure 4 — La fenêtre Éditeur. Elle regroupe l'affichage, le rafraîchissement du moniteur, le thème, l'onglet du bas et la barre d'outils.*

- **Afficher la mini-carte** : la petite vue d'ensemble en bas à droite du canevas.
- **Rafraîchir les entrées** : la fréquence de mise à jour du moniteur d'E/S (chapitre 2, section 2.10) : jamais, toutes les secondes, ou toutes les 2 secondes.
- **Suspendre pendant une séquence** (cochée par défaut) : arrête la mise à jour du moniteur pendant une séquence.
- **Thème** : clair, sombre, ou automatique (selon le système).
- **Onglet affiché en bas** : **Journal** ou **Chronogramme**, l'onglet qui s'ouvre dans la zone du bas.
- **Barre d'outils** : **Icônes** (par défaut) ou **Libellés**, pour afficher le nom des boutons au lieu de leur icône.
- **Afficher les pastilles « fixe / front / moteur » sur les blocs** (cochée par défaut) : montre ou cache la petite pastille de plan de chaque bloc (chapitre 2, section 2.11). La décocher ne change rien au programme ni à la carte.

Ces réglages sont gardés dans ce navigateur. Ils ne changent pas le programme.

---

## 3.5 Blocs affichés

**Configuration › Blocs affichés…** (raccourci **Ctrl+,**) choisit les blocs visibles dans la palette.

![Fenêtre Blocs affichés](img/editeur-blocs-affiches.png)

*Figure 3 — La liste des blocs, rangés par famille. Une case décochée masque le bloc dans la palette.*

- Décocher un bloc le retire de la palette. Il reste utilisable dans un programme déjà ouvert.
- **Tout réafficher** rétablit la palette complète.
- Ce choix est une préférence de **ce navigateur**. Il n'affecte pas le programme enregistré.

Utile pour une palette allégée : par exemple, ne garder que les blocs de sortie et d'entrée pour une installation simple.

---

## 3.6 Valeurs par défaut des blocs

**Configuration › Valeurs par défaut des blocs…** fixe le réglage donné à chaque **nouveau** bloc de ce type.

![Fenêtre Valeurs par défaut des blocs](img/v2-valeurs-par-defaut.png)

*Figure 5 — Les réglages par défaut, en tableau : une ligne par type de bloc, une colonne par réglage.*

Les colonnes proposées :

| Réglage | Blocs concernés | Valeurs | Ce que ça veut dire |
|---|---|---|---|
| **Attendre la fin de l'impulsion** | Sortie numérique, Vanne, Déclencheur flash, Déclencheur caméra | **Non (continuer aussitôt)** / **Oui (attendre la fin)** | Une impulsion dure un temps réglé. Avec **Non**, le programme passe à l'étape suivante tout de suite. Avec **Oui**, il attend la fin de l'impulsion avant de continuer. |
| **Réglable en prise de vue** | Délai, Vanne, Déclencheur flash | **Non** / **Oui (panneau Prise de vue)** | Si **Oui**, la durée peut être ajustée dans le panneau **Prise de vue**, sans modifier le programme. Voir le chapitre 5 et le chapitre 8. |

Règles :

- **Rétablir les valeurs d'origine** remet les réglages d'usine.
- Ces valeurs ne s'appliquent qu'aux **nouveaux** blocs. Les blocs d'un programme déjà enregistré gardent leurs réglages.
- Pour le **PWM**, le tableau propose aussi le **rapport cyclique** (7 % par défaut) et la **fréquence** (50 Hz par défaut, la fréquence des servos courants). Ces valeurs ont changé avec la version 0.2.30 de l'éditeur (50 % et 1000 Hz auparavant) : un PWM déjà posé dans un programme garde ses réglages.
- Elles sont propres à ce navigateur.

---

## 3.7 Bibliothèques de matériel

Deux entrées du menu Configuration ouvrent des bibliothèques :

- **Flashs** : les flashs connus, avec leur puissance et leur retard. L'étalonnage et la bibliothèque sont décrits au **chapitre 8** (blocs spécialisés).
- **Électrovannes** : les vannes connues, avec leur temps de réponse. Décrites au **chapitre 8**.

---

### Types de servo

**Configuration › Types de servo…** ouvre la liste des servos que l'éditeur connaît : leur nom, leur plage d'impulsion minimale et maximale (en µs) et leur angle total. Deux types sont fournis : **SG90** et **TD-8120MG**. Le bloc PWM s'en sert pour borner son rapport cyclique à une plage sûre. Le détail est au **chapitre 7, section 7.4**.

La liste est enregistrée **avec le programme** : un programme ouvert sur un autre ordinateur apporte ses types de servo, sans écraser ceux qui existent déjà.

---

## 3.8 Ce qui n'est pas dans ce menu

- **Mise à jour du firmware** : au **chapitre 2, section 2.8**.
- **Carnet de séance** : au **chapitre 2, section 2.7**.
- **Connecter / Déconnecter** : au **chapitre 2, section 2.2**.

---

## 3.9 Points de vigilance

- **Un réglage de l'éditeur ne suit pas le programme**, sauf les prises (et leur état au STOP). Un programme ouvert sur un autre ordinateur garde ses blocs, mais ses **prises** sont recopiées dans la liste locale.
- **Une prise sans nom ou à adresse invalide n'est pas envoyée** : vérifiez les messages rouges.
- **Le mot de passe du Wi-Fi** se retape à chaque enregistrement (chapitre 1).
- **Appliquer à la prise** exige une carte connectée.

---

## À vérifier avant la publication de ce chapitre

- Comportement réel de **Appliquer à la prise** sur une vraie Shelly Plug S, avec la carte branchée. **[À FAIRE]**
- Les réglages de la fenêtre **Éditeur…** ont été relus à l'écran, mais leur effet sur la carte connectée (rafraîchissement, onglet du bas) n'a pas été vérifié. **[À CONFIRMER]**
