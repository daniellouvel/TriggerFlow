# Chapitre 5 — Blocs temporels

Les blocs temporels font attendre la séquence. Il y en a deux dans la palette **TEMPOREL** : **Délai**, qui attend une durée réglée, et **Délai calculé**, qui attend le moment où un objet mesuré arrive à une cible.

> **Brouillon à valider.** Les points marqués **[À CONFIRMER]** n'ont pas été vérifiés sur la carte. **Les mesures de précision sont partielles** : ce chapitre décrit ce que le bloc fait, et la section 5.4 donne les écarts relevés, avec leurs limites.

---

## 5.1 Délai

Attend une durée, puis passe à la suite du programme.

![Délai relié entre Départ et Fin](img/editeur-chaine-delai.png)

*Figure 1 — Un Délai relié entre Départ et Fin, sélectionné. Son panneau affiche la durée (20 ms par défaut), l'unité, et le réglage « Réglable en prise de vue ».*

| Réglage | Choix | Effet |
|---|---|---|
| **Durée** | un nombre | Le temps d'attente. |
| **Unité** | **us** (µs), **ms**, **s** | L'unité de la durée. Défaut : ms. |
| **Réglable en prise de vue** | **Non** / **Oui (panneau Prise de vue)** | Si **Oui**, la durée peut être ajustée pendant les essais (section 5.3). |

**Règles à connaître :**

- La durée est comptée **à partir du moment où la séquence arrive au bloc**. Un Délai de 2 s placé après une autre étape attend 2 s après cette étape, pas 2 s depuis le départ du programme. Pour un délai depuis le départ, placez-le sur une branche qui part de **Départ**.
- La durée doit être comprise entre **0** et **30 minutes**. Une valeur négative, ou au-delà de 30 minutes, fait apparaître le bloc en alerte, et le programme est refusé à l'envoi.
- Un Délai ne fait rien d'autre que d'attendre : il ne pilote aucune sortie.

**Sortie « temps atteint »** : une fois le délai écoulé, le bloc fournit la valeur **1**. Avant, la valeur est **0**. Vous pouvez relier cette sortie à un bloc qui lit une valeur (**Comparer**, **Logique**, **Non**) : la valeur devient 1 au moment où le délai est écoulé. Voir le chapitre 4, section 4.10 pour la règle de lecture d'une valeur.

**Exemple** : une vanne s'ouvre, un Délai de 200 ms attend, puis la vanne se ferme. Le Délai se place entre les deux blocs Vanne.

---

## 5.2 Délai calculé

Attend le moment où un objet arrive à une cible placée plus bas (ou plus loin), à partir de sa vitesse mesurée. Il sert à déclencher un flash au bon instant, quand l'objet passe devant un premier capteur puis un second.

![Schéma : chronomètre, délai calculé, flash](img/ch5-schema-delai-calcule.svg)

*Figure 2 — Principe. Les deux cellules mesurent le temps que l'objet met à passer de l'une à l'autre. Le Délai calculé en déduit le temps pour atteindre la cible. Schéma de principe, pas une capture.*

![Chaîne Entrée, Chronomètre, Délai calculé](img/editeur-chaine-delai-calcule.png)

*Figure 3 — La chaîne complète : Départ, Entrée, Chronomètre, puis Délai calculé, sélectionné. Le fil « mesuré » du Chronomètre alimente le Délai calculé. Le panneau **Prise de vue** s'ouvre sous ses réglages lorsque la carte est connectée.*

### Ce qui doit précéder le bloc

Un Délai calculé **doit suivre directement un Chronomètre**, relié à la sortie **mesuré** de celui-ci. Sans cela, la carte refuse le programme à l'envoi, avec le message : « Un Délai calculé doit suivre un Chronomètre. » Le Chronomètre est décrit au chapitre 6.

### Réglages

| Réglage | Ce que c'est |
|---|---|
| **Distance de la cible après le 2e capteur (mm)** | La distance entre le second capteur et l'endroit où le flash doit partir. |
| **Mouvement** | **Vitesse constante** (plomb, objet lancé) ou **Chute libre** (goutte, objet lâché). |
| **Compenser le retard de** | **Aucun flash**, ou le flash / la vanne dont le retard doit être retiré (voir ci-dessous). |
| **Correction (µs, retirée du délai)** | Un décalage fixe, retiré du délai. Positif = le bloc part plus tôt. |

### Le calcul

- **Vitesse constante** : le délai est proportionnel à la distance. Si l'objet a mis 10 ms entre les deux cellules, séparées de 100 mm, et que la cible est à 200 mm après la seconde, le délai est de 20 ms.
- **Chute libre** : l'objet accélère sous la pesanteur, donc il arrive plus vite qu'à vitesse constante. Le calcul en tient compte. Exemple : pour une goutte à 1 m/s et une cible 200 mm plus bas, le délai est d'environ **120 ms**, contre 200 ms si l'on supposait une vitesse constante. Utilisez **Chute libre** pour une goutte.

Pour régler le bon mouvement, faites un essai avec un objet réel et comparez le flash à l'objet. Le bon réglage est celui qui donne une photo nette.

### Compenser le retard d'un flash ou d'une vanne

Un flash ou une vanne ne réagit pas à l'instant où on lui envoie l'ordre : il a un **retard** propre. Le champ **Compenser le retard de** retire ce retard du délai, pour que le flash réellement éclaire l'objet au bon moment.

