# 12. Procédure de test manuel sur carte de développement

Écrit le 2026-09-18. Objectif : passer **tous les blocs du catalogue en revue** sur la vraie carte, avec des entrées et des LED câblées à la main, sans attendre la carte définitive.

Ce document est fait pour être suivi au banc, dans l'ordre. Chaque test dit quoi câbler, quoi faire, et **ce qui prouve que ça marche** — pas seulement « ça a l'air bon ».

Si tu ne dois en faire qu'un seul : **§12.8**, la mesure de latence. Elle ne demande qu'un fil et répond à la seule question qui décide vraiment si l'appareil convient à la photographie haute vitesse.

---

## 12.1 Ce que cette procédure prouve, et ce qu'elle ne prouve pas

**Elle prouve** : que chaque type de bloc s'exécute réellement sur le matériel, dans le bon ordre, et agit sur la bonne broche.

**Elle ne prouve rien sur la précision temporelle.** Un œil humain et une LED ne mesurent rien en dessous de ~50 ms. Toutes les mesures de timing réelles appartiennent à la Phase 7, à l'oscilloscope ([09-strategie-test-timing.md](09-strategie-test-timing.md)).

> ⚠️ **Les durées des tests ci-dessous (300 ms, 2 s, 4 s…) sont choisies pour être *visibles à l'œil*, pas parce que le moteur serait lent.** Les blocs eux-mêmes coûtent des microsecondes : mesuré sur la carte le 2026-09-18 via les horodatages internes, enchaîner un bloc au suivant prend **~7 µs**, une Convergence ajoute **~41 µs**, et un délai de 300 ms s'exécute en 300 036–300 041 µs (soit **+38 µs** au nominal, 5 µs de dispersion sur 5 passages). Si un test dit « la LED s'allume après ~4 s », c'est parce que le graphe contient un bloc Délai de 4 s — retire-le et ce sera instantané. Ces chiffres sont des mesures **internes** (l'instant où le moteur exécute chaque bloc) ; la sortie électrique réelle à la broche reste à mesurer à l'oscilloscope.

**Elle ne teste pas la carte définitive.** Le brochage de [03-architecture-materielle.md](03-architecture-materielle.md) §3.6 (driver MOSFET, opto-isolation, expandeur I2C) n'existe pas encore. La carte de développement expose 8 GPIO nus — voir §12.4, c'est le principal piège.

---

## 12.2 Matériel minimal

| Quantité | Élément | Pour |
|---|---|---|
| 8 | LED (n'importe quelle couleur) | observer les sorties |
| 8 | Résistances 330 Ω à 1 kΩ | en série avec chaque LED |
| 2 | Boutons poussoirs | entrées numériques |
| 1 | Potentiomètre 10 kΩ | entrée analogique (bloc Comparer) |
| 1 | Strap (fil simple) | mesure de latence §12.8 |
| — | Plaque d'essai + fils | — |

Les deux ports USB-C de la carte doivent être branchés **en même temps** :
- le port marqué **UART** sert à flasher (COM17 ici) ;
- le port marqué **USB** est celui que l'éditeur utilise (COM16 ici).

---

## 12.3 Sécurité électrique — non négociable

> **Ne branche jamais une vanne, un flash, un solénoïde ou un appareil photo directement sur un GPIO.** Ni « juste pour voir », ni « juste deux secondes ».

La règle du projet ([03-architecture-materielle.md](03-architecture-materielle.md) §3.4) est : GPIO → driver / opto-isolation → étage de puissance → charge, avec une alimentation séparée pour la charge. Rien de tout ça n'existe sur la carte de développement.

Ce qui est acceptable ici : **une LED avec sa résistance en série**, quelques milliampères, pour *observer* un signal. Ce n'est pas une charge, c'est un témoin.

Câblage des LED : GPIO → résistance → anode LED → cathode → GND.

Câblage des boutons : GPIO → bouton → 3V3. **Pas besoin de résistance externe** : depuis le 2026-09-18, le firmware active le pull interne opposé au front attendu (pull-down pour un front montant, pull-up pour un front descendant). Une entrée non câblée repose donc à un niveau défini au lieu de flotter.

Potentiomètre : 3V3 → extrémité 1, GND → extrémité 2, curseur → GPIO. Ne dépasse jamais 3,3 V sur une entrée analogique.

---

## 12.4 Le piège principal : quelle broche pour quel canal ?

**Le nom du canal dans l'éditeur ne détermine PAS la broche physique sur la carte de développement.**

Les noms (`Vanne 1`, `Flash 2`, `Entrée 1`…) correspondent au brochage de la *future* carte. Sur la carte de développement, le firmware fait autre chose :

> Le firmware attribue un **index** à chaque nom de canal distinct, dans l'ordre où il le rencontre en parcourant le tableau `nodes` du programme. Cet index donne la broche : **index 0 → GPIO4, index 1 → GPIO5, … index 7 → GPIO11.**

Conséquence pratique : le même bloc `Vanne 1` peut tomber sur GPIO4 dans un programme et sur GPIO6 dans un autre, selon les autres blocs présents.

**Comment travailler avec ça, simplement :**

1. **Un seul canal par programme de test** quand c'est possible → il prend forcément l'index 0 → **GPIO4**. C'est le cas de la plupart des tests ci-dessous.
2. Pour un programme à plusieurs canaux, **exporte le programme** (bouton « Exporter le programme ») et lis le tableau `nodes` de haut en bas : le 1ᵉʳ nom de canal rencontré est sur GPIO4, le 2ᵉ nom **différent** sur GPIO5, etc.
3. En cas de doute, fais le test 0 ci-dessous avant tout le reste.

### Test 0 — établir la correspondance (à faire en premier)

| | |
|---|---|
| **Câblage** | Une LED sur **GPIO4**, une sur **GPIO5**. |
| **Programme** | Départ → Vanne (`Vanne 1`, État = Activé) → Délai 1 s → Sortie numérique (`Sortie 1`, État = Activé) → Fin |
| **Attendu** | La LED GPIO4 s'allume, puis une seconde plus tard celle de GPIO5. |
| **Si ça échoue** | Les deux LED inversées = ton ordre de nœuds diffère ; relis l'export JSON. Aucune LED = vérifie d'abord la connexion (§12.5). |

---

## 12.5 Démarrer l'éditeur et se connecter

```
cd pc-editor
npm install        # la première fois seulement
npm run dev
```

Le serveur affiche l'adresse à ouvrir, typiquement `http://localhost:5173/` (il prend 5174, 5175… si le port est déjà pris — lis la ligne `Local:` affichée). Ouvre-la dans **Chrome ou Edge** : Web Serial n'existe pas dans Firefox ni Safari.

Pour arrêter le serveur : `Ctrl+C` dans ce terminal.

Ensuite, dans l'éditeur :
1. **Connecter** → choisis le port du connecteur **USB** (pas UART) dans la fenêtre du navigateur.
2. Construis le graphe.
3. **Envoyer au contrôleur**.
4. **Démarrer**.
5. Lis le **Journal** à droite (bouton *Rafraîchir*). *Vider* avant chaque test rend la lecture beaucoup plus claire.

> ⚠️ **Avant tout reflash de la carte, clique sur Déconnecter** (ou ferme l'onglet). Tant que le navigateur tient le port, `idf.py flash` échoue.

---

## 12.6 Limites connues — ne pas les confondre avec un bug

| Limite | Détail |
|---|---|
| **8 canaux distincts maximum** | La carte de développement n'expose que GPIO4–GPIO11. Un 9ᵉ canal distinct dans un programme ne pilote **rien**, silencieusement. |
| **6 canaux PWM simultanés** | Vraie limite matérielle (2 groupes MCPWM × 3 opérateurs). Le 7ᵉ ne fait rien. |
| **Impulsion : 10 s maximum** | Au-delà, la durée est écrêtée, avec un avertissement sur le port UART. |
| **Analogique : évite le 8ᵉ canal** | Un canal analogique qui tombe sur l'index 7 (GPIO11) est lu sur le mauvais convertisseur et renvoie une valeur fausse sans erreur. Bug connu, à corriger. Garde le potentiomètre sur les index 0 à 6. |
| **Une valeur est un instantané** | Si/Comparer/Logique/Non lisent ce que le bloc câblé en amont a calculé **la dernière fois qu'il s'est exécuté**, pas l'état live du matériel. Un bloc qui n'a pas encore tourné vaut 0. |
| **Le Journal se vide à la lecture** | *Rafraîchir* consomme les événements. Ce qui est affiché ne réapparaîtra pas. |
| **Pause : les entrées sont perdues** | Un front qui arrive pendant une pause est ignoré, pas mis en file. C'est voulu. |

---

## 12.7 Tests bloc par bloc

21 blocs, regroupés. Coche au fur et à mesure. Sauf mention contraire : **Vider** le journal, **Envoyer**, **Démarrer**, puis **Rafraîchir**.

### Contrôle

| # | Bloc | Programme de test | Preuve attendue |
|---|---|---|---|
| 1 | **Départ**, **Fin** | Départ → Vanne (Activé) → Fin | LED GPIO4 allumée ; le bandeau repasse à « Connecté » (et non « En cours ») : le graphe s'est terminé seul. |
| 2 | **Délai** | Départ → Vanne (Activé) → Délai 2 s → Vanne (Désactivé) → Fin | LED allumée **2 s** puis éteinte. Chronomètre au téléphone : c'est le seul test où l'ordre de grandeur se vérifie à l'œil. |
| 3 | **Boucle** | Départ → Boucle (3) —`continue`→ Vanne (Activé) → Délai 300 ms → Vanne (Désactivé) → Délai 300 ms → **retour vers l'entrée de Boucle** ; `done` → Fin | La LED clignote **exactement 3 fois** puis s'arrête. Le fil de retour est le point clé : sans lui la boucle ne boucle pas. |
| 4 | **Variable** (Constante) + **Si** | Départ → Variable (Constante, Valeur = 1) → Si —`true`→ Vanne (Activé) → Fin ; `false` → Fin | LED allumée. Repasse la Valeur à **0** et renvoie : LED éteinte. C'est le test qui prouve que la branche `false` est bien prise. |
| 5 | **Variable** (Capturer numérique) | Bouton sur GPIO4. Départ → Délai 3 s → Variable (Capturer entrée numérique, `Entrée 1`) → Si —`true`→ Sortie numérique (`Sortie 1`, Activé) | **Maintiens le bouton appuyé** pendant les 3 s. LED GPIO5 allumée. Recommence sans appuyer : éteinte. Prouve la capture instantanée. |
| 6 | **Comparer** | Potentiomètre sur GPIO4. Départ → Variable (Capturer entrée analogique, `Analogique 1`) → Comparer (`>`, Seuil 2000) —`true`→ Sortie numérique (Activé) | Potentiomètre à fond → LED allumée. Au minimum → éteinte. Cherche le point de bascule en tournant doucement. |
| 7 | **Logique** (ET puis OU) | Départ → (branche A) Vanne 1 (Activé) ; (branche B) Vanne 2 (**Désactivé**) ; les deux → Logique → Sortie numérique (Activé) | Formule = **ET** → LED de sortie éteinte. Bascule sur **OU**, renvoie → allumée. ⚠️ Mets bien une vanne à Activé et l'autre à **Désactivé** : avec les deux à Activé, ET et OU donnent le même résultat et le test ne prouve rien. |
| 8 | **Non** | Départ → Variable (Constante, 0) → Non —`true`→ Vanne (Activé) | LED allumée (car NON(0) = vrai). Passe la constante à 1 : éteinte. |
| 9 | **Convergence** | Départ → (branche A) Délai 500 ms ; (branche B) Délai 4 s ; les deux → Convergence → Vanne (Activé) → Fin | La LED s'allume après **~0,5 s**, pas 4 s. C'est toute la différence avec une jonction ordinaire, qui attendrait les deux. (Les 0,5 s et 4 s sont les deux blocs Délai du graphe ; la Convergence elle-même coûte ~41 µs.) |
| 10 | Jonction ordinaire (comparaison) | Le même graphe mais Convergence remplacée par la Vanne directement (les deux branches arrivent sur la Vanne) | La LED s'allume après **~4 s**. À faire juste après le test 9 : c'est la comparaison qui rend la sémantique évidente. |

### Entrée

Ces cinq blocs partagent le même exécuteur : ils attendent un front sur leur canal. Ce qui change, c'est le pool de broches et, pour deux d'entre eux, le champ Front.

| # | Bloc | Programme de test | Preuve attendue |
|---|---|---|---|
| 11 | **Entrée numérique** | Bouton GPIO4, LED GPIO5. Départ → Entrée numérique (`Entrée 1`) → Sortie numérique (`Sortie 1`, Activé) → Fin | Après *Démarrer*, **rien ne se passe**. Appuie sur le bouton → la LED s'allume. Le journal montre un événement `input`. |
| 12 | **Front d'entrée** — montant | Même graphe, bloc Front d'entrée, Front = **Montant** | La LED s'allume à l'**appui**. |
| 13 | **Front d'entrée** — descendant | Idem, Front = **Descendant** | La LED s'allume au **relâchement**, pas à l'appui. C'est le seul test qui prouve que le champ Front a un effet réel. |
| 14 | **Cellule photoélectrique** | Même graphe (bloc Cellule photoélectrique, champ Front disponible) | Identique au test 12. Vérifie surtout que le canal choisi tombe bien sur la broche où est ton bouton (§12.4). |
| 15 | **Déclencheur externe** | Même graphe, bloc Déclencheur externe | Identique. |
| 16 | **Capteur piézo** | Même graphe, bloc Capteur piézo (champ canal en **texte libre** — tape le même nom que ton bouton) | Identique. Si le canal ne réagit pas, c'est probablement que le texte libre a créé un canal distinct : vérifie l'export. |

### Sortie et Spécialisé

| # | Bloc | Programme de test | Preuve attendue |
|---|---|---|---|
| 17 | **Sortie numérique**, **Vanne** | Départ → le bloc (Activé) → Délai 2 s → le bloc (Désactivé) → Fin | LED 2 s. Journal : deux événements `output` (valeur 1 puis 0). |
| 18 | **Mode Impulsion** | Départ → Vanne (État = **Impulsion**, Durée = **2 s**) → Fin | LED allumée ~2 s puis éteinte **toute seule**, sans second bloc. Journal : un événement `pulse`, aucun `output`. C'est le test qui prouve les impulsions longues (avant le 2026-09-18 elle ne durait que 33 ms). |
| 19 | **Sortie impulsion**, **Déclencheur flash**, **Déclencheur caméra** | Départ → le bloc (Durée = **1 s**) → Fin | LED ~1 s puis extinction seule. Avec la durée par défaut (100 µs / 50 µs) tu ne verras **rien** : c'est normal, une impulsion de flash est invisible à l'œil. Monte toujours à 1 s pour ce test. |
| 20 | **PWM** | Départ → PWM (Activé, Fréquence 1000 Hz, Rapport cyclique **10 %**) → Délai 5 s → PWM (Désactivé) → Fin | LED faiblement allumée 5 s. Refais à **90 %** : nettement plus lumineuse. La différence de luminosité est la preuve. |
| 21 | **Arrêt et état sûr** | Reprends le test 20 à 90 %, mais **clique sur Arrêter** pendant les 5 s | La LED s'éteint immédiatement. Refais avec le test 18 (Impulsion 5 s) et Arrête au milieu : la LED doit s'éteindre aussi, sans attendre la fin de l'impulsion. |

### Commandes (hors blocs)

| # | Quoi | Comment | Preuve attendue |
|---|---|---|---|
| 22 | **Pause / Reprendre** | Test 2 mais avec un Délai de **10 s**. Démarrer, attendre ~3 s, **Pause**, attendre 10 s, **Reprendre**. | La LED s'éteint ~7 s après la reprise, pas immédiatement : le temps restant a été préservé. |
| 23 | **Télécharger depuis le contrôleur** | Sur un canevas vide, clique *Télécharger depuis le contrôleur* | Le dernier programme envoyé réapparaît à l'identique. |
| 24 | **Bloc retiré** | Ouvre un ancien fichier de programme utilisant `SOLENOID`, `COUNTER`, `TIMEOUT`, `PULSE`, `STOP`, `LASER`, `STROBE` ou `SENSOR` | Le contrôleur refuse avec *block type not compiled by this firmware build*. Attendu : ces blocs ont été retirés le 2026-09-18. |

---

## 12.8 Mesurer la latence du chemin critique (un seul strap)

C'est le test le plus important du document pour ton usage réel, et il ne demande **qu'un fil**.

La question à laquelle il répond : combien de temps s'écoule entre le front de la cellule photoélectrique et la réaction du moteur, et surtout **de combien ce délai varie d'un déclenchement à l'autre**. Un retard constant se rattrape avec un bloc Délai. Une dispersion, non — c'est elle qui fait que deux photos d'une même série ne se ressemblent pas.

### Câblage

Un unique strap entre **GPIO4** et **GPIO5**. Rien d'autre. Débranche les LED et les boutons.

```
    GPIO4 (sortie, stimulus) ──────┐
                                   │   un seul fil
    GPIO5 (entrée, photogate) ─────┘
```

### Exécution

Ferme l'onglet de l'éditeur (ou clique *Déconnecter*), puis :

```
cd firmware/hal/esp32s3/tools
python measure_input_latency.py --port COM16 -n 200
```

Le programme fait diverger deux branches : l'une se met en attente d'un front sur GPIO5, l'autre attend 20 ms puis met GPIO4 à 1. Le strap transforme ça en vrai front électrique, et les horodatages internes du firmware donnent l'écart.

### Lecture du résultat

L'outil affiche min / médiane / p95 / max / écart-type, et surtout **l'amplitude** (max − min). C'est ce dernier chiffre qui compte. Il le convertit aussi en millimètres : à 2,4 m/s (goutte tombée d'environ 30 cm), 1 ms de dispersion = 2,4 mm de variation de position.

| Amplitude mesurée | Ce que ça veut dire |
|---|---|
| < 200 µs | Excellent — 0,5 mm de variation, invisible sur une série |
| 200 µs – 1 ms | Correct pour des gouttes, à surveiller pour des collisions serrées |
| > 1 ms | Problématique : > 2,4 mm d'écart entre deux photos supposées identiques |

Si l'outil dit *« Aucun front détecté »*, c'est presque toujours le strap : vérifie qu'il relie bien GPIO4 et GPIO5.

### Ce que ce test ne dit pas

Il mesure jusqu'à la **réaction du moteur**, pas jusqu'au front électrique en sortie de la broche du flash. C'est donc une **borne inférieure** de la latence réelle bout-en-bout, et une bonne estimation de la dispersion. La mesure complète reste à faire à l'oscilloscope en Phase 7 ([09-strategie-test-timing.md](09-strategie-test-timing.md)).

---

## 12.9 Quoi noter

Pour chaque test qui échoue, note ces quatre choses — sans elles, un diagnostic à distance est de la devinette :

1. **Le numéro du test** et ce que tu attendais.
2. **Ce qui s'est réellement passé** (quelle LED, quand).
3. **Le contenu du Journal** (bouton *Rafraîchir*), copié tel quel.
4. **Le programme exporté** (bouton *Exporter le programme*) — c'est lui qui donne l'ordre des nœuds, donc le mapping des broches.

Le point 4 est celui qu'on oublie et c'est presque toujours le plus utile : plusieurs faux bugs se sont révélés être un canal tombé sur une autre broche que prévu, ou un graphe de test non discriminant (voir l'avertissement du test 7).

Si la carte cesse complètement de répondre — plus aucune commande, même *Rafraîchir* — c'est un blocage dur : appuie sur le bouton **RESET** de la carte, puis note précisément le graphe qui l'a provoqué. Ce symptôme exact a déjà été rencontré et corrigé une fois (voir CLAUDE.md), sa réapparition serait une régression importante.
