# TriggerFlow — Guide de l'utilisateur

Ce guide s'adresse à toute personne qui veut déclencher un flash, un appareil photo ou une électrovanne au bon moment, sans savoir programmer ni maîtriser l'électronique. Il explique ce que fait l'appareil, comment le brancher, comment construire un programme simple, et ce qu'il faut faire quand quelque chose ne marche pas.

Il ne remplace pas la fiche technique de la carte. Si une étape demande de toucher à l'intérieur de l'appareil, arrête-toi et demande à la personne qui l'a conçu.

> **Note de version.** Ce guide décrit la version destinée aux premiers tests terrain. Les parties marquées **[À COMPLÉTER]** dépendent de choix matériels encore en cours de validation.

---

## 1. À quoi sert TriggerFlow

TriggerFlow reçoit des signaux (un capteur qui voit passer un objet, un bouton, un signal sonore) et envoie des ordres (allumer un flash, déclencher un appareil photo, ouvrir une vanne), à des moments précis et réglables.

Exemples d'utilisation :

- **Photo de goutte d'eau** : une vanne laisse tomber une goutte, une cellule laser la détecte, le flash part au bon instant après.
- **Photo d'objet en mouvement** : une cellule photoélectrique voit passer un objet, le flash part après un délai réglé.
- **Mesure de vitesse** : deux cellules séparées d'une distance connue mesurent le temps entre les deux passages.
- **Séquence simple** : allumer une vanne pendant 200 ms, attendre 1 s, puis déclencher l'appareil photo.

Tout se règle à l'écran, sous forme de blocs à relier entre eux. Aucun code à écrire.

---

## 2. Ce qu'il vous faut

**Matériel**

- La carte TriggerFlow, dans son boîtier. **[À COMPLÉTER : référence et photo du boîtier]**
- Un câble USB (type C) pour relier la carte à l'ordinateur.
- Une alimentation **+5 V** pour la carte, si elle n'est pas alimentée par l'USB pendant les essais. **[À COMPLÉTER : type et référence]**
- Vos capteurs (cellules, contacts) et vos sorties (flash, appareil photo, vannes), chacun avec son câble.

**Ordinateur**

- Windows, macOS ou Linux.
- Le navigateur **Google Chrome** ou **Microsoft Edge** (récent). Les autres navigateurs ne peuvent pas communiquer avec la carte.

---

## 3. Mise en route

### 3.1 Brancher la carte

1. Branchez le câble USB entre la carte et l'ordinateur.
2. Si vous utilisez une alimentation +5 V, branchez-la aussi. **Ne branchez jamais le secteur 230 V directement sur la carte.**
3. Un voyant doit s'allumer sur la carte. Si rien ne s'allume, vérifiez le câble USB.

### 3.2 Ouvrir l'éditeur

L'éditeur est la page sur laquelle vous construisez vos programmes. **[À COMPLÉTER : adresse de l'éditeur ou fichier à ouvrir, selon le mode de diffusion choisi]**

Une fois ouvert, vous voyez :

- à gauche, la **palette** : la liste des blocs disponibles ;
- au centre, le **canevas** : là où vous placez et reliez les blocs ;
- à droite, le **panneau de réglage** : les paramètres du bloc sélectionné ;
- en haut, les boutons **Connecter**, **Envoyer au contrôleur**, **Démarrer**, **Arrêter**.

### 3.3 Connecter la carte

1. Cliquez sur **Connecter**.
2. Le navigateur demande quel port série utiliser. Choisissez la carte TriggerFlow dans la liste.
3. Le bouton doit indiquer que la carte est connectée. Si ce n'est pas le cas, débranchez puis rebranchez le câble USB et recommencez.

---

## 4. Comprendre les blocs

Un programme est une suite de blocs reliés par des flèches. Il part toujours du bloc **Départ** et s'exécute de haut en bas.

| Famille | Bloc | Ce qu'il fait |
|---|---|---|
| Contrôle | **Départ** | Point de départ obligatoire. Un seul par programme. |
| Contrôle | **Fin** | Termine le programme. |
| Contrôle | **Boucle** | Répète une partie du programme un nombre de fois réglé. |
| Temps | **Délai** | Attend une durée réglée (µs, ms ou s). |
| Entrée | **Entrée** | Attend qu'un signal arrive sur une entrée. Le réglage **Type** choisit Contact, Cellule photoélectrique, Déclencheur ou Piézo. Le réglage **Front** choisit le passage au niveau haut ou bas. |
| Mesure | **Chronomètre** | Mesure le temps entre deux passages (deux entrées). |
| Mesure | **Délai calculé** | Attend le moment où un objet mesuré atteindra une cible à distance réglée. |
| Sortie | **Vanne** | Ouvre ou ferme une vanne. |
| Sortie | **Sortie numérique** | Allume ou éteint une sortie générique. |
| Sortie | **Sortie impulsion** | Envoie une impulsion de durée réglée. |
| Sortie | **Déclencheur flash** | Envoie une impulsion courte au flash. |
| Sortie | **Déclencheur caméra** | Envoie une impulsion à l'appareil photo. |

