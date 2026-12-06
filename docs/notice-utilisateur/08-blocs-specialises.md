# Chapitre 8 — Blocs spécialisés

Les blocs spécialisés sont des blocs de sortie et de connexion adaptés à un usage précis : une **Vanne**, un **Déclencheur flash**, un **Déclencheur caméra**, une **Prise connectée**. Ce sont des blocs de sortie génériques (chapitre 7) avec un nom, un canal dédié et, pour le flash et la vanne, une bibliothèque de matériel qui mémorise le temps de réaction de l'appareil.

Ils sont dans la palette **SPÉCIALISÉ**.

> **Brouillon à valider.** Les points marqués **[À CONFIRMER]** n'ont pas été vérifiés sur la carte.

> **Sécurité.** Vanne, flash et appareil photo se branchent sur leur circuit de puissance séparé, alimenté à part (chapitre 1, section 1.2). Ne reliez jamais directement une de ces charges à la carte. Testez d'abord sans charge réelle, avec une LED et sa résistance, comme le conseille l'équipe de développement.

![Chaîne de blocs spécialisés](img/editeur-chaine-vanne.png)

*Figure 1 — La chaîne : Départ, Vanne, Déclencheur flash, Déclencheur caméra, Fin. La Vanne est sélectionnée : son panneau affiche le canal, l'état, l'état au STOP et le modèle d'électrovanne.*

---

## 8.1 Vanne

Commande une électrovanne sur l'une des six sorties **Vanne 1 à Vanne 6**. C'est une sortie qui maintient son niveau, comme la Sortie numérique (chapitre 7).

### Réglages

| Réglage | Choix | Effet |
|---|---|---|
| **Canal** | Vanne 1 à Vanne 6 | La sortie physique. |
| **État** | **Activé**, **Désactivé**, **Impulsion** | Ouvrir, fermer, ou envoyer une impulsion d'ouverture. |
| **Durée d'impulsion** | un nombre, unité µs, ms ou s | Visible en mode **Impulsion**. Plafond : 10 s. |
| **Attendre la fin de l'impulsion** | Non / Oui | Visible en mode **Impulsion** (chapitre 7, section 7.2). |
| **Réglable en prise de vue** | Non / Oui | Si **Oui**, la durée peut être ajustée pendant les essais (chapitre 5). |
| **État au STOP** | **Désactivé** (défaut), **Activé** | Hors mode Impulsion. L'état que prend la vanne à l'arrêt. |

**Le modèle de vanne** s'ajoute dans le panneau **Électrovanne**, sous les réglages du bloc :

- **Modèle** : le modèle enregistré dans la bibliothèque (voir 8.5), ou **Sans configuration**.
- **Temps de réponse à l'ouverture (ms)** : le délai que met la vanne à s'ouvrir après l'ordre. Il est rempli à partir du modèle.
- **Enregistrer dans la configuration** : mémorise le modèle choisi pour cette sortie.

**En mode Impulsion**, le panneau Électrovanne affiche la durée réelle de commande, par exemple : « Impulsion : la carte commande la vanne pendant 120 ms (100 ms + 20 ms de temps de réponse). La vanne s'ouvre à l'heure prévue et reste ouverte 100 ms. » Autrement dit, la carte **avance** l'ordre du temps de réponse de la vanne et **l'allonge d'autant**. La vanne s'ouvre à l'instant du programme et reste ouverte la durée que vous avez saisie. Ne retranchez donc pas vous-même le temps de réponse de la durée d'impulsion.

Ce temps de réponse sert au **Délai calculé** : il permet de compenser le retard de la vanne pour que le liquide arrive au bon moment (chapitre 5, section 5.2).

> **Attention à l'unité.** Le temps de réponse est en **millisecondes**. Une valeur de 0,02, ou une valeur de plusieurs milliers, est probablement une erreur d'unité. L'éditeur affiche alors un avertissement.

---

## 8.2 Déclencheur flash

Envoie une impulsion au flash, sur l'une des quatre sorties **Flash 1 à Flash 4**. Son réglage par défaut est **Impulsion** de 100 µs.

