# Chapitre 1 — Mise en route

## À quoi sert TriggerFlow

TriggerFlow reçoit des signaux (un capteur qui voit passer un objet, un contact, un signal sonore) et envoie des ordres (allumer un flash, déclencher un appareil photo, ouvrir une vanne), **à des moments précis et réglables**. Tout se règle à l'écran, sous forme de blocs à relier entre eux. Aucun code à écrire. Une fois le programme envoyé, la carte l'exécute **seule** : l'ordinateur n'est plus nécessaire.

Exemples d'utilisation :

- **Photo de goutte d'eau** : une vanne laisse tomber une goutte, une cellule la détecte, le flash part au bon instant après.
- **Photo d'objet en mouvement** : une cellule voit passer un objet, le flash part après un délai réglé.
- **Mesure de vitesse** : deux cellules séparées d'une distance connue mesurent le temps entre les deux passages (chapitre 6).
- **Séquence simple** : ouvrir une vanne 200 ms, attendre 1 s, déclencher l'appareil photo.

**Performances.** Le temps est géré par le matériel de la carte, pas par l'ordinateur, donc la précision ne dépend ni de l'éditeur ni du câble USB. Ordres de grandeur typiques, sur un programme simple :

- un signal d'entrée (une cellule, par exemple) déclenche un flash en **environ 6 µs** ;
- un délai réglé est tenu à **quelques microsecondes** près (environ 6 µs de plus que la valeur réglée) ;
- un signal d'entrée ouvre une vanne en **environ 25 µs** ;
- une impulsion de flash de 100 µs dure 100 µs, à environ 2 µs près.

Ce sont des valeurs typiques, pas des garanties. Le flash, la vanne ou l'appareil photo ont leur propre latence, que la carte ne peut pas connaître. Le détail est au chapitre 5, section 5.4.

Si une étape de cette notice demande de toucher à l'intérieur de l'appareil, arrêtez-vous et demandez à la personne qui l'a conçu.

## Ce que couvre ce chapitre

Ce chapitre couvre les trois premières étapes : alimenter la carte, lui donner son réseau Wi-Fi, ouvrir l'éditeur sur l'ordinateur. Une fois ces étapes faites, la carte est prête à recevoir un programme (chapitre 2).

![Schéma de mise en route](img/ch1-schema-mise-en-route.svg)

*Figure 1 — Vue d'ensemble. La carte se règle par USB depuis l'éditeur, puis elle crée son propre réseau Wi-Fi. Le téléphone et les prises s'y connectent.*

---

## 1.1 Ce qu'il vous faut

**Matériel**

- La carte TriggerFlow, avec son câble USB (type C) vers l'ordinateur. Le câble doit transmettre les données, pas seulement le courant : un câble « de charge » seul ne permet pas de se connecter à la carte.
- Pour les essais sur table, rien d'autre n'est nécessaire. Pour un usage réel (vannes, flash), voir la section 1.2.
- Un téléphone avec Wi-Fi, si vous voulez piloter la séquence depuis la page web (section 1.4).

**Logiciel**

- **Google Chrome** ou **Microsoft Edge**, récent. L'éditeur s'appuie sur une fonction de ces navigateurs (le « Web Serial ») pour parler à la carte : Firefox et Safari ne peuvent pas se connecter.
- **Node.js** (version LTS), nécessaire à la première ouverture de l'éditeur : c'est lui qui installe les composants de l'éditeur.

---

## 1.2 Alimenter la carte

La carte se règle par USB, mais elle **fonctionne réellement avec son alimentation 12 V**.

