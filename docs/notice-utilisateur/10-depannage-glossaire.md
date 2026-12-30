# Annexe — Dépannage et glossaire

Cette annexe rassemble les problèmes les plus fréquents, avec renvoi au chapitre qui les explique, puis le sens des mots utilisés dans la notice.

---

## A. Dépannage

### La carte et la connexion

| Ce que vous voyez | Ce qu'il faut faire | Détail |
|---|---|---|
| **Connecter** ne propose aucune carte | Changez de câble USB (il doit transmettre les données), puis de port de l'ordinateur. | Ch. 1, §1.8 |
| « Connexion échouée » ou « Version de protocole incompatible » | Mettez l'éditeur ou le firmware à jour pour qu'ils aient la même version. | Ch. 2, §2.2 et §2.8 |
| La carte n'alimente rien, ou rien ne s'allume | Vérifiez le câble USB, puis l'alimentation 12 V (centre positif, 12 V). | Ch. 1, §1.2 |
| L'éditeur ne s'ouvre pas, ou la page est blanche | Fermez la fenêtre noire `Editeur.bat`, puis relancez-la. | Ch. 1, §1.5 |
| « Web Serial n'est pas supporté » | Utilisez Chrome ou Edge. | Ch. 1, §1.1 |

### Le réseau Wi-Fi et les prises

| Ce que vous voyez | Ce qu'il faut faire | Détail |
|---|---|---|
| Le réseau n'apparaît pas sur le téléphone | Redémarrez la carte après l'enregistrement du Wi-Fi. | Ch. 1, §1.3 |
| La page `192.168.4.1` dit « Impossible de joindre la carte » | Le téléphone doit être connecté au réseau de la carte, et non au Wi-Fi de la maison. | Ch. 1, §1.4 |
| Une prise ne réagit pas, le journal dit « non acquittée » | Vérifiez son adresse, et qu'elle est sur le réseau de la carte. | Ch. 2, §2.5 et ch. 8, §8.4 |
| Une prise réagit avec plusieurs secondes de retard pendant un tir | En mode tir, les commandes données pendant la coupure du Wi-Fi sont gardées et partent à la fin. | Ch. 8, §8.4 |
| Le programme est refusé à cause d'une prise | Une prise sans nom, en double, ou à adresse invalide ne peut pas être envoyée. | Ch. 3, §3.3 |

### La séquence

