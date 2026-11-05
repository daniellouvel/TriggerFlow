# Simulations LTspice (31/10/2026)

Trois montages simulés avec LTspice en mode automatique. Chaque fichier `.cir` s'ouvre dans LTspice (Fichier, Ouvrir), et les valeurs se changent dans les lignes `.param`. Les courbes PNG sont produites par `tracer.py` à partir des fichiers `.raw`.

Les modèles sont proches des vraies pièces, pas identiques : AO3400A remplacé par l'IRLML6344 (30 V, seuil d'environ 1 V, 22 mΩ, 6,8 nC), SS34 par la MBRS340, SMF9.0A par une diode Zener de 10,5 V, TLV9062 et MCP6S91 par l'ampli générique de LTspice réglé sur les valeurs de leur fiche. Les chiffres donnent donc des ordres de grandeur fiables, à confirmer par la mesure.

## 1. Fermeture d'une électrovanne (`vanne.cir`)

Montage d'une sortie VALVE de la carte principale : 12 V, bobine (L variable, 24 Ω, soit une vanne 12 V d'environ 6 W), Q91, SS34 en série avec la TVS SMF9.0A, grille commandée par le GPIO à travers 220 Ω. La vraie vanne n'est pas encore connue : trois inductances sont essayées. La simulation ne tient pas compte du mouvement mécanique du noyau.

| Inductance | Coupure à 50 % du courant, diode seule | Coupure à 50 %, avec TVS | Coupure à 10 %, diode seule | Coupure à 10 %, avec TVS | Gain |
|---|---|---|---|---|---|
| 20 mH | 0,56 ms | 0,25 ms | 1,78 ms | 0,53 ms | 3,4 fois plus rapide |
| 60 mH | 1,68 ms | 0,75 ms | 5,34 ms | 1,58 ms | 3,4 fois |
| 150 mH | 4,19 ms | 1,87 ms | 13,3 ms | 3,94 ms | 3,4 fois |

- **Tension maximale sur le drain de Q91 :** 23,2 V avec la TVS (12,3 V avec la diode seule), sous les 30 V de l'AO3400A : marge de 6,8 V. Avec un bloc de 13 V, environ 25 V. Conforme au calcul du 30/10.
- **Énergie absorbée par la TVS à chaque fermeture :** 1,4 mJ (20 mH), 4,3 mJ (60 mH), 10,7 mJ (150 mH). Très en dessous de ce que supporte une SMF9.0A ; même à 5 fermetures par seconde avec 150 mH, environ 54 mW en moyenne.
- **Oscillation en fin de coupure :** quand la TVS cesse de conduire, la tension du drain oscille quelques dizaines de µs autour de 12 V (entre environ 2 et 23 V), sans dépasser la tension maximale. Sans danger.
- **Ouverture :** le courant atteint 90 % de sa valeur finale après 1,9 ms (20 mH), 5,8 ms (60 mH) et 13,9 ms (150 mH), limité par L/R sous 12 V. Avec la TVS, la vanne se ferme donc plus vite qu'elle ne s'ouvre. Conséquence pour le firmware : mesurer le retard d'ouverture de la vraie vanne et le compenser dans les délais. Une ouverture plus rapide demanderait une surtension au démarrage (non prévue sur la V3).

Courbes : `vanne_courant.png`, `vanne_tension_drain.png`, `vanne_ouverture.png`.

**Conclusion :** la TVS SMF9.0A fait ce qu'on attendait (fermeture environ 3,4 fois plus rapide) sans mettre l'AO3400A en danger.

## 2. Carte Photo : amplificateur de transimpédance (`photo_tia.cir`, `photo_tia_tran.cir`)

BPW34 (capacité de 40, 70 ou 100 pF), R7 = 47 kΩ, C6 = 10 pF, TLV9062 (10 MHz, 6,5 V/µs), polarisation de 0,108 V par R5 et R6, sortie par R2 et 100 pF de câble.