| Source | Ce qu'elle permet |
|---|---|
| **Alimentation 12 V** (prise DC, centre positif) | Alimente la carte complète : logique, entrées, sorties, Wi-Fi, et les électrovannes qui sont en 12 V. C'est l'alimentation de fonctionnement. |
| **USB** (câble vers l'ordinateur) | La carte démarre, et l'éditeur peut s'y connecter. Suffisant pour configurer la carte, écrire un programme et tester la communication. |

Quand la carte n'est alimentée que par l'USB, ses entrées et ses sorties ne sont pas en service. Le Wi-Fi n'est pas fiable sans le 12 V : la tension fournie par l'USB seule peut être trop basse pour le module. Branchez toujours le 12 V pour une vraie séquence.

**Caractéristiques de l'alimentation 12 V**

- **Tension** : 12 V, **sans dépasser 13 V**.
- **Polarité** : centre positif.
- **Courant** : 8 A pour un usage sans limite du nombre de vannes ouvertes, 6 A minimum si la limite de vannes est réglée sur la carte (voir plus bas).
- Un fusible de 6,3 A protège l'entrée de la carte.

**Choisir le bloc d'alimentation**

- **Le plus simple : un bloc 12 V, centre positif, de 8 A.** À 12 V, cela représente environ 96 W : assez pour la carte et les six électrovannes ouvertes à la fois. Il n'y a rien à régler.
- **Possible : un bloc de 6 A, avec la limite de vannes réglée à 4.** Il faut le firmware 0.3.15 ou plus, et régler la limite **avant** de brancher les vannes (« Régler la limite de vannes », ci-dessous). **[À CONFIRMER : limite testée sur la carte sans vannes branchées ; courant réel pas encore mesuré]**
- **Ne dépassez pas 13 V.** Un bloc 15 V ou 24 V peut endommager la bobine du relais et la protection d'entrée. Un bloc 12 V « nominal » est acceptable s'il ne sort pas au-delà de 13 V à vide.
- **N'utilisez pas un chargeur de téléphone ou un bloc USB** à la place : leur tension et leur courant ne conviennent pas.
- **Contrôlez la polarité** : le symbole doit indiquer le centre positif (+ au centre de la fiche). Une inversion ne doit jamais être tentée au hasard.
- **Vérifiez la fiche** : elle doit correspondre à la prise DC de la carte, sans jeu excessif.

> Les électrovannes sont en 12 V. Elles tirent leur courant sur cette même alimentation : c'est pourquoi le bloc doit suffire à toutes les vannes ouvertes en même temps.

**Régler la limite de vannes (bloc de 6 A)**

La limite se règle depuis le téléphone, une seule fois. La carte la garde en mémoire, même débranchée.

1. Ouvrez la page web de la carte (section 1.4), séquence arrêtée.
2. Dans **Alimentation 12 V**, choisissez **4 (bloc 6 A)**, puis **Appliquer**. Le message « Enregistré : 4 au plus. » confirme.
3. Pour revenir à un bloc de 8 A, choisissez **Sans limite**. C'est le réglage d'origine.

Quand la limite est atteinte, la vanne en trop **reste fermée** et la séquence **continue** : le flash et l'appareil photo partent à l'heure prévue. La page indique combien d'ouvertures ont été refusées, et le journal nomme la vanne. La règle vaut aussi pour les vannes ouvertes à la main.

- Une vanne qui se ferme laisse sa place à la suivante au même instant : des vannes qui s'ouvrent l'une après l'autre ne sont pas gênées.
- La limite compte les **ouvertures à venir** : elle ne ferme pas une vanne déjà ouverte.
- Elle ne limite pas la **durée** : une vanne mise sur « Activé » reste ouverte jusqu'à « Désactivé » ou **Arrêter**.

> **D'où vient le chiffre 4 ?** D'un calcul, pas d'une mesure : 4 vannes à 0,6 A, un servo bloqué (1,5 A), le reste de la carte (1 A) et le relais font environ 5 A. Si vos vannes consomment plus de 0,6 A, choisissez moins. **[À CONFIRMER avec la fiche de vos vannes]**

**Ordre à respecter**

1. Coupez tout ce qui est relié aux sorties (vannes, flash, appareil photo) avant de brancher.
2. Branchez l'USB à l'ordinateur. Un voyant s'allume sur la carte.
3. Branchez l'alimentation 12 V, si vous voulez tester les sorties ou le Wi-Fi.

> **Sécurité.** Ne branchez jamais le secteur 230 V directement sur la carte. Les sorties ne pilotent pas de charge directement : une vanne ou un flash passe par son propre circuit et sa propre alimentation. Coupez l'alimentation avant de changer un câble.

**Si rien ne s'allume :** essayez un autre câble USB, puis un autre port de l'ordinateur.

**La LED d'état de la carte.** La carte signale son état par une LED :

| Ce que fait la LED | Sens |
|---|---|
| Battement lent | La carte est au repos. |
| Clignotement rapide | Un ordinateur est connecté par USB. |
| Double clignotement | La carte démarre. |
| Éteinte | Une séquence est en cours. |
| N clignotements | Le dernier programme envoyé a été refusé ; le nombre de clignotements est le code de l'erreur. |

La LED sert à un repérage rapide. Pour connaître la cause d'un refus, lisez le message de l'éditeur.

**Brancher les capteurs et les sorties.** Chaque entrée et chaque sortie porte un numéro, et l'éditeur vous le fait choisir dans une liste (par exemple « Entrée 1 — RJ45 1 »). Vous ne risquez donc pas de vous tromper de canal dans le programme. Reste à brancher le bon câble sur le bon connecteur :

| Ce que vous branchez | Connecteur de la carte | À savoir |
|---|---|---|
| **Capteurs** (cellules, contacts) : Entrée 1 à 6 | **RJ45 blindé**, un par entrée | Un câble réseau ou téléphonique standard peut suffire pour un câble court. Branchez le capteur sur le RJ45 dont le numéro est celui du canal choisi. Un capteur simple se branche par la **carte capteur universelle** (chapitre 6, section 6.4). |
| **Flashs** : Flash 1 à 4, et **appareil photo** (focus et déclencheur) | **Jack PJ-325M** (jack à contact), un par sortie | Ces sorties sont **isolées par optocoupleur** : un flash ne peut pas perturber la carte. |
| **Électrovannes** : Vanne 1 à 6 | **JST XH**, un par vanne | Vannes en 12 V, alimentées par la prise 12 V de la carte (section ci-dessus). |
| **Servo** | **JST XH** | Alimentation 6 V séparée, coupée quand le servo est à l'arrêt. |
| **Relais** | **JST VH** | Contact de relais, pour une charge qui a sa propre alimentation. |
| **Alimentation** | Prise DC 12 V | Centre positif, 12 V, 13 V au plus. |
| **Ordinateur** | USB-C | Réglage, programmes, mise à jour. |

**Règles de sécurité à retenir**

- Ne branchez **jamais** de tension secteur (230 V) sur une entrée ou une sortie de la carte.
- Ne dépassez jamais la tension ou le courant prévus pour une sortie. Pour un flash, voir la limite de 24 V au chapitre 8, section 8.2.
- Coupez l'alimentation avant de changer un câble.
- Une sortie ne pilote jamais une charge directement : la vanne, le flash ou l'appareil passe par son propre circuit.


---

## 1.3 Donner un réseau Wi-Fi à la carte

La carte crée son propre réseau Wi-Fi. Les prises connectées (Shelly Plug S) et votre téléphone s'y connectent. La séquence fonctionne ainsi hors de chez vous, sans box internet.

**Ce réseau n'existe pas à la sortie de l'usine.** Vous le créez une fois, depuis l'éditeur, en choisissant son nom et son mot de passe. La carte garde ces réglages en mémoire : vous n'avez à les refaire qu'en cas de changement.

### Étapes

1. Branchez la carte en USB et ouvrez l'éditeur (section 1.5).
2. Cliquez sur le bouton **Connecter** (icône de prise) dans la barre d'outils, ou ouvrez **Configuration › Connecter**. Le navigateur demande le port série : choisissez la carte TriggerFlow.
3. Ouvrez **Configuration › Wi-Fi de la carte…**.

   ![Fenêtre Wi-Fi de la carte](img/editeur-wifi-carte.png)

   *Figure 2 — La fenêtre « Wi-Fi de la carte ». Carte non connectée sur cette capture : les champs se remplissent une fois la carte reliée.*

4. Renseignez les champs :

   | Champ | Valeur | Règle |
   |---|---|---|
   | **Nom du réseau (SSID)** | par exemple `TriggerFlow` | de 1 à 32 caractères |
   | **Mot de passe** | à votre choix, à noter | de 8 à 63 caractères |
   | **Adresse IP de la carte** | `192.168.4.1` (défaut) | format a.b.c.d |
   | **Masque de sous-réseau** | `255.255.255.0` (défaut) | format a.b.c.d |

   Gardez les valeurs par défaut pour l'adresse et le masque, sauf raison précise. Les prises doivent avoir une adresse du même sous-réseau (par exemple `192.168.4.50`).

5. Cliquez sur **Enregistrer sur la carte**. Le message « Wi-Fi enregistré sur la carte. » confirme l'écriture et rappelle de redémarrer la carte.
6. **Redémarrez la carte.** Débranchez l'USB et l'alimentation 12 V, puis rebranchez-les, ou appuyez sur le bouton de réinitialisation **EN**.

> **Pourquoi redémarrer ?** La carte ne crée le réseau qu'au démarrage. Enregistrer les réglages ne suffit pas : sans redémarrage, le réseau n'apparaît pas et les prises ne se connectent pas.

### Le mot de passe

- Il n'est **jamais relu** par l'éditeur ni par la carte : même la fenêtre « Wi-Fi de la carte » laisse le champ vide à l'ouverture.
- Pour enregistrer de nouveau le nom ou l'adresse, il faut donc **retaper le mot de passe** : l'enregistrement envoie toujours le nom et le mot de passe ensemble.
- Si vous l'oubliez, il n'existe pas de moyen de le lire. Refaites l'enregistrement avec un nouveau mot de passe, puis redémarrez la carte.
- Le mot de passe n'est jamais écrit dans un programme, ni dans un fichier exporté.

### Vérifier que le réseau est actif

1. Rouvrez **Configuration › Wi-Fi de la carte…** l'éditeur étant connecté à la carte.
2. Dans la section **État du réseau**, cliquez sur **Actualiser**.
3. La ligne **Réseau de la carte** doit indiquer **actif**. Le nombre d'**appareils connectés** passe à 1 ou plus quand votre téléphone ou une prise rejoint le réseau.

   ![Menu Configuration](img/v2-menu-configuration.png)

   *Figure 3 — Le menu Configuration (carte non connectée). « Wi-Fi de la carte… » vient juste après « Mettre à jour le firmware ». Les réglages de l'éditeur (mini-carte, thème, rafraîchissement, barre d'outils) sont regroupés sous « Éditeur… ».*

