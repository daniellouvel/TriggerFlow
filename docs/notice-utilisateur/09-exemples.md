# Chapitre 9 — Exemples de programmes

Ce chapitre présente les programmes fournis avec l'éditeur, puis un premier programme à construire soi-même. Les exemples sont un point de départ : ils ne sont pas réglés pour votre matériel.

> **Avant de lancer un exemple avec des charges réelles**, branchez d'abord une LED avec sa résistance, ou laissez les sorties débranchées. Vérifiez les canaux, les durées, et l'état au STOP de chaque bloc (chapitre 7).

---

## 9.1 Ouvrir un exemple

1. **Fichier › Exemple : …** : trois exemples sont proposés.
2. L'éditeur demande confirmation, car le programme affiché sera remplacé. Cliquez sur **OK**. Vous pouvez annuler avec **Ctrl+Z** (chapitre 2, section 2.3).
3. Le programme apparaît sur le canevas, avec son nom en haut.

Un exemple est un programme ordinaire : vous pouvez le modifier, l'enregistrer, et l'envoyer à la carte (**Envoyer au contrôleur**, puis **Démarrer**, chapitre 2).

---

## 9.2 Exemple 1 : vanne avec temps de réponse

**Ce qu'il fait.** Attend 1 seconde après le départ, puis envoie une impulsion de 100 ms à la **Vanne 1**, et termine après l'impulsion.

![Exemple : vanne avec temps de réponse](img/editeur-exemple-vanne-temps-reponse.png)

*Figure 1 — Départ, Délai de 1 s, Vanne 1 en impulsion de 100 ms, Fin. Le réglage « Attendre la fin de l'impulsion » est sur **Oui** : la séquence ne passe à Fin qu'après l'impulsion.*

**À quoi il sert.** Mesurer le temps de réponse d'une électrovanne : vous observez à quel instant la vanne réagit, par rapport au signal de 1 s. Si la vanne a un temps de réponse connu, reportez-le dans son modèle (chapitre 8, section 8.5) : un Délai calculé pourra alors le compenser (chapitre 5).

**Ce qu'il faut régler avant de l'envoyer :**
- le canal de la vanne (Vanne 1) doit correspondre à celui qui est branché ;
- la durée de l'impulsion (100 ms) doit être adaptée à votre vanne.

---

## 9.3 Exemple 2 : deux vannes synchronisées

**Ce qu'il fait.** Après 1 seconde, la **Vanne 1** et la **Vanne 2** reçoivent chacune une impulsion de 100 ms, au même instant. La séquence se termine quand les deux impulsions sont finies.

![Exemple : deux vannes synchronisées](img/editeur-exemple-deux-vannes.png)

*Figure 2 — Départ, Délai de 1 s, puis deux Vannes en parallèle, réunies sur Fin. Le bloc Fin attend les deux branches : c'est la jonction du chapitre 4.*

**À quoi il sert.** Commander deux vannes en même temps. C'est le modèle à reprendre pour tout embranchement : deux branches qui partent d'un même point, puis se rejoignent.

**Point d'attention.** Les deux vannes partent au même moment, parce qu'elles sont branchées directement sur la même sortie du Délai. Pour décaler la Vanne 2, placez un Délai entre le Délai de 1 s et elle.

---

## 9.4 Exemple 3 : déclencheur et flash

**Ce qu'il fait.** Le programme déclenche la caméra, attend 500 ms, envoie une impulsion de 100 µs au **Flash 1**, puis relâche la caméra.

![Exemple : déclencheur et flash](img/editeur-exemple-declencheur-flash-complet.png)

*Figure 3 — Départ, Déclencheur caméra (état Activé), Délai de 500 ms, Déclencheur flash (impulsion de 100 µs), Déclencheur caméra (état Désactivé), Fin.*

**Ce qu'il montre.** Le déclencheur de caméra est d'abord **Activé**, puis **Désactivé** plus tard : la caméra reste ouverte le temps que le flash parte. Le flash, lui, ne tient pas de niveau : il part en impulsion.

**Ce qu'il faut régler avant de l'utiliser :**
- Le flash de l'exemple est associé à un profil de retard qui n'existe pas forcément dans votre bibliothèque. Étalonnez votre flash (chapitre 8, section 8.6), puis affectez-le à la sortie Flash 1 : sinon le retard n'est pas compensé.
- Le comportement exact de l'appareil photo (ouverture maintenue par un niveau) dépend du modèle. Vérifiez-le avec votre appareil.

---

## 9.5 Construire un premier programme

Voici un programme simple, à faire à la main : une vanne, une attente, puis un flash.

**Objectif** : ouvrir la Vanne 1 pendant 200 ms, attendre 1 seconde, puis déclencher le Flash 1.

1. Depuis la palette, faites glisser un bloc **Vanne** sous le Départ.
2. Dans le panneau de droite, réglez : **Canal** = Vanne 1, **État** = Impulsion, **Durée** = 200 ms, **Attendre la fin de l'impulsion** = Oui.
3. Faites glisser un bloc **Délai** sous la Vanne. Durée : 1 s.
4. Faites glisser un bloc **Déclencheur flash** sous le Délai. Canal = Flash 1, État = Impulsion, Durée = 100 µs.
5. Ajoutez un bloc **Fin** sous le flash.
6. Vérifiez que la palette ne signale aucun bloc isolé (bandeau d'avertissement, chapitre 4).
7. Cliquez sur **Envoyer au contrôleur**, puis sur **Démarrer**.

> **Astuce.** Pour insérer un bloc entre deux blocs déjà reliés, faites-le glisser directement sur le fil : l'éditeur le place entre les deux et refait les liaisons.

**Conseils pour vos premiers essais**

- **Testez d'abord la Vanne seule**, sans flash ni appareil photo branchés. Cela évite les surprises (chapitre 1, section 1.2 pour le branchement).
- **Donnez un nom au programme** : le champ en haut de l'écran, à côté du logo (par exemple « Goutte test 1 »). Ce nom sert aussi au fichier exporté.
- **Donnez un nom et une couleur aux blocs importants** (par exemple « Vanne goutte » en rouge), pour retrouver du premier coup quel bloc commande quel élément (chapitre 2, section 2.9).
- **Un programme qui n'a pas été envoyé au contrôleur ne tourne pas**, même si vous le voyez à l'écran. Le bouton **Envoyer au contrôleur** est en rouge tant que le programme a changé depuis le dernier envoi (chapitre 2, section 2.3).
- **Une cellule qui déclenche sans arrêt, ou jamais** : refaites le réglage du seuil (chapitre 6, section 6.2).

---

## 9.6 Vérifier une exécution

Après un démarrage, observez :

- le **journal** : chaque bloc exécuté apparaît, avec l'instant en µs (chapitre 2, section 2.5) ;
- le **chronogramme** : les impulsions de chaque sortie, sur une ligne du temps (chapitre 2, section 2.6) ;
- le **carnet de séance** : la séance est gardée à la fin (chapitre 2, section 2.7).

Si le journal ne montre pas ce que vous attendez, comparez-le au programme : un bloc absent du journal n'a pas été atteint, souvent à cause d'un fil manquant (chapitre 4).
