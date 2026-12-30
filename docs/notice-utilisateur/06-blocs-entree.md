# Chapitre 6 — Blocs d'entrée

Les blocs d'entrée font attendre la séquence sur un signal venant de l'extérieur : une cellule photoélectrique qui voit passer un objet, un contact, un détecteur de son. Il y en a deux dans la palette **ENTRÉE** : **Entrée**, qui attend un signal, et **Chronomètre**, qui mesure le temps entre deux signaux.

---

## 6.1 Ce qu'il faut savoir avant de brancher

- Les entrées de la carte sont **Entrée 1 à Entrée 6**. Chacune a son connecteur RJ45 numéroté (la liste affiche « Entrée 1 — RJ45 1 »). Branchez votre capteur sur le connecteur dont le numéro correspond au canal choisi dans le bloc.
- **Un capteur ne se branche jamais directement sur une sortie de la carte.** Les entrées acceptent les signaux de capteurs ; les sorties commandent des appareils par leur propre circuit (chapitre 1, section 1.2).
- Une entrée **attend indéfiniment** un signal. Si le capteur ne parle pas, la séquence reste en cours. Arrêtez-la avec **Arrêter** (chapitre 2).

---

## 6.2 Entrée

Attend qu'un signal arrive sur l'entrée choisie, puis passe à la suite du programme. C'est le bloc qui fait réagir la séquence au monde extérieur.

![Entrée reliée au départ](img/editeur-chaine-entree.png)

*Figure 1 — Une Entrée reliée au départ, sélectionnée (réglage **Automatique**). Le panneau affiche le type, le canal, le front et le réglage. Pour le réglage **Manuel** (gain, seuil, tirage au +), voir le tableau ci-dessous.*

### Réglages

| Réglage | Choix | Effet |
|---|---|---|
| **Type** | Contact, Photogate, Trigger, Piézo | Ne change pas le fonctionnement : il choisit seulement la liste des canaux proposés. Pour une cellule, prenez **Photogate** ; pour un contact sec, **Contact** ; pour un capteur de son, **Piézo**. |
| **Canal** | Entrée 1 à Entrée 6 | L'entrée de la carte à laquelle le capteur est branché. |
| **Front** | **Montant** / **Descendant** | Le sens du changement qui compte : **Montant** = le signal passe de bas à haut ; **Descendant** = de haut à bas. |
| **Réglage** | **Automatique** (défaut) / **Manuel** | Voir ci-dessous. |

**Réglage Automatique** (le choix à garder dans la plupart des cas) : la carte reconnaît le capteur branché et choisit elle-même le gain, le seuil et le tirage au +.

**Réglage Manuel** fait apparaître trois champs :

| Champ | Valeurs | À quoi ça sert |
|---|---|---|
| **Gain** | ×1, ×2, ×4, ×5, ×8, ×10, ×16, ×32 | Amplifie le signal faible d'un capteur lointain. Plus le gain est élevé, plus les petits signaux sont vus, et plus le bruit l'est aussi. |
| **Seuil (mV)** | de 0 à 3300 | Le niveau au-delà duquel le signal est considéré comme présent. Défaut : 1650 mV. |
| **Tirage au +** | Non / Oui (contact sec) | Pour un contact sec branché directement entre l'entrée et la masse, mettez **Oui**. Sinon, **Non**. |

> Ces réglages sont envoyés à la carte avec le programme. Deux blocs Entrée réglés différemment sur le même canal : le dernier compilé l'emporte. Évitez-le.

### Régler le seuil avec le panneau « Réglage du seuil »

Le panneau **Réglage du seuil** apparaît sous les réglages du bloc quand l'entrée est une des entrées 1 à 6 de la carte.

> Le panneau **Réglage du seuil** n'apparaît que lorsque la carte est connectée, car il lit le signal réel de l'entrée.

Pour régler le seuil :

1. **Connectez la carte**, et **arrêtez la séquence** : la mesure n'est possible qu'au repos. Le panneau le signale sinon.
2. Cliquez sur **Mesurer**. La bande affiche les niveaux minimum et maximum vus par l'entrée. Le trait rouge marque le seuil actuel.
3. Choisissez le seuil proposé :
   - **Seuil au-dessus du bruit** : pour un son, un signal piézo ou une lumière qui varie ;
   - **Seuil au milieu** : pour une barrière. Mesurez d'abord le **Niveau A** (faisceau reçu), puis le **Niveau B** (faisceau coupé) ; le seuil se place au milieu.