- **Gain :** 47 kΩ (93,4 dBΩ), conforme.
- **Bande passante à -3 dB :** 403 kHz (40 pF), 447 kHz (70 pF), 475 kHz (100 pF). L'estimation du 30/10 (environ 340 kHz) était prudente.
- **Stabilité :** aucune surtension en fréquence, dépassement de 0 à 0,9 % sur un front de lumière. Montage stable, bien amorti, quelle que soit la capacité de la photodiode.
- **Front de lumière de 10 µA :** sortie de 0,108 à 0,578 V ; temps de montée (10 à 90 %) de 0,72 à 0,87 µs ; mi-hauteur atteinte en 0,39 à 0,46 µs.

Courbe : `photo_tia_front.png`.

**Conclusion :** R7 = 47 kΩ et C6 = 10 pF conviennent, rien à changer.

## 3. Latence d'une entrée capteur de la carte principale (`entree_latence.cir`)

Chaîne de la voie 1 : sortie de la carte fille (100 Ω) et câble, R17 2,2 kΩ et C12 100 pF, écrêtage BAT54S, PGA MCP6S91 (bande passante et vitesse de la fiche pour chaque gain), R15 10 kΩ, comparateur TLV3501 avec hystérésis (R20 680 kΩ), R16 33 Ω, GPIO.

| Cas | Retard du front capteur au GPIO |
|---|---|
| Module numérique 0 à 3,3 V, gain 1 | 0,83 µs |
| Carte Photo, 10 µA de lumière, gain 4 | 0,24 µs |
| Carte Photo, signal faible de 50 mV, gain 16 | 0,27 µs |

Ajouter 4,5 ns (typique) à 7 ns (pire cas) pour le comparateur lui-même. Au gain 1, c'est la vitesse de sortie du PGA (4 V/µs) qui limite.

Courbes : `entree_latence.png`, `entree_pga.png`.

**Conclusions :**

- La latence de l'entrée est inférieure à 1 µs dans tous les cas, négligeable devant le temps de chute d'une goutte et le retard d'une vanne (millisecondes).
- **Pour le firmware :** avec la carte Photo, la sortie au repos vaut 0,108 V ; au gain 32, le PGA sortirait 3,46 V et resterait saturé (alimentation de 3,3 V). Limiter le gain à 16 avec la carte Photo (repos à 1,73 V) ou choisir le gain en fonction du niveau de repos mesuré par l'ADC.

## 4. Entrée capteur : bruit, mauvais branchement, réglage du seuil

### 4.1 Front lent et bruité (`entree_bruit.cir`)

Signal capteur qui monte lentement (0,4 à 1,2 V en 200 µs) avec 30 mV crête à crête de bruit, gain 1, seuil à 0,8 V. Comparaison entre la carte actuelle (hystérésis par R20 680 kΩ) et la même sans R20.

- **Sans hystérésis :** le GPIO bascule au moins 3 fois en 2 µs autour du seuil : plusieurs déclenchements pour un seul événement.
- **Avec hystérésis (carte actuelle) :** un seul front propre.
- L'hystérésis vaut environ 48 mV à la sortie du PGA, soit 48 mV divisés par le gain à l'entrée : 48 mV au gain 1, 3 mV au gain 16. Aux gains élevés, un signal lent et bruité peut donc encore donner plusieurs fronts. **Pour le firmware :** ne prendre en compte que le premier front d'un déclenchement (verrouillage pendant la séquence).

Courbes : `entree_bruit_gpio.png`, `entree_bruit_signal.png`.

### 4.2 Tension anormale sur SENS (`entree_surtension.cir`)

Tension continue de -12 à +15 V appliquée sur SENS, par une source franche (1 Ω) ou à travers les 100 Ω de sortie d'une carte fille.

