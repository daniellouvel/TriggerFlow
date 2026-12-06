# Chapitre 4 — Blocs de contrôle

Les blocs de contrôle organisent le déroulement d'un programme : où il commence, où il finit, combien de fois une partie se répète, et quelles branches sont suivies selon une condition. Ils ne pilotent aucun appareil eux-mêmes. Ce sont les blocs que vous placez entre les blocs qui agissent.

Cette famille compte huit blocs, dans la palette **CONTRÔLE** : **Départ**, **Fin**, **Boucle**, **Variable**, **Comparer**, **Logique**, **Non** et **Convergence**.

> **Brouillon à valider.** Les points marqués **[À CONFIRMER]** n'ont pas été vérifiés sur la carte.

![Blocs de contrôle, schémas de principe](img/ch4-schema-controle.svg)

*Figure 1 — Trois usages typiques : une boucle qui répète une action, une condition sur une valeur, une formule sur plusieurs entrées. Schéma de principe, pas une capture.*

---

## 4.1 Les règles qui s'appliquent à tous les blocs

- **Un programme part de Départ et finit par Fin.** L'éditeur signale un programme sans l'un ou l'autre.
- **Un bloc doit être relié à Départ.** Un bloc isolé fait apparaître un bandeau d'avertissement : « N bloc(s) inaccessible(s) depuis Départ ». Le programme peut quand même être envoyé, mais ce bloc ne s'exécutera jamais : corrigez-le avant.
- **Une boucle ne se fait que par un bloc Boucle.** Une liaison qui revient en arrière hors d'une Boucle est signalée comme « boucle non explicite ».
- **Plusieurs fils peuvent arriver sur un même bloc.** L'éditeur attend alors que toutes les branches soient arrivées avant de continuer, sauf pour **Convergence** et **Logique** (voir plus bas).

Pour relier deux blocs, tirez un fil depuis la sortie d'un bloc jusqu'à l'entrée du suivant.

---

## 4.2 Départ

![Bloc Départ dans la palette](img/editeur-vue-generale.png)

*Figure 2 — Le canevas au premier lancement : Départ, puis Fin. Ce sont les deux blocs de départ de tout programme.*

- **Rôle** : point d'entrée unique du programme. Il n'a pas d'entrée, une seule sortie.
- **Un seul par programme.** La palette l'affiche en grisé quand il est déjà posé.
- **Réglages** : le **mode tir** (voir ci-dessous). Par défaut, il est désactivé et le bloc n'a rien d'autre à régler.

### Le mode tir

Le mode tir sert aux prises de vue où l'on veut que la carte soit **au plus calme possible** pendant la séquence. Quand il est activé, la carte **coupe son réseau Wi-Fi** pendant que le programme tourne, puis le rallume à la fin. Sans Wi-Fi, la carte n'a plus de communication radio à gérer pendant que les flashs, les vannes et l'appareil photo sont commandés.