- Choisissez le flash (Flash 1 à 4) ou la vanne (Vanne 1 à 6) qui est branché sur la sortie.
- Le retard vient de la bibliothèque des **Flashs** et des **Électrovannes** (chapitre 3, section 3.7). **Sans étalonnage ni saisie manuelle**, le retard n'est pas connu et ne peut pas être retiré.

### Le délai ne peut pas être grand

Le délai calculé est plafonné à **10 s**. Un délai négatif (cible trop proche, ou correction supérieure au trajet) part tout de suite. **[À CONFIRMER : comportement exact sur la carte]**

### Ajuster pendant les essais

Le bloc apparaît dans le panneau **Prise de vue** (sous les réglages du bloc). Vous pouvez y avancer ou reculer le déclenchement d'un petit pas, sans renvoyer le programme :

- **Plus tôt** / **Plus tard** : pas de 1, 10 ou 100 µs, ou les flèches ← et → du clavier ;
- **Garder dans le programme** : reporte la correction dans le réglage du bloc (à renvoyer ensuite) ;
- **Garder pour le flash** : corrige le retard de ce flash dans la bibliothèque des flashs de ce navigateur.

Une correction non gardée disparaît au prochain envoi du programme, après confirmation.

> Le panneau Prise de vue demande une carte connectée pour être modifié en direct.

---

## 5.3 Réglable en prise de vue (Délai réglable)

Ce réglage existe sur **Délai**, et peut être pris par défaut pour chaque nouveau bloc (chapitre 3, section 3.6). Il ne change pas le fonctionnement : il ajoute seulement le bloc au panneau **Prise de vue**, où l'on règle le décalage pendant les essais.

---

## 5.4 Précision

Les blocs temporels reposent sur les minuteurs matériels de la carte, pas sur l'ordinateur : une fois le programme envoyé, la précision ne dépend ni de l'éditeur ni du câble USB.

**Ce qui a été mesuré** (décembre 2026, analyseur logique sur la carte V3, firmware 0.3.11 à 0.3.14, Wi-Fi actif avec deux clients connectés ou coupé selon le cas ; le détail et les conditions exactes sont dans `docs/09-strategie-test-timing.md`, section 9.4) :

| Mesure | Résultat (médiane) | Conditions |
|---|---|---|
| Entrée → impulsion de flash, sans délai | environ **6 µs** (6,25 µs, pire valeur 7,5 µs) | Flash 1, firmware 0.3.10, Wi-Fi actif, 10 000 mesures ; 6,00 µs en mode tir avec le firmware 0.3.11 (2 499 mesures) |
| Délai de 1 ms entre l'entrée et le flash | le flash part **environ 6 µs après** les 1 ms réglées (+6,25 µs) | Flash 1, firmware 0.3.11, Wi-Fi actif avec deux clients |
| Entrée → ouverture d'une vanne | environ **25 µs** | Vanne lancée par le moteur après une condition, firmware 0.3.11 et 0.3.12 |
| Flash après une jonction de délais (barrière ou Convergence) | environ **8 à 9 µs** de plus que la date prévue | Firmware 0.3.14 |
| Premier signal d'entrée après une pause suivie d'une reprise | environ **6 µs** | Firmware 0.3.13 |

**Ce qui n'est pas mesuré :** la dérive de l'horloge sur de longues durées (en ppm), les autres sorties, la consommation, et toute mesure avec un programme complexe. **Un retard d'environ 11 µs, une fois par seconde, a été vu sur une vanne lancée par le moteur le 3 décembre ; il n'a pas été revu le 4 décembre et sa cause est inconnue.** Ces valeurs sont celles d'une carte, d'un montage et d'un jour : elles ne sont **pas garanties**. Pour une prise de vue où la microseconde compte, mesurez avec votre propre montage.

Un délai est aussi limité par le matériel de sortie : un flash ou un appareil photo a sa propre latence, que la carte ne peut pas connaître (chapitres 8.2 et 8.3).

---

## 5.5 Erreurs fréquentes

| Ce que vous voyez | Cause probable | Ce qu'il faut faire |
|---|---|---|
| « Un Délai calculé doit suivre un Chronomètre » | Pas de Chronomètre juste avant | Placez un Chronomètre, relié à sa sortie **mesuré**. |
| Bloc Délai en alerte | Durée négative ou plus de 30 min | Corrigez la durée. |
| Le flash part trop tôt ou trop tard | Mauvais mouvement, ou retard non compensé | Choisissez le bon mouvement, puis **Compenser le retard de** avec un flash étalonné. |
| La séquence attend longtemps | Délai calculé trop long, ou capteur qui ne se déclenche pas | Vérifiez la distance et l'alignement des cellules. |

---

## À vérifier avant la publication de ce chapitre

- Le plafond de 10 s du Délai calculé et le comportement d'un délai négatif sur la carte (point marqué [À CONFIRMER]).
- L'exemple de chute libre (120 ms) : vérifier le résultat réel avec une goutte.
- Captures d'une séquence avec Délai calculé et Chronomètre reliés : elles nécessitent un programme construit à la main, puis lancé avec la carte. **[À FAIRE]**
- Le panneau Prise de vue sans carte connectée : texte affiché et capture à compléter. **[À FAIRE]**