![Déclencheur flash sélectionné](img/editeur-chaine-flash.png)

*Figure 2 — Le Déclencheur flash sélectionné. Le panneau **Flash et retard** s'affiche sous les réglages, avec le flash branché sur cette sortie et sa puissance.*

> **Tension de synchro du flash : à mesurer avant tout branchement.**
> La sortie flash de la carte ne supporte que **24 V** au maximum. Certains anciens flashs présentent 100 à 400 V sur leur contact de synchro, ce qui détruirait la sortie de la carte.
> 1. Mesurez la tension de synchro de chaque flash, au multimètre, flash allumé et hors tension de l'appareil qui le déclenche.
> 2. **Au-delà de 24 V**, ne branchez pas le flash directement. Il faut un adaptateur **Safe-Sync** (boîtier externe à isolation optique, avec sa propre pile). **Ce boîtier est au stade de projet** : il n'est pas encore fabriqué ni mesuré. **[À CONFIRMER : disponibilité]**
> 3. Tant que vous n'avez pas l'adaptateur, n'utilisez que des flashs dont la synchro est en dessous de 24 V.

### Réglages

| Réglage | Choix | Effet |
|---|---|---|
| **Canal** | Flash 1 à Flash 4 | La sortie du flash. |
| **État** | **Impulsion** (défaut), **Activé**, **Désactivé** | Une impulsion, ou un niveau maintenu. |
| **Durée d'impulsion** | défaut 100 µs | Visible en mode Impulsion. Plafond : 10 s. |
| **Attendre la fin de l'impulsion** | Non / Oui | Visible en mode Impulsion. |
| **Réglable en prise de vue** | Non / Oui | Ajustement du déclenchement pendant les essais (chapitre 5). |
| **État au STOP** | Désactivé (défaut), Activé | Hors mode Impulsion. |

### Le panneau « Flash et retard »

Le flash ne réagit pas à l'instant où il reçoit l'ordre : il a un **retard**, qui dépend de la puissance réglée sur le flash. Le panneau relie la sortie à un flash de la bibliothèque et à une puissance :

- **Flash** : le flash branché, choisi dans la bibliothèque (voir 8.6), ou **Sans configuration (aucun retard)** ;
- **Puissance** : de **1/1** (pleine puissance) à **1/128**, les fractions proposées dans la liste ;
- **Retard** : affiché en µs, avec la mention **estimé** si la puissance n'a pas été étalonnée ;
- **Enregistrer dans la configuration** : écrit le choix dans le programme, pour que le Délai calculé puisse retirer ce retard.

> **Puissance réelle.** Si vous changez la puissance sur le flash lui-même, changez-la aussi dans le panneau. Un retard calculé pour une autre puissance fait partir le flash au mauvais moment.

Quand la puissance n'a pas été étalonnée, le retard est une **estimation** entre les puissances mesurées les plus proches. Étalonnez le flash (8.6) pour un résultat fiable.

---

## 8.3 Déclencheur caméra

Envoie une impulsion à l'appareil photo, sur la sortie **Déclencheur**. Une seconde sortie, **Mise au point**, est disponible pour un câble de mise au point. **[À CONFIRMER : usage réel de la sortie Mise au point avec l'appareil]**

![Déclencheur caméra sélectionné](img/editeur-chaine-camera.png)

*Figure 3 — Le Déclencheur caméra sélectionné dans la chaîne : canal Déclencheur, impulsion de 5 ms par défaut.*

### Réglages

| Réglage | Choix | Effet |
|---|---|---|
| **Canal** | Déclencheur, Mise au point | La sortie de l'appareil photo. |
| **État** | **Impulsion** (défaut), Activé, Désactivé | |
| **Durée d'impulsion** | défaut 5 ms | Visible en mode Impulsion. Plafond : 10 s. |
| **Attendre la fin de l'impulsion** | Non / Oui | Visible en mode Impulsion. |
| **État au STOP** | Désactivé (défaut), Activé | Hors mode Impulsion. |