- **Jusqu'à 5 V (cas d'un capteur alimenté en 5 V) :** aucun risque. La TVS D14 ne conduit pas, l'écrêtage BAT54S limite l'entrée du PGA à 3,53 V (maximum admis : 3,6 V), avec 0,6 mA dans les diodes.
- **Entre -12 et +12 V :** l'entrée du PGA reste entre -0,28 et 3,57 V, protégée par R17 et la BAT54S (3 mA au plus dans les diodes, sans risque).
- **Point faible : la TVS D14 (PESD5V0S1BB), faite pour les décharges électrostatiques, pas pour une tension permanente.** Elle commence à conduire vers 7 V. À 12 V, environ 45 mA et 0,33 W à travers 100 Ω (trop pour un boîtier SOD-523), et plus d'un ampère avec une source franche : elle claquerait. En général elle se met alors en court-circuit : la voie concernée ne fonctionne plus, les autres voies ne sont pas touchées. Réparation : remplacer ou retirer D14.
- **Pour la notice :** capteurs alimentés en 5 V uniquement ; ne jamais brancher un capteur ou un appareil qui sort plus de 5 V sur une entrée.

Courbes : `entree_surtension_pga.png`, `entree_surtension_tvs.png`.

### 4.3 Réglage du seuil (`entree_seuil.cir`)

Changement de seuil de 0,5 à 1,65 V par le MCP4728, à travers le filtre R13 1 kΩ / C11 100 nF (constante de temps 0,1 ms).

- À 1 % de la nouvelle valeur après 0,46 ms, à 5 mV après 0,55 ms, à 1 mV après 0,71 ms.
- **Pour le firmware :** après avoir écrit un seuil, attendre au moins 1 ms avant d'armer l'interruption de la voie. Le filtre a un avantage : le seuil ne bouge pas avec le bruit.

Courbe : `entree_seuil.png`.

## 5. Sortie flash (`flash_sortie.cir`)

GPIO, 180 Ω, LED du HCPL-063L, sortie collecteur ouvert avec rappel de 10 kΩ, SN74LVC2G04, 2N7002 (rappel de grille 100 kΩ), TVS SMF24A, câble et flash moderne (contact tiré à 6 V par 47 kΩ et 1 nF dans le flash). Le HCPL-063L est modélisé par les temps de sa fiche (pas de modèle LTspice) : retard de 50 ns typique, 75 ns au maximum.

- **Retard de l'ordre du GPIO à la fermeture du contact du flash :** 78 ns (opto typique), 103 ns (opto au maximum de la fiche). Le front qui déclenche le flash est le front descendant de l'opto, rapide ; la résistance de rappel de 10 kΩ ne ralentit que le relâchement.
- **Relâchement :** 130 à 150 ns.
- **Courant de LED :** 9,6 mA, au-dessus du seuil garanti de l'opto (5 mA au maximum).
- Le contact descend à 0,5 mV : fermeture franche.

Courbe : `flash_sortie.png`.

**Conclusion :** environ 0,1 µs de retard électronique, négligeable devant le retard propre d'un flash (plusieurs µs à plusieurs dizaines de µs selon le modèle).

## 6. Maintien des vannes en PWM (`vanne_pwm.cir`)

Option envisagée pour le firmware : ouvrir la vanne à pleine tension pendant 20 ms, puis la maintenir en PWM (rapport cyclique de 50 %) pour réduire l'échauffement. Bobine de 60 mH / 24 Ω ; fréquences de 1, 5 et 20 kHz.

| Montage | Courant de maintien moyen | Puissance dans la TVS | Puissance dans la bobine |
|---|---|---|---|
| Diode seule (TVS pontée) | 0,245 à 0,250 A (50 % du nominal) | 0 | 1,4 à 1,5 W au lieu de 6 W |
| Carte actuelle (avec TVS) | 0,028 à 0,044 A (6 à 9 % du nominal) | 0,15 à 0,22 W en continu | 0,02 à 0,06 W |

**Conclusion importante pour le firmware : avec la TVS, le maintien en PWM ne fonctionne pas.** Pendant chaque coupure de la PWM, la TVS vide le courant de la bobine très vite : le courant de maintien tombe à 6 à 9 % du nominal, la vanne se refermerait, et la TVS chaufferait inutilement. **Commander les vannes en tout ou rien.** Pour la photo de gouttes, les vannes ne restent ouvertes que quelques millisecondes à quelques centaines de millisecondes : l'échauffement n'est pas un problème. Si un usage demande un jour de longues ouvertures avec maintien en PWM, il faut ponter la TVS de la voie concernée (pont de soudure), au prix d'une fermeture plus lente.

