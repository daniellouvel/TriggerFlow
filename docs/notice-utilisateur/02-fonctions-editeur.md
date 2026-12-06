# Chapitre 2 — Fonctions de l'éditeur

Ce chapitre décrit ce que font les boutons de la barre d'outils, le journal, le chronogramme, le carnet de séance et la mise à jour du firmware. Le chapitre 1 a montré comment brancher la carte et ouvrir l'éditeur. Ici, on passe de la connexion à la séquence qui tourne.

> **Brouillon à valider.** Les points marqués **[À CONFIRMER]** n'ont pas été vérifiés sur la carte.

![Cycle d'une séquence](img/ch2-schema-cycle-sequence.svg)

*Figure 1 — Le cycle d'une séquence. Une fois la carte connectée, un programme part de l'éditeur vers la carte, puis la carte l'exécute seule. L'éditeur ne fait que suivre et piloter.*

---

## 2.1 Le principe : la carte exécute, l'éditeur pilote

La séquence tourne **sur la carte**, pas dans l'éditeur. Une fois démarrée, elle continue même si l'éditeur est fermé ou si l'ordinateur est débranché. Ce que l'éditeur fait :

- il envoie le programme à la carte ;
- il lance, met en pause et arrête la séquence ;
- il relit le journal et l'état de la carte, environ une fois par seconde, tant qu'il est connecté.

Conséquence : si vous fermez l'éditeur pendant une séquence, la séquence continue, mais vous ne verrez plus son journal tant que vous ne vous reconnectez pas.

---

## 2.2 Connecter et déconnecter

**Connecter** est le premier bouton à utiliser. Il est dans la barre d'outils (icône de prise) et dans le menu **Configuration › Connecter**. Le bouton devient **Déconnecter** une fois la carte reliée.

Ce qui se passe au clic :

1. Le navigateur demande le port série. Choisissez la carte TriggerFlow dans la liste.
2. L'éditeur vérifie que le firmware parle la même version de protocole que lui. **Si les versions ne correspondent pas, la connexion est refusée** avec un message d'erreur. Mettez alors le firmware à jour (section 2.8) ou l'éditeur.
3. L'éditeur relit le programme présent sur la carte, pour savoir s'il correspond à celui de l'écran, et interroge les prises connectées (voir le chapitre sur les prises).

Au redémarrage de l'éditeur, s'il était connecté à la fermeture, il tente de se reconnecter tout seul. **Déconnecter** désactive cette reconnexion automatique.

Le statut à droite de la barre d'outils indique l'état :

| Statut | Signification |
|---|---|
| **Non connecté** | Aucune carte. Les boutons d'envoi et de contrôle sont grisés. |
| **Connexion…** | L'éditeur ouvre le port et vérifie le firmware. |
| **Connecté** | La carte répond et attend un programme ou un ordre. |
| **Communication…** | Un ordre est en cours d'envoi. Patientez. |
| **En cours** | La séquence tourne. |
| **En attente d'une entrée** | La séquence attend un signal sur une entrée (cellule, contact). |
| **En pause** | La séquence est suspendue. |
| **Erreur contrôleur** | La carte signale un défaut. Le message indique la cause. |

---

## 2.3 Envoyer, envoyer et lancer, télécharger

Ces trois boutons font le lien entre l'écran et la carte. Pour les essayer sans carte, **Fichier › Exemple : déclencheur et flash** ouvre un programme fourni avec l'éditeur (après confirmation) :

![Exemple déclencheur et flash](img/editeur-exemple-declencheur-flash.png)

*Figure 2 — Le programme « Déclencheur et flash » chargé dans l'éditeur, carte non connectée : les boutons d'envoi sont grisés.*

### Envoyer au contrôleur

Transfère le programme affiché dans la carte. Le bouton est mis en évidence (rouge) quand le programme a été modifié depuis le dernier envoi. Son info-bulle le précise : « Le programme a changé depuis le dernier envoi » ou « Le contrôleur exécute déjà exactement ce programme ».

**Cas particuliers :**

- **Refus pendant une séquence.** La carte refuse l'envoi tant qu'une séquence tourne ou est en pause : « Une séquence est en cours : arrêtez-la d'abord. » Arrêtez la séquence, puis envoyez.
- **Erreur de compilation.** Si la carte refuse le programme, le bloc fautif est signalé sur le canevas. Le message indique la raison.
- **Corrections de prise de vue perdues.** Si des corrections de la prise de vue n'ont pas été gardées (voir le chapitre 3), l'éditeur demande confirmation avant l'envoi : l'envoi les efface sur la carte.

### Envoyer et lancer (F5)

Envoie le programme, puis démarre la séquence si l'envoi a été accepté. Rien ne démarre si l'envoi est refusé. C'est le geste à répéter pendant un réglage : **F5** l'exécute depuis le clavier.

Le bouton n'est actif que lorsque la carte est connectée et au repos (statut **Connecté**).

### Télécharger depuis le contrôleur

Lit le programme qui est sur la carte et le place sur le canevas à la place du programme affiché. Il récupère aussi les flashs, les électrovannes et les prises du programme.

> **Attention.** Le programme affiché est remplacé **sans confirmation**. Si vous aviez des modifications non envoyées, elles sont perdues, sauf **Ctrl+Z** (annuler) qui rétablit l'écran précédent.

---

## 2.4 Démarrer, Pause, Reprendre, Arrêter

| Bouton | Quand il est actif | Ce qu'il fait |
|---|---|---|
| **Démarrer** | Connecté, séquence au repos | Lance le programme déjà sur la carte. Les pastilles vertes des blocs repartent de zéro. |
| **Pause** | Séquence en cours | Suspend la séquence. Les sorties restent dans leur état. |
| **Reprendre** | Séquence en pause | Reprend là où elle s'était arrêtée. Le bouton n'apparaît que pendant la pause. |
| **Arrêter** | Connecté | Arrête la séquence et ramène les sorties à leur état de sécurité. |

Raccourcis clavier :

- **F5** : envoyer le programme puis démarrer ;
- **Maj + F5** : arrêter la séquence.

> **Pendant une pause**, une entrée qui reçoit un signal n'est **pas mise en mémoire** : le passage est manqué. Ne comptez pas sur une pause pour retenir un événement.

**Arrêter** est le bouton de sécurité : il reste utilisable à tout moment pendant une séquence. Dans le doute, arrêtez, puis vérifiez les sorties avant de reprendre.

---

## 2.5 Journal d'exécution

Le journal est dans la **zone du bas**, sous le canevas, avec l'onglet **Journal**. Il liste ce que la carte a fait, avec l'instant en microsecondes depuis le départ de la séquence.

![Zone du bas : journal au repos](img/v2-zone-basse-journal.png)

*Figure 3 — Le journal au repos (zone du bas). Une fois une séquence lancée, les événements apparaissent ici.*

**Ce qui y apparaît**, par exemple :

- « Séquence démarrée » ;
- le temps mesuré par un Chronomètre (« Chronomètre #3 : 12 345 µs ») ou une arrivée non vue à temps ;
- l'exécution d'un bloc (« Bloc #5 (VALVE) exécuté ») ;
- les commandes envoyées aux prises connectées, et les commandes non acquittées.

Ces commandes se trouvent dans la zone du bas, à droite de l'onglet **Journal**. Ici, aucune séquence n'a encore tourné : **Vider** et **Rafraîchir** sont grisés (carte non connectée).

**Les commandes du journal :**

- **Dernière séquence seulement** (case cochée par défaut) : n'affiche que les événements depuis le dernier départ. Décochez-la pour voir l'historique gardé par l'éditeur.
- **Rafraîchir** : relit tout de suite le journal de la carte, au lieu d'attendre la seconde suivante.
- **Vider** : efface l'affichage **de l'éditeur** seulement. La carte garde ses événements jusqu'à leur lecture.

Le journal de l'éditeur est gardé au plus 200 événements. Il est réinitialisé à chaque nouvelle connexion.

### L'avertissement « Événements perdus »

Quand la carte n'a pas pu tout noter ou tout prendre en compte, l'éditeur affiche une pastille d'avertissement au-dessus du canevas :

> ⚠ Événements perdus : 2 front(s) d'entrée, 0 ligne(s) de journal

Elle compte deux choses différentes :

- **Les fronts d'entrée perdus.** Un front est le moment où un signal change (une cellule qui passe de libre à coupée, par exemple). Il est perdu quand il arrive **pendant une pause**, **avant que la séquence n'attende cette entrée**, ou quand la carte est trop chargée pour le noter. Un front perdu n'a rien déclenché. Si une goutte n'a pas déclenché son flash, regardez d'abord ce compteur.
- **Les lignes de journal perdues.** Ce sont les plus anciennes lignes du journal de la carte, écrasées avant que l'éditeur ne les lise. Le journal a un trou, mais la séquence, elle, s'est déroulée normalement.

Passez la souris sur la pastille pour relire cette explication. La pastille ne dit pas **quel** front a été perdu. Pour un essai important, relancez la séquence après avoir corrigé la cause (pas de pause à ce moment-là, entrée bien câblée, lecture du journal plus régulière).

Comment les compteurs se remettent à zéro :

- Les fronts perdus pendant une pause, sans attente ou trop anciens repartent de zéro **à chaque nouvelle séquence**. Ceux perdus parce que la carte était trop chargée sont comptés **depuis son démarrage** : seul un redémarrage de la carte les efface.
- Les lignes de journal perdues sont additionnées par l'éditeur **depuis son ouverture**, et ne retombent à zéro que si vous le relancez.

La pastille peut donc rester affichée après une séquence réussie. Pour savoir si elle concerne la séquence en cours, démarrez-en une nouvelle, puis regardez si le nombre de fronts d'entrée augmente.

---

## 2.6 Chronogramme

Le chronogramme est l'onglet **Chronogramme**, dans la zone du bas, à côté de **Journal**. Il montre, sur une ligne du temps, quand chaque sortie s'est allumée ou éteinte, et quand chaque entrée a changé d'état, pendant la dernière séquence.

- Chaque canal occupe une ligne. Un bloc allumé apparaît en couleur ; les noms des canaux restent fixes à gauche.
- **Unité de temps** : µs, ms ou s. La valeur par défaut est ms.
- **Agrandir le temps / Réduire le temps / Taille normale** : zoom horizontal, pour lire une impulsion courte ou une séquence longue.
- **Agrandir la fenêtre** : ouvre le chronogramme en plein écran de l'éditeur.

Tant qu'aucune séquence n'a été exécutée, le chronogramme indique : « Aucune impulsion, sortie ou entrée enregistrée dans la dernière séquence. »

![Chronogramme vide](img/v2-zone-basse-chronogramme.png)

*Figure 4 — Le chronogramme avant la première séquence. Il se remplit après une séquence avec la carte connectée.*

**Ce que vous verrez après une séquence** : une ligne par canal, une barre pour chaque période où la sortie est allumée, et les temps lus sur l'axe, dans l'unité choisie. Le schéma ci-dessous montre comment le lire. **Ce n'est pas une capture de l'éditeur, et les valeurs sont fictives.**

![Illustration d'un chronogramme](img/ch2-illustration-chronogramme.svg)

*Figure 5 — Illustration (schéma, données fictives) : lecture d'un chronogramme. La vanne reste allumée 200 ms ; la cellule voit deux passages ; le flash et la caméra partent ensemble à 800 ms, la caméra plus longtemps. Une capture réelle reste à faire **[À FAIRE : avec la carte branchée]**.*

> Le chronogramme montre ce que la carte a enregistré, pas une mesure de précision. Les mesures de temps réel sont partielles et ne sont pas encore validées (chapitre 5, section 5.4).

---

## 2.7 Carnet de séance

Le carnet garde une trace de chaque séquence terminée.

![Carnet de séance vide](img/editeur-carnet-vide.png)

*Figure 6 — Le carnet au premier lancement, sans séance enregistrée.*

**Comment une séance est ajoutée :** quand la carte passe directement de « En cours » à au repos (fin de séquence), l'éditeur garde les événements depuis son dernier départ, avec le nom du programme et la date. Une séquence arrêtée pendant une pause n'est donc pas gardée. **[À CONFIRMER : comportement exact lors d'un arrêt à la main]**

**Ce que vous pouvez faire dans la fenêtre :**

- lire le nombre d'événements de chaque séance ;
- écrire une **note** (réglages, observations) : elle est enregistrée avec la séance ;
- **supprimer** une séance ;
- **exporter le carnet** en Markdown (`carnet-seance.md`), pour l'archiver ou le relire dans un traitement de texte. Les blocs exécutés n'y figurent pas, seulement les impulsions, sorties et entrées.

Le carnet garde au plus **50 séances**. La plus ancienne est retirée quand la 51e arrive.

> Le carnet est enregistré dans le navigateur de cet ordinateur. Il n'est ni envoyé à la carte, ni partagé. Si vous changez d'ordinateur ou effacez les données du navigateur, il disparaît : exportez-le avant.

---

## 2.8 Mettre à jour le firmware

Le firmware est le programme qui tourne sur la carte. Sa mise à jour se fait **par le câble USB**, depuis **Configuration › Mettre à jour le firmware**.

**Avant de commencer**

1. Connectez la carte (**Configuration › Connecter**). Sans connexion, l'éditeur répond : « Connectez d'abord la carte (menu Configuration > Connecter). »

   ![Mise à jour du firmware sans connexion](img/editeur-firmware-sans-connexion.png)

   *Figure 7 — Le message affiché si l'on lance la mise à jour sans carte connectée.*

2. Repérez le fichier du firmware. Il s'appelle `triggerflow_v<maj>_<min>_<patch>_esp32s3_poc.bin` (par exemple `triggerflow_v0_3_14_esp32s3_poc.bin`). **Ne prenez que le fichier fourni par l'équipe de développement.**

**Déroulement**

1. Choisissez le fichier `.bin` dans la fenêtre qui s'ouvre.
2. L'éditeur affiche une confirmation : « Installer … ? Le programme en cours est arrêté, les sorties passent en état sûr, et la carte redémarre à la fin. » Confirmez seulement si c'est ce que vous voulez.
3. Une barre indique l'avancement en pourcentage. **Pendant ce temps, ne débranchez pas la carte et ne fermez pas l'éditeur.**
4. À la fin, le message « Image envoyée. La carte redémarre dans quelques secondes : reconnectez-la. » apparaît. Reconnectez la carte (**Connecter**).

**En cas d'échec**, l'éditeur affiche « Mise à jour échouée » avec la raison. L'ancienne version reste en place : il suffit de relancer la mise à jour une fois le problème corrigé.

**Vérifier la version** : **Aide › À propos de TriggerFlow** affiche la version de l'éditeur et celle du firmware de la carte connectée.

---

## 2.9 Nommer et colorer les blocs

Dans le panneau **Propriétés du bloc**, deux réglages servent à retrouver un bloc sur un programme chargé.

![Panneau d'un bloc : nom et couleur de repérage](img/editeur-chaine-vanne.png)

*Figure 8 — Le panneau d'un bloc sélectionné (ici une Vanne) : le champ **Nom sur le canevas** et les pastilles de **Couleur de repérage** se trouvent en haut du panneau.*

- **Nom sur le canevas** : écrivez le nom que vous voulez voir sur le bloc, par exemple « Capteur goutte ». Le nom remplace le titre du bloc ; le type reste écrit en petit dessous. Laissez le champ vide pour revenir au nom du type.
- **Couleur de repérage** : cliquez sur une pastille. La barre et le contour du bloc prennent cette couleur. Huit couleurs sont proposées : rouge, orange, jaune, vert, sarcelle, bleu, violet et rose. Cliquez sur le cercle **∅** (« Aucune ») pour l'enlever.

Ce nom et cette couleur **n'ont aucun effet sur le fonctionnement** : ils servent seulement à vous y retrouver. Ils sont enregistrés avec le programme.

**Repérer l'élément réel.** Collez sur l'élément branché une étiquette de la même couleur que le bloc. Par exemple, une pastille rouge sur l'électrovanne dont le bloc est rouge : vous savez du premier coup quel bloc commande quel élément.

---

## 2.10 Moniteur d'E/S et mode manuel

La colonne de droite affiche, sous les propriétés du bloc, un **moniteur d'E/S** : un tableau unique qui liste les entrées et les sorties du programme, avec leur **canal**, leur **type** (Entrée, Sortie, ou Prise), et leur **état** (HIGH ou LOW).

![Mode manuel : interrupteur grisé sans carte](img/v2-mode-manuel.png)

*Figure 9 — Le moniteur d'E/S avec l'interrupteur **Mode manuel** (test E/S hors séquence). Sans carte connectée, l'interrupteur est grisé : il ne s'active qu'une fois la carte reliée.*

**Ce que vous pouvez faire :**

- **Lire les états** : le tableau se rafraîchit selon le réglage **Rafraîchir les entrées** de **Configuration › Éditeur…** (jamais, toutes les secondes, ou toutes les 2 secondes). Une option **Suspendre pendant une séquence** (cochée par défaut) met la lecture en pause pendant une séquence.
- **Commander une sortie à la main** : une fois le **mode manuel** activé, la colonne **Commande** permet d'activer ou de désactiver une sortie du programme. C'est le moyen de vérifier un câblage sans lancer de séquence.
- **Commander une prise à la main** : une prise du programme s'allume ou s'éteint depuis le tableau, hors séquence uniquement. Cette commande demande le firmware **0.3.1** ou plus, et la prise doit être dans la liste des prises (chapitre 3, section 3.3).

> **Hors séquence seulement.** Pendant une séquence, le mode manuel est refusé par la carte : arrêtez la séquence avant de commander une sortie ou une prise à la main.

> **Non vérifié sur la carte.** La lecture des états et les commandes manuelles des prises n'ont pas encore été testées sur la carte réelle. **[À CONFIRMER]**

---

## 2.11 Pastilles de plan : « fixe », « front », « moteur »

Quand le programme est sur la carte, chaque bloc peut porter une petite **pastille de plan**. Elle dit **comment la carte a prévu d'exécuter ce bloc** : à une date calculée à l'avance, après un signal d'entrée, ou en décidant au dernier moment. C'est une information, pas un réglage : elle ne change rien à ce que fait le programme.

| Pastille | Sens | Ce que ça veut dire pour vous |
|---|---|---|
| **fixe** | Date fixe | La carte a calculé la date du bloc à l'avance : elle est égale à celle de sa référence (le départ ou le dernier signal d'entrée) plus un décalage affiché en microsecondes. C'est le cas d'un Délai suivi d'un flash : l'instant du flash est connu avant même que la séquence démarre. |
| **front** | Attend un signal d'entrée | Le bloc attend un front sur une entrée (une cellule, un contact). Ce signal devient le **nouveau repère de temps** : les blocs « fixe » qui suivent se calculent à partir de lui. |
| **moteur** | Décidé à l'exécution | Le bloc dépend de quelque chose qui ne se sait qu'au moment voulu : une condition (Comparer, Logique), une boucle, une jonction de branches, une valeur lue. La carte le traite quand elle y arrive. |

Passez la souris sur une pastille pour lire son explication. Une pastille **fixe** peut aussi préciser que **sa sortie peut partir depuis l'interruption, sans attendre le moteur** : la carte a préparé l'ordre à l'avance pour qu'il parte au plus près de la date prévue, sans passer par le programme principal.

**D'où viennent les pastilles.** L'éditeur interroge la carte après chaque envoi, chaque téléchargement et chaque connexion. Elles décrivent donc **le programme qui est sur la carte**. Sans carte connectée, ou avec un firmware plus ancien que la version 0.3.12, aucune pastille n'apparaît. Si vous modifiez le programme sans le renvoyer, les pastilles restent celles de la version envoyée.

**Les masquer.** Si elles encombrent l'écran, **Configuration › Éditeur…** propose la case **Afficher les pastilles « fixe / front / moteur » sur les blocs** (cochée par défaut). Décochée, les pastilles disparaissent, mais l'éditeur continue d'interroger la carte. Ce choix est gardé dans le navigateur.

> **Une pastille ne mesure rien.** Elle décrit le plan de la carte, pas une précision obtenue. Les mesures de temps réel sont dans `docs/09-strategie-test-timing.md` et ne sont pas encore complètes. Cette fonction n'a pas été vérifiée à l'écran avec une carte connectée au moment de la rédaction. **[À CONFIRMER]**

---

## 2.12 Points de vigilance

- **Télécharger** remplace le programme affiché sans demander confirmation (Ctrl+Z pour revenir).
- **Envoyer** est refusé pendant une séquence : arrêtez d'abord.
- Une **pause** ne met pas les événements d'entrée en mémoire.
- Le **journal** et le **chronogramme** ne montrent que ce que l'éditeur a relu depuis la carte. Fermer l'éditeur pendant une séquence ne l'arrête pas, mais vous en perdez le suivi.
- Le **carnet** est propre à ce navigateur.
- La mise à jour du firmware **arrête le programme en cours** et redémarre la carte.
- En **mode tir**, le Wi-Fi de la carte est coupé pendant la séquence : le téléphone perd la liaison, c'est normal (chapitre 4, section 4.2). L'éditeur branché en USB, lui, continue de suivre la séquence.
- Une pastille **⚠ Événements perdus** signifie qu'un signal d'entrée n'a rien déclenché, ou que le journal a un trou (section 2.5).

---

## À vérifier avant la publication de ce chapitre

- Captures de la séquence en cours : journal rempli, chronogramme rempli, pastilles vertes. Elles nécessitent la carte branchée **[À FAIRE]**.
- Comportement du carnet lors d'un arrêt à la main (point marqué [À CONFIRMER]).
- Le moniteur d'E/S et le mode manuel (section 2.10) : états E/S lus et prises manuelles, non vérifiés sur la carte. **[À CONFIRMER]**