Le Déclencheur caméra n'a pas de réglage « Réglable en prise de vue ».

> **Latence de l'appareil photo.** La carte envoie l'impulsion au moment voulu, mais l'appareil a sa propre latence d'obturation. Mesurez-la avec votre appareil avant de compter sur un instant précis.

---

## 8.4 Prise connectée

Allume ou éteint une prise Wi-Fi Shelly Plug S, placée ailleurs que sur la carte : une lampe, un ventilateur, une lumière de studio. La prise se choisit par son **nom**, dans la liste que vous avez créée (chapitre 3, section 3.3).

![Prise connectée sélectionnée](img/editeur-chaine-prise.png)

*Figure 4 — Un bloc Prise connectée posé entre Départ et Fin. Sans prise dans la liste, le champ affiche « Aucune prise définie ».*

### Réglages

| Réglage | Choix | Effet |
|---|---|---|
| **Prise** | une prise de la liste | La prise à commander. |
| **Action** | **Allumer** / **Éteindre** | L'ordre envoyé à la prise. Défaut : Éteindre. |

**Ce qu'il faut savoir :**

- **La séquence ne s'arrête pas pour la prise.** L'ordre part sur le réseau de la carte, et le programme continue. Le temps de la prise ne s'ajoute pas à la séquence.
- **Si la prise ne répond pas**, un événement « Commande non acquittée par la prise » apparaît dans le journal (chapitre 2, section 2.5). La séquence continue quand même.
- **Une prise absente de la liste**, sans nom, ou à adresse invalide, fait refuser le programme à l'envoi. Vérifiez la liste (chapitre 3).
- **À la main, hors séquence** : la prise peut aussi être commandée depuis le moniteur d'E/S, en mode manuel (chapitre 2, section 2.10). Cette commande demande le firmware 0.3.1 ou plus.
- **Pour que la prise réagisse**, elle doit être connectée au réseau de la carte (chapitre 1, section 1.3).
- **En mode tir** (chapitre 4, section 4.2), le Wi-Fi de la carte est coupé pendant le programme, et la prise ne peut plus être jointe. Les commandes données **au début** du programme partent avant la coupure. Une commande donnée **pendant** le tir est **gardée** et part à la fin, au retour du Wi-Fi, avec quelques secondes de retard : la carte la renvoie chaque seconde pendant 30 secondes, le temps que la prise se reconnecte. L'éditeur le signale par un avertissement. N'utilisez donc pas une prise pour un instant précis pendant un tir ; servez-vous-en pour allumer ou éteindre avant et après.

---

## 8.5 Bibliothèque des électrovannes

**Configuration › Électrovannes** ouvre la bibliothèque des modèles de vanne.

![Bibliothèque des électrovannes](img/v2-bibliotheque-electrovannes.png)

*Figure 5 — La fenêtre Électrovannes, à l'état initial : aucun modèle enregistré, aucune vanne configurée. Le modèle et le temps de réponse de chaque sortie se règlent ici.*

La fenêtre se divise en trois parties :

1. **Vannes du programme** : pour chaque sortie Vanne 1 à 6, le modèle installé. Le temps d'ouverture correspondant s'affiche à droite.
2. **Nouveau modèle** : un **nom**, un **temps de réponse à l'ouverture** en millisecondes (20 ms par défaut), et la **sortie par défaut** à laquelle ce modèle est proposé. Cliquez sur **Ajouter et utiliser ce modèle**.
3. **Modèles enregistrés** : la liste de vos modèles, avec les boutons Modifier et Supprimer. **Importer la bibliothèque** et **Exporter la bibliothèque** permettent de la sauvegarder ou de la transférer.

> Le modèle se choisit dans le panneau de la Vanne (8.1). Son temps de réponse est recopié dans le bloc, et le programme garde une copie de ce temps.

---

## 8.6 Bibliothèque des flashs et étalonnage

**Configuration › Flashs** ouvre la fenêtre des flashs.