| Réglage | Choix | Effet |
|---|---|---|
| **Mode tir** | **Non (Wi-Fi allumé)** (défaut), **Oui (Wi-Fi coupé pendant l'exécution)** | Active la coupure du Wi-Fi pendant la séquence. |
| **Wi-Fi coupé au plus (min, 0 = sans limite)** | un nombre entier de minutes, de 0 à 1440. Défaut : 5 | Visible seulement en mode tir. Au bout de ce délai, le Wi-Fi revient **même si le programme tourne encore**. Avec 0, il ne revient qu'à la fin du programme. |

**Ce qui se passe, dans l'ordre :**

1. Vous envoyez le programme et vous le démarrez, depuis l'éditeur ou depuis le téléphone.
2. Une demi-seconde après le départ, la carte coupe son Wi-Fi. Si le programme contient des prises connectées, elle commence par envoyer les commandes de prise du début (au plus 2,5 secondes d'attente de plus).
3. Le téléphone perd la liaison avec la carte : c'est normal. La page web affiche « Mode tir en cours ».
4. Quand le programme se termine ou qu'on l'arrête, le Wi-Fi revient. Le téléphone se reconnecte de lui-même au bout de quelques secondes (4 à 11 secondes relevées à l'essai).

> **Arrêter un programme pendant le tir.** Sans Wi-Fi, le téléphone ne peut plus rien commander. Les boutons de la carte sont dans le boîtier, donc inaccessibles. Il reste l'éditeur branché en **USB** (bouton **Arrêter**) ou la coupure de l'alimentation. C'est pour cela que le délai « Wi-Fi coupé au plus » existe : passé ce délai, le Wi-Fi revient et le téléphone peut arrêter le programme. **Ne mettez 0 (sans limite) que pour un programme qui se termine de lui-même.** Un programme sans fin, avec 0, ne pourra plus être arrêté que par l'USB.

> **Prises connectées pendant le tir.** Une prise ne peut être commandée que si le Wi-Fi est allumé. Une commande donnée pendant la coupure est **gardée**, et part au retour du Wi-Fi, avec quelques secondes de retard (la prise doit d'abord se reconnecter, ce qui a pris de 5 à 20 secondes à l'essai). L'éditeur affiche un avertissement « Mode tir : les prises sont commandées avant la coupure du Wi-Fi… » quand un programme en mode tir contient une prise (voir le chapitre 8, section 8.4).

> **Ce qui est mesuré, et ce qui ne l'est pas.** La coupure et le retour du Wi-Fi ont été vérifiés sur la carte. L'effet du mode tir sur la précision des flashs et des vannes **n'est pas établi** : les mesures disponibles sont dans `docs/09-strategie-test-timing.md`. N'activez pas le mode tir en comptant sur un gain de précision.

L'éditeur refuse un programme dont la durée maximale n'est pas un nombre entier de minutes entre 0 et 1440 (bandeau rouge « Mode tir : durée maximale à donner en minutes entières, de 0 à 1440 »). Un firmware plus ancien que la version 0.3.8 ignore ce réglage : le Wi-Fi reste alors allumé.

---

## 4.3 Fin

- **Rôle** : termine la branche qui y arrive. Les autres branches continuent.
- **Plusieurs fils peuvent arriver sur un même Fin** : il attend que toutes les branches arrivent, puis termine le programme. Vous n'avez donc pas besoin d'un Fin par branche.
- **Réglages** : aucun.

> Le Fin n'arrête pas les appareils. Pour couper les sorties à la main, utilisez **Arrêter** (chapitre 2).

---

## 4.4 Boucle

Répète la partie du programme branchée sur la sortie **continue**, un nombre de fois réglé. Quand le compte est atteint, la séquence part par la sortie **done**.

![Boucle branchée sur le canevas](img/editeur-chaine-boucle.png)

*Figure 3 — Une boucle reliée : Départ, puis Boucle. La sortie **continue** va vers une Sortie numérique, dont le fil revient sur l'entrée de la Boucle. La sortie **done** va vers Fin. Le nombre d'itérations (3 par défaut) se règle dans le panneau de droite.*

| Élément | Rôle |
|---|---|
| **Entrée** | Reçoit le fil venant de la partie précédente. |
| **continue** (sortie) | Part vers le corps de la boucle, c'est-à-dire les blocs à répéter. |
| **done** (sortie) | Part vers la suite, une fois la boucle terminée. |
| **Nombre d'itérations** | Combien de fois le corps tourne. Défaut : 3. |

**Pour construire une boucle :**

1. Posez une **Boucle**, puis reliez-la à la suite du programme.
2. Sur la sortie **continue**, branchez les blocs à répéter (par exemple une Vanne et un Délai).
3. **Reliez la dernière étape du corps à l'entrée de la Boucle elle-même.** C'est ce fil de retour qui fait tourner la boucle.
4. Sur la sortie **done**, branchez la suite (ou un Fin).

> Le fil de retour est le seul moyen de répéter une partie : les blocs ne se répètent pas tout seuls. Sans ce fil, le corps ne tourne qu'une fois.

Avec 3, le corps est exécuté trois fois, puis la séquence part par **done**. **[À CONFIRMER : vérifier sur la carte le nombre exact de passages avec une vanne dont l'état est visible]**

---

## 4.5 Variable

Le bloc **Variable** fournit une valeur à d'autres blocs. Il ne pilote rien.

![Variable reliée au départ](img/editeur-chaine-comparer.png)

*Figure 4 — Une Variable reliée juste après Départ, en haut de la chaîne. Elle affiche sa valeur sur le bloc (« = 0 »). Son mode et sa valeur se règlent dans le panneau de droite.*

Trois modes :

| Mode | Ce qu'il fait |
|---|---|
| **Constante** | Fournit la valeur tapée dans le champ **Valeur** (0 par défaut). |
| **Capturer une entrée numérique** | Lit l'entrée choisie au moment où le bloc est atteint : 0 ou 1. |
| **Capturer une entrée analogique** | Lit la tension de l'entrée choisie au moment où le bloc est atteint. |

Points importants :

- **La capture se fait une seule fois**, quand la séquence passe par le bloc. Ce n'est pas une lecture continue.
- La valeur est celle **de ce bloc Variable**. Les blocs qui la lisent (**Comparer**, **Logique**, **Non**) la reçoivent telle qu'elle est au moment de leur lecture. Elle ne change que si le bloc Variable est de nouveau exécuté.
- Pour le mode capture, choisissez le canal parmi les entrées de la carte (chapitre 6).

---

## 4.6 Comparer

Compare une valeur à un seuil, et choisit une branche : **true** si la comparaison est vraie, **false** sinon.

![Comparer relié à une Variable](img/editeur-chaine-comparer.png)

*Figure 5 — Un Comparer, sélectionné, relié à la Variable. Sa sortie **true** va vers une Sortie numérique, **false** directement vers Fin. Le panneau affiche l'opérateur (par défaut « supérieur à ») et le seuil (500).*

| Réglage | Choix |
|---|---|
| **Opérateur** | = égal à, ≠ différent de, < inférieur à, > supérieur à, ≤ inférieur ou égal à, ≥ supérieur ou égal à |
| **Seuil** | Le nombre auquel la valeur est comparée. |

**Ce qu'il compare** : la valeur du bloc relié à son entrée. Ce bloc doit fournir une valeur : une **Variable**, un **Délai**, une **Vanne** ou une **Sortie numérique**. Si vous essayez de relier un bloc qui ne fournit pas de valeur (par exemple un Fin), **le fil ne se crée pas**.

Exemple : une Variable en mode *Capturer une entrée numérique* relie son fil à Comparer (opérateur =, seuil 1). La branche **true** s'exécute si l'entrée était à 1.

---

## 4.7 Logique

Calcule une formule sur jusqu'à quatre valeurs, et choisit une branche : **true** ou **false**.

![Logique reliée au départ](img/editeur-chaine-logique.png)

*Figure 6 — Une Logique reliée : la Variable est branchée sur l'entrée **a**. Le champ **Formule** contient `a+b` (défaut). Les quatre entrées **a, b, c, d** sont en haut du bloc.*

**Les entrées** sont nommées **a**, **b**, **c** et **d**. Chaque lettre reçoit **au plus un fil**. Un fil vers une lettre déjà reliée est refusé. Pour une Logique, la séquence entre aussi par une lettre : c'est la liaison qui arrive sur **a** (dans la figure 6) qui fait avancer le programme. Il n'y a pas d'entrée séparée pour la séquence.

**La formule** s'écrit avec :

| Signe | Sens |
|---|---|
| `.` | ET |
| `+` | OU |
| `!` | NON |
| `( )` | parenthèses |

Le ET est prioritaire sur le OU : `a+b.c` se lit `a OU (b ET c)`. Utilisez les parenthèses dès qu'il y a un doute : `(a+b).c` n'est pas la même chose.

**Une lettre sans fil vaut 0 (faux)**. Une formule qui parle de `c` alors que rien n'est relié à `c` raisonne donc avec `c = faux`.

**La formule se calcule dès que son résultat est connu.** Exemple : avec `a+b`, si `a` est vrai, le résultat est vrai dès son arrivée, sans attendre `b`. Dans ce cas, la branche **true** part tout de suite, et les arrivées ultérieures sont ignorées. C'est utile quand `b` est une entrée qui ne se déclenche jamais.

> **Attention.** Si une lettre dont dépend le résultat est reliée à une entrée qui ne se déclenche jamais (une cellule absente, par exemple), la formule attend indéfiniment et la séquence reste en cours. Testez chaque formule sur la carte avant de compter dessus.

---

## 4.8 Non

Inverse une valeur : **true** si la valeur du bloc relié est **nulle** (0), **false** sinon.

- Entrée : un bloc qui fournit une valeur, comme une Variable.
- Deux sorties : **true** et **false**.
- Réglages : aucun.

Le bloc **Non** équivaut à une formule `!a` dans **Logique**. Utilisez l'un ou l'autre selon ce qui se lit le mieux.

---

## 4.9 Convergence

Réunit plusieurs branches en une seule, **sans attendre** qu'elles soient toutes arrivées.

- Dès qu'une branche arrive, la séquence continue par la sortie du bloc.
- Les arrivées suivantes, de la même passe, sont ignorées.
- Le symbole affiché sur le bloc est « ≥ 1 » : un OU appliqué au flux d'exécution.

**Exemple** : deux branches, une vanne suivie d'un Délai de 50 ms, et une autre suivie d'un Délai de 300 ms, doivent rejoindre une même Vanne de sortie. Avec **Convergence**, la suite part dès que la branche la plus rapide arrive ; la branche la plus lente est ignorée à son arrivée.

> **Différence avec les autres blocs.** Un bloc normal qui reçoit deux fils attend les deux. Convergence ne fait pas cela : c'est le seul moyen de dire « la première qui arrive suffit ».

---

## 4.10 Ce que la carte fait avec ces blocs

- Les blocs de contrôle n'ont pas de temps propre : une Boucle ou une Logique se calcule à l'instant où une branche arrive.
- Une **valeur** (Variable, Vanne, Délai, Comparer…) est la **dernière valeur calculée** par le bloc, au moment où il est lu. Si le bloc n'a pas encore été exécuté, sa valeur est 0.
- Un bloc qui fournit une valeur doit être exécuté **avant** le bloc qui la lit. Si ce n'est pas le cas, la lecture donne 0. L'éditeur signale cette situation par un contour pointillé bleu sur le bloc qui lit la valeur. **[À CONFIRMER : contour visible sur la carte]**

---

## 4.11 Ce qui a changé

Ces blocs ont évolué au fil des versions. Un programme ancien qui utilise un bloc retiré est refusé à l'envoi, avec un message d'erreur :

- **Si** est remplacé par **Logique** (formule `a`).
- **ET** et **OU** sont remplacés par **Logique** (formules `a.b` et `a+b`).
- **Compteur** est remplacé par **Boucle**.

---

## À vérifier avant la publication de ce chapitre

- Nombre exact de passages d'une Boucle sur la carte (point marqué [À CONFIRMER]).
- Avertissement affiché pour une valeur lue avant d'être produite (point marqué [À CONFIRMER]).
- Comportement d'une Logique avec une lettre dont la source ne se déclenche jamais, sur la carte. **[À FAIRE]**
- Captures d'un programme complet avec boucle et branches reliées : elles nécessitent un programme construit à la main (glisser-déposer et fils), puis capturé dans l'éditeur. **[À FAIRE]**