**Règle à retenir** : une **Vanne** ou une **Sortie numérique** garde son état jusqu'à ce qu'un autre bloc le change. Un **Déclencheur** ou une **Sortie impulsion** envoie une impulsion puis revient seul à l'arrêt.

---

## 5. Construire votre premier programme

Exemple : allumer une vanne pendant 200 ms, attendre 1 seconde, puis déclencher le flash.

1. Depuis la palette, faites glisser un bloc **Départ** sur le canevas.
2. Faites glisser un bloc **Vanne** sous le Départ. Dans le panneau de réglage :
   - Canal : **Vanne 1**
   - État : **Impulsion**
   - Durée : **200 ms**
3. Faites glisser un bloc **Délai** sous la Vanne. Durée : **1 s**.
4. Faites glisser un bloc **Déclencheur flash** sous le Délai. Canal : **Flash 1**.
5. Reliez les blocs : tirez une flèche depuis la sortie d'un bloc jusqu'à l'entrée du suivant.
6. Cliquez sur **Envoyer au contrôleur** : le programme est transféré dans la carte.
7. Cliquez sur **Démarrer** : le programme se lance.
8. Pour arrêter à tout moment, cliquez sur **Arrêter** : toutes les sorties s'éteignent.

### Conseils

- Donnez un nom au programme : le champ en haut de l'écran, à côté du logo (par exemple « Goutte test 1 »). Ce nom sert aussi au fichier exporté.
- Donnez un nom et une couleur à chaque bloc important (par exemple « Vanne goutte » en rouge). Voir la section 5 bis.
- Testez d'abord avec **Vanne** seule, sans flash ni appareil photo branchés. Ça évite les surprises.
- Un programme qui n'a pas été envoyé au contrôleur ne tourne pas, même si vous le voyez à l'écran.

---

## 5 bis. Nommer et colorer les blocs

Pour repérer rapidement un élément sur un programme chargé :

1. Sélectionnez le bloc sur le canevas.
2. Dans le panneau de droite, tapez un **Nom sur le canevas** (par exemple « Capteur goutte »). Le nom remplace le titre du bloc ; le type reste écrit en petit dessous. Laissez le champ vide pour revenir au nom du type.
3. Cliquez sur une pastille de **Couleur de repérage** : la barre et le contour du bloc prennent cette couleur. Cliquez sur ∅ pour l'enlever.

Le nom et la couleur n'ont aucun effet sur le fonctionnement : ils servent uniquement à vous y retrouver. Ils sont enregistrés avec le programme.

**Repérer l'élément réel.** Collez une étiquette de la même couleur que le bloc sur l'élément branché : par exemple une pastille rouge sur l'électrovanne dont le bloc est rouge. Vous retrouvez ainsi du premier coup quel bloc commande quel élément.

## 6. Brancher les capteurs et les sorties

**[À COMPLÉTER : schéma de la face avant de la carte, avec le numéro de chaque connecteur]**

Principes généraux :

- Chaque entrée et chaque sortie porte un numéro. Dans l'éditeur, vous choisissez le numéro dans une liste déroulante, sans risque de se tromper de canal.
- Les **cellules photoélectriques** se branchent sur les connecteurs marqués photogate (RJ45). Un câble téléphonique standard peut suffire pour les câbles courts.
- Les **flashs** et **appareils photo** se branchent sur leurs connecteurs dédiés. Les sorties sont isolées, donc un flash ne peut pas perturber la carte.
- Les **vannes** se branchent sur les bornes à vis. Elles demandent une alimentation séparée : **[À COMPLÉTER : tension et courant maximum par vanne]**.

**Règles de sécurité**

- Ne branchez jamais de tension secteur (230 V) sur une entrée ou une sortie de la carte.
- Ne dépassez jamais la tension ou le courant indiqués pour chaque sortie.
- Coupez l'alimentation avant de changer un câble.

---

## 7. Régler un capteur

Pour une cellule photoélectrique ou une entrée, le seuil détermine à partir de quel niveau le signal est considéré comme « présent ».

