# Chapitre 7 — Blocs de sortie

Les blocs de sortie commandent un appareil : allumer ou éteindre une sortie, envoyer une impulsion, produire un signal continu. Ils sont dans la palette **SORTIE**. Ce chapitre couvre les trois blocs génériques : **Sortie numérique**, **Sortie impulsion** et **PWM**. Les blocs spécialisés (Vanne, Déclencheur flash, Déclencheur caméra) sont au chapitre 8.

> **Brouillon à valider.** Les points marqués **[À CONFIRMER]** n'ont pas été vérifiés sur la carte.

> **Sécurité.** Une sortie de la carte ne pilote jamais une charge directement. Elle commande un circuit de puissance séparé, alimenté à part (chapitre 1, section 1.2). Ne branchez jamais un appareil sur une sortie sans ce circuit.

![Sorties reliées dans le canevas](img/editeur-chaine-sortie-numerique.png)

*Figure 1 — Une chaîne complète : Départ, Sortie numérique, Sortie impulsion, PWM, puis Fin. Le bloc sélectionné affiche ses réglages dans le panneau de droite.*

---

## 7.1 Les règles communes

- **Une sortie reçoit toujours un canal.** Le canal est choisi dans une liste : vous ne pouvez pas taper un nom libre.
- **Une sortie qui maintient un niveau** (Sortie numérique, PWM) garde son état jusqu'à une nouvelle commande ou jusqu'à **Arrêter**.
- **Une impulsion** (Sortie impulsion, ou Sortie numérique en mode Impulsion) part pendant une durée réglée, puis revient seule au repos.
- **État au STOP** : au moment d'un arrêt, les sorties qui maintiennent un niveau passent à leur **état de sécurité**. Une impulsion n'a pas d'état de sécurité : elle est simplement coupée.

---

## 7.2 Sortie numérique

Commande une sortie à niveau : **Activée** ou **Désactivée**. Elle peut aussi envoyer une impulsion.

![Sortie numérique sélectionnée](img/editeur-chaine-sortie-numerique.png)

*Figure 2 — Une Sortie numérique, réglée en Activé (défaut). Le canal « Relais » est affiché sur le bloc.*

### Réglages

| Réglage | Choix | Effet |
|---|---|---|
| **Canal** | **Relais**, **Sortie réserve** | La sortie physique. Voir la remarque ci-dessous. |
| **État** | **Activé**, **Désactivé**, **Impulsion** | Le niveau à tenir, ou la mise en impulsion. |
| **Durée d'impulsion** | un nombre, unité µs, ms ou s | Visible seulement en mode **Impulsion**. Plafond : **10 s**. |
| **Attendre la fin de l'impulsion** | **Non (continuer aussitôt)** / **Oui (attendre la fin)** | Visible seulement en mode **Impulsion** (voir ci-dessous). |
| **État au STOP** | **Désactivé** (défaut), **Activé** | Visible hors mode **Impulsion**. L'état que prend la sortie quand on arrête la séquence. |

### Activé et Désactivé

Le bloc écrit le niveau choisi, et la séquence **continue aussitôt**. Le niveau reste jusqu'à la commande suivante sur ce même canal, ou jusqu'à **Arrêter**, qui applique l'état au STOP.

### Impulsion

Le bloc envoie un signal d'une durée réglée, puis revient seul au repos. Deux comportements possibles :

- **Non (continuer aussitôt)** : l'impulsion part, et la séquence continue sans l'attendre.
- **Oui (attendre la fin)** : la séquence attend la fin de l'impulsion avant de passer au bloc suivant. C'est l'équivalent d'un Délai de même durée.

**Arrêter** coupe une impulsion en cours. **Pause** suspend la séquence, mais pas une impulsion déjà partie.

### Remarque sur le canal Relais

Les canaux **Relais** et **Sortie réserve** passent par le circuit d'extension de la carte (écriture plus lente qu'une sortie directe). Ils conviennent à un appareil qui n'a pas besoin d'une précision de temps fine. Pour une commande rapide ou minutée finement, utilisez une sortie dédiée (Flash, Vanne, Déclencheur caméra : chapitre 8). **[À CONFIRMER : canal Relais pour les impulsions courtes, sur la carte]**

### Valeur produite

La Sortie numérique fournit la valeur **1** quand elle est activée et **0** quand elle est désactivée. Vous pouvez relier cette sortie à une Comparer, une Logique ou une Non (chapitre 4). En mode **Impulsion**, la valeur ne reflète pas l'état de la sortie : elle reste à 0.

---

## 7.3 Sortie impulsion

Envoie une impulsion calibrée d'une durée précise, puis revient seule au repos. Elle ne fait qu'une chose : impulsion, et c'est tout.

![Sortie impulsion sélectionnée dans la chaîne](img/editeur-chaine-sortie-impulsion.png)

*Figure 3 — Une Sortie impulsion posée dans la chaîne, sélectionnée. Elle utilise le canal « Sortie réserve » par défaut.*

### Réglages

| Réglage | Choix | Effet |
|---|---|---|
| **Canal** | **Relais**, **Sortie réserve** | La sortie physique. Même remarque que pour la Sortie numérique. |
| **Durée d'impulsion** | un nombre, unité µs, ms ou s | Plafond : **10 s**. Au-delà, la durée est ramenée à 10 s. |

**Règles :**

- La séquence **continue aussitôt** : une Sortie impulsion ne bloque pas le programme. Si vous voulez attendre la fin, utilisez une Sortie numérique en mode Impulsion avec **Oui (attendre la fin)**, ou placez un Délai de même durée.
- Elle n'a **pas d'état de sécurité** : une impulsion revient au repos toute seule, et **Arrêter** la coupe.
- Elle ne fournit **aucune valeur**. Elle ne peut donc pas être relue par Comparer, Logique ou Non.