Courbe : `vanne_pwm.png`.

## 7. Mise sous tension (`demarrage.cir`)

Bloc 12 V qui monte en 1, 10 ou 50 ms ; LM2596 5 V, SS14, AMS1117 vers 3V3_MCU et vers +3V3 modélisés par leur comportement (pas leur commutation) ; EN de l'ESP32 par R108 10 kΩ et C102 1 µF.

| Montée du bloc 12 V | 3V3_MCU atteint 3,0 V | EN atteint 2,47 V (seuil haut, 0,75 x 3,3 V) | Marge | EN quand 3V3_MCU atteint 3,0 V |
|---|---|---|---|---|
| 1 ms | 0,5 ms | 14,3 ms | 13,8 ms | 0,04 V |
| 10 ms | 4,9 ms | 17,7 ms | 12,8 ms | 0,35 V |
| 50 ms | 24,2 ms | 33,2 ms | 9,0 ms | 1,29 V |

- L'ESP32 sort du reset 9 à 14 ms après que son alimentation a atteint 3,0 V, très au-delà des 50 µs demandés par Espressif, même avec un bloc lent.
- Le +3V3 des périphériques (U124) arrive en même temps que 3V3_MCU (0,03 à 0,8 ms d'écart) : les circuits I2C et SPI sont alimentés avant que l'ESP32 démarre.
- Pendant toute la montée, les sorties restent au repos (rappels vérifiés le 31/10).

Courbe : `demarrage.png`.

**Conclusion :** démarrage sûr, pas besoin de superviseur de tension.

## 8. Carte Audio (`audio.cir`, `audio_r12_vmid.cir`)

Schéma de la carte Audio (PCB8) lu dans EasyEDA : entrée polarisée à VMID (2,5 V) par R9, écrêtage D2 ; U1A en gain 1 + R7/R8 = 22, coupure basse 34 Hz (R8, C7), coupure haute 16 kHz (R7, C6) ; liaison par C9 vers U1B, **dont l'entrée + est rappelée à GND par R12** ; U1B en détecteur de crête (D3, C10, R13, constante de décroissance 1 ms). Trois cas : micro avec 20 mV crête (environ 100 dB SPL), micro avec 100 mV crête (claquement de mains proche), piézo frappé (sinus amorti de 20 V crête à 3 kHz). Les diodes de protection d'entrée de U1B sont ajoutées au modèle.

| Cas | Montage actuel : entrée + de U1B au plus bas | Courant dans la protection d'entrée de U1B | Enveloppe (au-dessus du repos) | Retard de l'enveloppe |
|---|---|---|---|---|
| Micro, 20 mV | -0,22 V | négligeable | 0,21 V | — |
| Micro, 100 mV | -0,73 V | 4,2 mA | 1,54 V | 0,09 ms |
| Piézo frappé | -0,99 V | **25 mA** (limite de sortie de U1A) | 4,5 V | 0,003 ms |

**Défaut trouvé :** l'entrée + de U1B reçoit le signal alternatif centré sur 0 V (R12 vers GND), sans résistance série. Les alternances négatives la font passer sous la masse ; la protection interne de l'ampli conduit et absorbe jusqu'à 25 mA sur un choc de piézo, alors que la fiche du TLV9062 admet 10 mA au plus sur une entrée. Risque de dégradation de U1 ou de comportement anormal (verrouillage). Effet secondaire : C9 se charge par cette diode, et la sortie met plus de 100 ms à revenir au repos après un son fort (0,5 V encore présents 13 ms après la fin de la salve).

**Correction (appliquée le 31/10/2026 dans le schéma et le PCB8, DRC à 0, Gerber ré-exporté) : relier R12 à VMID au lieu de GND.** Simulation de cette variante :

- L'entrée + de U1B reste entre 0,02 et 5 V dans tous les cas : plus aucun courant dans la protection (quelques pA).
- Sortie au repos à 2,5 V (au lieu de 0 V) ; enveloppe de 0,21 V (micro, 20 mV), 1,06 V (claquement) et 2,26 V (piézo) au-dessus du repos ; retard de l'enveloppe identique (0,09 ms).
- Retour au repos en environ 2 ms après la fin du son, au lieu de plus de 100 ms.
- Conséquences pour la carte principale et le firmware : avec la carte Audio, régler le seuil au-dessus de 2,5 V (par exemple 2,7 V), gain du PGA à 1 (au gain 2 et plus, le repos de 2,5 V saturerait le PGA), résistance de tirage PU_EN coupée. L'enveloppe ondule entre les crêtes (comme dans le montage actuel) : ne prendre en compte que le premier front, règle déjà prévue.

Courbes : `audio_entree_u1b.png`, `audio_sortie.png`.

## 9. Codes ID au pire cas (`codes_id.py`, `codes_id.txt`)

Ligne ID : R14 10 kΩ vers +3V3, R1 de la carte fille vers GND, lecture par l'ADS7828 (référence interne 2,5 V, 12 bits). Pire cas cumulé : +3V3 de 3,235 à 3,365 V (AMS1117 sur toute sa plage), résistances à 1 % plus 0,4 % de dérive en température, référence de 2,475 à 2,525 V plus dérive, 6 LSB d'erreur de l'ADC, 0 à 6 mV de chute dans la masse du câble.

| Carte | R1 | Code nominal | Code minimal | Code maximal | Écart avec le code suivant |
|---|---|---|---|---|---|
| Contact sec | 0 Ω | 5 | 0 | 16 | 88 |
| Laser | 220 Ω | 121 | 104 | 139 | 102 |
| Barrière IR | 510 Ω | 267 | 242 | 294 | 126 |
| Lumière | 910 Ω | 456 | 420 | 493 | 168 |
| Audio | 1,5 kΩ | 710 | 661 | 761 | 156 |
| Piézo (réservé) | 2,2 kΩ | 980 | 917 | 1045 | 132 |
| PIR | 3 kΩ | 1253 | 1177 | 1331 | 208 |
| Émetteur IR | 4,3 kΩ | 1631 | 1539 | 1726 | 239 |
| Module | 6,2 kΩ | 2074 | 1965 | 2187 | 131 |
| Module 2 | 8,2 kΩ | 2441 | 2319 | 2567 | 248 |
| Micro (module) | 12 kΩ | 2954 | 2816 | 3097 | 232 |
| Hall | 18 kΩ | 3481 | 3329 | 3637 | 458 |
| Pas de capteur | ligne ouverte | 4095 | 4095 | 4095 | — |

**Conclusion :** les 12 codes ne se chevauchent jamais, même au pire cas cumulé : au moins 88 LSB (environ 54 mV) entre deux fenêtres voisines. Seuils de décision proposés pour le firmware (milieu des écarts) : 60, 190, 357, 577, 839, 1111, 1435, 1845, 2253, 2692, 3213, 3866 (au-dessus : pas de capteur). La carte Photo actuelle utilise 220 Ω (code « laser »), la carte Audio 1,5 kΩ.

## 10. Carte capteur universelle, versions 3 et 4 (`universel_photo.cir`, `universel_audio.cir`) — 01/11/2026

Circuit de la carte universelle tel qu'il est câblé : un seul ampli double partagé entre les modes photo et audio, capteur sur J2 (broche S), ponts ou cavaliers modélisés par 1 mΩ (fermé) ou 1 GΩ (ouvert). Tout ce qui reste branché sur les nœuds de l'ampli dans chaque mode est inclus (R13 et C10 vers VMID, contre-réaction de l'autre mode vers un nœud mort, moitié B à vide en mode photo). Deux jeux de pièces comparés :

- version 3 : TLV9062 (10 MHz, 6,5 V/µs, marge de phase 55°) et BAT54 ;
- version 4 : MCP6022 (10 MHz, 7 V/µs, marge de phase 65°, valeurs de sa fiche technique) et BAT85.

Les deux amplis sont représentés par le même modèle générique `level3a`, comme dans les simulations précédentes ; ce n'est pas le modèle du fabricant.

**Mode photo** (front de lumière de 10 µA, photodiode de 40 ou 100 pF, 50 pF de câble capteur, 100 pF sur SENS) :

| Pièces | Photodiode | Montée 10-90 % | Mi-hauteur sur SENS | Dépassement |
|---|---|---|---|---|
| V3 TLV9062 | 40 pF | 1,12 µs | 0,53 µs | 0,3 % |
| V4 MCP6022 | 40 pF | 1,12 µs | 0,53 µs | 0,3 % |
| V3 TLV9062 | 100 pF | 1,00 µs | 0,58 µs | 0,4 % |
| V4 MCP6022 | 100 pF | 1,01 µs | 0,58 µs | 0,4 % |

Sortie de 0,107 V au repos à 0,576 V. Par rapport à la carte Photo séparée (section 2), la réponse est plus lente d'environ 0,15 µs à mi-hauteur, à cause du câble capteur et des pièces audio restées sur l'entrée −. Elle reste stable (dépassement inférieur à 0,5 %).

**Modes micro et piézo** (mêmes cas qu'en section 8) :

| Cas | Pièces | Enveloppe au-dessus du repos (2,50 V) | Retard (seuil 3 V) | Entrée audio, min / max |
|---|---|---|---|---|
| Micro, 20 mV | V3 et V4 | 0,22 V | seuil non atteint | 2,49 / 2,51 V |
| Micro, 100 mV | V3 et V4 | 1,10 V | 0,086 ms | 2,45 / 2,55 V |
| Piézo frappé | V3 TLV9062 | 2,26 V | 0,002 ms | −0,25 / 5,24 V |
| Piézo frappé | V4 MCP6022 | 2,27 V | 0,002 ms | −0,23 / 5,22 V |

Résultats identiques à la carte Audio corrigée (section 8). Sur un choc de piézo, l'entrée de l'ampli est limitée par les diodes à environ 0,25 V au-delà des rails, courant limité par R10 (10 kΩ) : dans les limites des deux amplis (0,3 V au-delà des rails pour le MCP6022). Aucun courant dans la protection d'entrée de la moitié B.

**Origine du ralentissement en mode photo** (`universel_photo_pieces.cir`, MCP6022, photodiode de 70 pF) :

| Pièces audio (R12, C9, R13, C10) | Câble capteur | Montée 10-90 % | Mi-hauteur sur SENS | Dépassement |
|---|---|---|---|---|
| montées | 50 pF | 1,06 µs | 0,56 µs | 0,3 % |
| montées | aucun | 1,17 µs | 0,51 µs | 0,3 % |
| non montées | 50 pF | 0,72 µs | 0,49 µs | 2,6 % |
| non montées | aucun | 0,78 µs | 0,43 µs | 0 % |

Le ralentissement vient surtout de R13 + C10 : ce réseau reste branché sur l'entrée − et multiplie par 11 le gain de bruit de l'ampli, ce qui réduit sa bande passante utile. R12 et C9 ne jouent pas, leur autre extrémité étant en l'air. Le câble capteur n'ajoute que 0,05 à 0,07 µs à mi-hauteur. Sans R13 (ou sans C10), on retrouve la vitesse de la carte Photo séparée.

**Conclusion :** le MCP6022 et les BAT85 de la version 4 se comportent comme le TLV9062 et les BAT54 de la version 3, dans les deux modes. Le partage de l'ampli entre photo et audio ne dégrade pas l'audio, et ralentit la photo d'environ 0,15 µs, sans effet sur la photo de gouttes.

## Fichiers

- `vanne.cir`, `photo_tia.cir`, `photo_tia_tran.cir`, `entree_latence.cir` : montages.
- `*.log` : mesures (lignes `.meas`) ; `*.raw` : données des courbes (régénérées à chaque simulation).
- `tracer.py` : lecture des `.raw` et tracé des PNG.
- Relancer une simulation : `LTspice.exe -b fichier.cir` (LTspice est installé dans `%LOCALAPPDATA%\Programs\ADI\LTspice`).