1. Sélectionnez le bloc **Entrée** correspondant.
2. Dans le réglage, choisissez **Automatique** : la carte reconnaît le type de capteur et règle le seuil. C'est le bon choix dans la plupart des cas.
3. Si la détection est instable, passez en **Manuel**, puis ouvrez le panneau **Réglage du seuil**. Il mesure le signal, puis propose un seuil : **Seuil au-dessus du bruit** (son, piézo, lumière) ou **Seuil au milieu** (faisceau reçu / coupé).
4. Utilisez **Tester le déclenchement** : il compte les évènements vus. Faites passer l'objet plusieurs fois et vérifiez que le compte est juste.
5. Renvoyez le programme (**Envoyer au contrôleur**) pour appliquer le nouveau réglage.

---

## 8. Mesurer une vitesse (Chronomètre)

1. Placez deux cellules à une distance connue l'une de l'autre, sur la trajectoire de l'objet.
2. Ajoutez un bloc **Chronomètre**. Entrée de départ : la première cellule. Entrée d'arrivée : la seconde.
3. Renseignez la **distance** entre les deux cellules, en millimètres.
4. Réglez **Attente maximale** : le temps au-delà duquel on considère que l'objet a raté la seconde cellule. Mettez 0 pour ne pas limiter.
5. Reliez la sortie **mesuré** à la suite de votre programme, par exemple un **Délai calculé** pour déclencher le flash au bon moment. La sortie **dépassé** sert à ne pas déclencher le flash si l'objet a raté la seconde cellule.

La vitesse n'est pas affichée directement : le chronomètre donne le temps entre les deux passages, et la distance que vous avez saisie permet de calculer la vitesse.

---

## 9. Suivre une exécution

- Le **journal** affiche chaque événement : passage détecté, bloc exécuté, sortie déclenchée, avec son horodatage.
- Le **moniteur d'E/S** montre en direct l'état de chaque entrée et sortie. Activez le **mode manuel** pour tester une sortie sans programme (par exemple allumer une vanne pour vérifier son câblage).

---

## 10. Problèmes fréquents

| Ce que vous voyez | Ce qu'il faut faire |
|---|---|
| **Connecter** ne trouve pas la carte | Vérifiez le câble USB (certains câbles ne transmettent que le courant). Essayez un autre port USB. |
| « Connexion impossible » après plusieurs essais | Débranchez puis rebranchez l'USB, puis relancez **Connecter**. |
| Le programme ne démarre pas | Vérifiez qu'il a été envoyé au contrôleur après sa dernière modification. Vérifiez qu'aucun bloc n'est signalé. |
| Un bloc est signalé (bordure pointillée, bannière) | Un bloc n'est pas relié au Départ. Reliez-le. |
| La cellule déclenche sans arrêt | Le seuil est trop bas, ou la lumière ambiante varie. Passez en réglage manuel et utilisez le réglage du seuil. |
| La cellule ne détecte rien | Le seuil est trop haut, ou la cellule n'est pas alignée. Vérifiez l'alignement, puis refaites le réglage du seuil. |
| Le flash part trop tôt ou trop tard | Ajustez le **Délai calculé** ou la **Correction**. Refaites quelques essais pour vérifier la régularité. |
| Une vanne reste ouverte | Cliquez sur **Arrêter**, puis coupez son alimentation. |

**En cas de doute, coupez l'alimentation de la carte et de la vanne avant toute intervention.**

---

## 11. Limites actuelles

- Les mesures de précision (combien de millisecondes d'écart) ne sont pas encore validées. Ce guide ne donne donc aucune garantie de précision. **[À COMPLÉTER : résultats des mesures, une fois la phase 7 terminée]**
- L'éditeur fonctionne dans le navigateur. Il n'est pas encore disponible comme application installable. **[À COMPLÉTER : mode d'installation choisi]**
- La commande sans fil (Wi-Fi, Bluetooth) n'est pas encore disponible.

---

## 12. Glossaire

- **Entrée** : un fil par lequel la carte reçoit un signal (cellule, contact).
- **Sortie** : un fil par lequel la carte envoie un ordre (vanne, flash, appareil photo).
- **Canal** : le numéro d'une entrée ou d'une sortie, tel qu'il apparaît dans l'éditeur.
- **Cellule photoélectrique (photogate)** : capteur qui détecte le passage d'un objet devant un faisceau lumineux.
- **Seuil** : niveau à partir duquel un signal est considéré comme présent.
- **Impulsion** : signal bref envoyé une seule fois.
- **Programme** : la suite de blocs reliés, qui décrit la séquence à exécuter.
- **Envoyer au contrôleur** : transférer le programme dans la carte.
- **Démarrer / Arrêter** : lancer ou stopper le programme. **Arrêter** coupe toutes les sorties immédiatement.