4. Cliquez sur **Tester le déclenchement**. L'entrée est armée sur le seuil choisi, et le panneau compte les fronts reçus (« Déclenché (N fronts) »). Passez l'objet plusieurs fois et vérifiez que le compte est juste. **Arrêter le test** termine la mesure.

Proposer un seuil fait passer le bloc en réglage **Manuel**. Il faut ensuite **envoyer le programme** pour que le seuil soit appliqué.

> **Test sans carte.** Le test du seuil n'est possible que carte connectée. Sans elle, réglez le seuil à la main, ou laissez le réglage **Automatique**.

### Sortie : « événement survenu »

Une fois le signal reçu, le bloc fournit la valeur **1** (0 avant). Vous pouvez relier cette sortie à **Comparer**, **Logique** ou **Non** (chapitre 4). Voir chapitre 4, section 4.10 pour la règle de lecture d'une valeur.

---

## 6.3 Chronomètre

Mesure le temps entre deux signaux : un **départ** (par exemple la première cellule) et une **arrivée** (la seconde cellule). C'est le bloc qui permet de connaître la vitesse d'un objet, puis de déclencher un flash au bon moment avec **Délai calculé** (chapitre 5).

![Chronomètre relié dans la chaîne](img/editeur-chaine-chronometre.png)

*Figure 2 — Un Chronomètre relié entre l'Entrée et le Délai calculé, sélectionné. Son panneau affiche les deux entrées, leurs fronts, l'attente maximale et la distance entre les capteurs.*

### Réglages

| Réglage | Ce que c'est |
|---|---|
| **Entrée de départ** et **Front** | Le signal qui lance la mesure. |
| **Entrée d'arrivée** et **Front** | Le signal qui arrête la mesure. |
| **Attente maximale de l'arrivée** | Le temps au-delà duquel l'arrivée est considérée comme ratée. Unité : us, ms ou s. Défaut : 1 s. **0 = pas de limite.** |
| **Distance entre les deux capteurs (mm)** | La distance qui sépare les deux cellules. Sert à calculer la vitesse. Défaut : 50 mm. |

### Les deux sorties

| Sortie | Quand elle part | Valeur fournie |
|---|---|---|
| **mesuré** | L'arrivée est vue à temps | Le temps mesuré, en µs. |
| **dépassé** | L'arrivée n'est pas vue avant l'attente maximale | 0. |