| Ce que vous voyez | Ce qu'il faut faire | Détail |
|---|---|---|
| **Envoyer** est refusé : « Une séquence est en cours » | Arrêtez la séquence (**Arrêter**), puis envoyez. | Ch. 2, §2.3 |
| Le programme est refusé à l'envoi | Lisez le message et le bloc signalé sur le canevas. | Ch. 2, §2.3 |
| Un bandeau « N bloc(s) inaccessible(s) depuis Départ » | Reliez le bloc au reste du programme. | Ch. 4, §4.1 |
| La séquence reste « En cours » sans rien faire | Une entrée attend un signal qui n'arrive pas. Vérifiez le capteur et le canal. Arrêtez la séquence. | Ch. 6, §6.2 |
| « Un Délai calculé doit suivre un Chronomètre » | Placez un Chronomètre juste avant, relié à sa sortie **mesuré**. | Ch. 5, §5.2 |
| « Durée négative ou de plus de 30 minutes » | Corrigez la durée du bloc signalé. | Ch. 5, §5.1 |
| Le journal ne montre pas un bloc attendu | Ce bloc n'a pas été atteint : vérifiez les fils. | Ch. 9, §9.6 |
| Une pause rate un signal | Pendant une pause, les signaux d'entrée ne sont pas mémorisés. | Ch. 2, §2.4 |
| Une pastille « ⚠ Événements perdus » apparaît | Un signal d'entrée n'a rien déclenché (arrivé pendant une pause, ou avant que la séquence n'attende cette entrée), ou le journal a un trou. Relancez la séquence sans pause et vérifiez le câblage de l'entrée. | Ch. 2, §2.5 |
| Le téléphone perd la page pendant la séquence | C'est le **mode tir** : le Wi-Fi est coupé pendant l'exécution et revient à la fin. Attendez la fin du programme, ou arrêtez-le par l'éditeur en USB. | Ch. 4, §4.2 |
| Un programme en mode tir ne peut plus être arrêté depuis le téléphone | Le Wi-Fi est coupé et la durée maximale est à 0 (sans limite). Arrêtez par l'éditeur branché en USB, ou coupez l'alimentation. Choisissez une durée maximale pour la prochaine fois. | Ch. 4, §4.2 |
| Une pastille « fixe », « front » ou « moteur » est absente | Elle n'apparaît qu'avec la carte connectée, un programme envoyé et un firmware récent. Vérifiez aussi la case dans **Configuration › Éditeur…**. | Ch. 2, §2.11 |

### Les sorties et les appareils

| Ce que vous voyez | Ce qu'il faut faire | Détail |
|---|---|---|
| L'interrupteur **Mode manuel** est grisé | Connectez la carte : le mode manuel n'est disponible que carte connectée. | Ch. 2, §2.10 |
| Une sortie ou une prise ne répond pas à la commande manuelle | Arrêtez la séquence : les commandes manuelles sont refusées pendant une séquence. Pour les prises, il faut le firmware 0.3.1 ou plus. | Ch. 2, §2.10 |
| Une vanne ne s'ouvre pas, et la page du téléphone parle d'ouvertures refusées | La limite de vannes ouvertes en même temps est atteinte. Décalez les ouvertures, ou changez la limite si votre bloc 12 V le permet. | Ch. 1, §1.2 |
| Une vanne reste ouverte après **Arrêter** | Mettez l'état au STOP sur **Désactivé**, et coupez l'alimentation de la vanne. | Ch. 7, §7.2 et ch. 8, §8.1 |
| Une impulsion dure moins longtemps que prévu | La durée est plafonnée à 10 s. | Ch. 7, §7.3 |
| Le flash part trop tôt ou trop tard | Étalonnez le flash, et vérifiez la puissance réglée sur le flash. | Ch. 8, §8.2 et §8.6 |
| La vanne n'est pas compensée par le Délai calculé | Le modèle de vanne n'est pas configuré, ou le temps est en mauvaise unité. | Ch. 8, §8.1 |
| Une cellule déclenche sans arrêt, ou ne déclenche jamais | Refaites le réglage du seuil, ou vérifiez l'alignement de la cellule. | Ch. 6, §6.2 |
| Le servo force contre sa butée, ou ne bouge pas jusqu'au bout | Choisissez le bon **type de servo** dans le bloc PWM. La carte limite de toute façon le rapport cyclique entre 3 % et 12 % à 50 Hz. | Ch. 7, §7.4 |

### La mise à jour du firmware

| Ce que vous voyez | Ce qu'il faut faire | Détail |
|---|---|---|
| « Connectez d'abord la carte » | Connectez la carte, puis relancez la mise à jour. | Ch. 2, §2.8 |
| « Mise à jour échouée » | L'ancienne version reste en place. Relancez une fois la cause corrigée. Ne débranchez pas la carte pendant la mise à jour. | Ch. 2, §2.8 |

**En cas de doute, coupez l'alimentation de la carte et de toutes les charges avant toute intervention.**

---

## B. Glossaire

**Activé / Désactivé** : les deux niveaux d'une sortie qui maintient son état. Activé = la sortie est commandée ; Désactivé = elle ne l'est pas.

**Annuler (Ctrl+Z)** : revient à l'écran précédent. Utile après un téléchargement ou une création de programme, qui remplacent le programme affiché.

**Bloc** : une étape du programme, posée sur le canevas. Chaque bloc a un type (Vanne, Délai…) et des réglages.

**Canal** : le nom d'une entrée ou d'une sortie de la carte, tel qu'il apparaît dans les listes de l'éditeur. Chaque canal correspond à un connecteur ou à une sortie précise.

**Canevas** : la zone centrale où l'on place et relie les blocs.

**Couleur de repérage** : couleur donnée à un bloc pour le retrouver sur le programme. Elle n'a aucun effet sur le fonctionnement (chapitre 2, section 2.9).

**Carte capteur universelle** : petite carte qui relie un capteur (laser, photo, micro, piézo, contact, PIR, module) à une entrée RJ45 de la carte principale. Elle se règle avec des ponts et une résistance d'identification (chapitre 6, section 6.4).

**Chronogramme** : vue sur une ligne du temps, qui montre quand chaque sortie a été allumée pendant la dernière séquence.

**Chronomètre** : bloc qui mesure le temps entre deux signaux d'entrée.

**Convergence** : bloc qui réunit des branches, en continuant dès que la première arrive.

**Délai** : bloc qui attend une durée réglée.

**Délai calculé** : bloc qui attend le moment où un objet mesuré arrive à une cible, en tenant compte de sa vitesse et du retard du flash ou de la vanne.

**Étalonnage** : mesure du retard d'un flash, pour une puissance donnée. Il permet au Délai calculé de compenser ce retard.

**État au STOP** : l'état que prend une sortie quand on arrête la séquence (Activé ou Désactivé).

**Firmware** : le programme qui tourne sur la carte. Il se met à jour par USB (chapitre 2, section 2.8).

**Fil** : la liaison tirée d'un bloc vers le suivant. La séquence suit les fils de haut en bas.

**Front** : le sens d'un changement de signal. **Montant** = de bas à haut ; **Descendant** = de haut à bas. Un **front perdu** est un changement de signal qui n'a rien déclenché (chapitre 2, section 2.5).

**Impulsion** : signal bref, d'une durée réglée, qui revient seul au repos.

**Jonction** : point où plusieurs fils arrivent sur un même bloc. Le bloc attend alors toutes les branches, sauf Convergence et Logique.

**Logique** : bloc qui calcule une formule sur les valeurs de ses entrées a, b, c et d.

**Mode manuel** : réglage qui permet de commander une sortie ou une prise à la main, hors séquence (chapitre 2, section 2.10).

**Mode tir** : réglage du bloc Départ qui coupe le Wi-Fi de la carte pendant la séquence, et le rallume à la fin (chapitre 4, section 4.2).

**Moniteur d'E/S** : tableau de la colonne de droite qui montre l'état des entrées et des sorties du programme.

**Pastille de plan** : petite étiquette « fixe », « front » ou « moteur » sur un bloc du programme chargé sur la carte. Elle dit comment la carte a prévu de l'exécuter (chapitre 2, section 2.11).

**Point d'accès (Wi-Fi)** : le réseau que la carte crée elle-même, auquel se connectent les prises et le téléphone.

**Résistance d'identification (RID)** : résistance enfichée sur la carte capteur universelle, dont la valeur indique à la carte principale le type de capteur branché (chapitre 6, section 6.4).

**Prise connectée** : prise Wi-Fi (Shelly Plug S) que la séquence peut allumer ou éteindre.

**Protocole** : les règles d'échange entre l'éditeur et la carte. Les versions doivent correspondre.

**PWM** : sortie qui produit un signal continu, à une fréquence et un rapport cyclique réglés. Sur cette carte, elle commande le servo.

**Servo (type de)** : modèle de servo, avec sa plage d'impulsion et son angle. Le bloc PWM s'en sert pour ne pas dépasser la plage du servo (chapitre 7, section 7.4).

**Séquence** : l'exécution d'un programme sur la carte, du Départ à la Fin.

**Zone du bas** : la zone sous le canevas qui affiche le journal et le chronogramme.

**SSID** : le nom du réseau Wi-Fi de la carte.

**USB seul** : la carte alimentée seulement par USB, sans l'alimentation 12 V. Elle reste joignable pour la configuration, mais ses entrées et ses sorties ne sont pas en service (chapitre 1, §1.2).

**Valeur** : nombre produit par un bloc (Variable, Délai, Entrée, sorties à niveau…) et lu par les blocs de comparaison ou de logique. Un bloc qui n'a pas encore été exécuté donne 0.

**Vanne** : bloc qui commande une électrovanne, sur l'une des six sorties Vanne 1 à Vanne 6.

**WPA2** : le type de chiffrement du réseau Wi-Fi de la carte. Le mot de passe fait de 8 à 63 caractères.