---

## 1.4 Ouvrir la page web depuis le téléphone

Une fois le réseau actif :

1. Sur le téléphone, connectez-vous au réseau **TriggerFlow** (ou le nom que vous avez choisi) avec son mot de passe.
2. Ouvrez le navigateur et tapez `http://192.168.4.1/`.
3. La page affiche l'état de la carte, les boutons **Démarrer**, **Arrêter**, **Pause**, **Reprendre**, les décalages des délais et des impulsions, et les derniers événements.

![Page web sur téléphone, carte non connectée](img/page-web-telephone-apercu.png)

*Figure 4 — La page web sur un téléphone. Quand la carte ne répond pas, la page affiche « Hors ligne ».

Si la page affiche « Impossible de joindre la carte », vérifiez que le téléphone est bien connecté au réseau de la carte et que la carte a été redémarrée après l'enregistrement du Wi-Fi.

Le bouton **◐** de la page bascule entre l'affichage clair et sombre. Par défaut, la page suit le réglage du téléphone, et votre choix est gardé dans son navigateur.

**Si le programme est en mode tir** (chapitre 4, section 4.2), la page prévient avant le démarrage : « Mode tir : le Wi-Fi de la carte se coupe une demi-seconde après le démarrage et revient à la fin du programme… », et le bouton de démarrage demande une confirmation : « Confirmer ? (Wi-Fi coupé) ». **C'est normal que la page perde la liaison** pendant l'exécution : elle revient seule quand le Wi-Fi est rallumé. Si le programme n'a pas de limite de durée, un programme sans fin ne pourra plus être arrêté depuis le téléphone ; la page l'indique.

