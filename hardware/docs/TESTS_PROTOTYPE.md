# Points à vérifier quand la carte sera faite

Liste du 30/10/2026. Les valeurs entre parenthèses sont les estimations ou les limites tirées des fiches ; rien n'est mesuré.

## 1. Avant la première mise sous tension (carte hors tension)

- [ ] Inspection visuelle : orientation des composants à polarité (voir `POLARITES.md`), soudures des pièces traversantes montées par JLCPCB.
- [ ] Test de court-circuit entre +12V, +5V, +3V3, 3V3_MCU, VISO_3V3 et leurs masses (GND, VISO_GND).
- [ ] Isolation entre GND et VISO_GND : aucune continuité (barrière d'isolation).
- [ ] Continuité des RJ45 : broches 1 et 2 (5 V), 7 et 8 (ligne ID) ; confirmer la broche 1.
- [ ] Continuité des jacks PJ-325M (J71, J81 à J84) : pointe = pin 5, bague = pin 3, manchon = pin 1.
- [ ] Brochage réel du capteur et du câble RJ45.

## 2. Alimentation

- [ ] Bloc secteur : centre positif, tension de 12 V et au plus 13 V (relais et TVS D121 SMBJ15A).
- [ ] Rails à vide : +12V, +5V, +3V3, 3V3_MCU, V_SERVO (6,03 V attendus), VISO_3V3.
- [ ] B0505S (U123) : tension à vide et sous charge, charge minimale de 20 mA (précharge 2 x 150 ohms, environ 24 mA estimés).
- [ ] Consommation de repos du +5V et du +3V3 ; bilan réel.
- [ ] Échauffement du LM2596, des AMS1117 et du AO4407A sous charge.

## 3. Électrovannes (objectif central : fermeture rapide)

- [ ] Mesurer sur la vraie électrovanne : inductance L, résistance R, courant, temps de fermeture.
- [ ] Comparer avec et sans les TVS SMF9.0A (D141 à D146) ; pont de soudure sur leurs pastilles = retour à la diode seule.
- [ ] Surtension au drain de l'AO3400A à l'ouverture : doit rester sous 30 V (clamp attendu environ 24 V).
- [ ] Courant réel contre le PTC de 1,1 A et contre le budget du bloc secteur (6 A minimum).
- [ ] Durée d'ouverture maximale et nombre de vannes ouvertes en même temps (limite en nombre : firmware 0.3.15, testée sur la carte sans vannes le 30/12/2026, à refaire avec les vannes ; durée : pas de limite, décision du 30/12/2026).

## 4. Entrées capteur (x6)

- [ ] Courant réel de chaque capteur contre le PTC SMD1206P020TF (maintien 0,20 A) et contre le fusible F11.
- [ ] Latence capteur vers comparateur : filtre 2,2 kohms + 100 pF et PGA selon le gain (quelques centaines de ns estimées).
- [ ] Seuil par MCP4728 : plage utile (référence VDD, 0 à 3,3 V, seuil minimum environ 25 mV) ; polarité (capteur actif bas, front descendant côté firmware).
- [ ] Hystérésis du TLV3501 (environ 48 mV) ; sorties TLV_OUT sans déclenchement parasite au démarrage.
- [ ] Lecture de l'ID par ADS7828 (12 codes, référence 2,5 V, bits PD1:PD0 = 11, attente d'environ 1 ms).
- [ ] Pont IO8 de mesure du +5V (R107 10 kohms / R109 15 kohms : 3,0 V à 5 V, proche de la limite de l'ADC).

## 5. Sorties flash et appareil photo

- [ ] Tension de synchro de chaque flash au multimètre avant le branchement (limite 24 V sans Safe-Sync).
- [ ] 2N7002 commandé à 3,3 V : fermeture franche avec les vrais flashs et boîtiers.
- [ ] Retard de la chaîne : sortie de la carte contre contact du flash (oscilloscope).
- [ ] Fiche mono sur prise caméra : bague (FOCUS) court-circuitée à VISO_GND, à signaler dans la notice.
- [ ] Au repos et au reset, toutes les sorties ouvertes (pull-downs R813 à R816, R77, R78).

## 6. Servo et relais

- [ ] Servo : pic de démarrage et de blocage (environ 2,5 A) contre le LM2596 (3 A) et le JST XH (3 A).
- [ ] PWM du servo forcé à 0 quand SERVO_OFF coupe le servo (firmware).
- [ ] Relais HF32F : bobine d'environ 320 ohms, fermeture 8 ms max, ouverture 5 ms max (pas un organe rapide).

## 7. Communication

- [ ] I2C : pull-ups 4,7 kohms, balayage des adresses 0x20 (MCP23017), 0x48 (ADS7828), 0x60 et 0x61 (MCP4728).
- [ ] Reprogrammer U113 en 0x61 une seule fois (I2C logiciel, LDAC sur IO11) avant toute écriture de seuils.
- [ ] USB-C natif : flash du firmware, enumération, CC1/CC2.
- [ ] Header UART J133 : câble croisé (TX de l'adaptateur sur RXD0).
- [ ] Wi-Fi : portée et débit boîtier fermé (antenne dans l'encoche du bord gauche, 15 mm de dégagement).

## 8. Safe-Sync (adaptateur pour flashs de plus de 24 V)

- [ ] Stock de l'AQY214SX (C719755), contrôle de la sérigraphie dans EasyEDA, exports de fabrication.
- [ ] Retard réel du photo-MOS (0,21 ms typique, 0,5 ms maximum à 5 mA) ; compensation dans le firmware.
- [ ] Tension de synchro des flashs concernés ; bornier limité à 250 V.
- [ ] Support de pile CR2032 : modèle 3D absent, vérifier l'ajustement sur la vraie pièce.
- [ ] La sortie ne reste pas fermée (la pile se vide à environ 5 mA).

## 9. Boîtier (impression 3D)

- [ ] Débord réel des RJ45 (environ 2,6 mm) et de l'USB-C (1,2 à 1,5 mm) sur la carte livrée.
- [ ] Essai d'impression de la façade seule avec les découpes (voir `MECANIQUE_BOITIER.md`).
- [ ] Trous de fixation de 3,2 mm (inserts M3), vis isolantes ou boîtier isolant.

## 10. À écrire pour la notice

- Bloc secteur : centre positif, 12 V, au plus 13 V ; 6 A minimum (8 A sans limite de vannes).
- Flash : 24 V maximum en direct ; au-delà, Safe-Sync (250 V maximum avec le bornier actuel, 100 mA).
- Câble UART croisé ; fiche mono sur prise caméra ; fixation par vis isolantes.