> **Sortie impulsion ou Sortie numérique en mode Impulsion ?** Les deux envoient une impulsion. La Sortie impulsion ne sert qu'à cela. La Sortie numérique peut aussi tenir un niveau, et permet d'attendre la fin de l'impulsion. Pour un déclenchement simple, les deux conviennent.

---

## 7.4 PWM

> Dans la palette et sur le canevas, ce bloc s'appelle **PWM / Servo**.

Produit un signal continu, à une fréquence et un rapport cyclique réglés. Il dure jusqu'à ce qu'on l'éteigne. Le canal est la sortie de **servo** de la carte.

![PWM sélectionnée dans la chaîne](img/editeur-chaine-pwm.png)

*Figure 4 — Un bloc PWM, sélectionné. Le canal est « Servo » et l'état est Activé. La capture date d'avant la version 0.2.30 de l'éditeur : elle montre les anciennes valeurs par défaut (50 % à 1000 Hz), et non les valeurs actuelles (7 % à 50 Hz) ni le champ **Type de servo**, qui est apparu depuis.*

### Réglages

| Réglage | Choix | Effet |
|---|---|---|
| **Canal** | **Servo** (seul choix) | La sortie de servo de la carte. |
| **État** | **Activé**, **Désactivé** | Allume ou éteint le signal. Pas de mode Impulsion. |
| **Type de servo** | **Aucun (pas de borne)** ou un type de la liste | Voir ci-dessous. Si un type est choisi, l'éditeur indique sa plage : « Plage : x à y % (50 Hz), environ z° au total ». |
| **Rapport cyclique (%)** | de 0 à 100 | La part du temps où le signal est haut. Défaut : **7**. Pour un servo, c'est lui qui règle la position. |
| **Fréquence (Hz)** | un nombre | La fréquence du signal. Défaut : **50 Hz**, la fréquence que demandent les servos courants. |
| **État au STOP** | **Désactivé** (défaut), **Activé** | L'état pris par le signal à l'arrêt de la séquence. |

### Types de servo

Un servo ne tourne que si l'impulsion qu'on lui envoie reste dans sa plage : en dehors, il force contre sa butée et peut s'abîmer. **Configuration › Types de servo…** ouvre la liste des servos connus. Chaque type a :

- un **nom** (par exemple SG90 ou TD-8120MG, les deux types fournis) ;
- une **impulsion min** et une **impulsion max**, en microsecondes (l'impulsion max doit rester sous 20 000 µs) ;
- un **angle** total, en degrés.

On ajoute un type avec **Nouveau type…**, on le change avec **Modifier**, on le retire avec **Supprimer**. L'éditeur refuse un type dont le nom est vide, dont l'impulsion min n'est pas inférieure à l'impulsion max, ou dont l'angle n'est pas positif.

Quand un **type de servo** est choisi dans le bloc PWM, l'éditeur **borne le rapport cyclique à la plage de ce type** : à la sortie du champ, et de nouveau à l'envoi du programme. Avec **Aucun**, il ne borne rien. La liste des types est enregistrée **avec le programme**. À l'ouverture d'un programme, ses types sont ajoutés à votre liste sans écraser ceux qui existent déjà.

> **Garde-fou de la carte.** Indépendamment de l'éditeur, le firmware (à partir de la version 0.3.2) force la fréquence de la sortie servo à 50 Hz et ramène le rapport cyclique **entre 3 % et 12 %** (soit 0,6 à 2,4 ms). Une valeur de 1 % est donc exécutée comme 3 %, et 20 % comme 12 %. Ce garde-fou protège les servos courants, mais il vaut aussi pour un servo qui demanderait une plage plus large : celle-ci ne sera pas atteinte.

**Règles :**

- Le signal continue tant qu'une autre commande ne l'éteint pas, ou qu'on n'arrête pas la séquence.
- **Pause** suspend la séquence, mais le signal en cours reste tel quel. **[À CONFIRMER]**
- Le PWM fournit la valeur 1 quand il est activé, 0 quand il est désactivé.

**Alimentation du servo.** Le servo est alimenté par un circuit séparé, qui se met en marche quand le bloc PWM est actif et se coupe à l'arrêt. **[À CONFIRMER sur la carte]**

---

## 7.5 Erreurs fréquentes

| Ce que vous voyez | Cause probable | Ce qu'il faut faire |
|---|---|---|
| Une impulsion dure moins longtemps que prévu | Durée supérieure à 10 s, ramenée à 10 s | Réduisez la durée, ou enchaînez deux impulsions. |
| La séquence continue avant la fin de l'impulsion | Sortie impulsion, ou Sortie numérique en mode **Non** | Utilisez une Sortie numérique en mode Impulsion avec **Oui (attendre la fin)**. |
| Une sortie reste active après Arrêter | Sortie à niveau dont l'état au STOP est **Activé** | Mettez l'état au STOP sur **Désactivé**, ou coupez l'alimentation du circuit (chapitre 1). |
| Le fil ne se crée pas entre une Sortie impulsion et un Comparer | La Sortie impulsion ne fournit pas de valeur | Reliez plutôt une Sortie numérique (hors mode Impulsion). |

---

## À vérifier avant la publication de ce chapitre

- Canal **Relais** : précision réelle d'une impulsion courte (point marqué [À CONFIRMER]).
- Comportement de **Pause** sur un PWM en cours (point marqué [À CONFIRMER]).
- Alimentation du servo et son état à l'arrêt (point marqué [À CONFIRMER]).
- Captures avec la carte branchée : impulsion en cours, sortie activée, PWM réel. **[À FAIRE]**