> La page web ne sert qu'à suivre et à piloter la séquence. Elle permet aussi de régler la limite de vannes (section 1.2), mais ni de modifier un programme, ni de changer le Wi-Fi.

---

## 1.5 Ouvrir l'éditeur

L'éditeur tourne sur votre ordinateur et s'affiche dans Chrome ou Edge. Pour le lancer, double-cliquez sur `Editeur.bat` (à la racine du dossier TriggerFlow) :

1. Au premier lancement, la fenêtre installe les composants de l'éditeur (`npm install`). Cela prend quelques minutes.
2. La fenêtre affiche « Editeur TriggerFlow sur http://localhost:5173 » et ouvre le navigateur.
3. **Ne fermez pas cette fenêtre noire** tant que vous travaillez : fermer la fenêtre arrête l'éditeur.

> Si la page s'affiche blanche après une mise à jour de l'éditeur, fermez la fenêtre noire et relancez `Editeur.bat` : il arrête l'ancien serveur resté ouvert sur le port 5173.

---

## 1.6 Présentation de l'écran

![Vue générale de l'éditeur](img/v2-vue-generale.png)

*Figure 5 — L'éditeur au premier lancement, avec le programme vide par défaut (Départ puis Fin). Carte non connectée.*

L'écran se découpe en cinq zones.

**1. Barre de menus** (en haut)

- **Fichier** : nouveau programme, ouvrir, exemples, enregistrer.
- **Édition** : annuler, rétablir, supprimer.
- **Configuration** : connexion, mise à jour du firmware, Wi-Fi de la carte, flashs, électrovannes, prises connectées, blocs affichés, valeurs par défaut des blocs, **Éditeur…** (réglages de l'éditeur), carnet de séance.
- **Aide** : version de l'éditeur et du firmware.

**2. Barre d'outils** (en haut, sous les menus)

De gauche à droite : annuler et rétablir, supprimer, **Réorganiser** (range les blocs automatiquement), le bouton de thème clair ou sombre, l'indicateur de **taille du programme** comparé à la capacité de la carte, **Connecter**, **Envoyer au contrôleur**, **Envoyer et lancer**, **Télécharger depuis le contrôleur**, puis la lecture, la pause et l'arrêt de la séquence, et le **statut de connexion** à droite.

Par défaut, les boutons sont des **icônes** : leur nom s'affiche au survol de la souris. Pour afficher les libellés à la place, ouvrez **Configuration › Éditeur…** et choisissez **Barre d'outils › Libellés** (chapitre 3, section 3.4).

**3. Palette** (à gauche)

Les blocs, rangés par famille : Contrôle (Départ, Fin, Boucle…), Temporel (Délai, Délai calculé), Entrée, Sortie, Spécialisé (Prise connectée, Vanne, Déclencheur flash…). Chaque bloc a une icône. Un champ **Rechercher un bloc** au-dessus de la liste filtre les blocs par leur nom.

**4. Canevas** (au centre, en haut)

La zone où vous placez et reliez les blocs. Un programme part toujours du bloc **Départ** et descend vers **Fin**. Les boutons de zoom et la mini-carte sont en bas à gauche et à droite.

**5. Zone du bas et colonne de droite**

- Sous le canevas, la **zone du journal** : l'onglet **Journal** (les événements de la dernière séquence) et l'onglet **Chronogramme**. Chapitre 2, sections 2.5 et 2.6.
- À droite, la **colonne de réglages** : **Propriétés du bloc** (les réglages du bloc sélectionné) et le **moniteur d'E/S**, avec l'interrupteur **Mode manuel** (chapitre 2, section 2.10).

Les fonctions de ces zones (envoyer, démarrer, arrêter, journal, chronogramme, carnet de séance, mise à jour du firmware) sont décrites au chapitre 2.

---

## 1.7 Vérifier que la mise en route est complète

Cochez chaque point avant de passer au chapitre 2 :

- [ ] La carte s'allume en USB, et l'éditeur se lance dans Chrome ou Edge.
- [ ] **Connecter** affiche la carte comme connectée, et le statut de connexion n'indique plus « Non connecté ».
- [ ] **Configuration › Wi-Fi de la carte…** : le nom et l'adresse sont relus sur la carte, et **Réseau de la carte** indique **actif** après **Actualiser**.
- [ ] Un téléphone connecté au réseau ouvre `http://192.168.4.1/`.

---

## 1.8 En cas de problème

| Ce que vous voyez | Ce qu'il faut faire |
|---|---|
| **Connecter** ne propose aucune carte | Changez de câble USB (il doit transmettre les données), puis de port de l'ordinateur. |
| La fenêtre Wi-Fi dit « Connectez la carte pour voir son état » | La carte n'est pas connectée : faites **Connecter** d'abord. |
| **Enregistrer sur la carte** reste grisé | La carte n'est pas connectée, ou le nom est vide, ou l'adresse n'est pas au format a.b.c.d. |
| « Nom du réseau ou mot de passe manquant » ou un message de longueur | Le nom doit faire 1 à 32 caractères, le mot de passe 8 à 63. |
| Le réseau n'apparaît pas sur le téléphone | Redémarrez la carte après l'enregistrement (section 1.3). |
| La page `192.168.4.1` affiche « Impossible de joindre la carte » | Le téléphone doit être connecté au réseau de la carte, et non au Wi-Fi de la maison. |
| La page `192.168.4.1` affiche « Hors ligne » | Même cause : vérifiez la connexion Wi-Fi du téléphone et que la carte est alimentée. |
| L'éditeur ne s'ouvre pas, ou la page est blanche | Fermez la fenêtre noire `Editeur.bat`, relancez-la (section 1.5). |