Sur le canevas, ces deux sorties s'affichent pour l'instant avec les noms **measured** et **timeout**. C'est une erreur d'affichage : elles correspondent à « mesuré » et « dépassé ». **[À CORRIGER dans l'éditeur]**

**Exemple d'usage** : la sortie **mesuré** part vers un Délai calculé, qui déclenche le flash. La sortie **dépassé** part vers un Fin, pour ne pas déclencher le flash sur un objet dont la seconde cellule n'a pas été vue (objet raté, ou sortie de la zone de mesure).

### Mesurer une vitesse

1. Placez deux cellules à une distance connue sur la trajectoire de l'objet.
2. Reliez la première à **Entrée de départ**, la seconde à **Entrée d'arrivée**.
3. Renseignez **Distance entre les deux capteurs** en mm.
4. Le journal affiche le temps en µs, et, quand la distance est renseignée, la vitesse. Format : « Chronomètre #3 : … µs (50 mm : … m/s) ».

Le temps mesuré est le temps entre les deux fronts, **tel que la carte l'a enregistré**. Sa précision est celle des minuteurs de la carte (chapitre 5, section 5.4).

### Points particuliers

- **L'attente du départ n'a pas de limite**, comme une Entrée : la séquence attend le premier signal indéfiniment.
- **Un seul capteur peut servir au départ et à l'arrivée.** Le bloc mesure alors une période : le temps entre deux passages du même capteur.
- Le bloc **Délai calculé** doit suivre directement un Chronomètre (chapitre 5).

---

## 6.4 La carte capteur universelle

La carte capteur universelle est une petite carte (environ 31 × 33 mm) qui se place entre votre capteur et une entrée de la carte principale. Un seul modèle sert pour tous les capteurs courants : barrière laser, lumière ambiante, micro, capteur piézo, module à sortie logique, détecteur de mouvement, contact sec et émetteur infrarouge. Elle remplace les anciennes cartes séparées (adaptateur, photo, audio).

**Comment elle s'utilise.** Le capteur se branche sur la carte universelle, et la carte universelle se branche sur une entrée RJ45 de la carte principale. Pour dire à la carte universelle quel capteur elle porte, on règle deux choses une fois pour toutes, avant de la brancher :

- des **ponts** : de petits plots (JP4 à JP17) à fermer avec une goutte d'étain ou une résistance de 0 Ω, selon le capteur ;
- une **résistance d'identification** (RID) : une résistance ordinaire de 1/4 W, enfichée dans la barrette à deux broches de la carte. Sa valeur indique le type de capteur à la carte principale, qui règle alors elle-même le gain, le seuil et le tirage au +. C'est ce qui permet le réglage **Automatique** du bloc Entrée (section 6.2). Un fil à la place de la résistance donne 0 Ω.

![Carte capteur universelle, vue de dessus](img/carte-universelle-dessus.png)

*Figure 3 — La carte capteur universelle, vue de dessus. Les ponts JP4 à JP17 sont regroupés sur le bord gauche en deux colonnes ; le connecteur du capteur J2 est en haut, la barrette de la résistance d'identification (RID) au milieu, et le connecteur RJ45 vers la carte principale en bas.*

![Carte capteur universelle, vue de dessous](img/carte-universelle-dos.png)

*Figure 4 — La même carte, vue de dessous. La légende des ponts et des valeurs de résistance d'identification y est imprimée.*

### Brancher le capteur

Le capteur se soude ou se branche sur le connecteur **J2** (JST XH, 3 broches) :

| Broche | Rôle |
|---|---|
| 1 | +5 V |
| 2 | S, le signal du capteur |
| 3 | GND, la masse |

### Régler la carte selon le capteur

| Capteur | Branchement sur J2 | Ponts à fermer | Résistance d'identification |
|---|---|---|---|
| **Photo, barrière laser** | cathode de la photodiode sur S, anode sur GND | JP4, JP5, JP6, JP13 | 220 Ω |
| **Photo, lumière ambiante** | idem | JP4, JP5, JP6, JP13 | 910 Ω |
| **Son, par micro** | sortie du micro à électret sur S, masse sur GND | JP7, JP8, JP9, JP10, JP14, JP17 | 1,5 kΩ |
| **Son, par capteur piézo** | piézo entre S et GND | JP7, JP8, JP10, JP15, JP17 | 2,2 kΩ |
| **Module à sortie logique** (type Arduino) | sortie sur S, alimentation sur +5 V et GND | JP12 | 6,2 kΩ |
| **Détecteur de mouvement** (PIR à sortie logique) | idem | JP12 | 3 kΩ |
| **Contact sec** | contact entre S et +5 V | JP11, JP12 | 0 Ω (un fil) |
| **Émetteur infrarouge** | anode de la LED sur S, cathode sur GND | JP16 | 4,3 kΩ |

Dans l'éditeur, le **Type** du bloc Entrée correspondant est **Photogate** pour une cellule, **Piézo** pour un capteur de son et **Contact** pour un contact sec (section 6.2).

> **Un seul pont d'aiguillage à la fois.** Parmi JP12 à JP16, ne fermez qu'un pont ; JP11 ne se ferme qu'avec JP12 (contact sec). Une erreur de pont ne peut pas mettre le +5 V en court-circuit avec la masse, mais le capteur ne fonctionnera pas.

### Précautions

- **Photodiode** : câble de moins de **20 cm**, en **paire torsadée**. Au-delà, le signal se dégrade.
- **Émetteur infrarouge** : la carte lui fournit un courant d'environ 17 mA. C'est une sortie, pas un capteur : la carte principale ne cherche pas à y détecter de signal.
- **Contact sec** : branchez le contact entre S et +5 V, et fermez JP11 et JP12 comme indiqué ci-dessus.
- **Coupez l'alimentation** avant de brancher ou de changer une carte capteur.
- Après un changement de capteur, vérifiez le réglage avec le panneau **Réglage du seuil** (section 6.2).

> **Disponibilité.** La carte capteur universelle est encore en cours de validation : sa fabrication n'est pas encore confirmée.

---

## 6.5 Erreurs fréquentes

| Ce que vous voyez | Cause probable | Ce qu'il faut faire |
|---|---|---|
| La séquence ne bouge pas | Le capteur ne déclenche pas, ou le mauvais canal | Vérifiez le câblage et le numéro de canal ; testez avec **Tester le déclenchement**. |
| Le compte de fronts ne correspond pas aux passages | Seuil trop haut, trop bas, ou bruit | Refaites le réglage du seuil avec le bon type de capteur. |
| Le flash part sur des objets ratés | Pas de sortie **dépassé** reliée à l'arrêt | Reliez la sortie **dépassé** à un Fin. |
| « Un Délai calculé doit suivre un Chronomètre » | Pas de Chronomètre juste avant | Placez le Chronomètre, relié à sa sortie **mesuré**. |