![Fenêtre Flashs](img/v2-bibliotheque-flashs.png)

*Figure 6 — La fenêtre Flashs, à l'état initial. En haut, le flash branché sur chaque sortie ; en dessous, l'étalonnage, avec deux modes : **Série de calibrage** et **Saisie à la main**.*

**Flashs du programme** : pour chaque sortie Flash 1 à 4, le flash et sa puissance, avec le retard qui en découle. Ce retard est retiré par les Délais calculés (chapitre 5).

**Étalonner** : mesurer le retard d'un flash pour une puissance donnée. Deux modes sont proposés, par les boutons en haut de la section :

- **Série de calibrage** : la carte mesure le retard, éclair par éclair.
- **Saisie à la main** : vous entrez vous-même un retard connu (voir plus bas).

**Série de calibrage** :

1. Donnez un **nom** au flash, par exemple le modèle de votre appareil.
2. Réglez le flash sur la **Puissance** indiquée (1/16 par défaut), et branchez-le sur la **Sortie** choisie.
3. Renseignez l'**Impulsion par défaut (ms)** : la durée d'impulsion envoyée au flash pendant la série. Elle est pré-remplie avec la valeur de la sortie.
4. Placez un **capteur de lumière** face au flash, branché sur une entrée (**Capteur de lumière**, par exemple Entrée 1). Réglez son **Seuil** (1650 mV par défaut) et son **Front**.
5. Lancez la série. Le boîtier tire les éclairs un par un, et mesure le temps jusqu'à l'éclair. Le champ **Retard** affiche le résultat, « mesuré par la série ».
6. Enregistrez le flash dans la bibliothèque : la moyenne, le minimum et le maximum sont gardés. **[À CONFIRMER : nombre d'éclairs et intervalle entre deux éclairs, non visibles sur la fenêtre actuelle]**

> **Attention.** La série **déclenche le flash** plusieurs fois. Ne la lancez que sur une sortie qui commande un flash. Lancer une série exige une carte connectée **[À CONFIRMER]**.

**Saisie à la main** : si vous connaissez déjà le retard d'un flash pour une puissance, saisissez-le directement, en microsecondes, sans étalonnage. Il est alors marqué **saisi** dans la bibliothèque.

**Importer** et **Exporter** la bibliothèque permettent de la transférer d'un ordinateur à un autre. La bibliothèque vit dans le navigateur de cet ordinateur.

---

## 8.7 Erreurs fréquentes

| Ce que vous voyez | Cause probable | Ce qu'il faut faire |
|---|---|---|
| Le flash part trop tôt ou trop tard | Retard non étalonné, ou puissance changée sur le flash | Étalonnez le flash, ou refaites l'enregistrement dans le panneau Flash et retard. |
| Un avertissement sur le temps de réponse de la vanne | Unité en secondes au lieu de millisecondes | Corrigez la valeur, en ms. |
| « Aucune prise définie » sur la Prise connectée | La liste des prises est vide | Ajoutez la prise dans Configuration › Prises connectées. |
| La prise ne réagit pas, et le journal dit « non acquittée » | Prise hors du réseau de la carte, ou adresse fausse | Vérifiez l'adresse et que la prise est sur le réseau de la carte. |
| La vanne reste ouverte après Arrêter | État au STOP sur **Activé** | Mettez l'état au STOP sur **Désactivé**, puis coupez l'alimentation de la vanne si besoin. |

---

## À vérifier avant la publication de ce chapitre

- Usage réel de la sortie **Mise au point** (point marqué [À CONFIRMER]).
- Disponibilité et mesure de l'adaptateur Safe-Sync, et tension de synchro de chaque flash utilisé. **[À CONFIRMER]**
- Précision du retard d'un flash étalonné, sur la carte. **[À FAIRE]**
- Captures avec la carte branchée : série d'étalonnage en cours, prise qui répond, vanne en impulsion. **[À FAIRE]**
- Seuil exact à partir duquel l'avertissement d'unité du temps de réponse s'affiche. **[À CONFIRMER]**
