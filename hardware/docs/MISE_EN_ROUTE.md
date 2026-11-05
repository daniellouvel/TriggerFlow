# Mise en route de la carte V3 (premier branchement)

Fiche à suivre dans l'ordre, au premier essai de la carte `carte-v3-validee-2026-11-04`. Les valeurs de broches viennent de `BROCHAGE.md`. Le firmware V3 n'a jamais tourné sur cette carte : il a été compilé et testé sur le devkit seulement (tests hôte 401/0, 14 scénarios matériels sur devkit).

Arrêter dès qu'une étape échoue et noter la mesure : ne pas passer à la suivante.

## 0. Avant de brancher

1. Contrôle visuel : soudures du WROOM-1, USBLC6, MCP23017, deux MCP4728, ADS7828, six TLV3501 et six MCP6S91. Pas de pont entre pistes voisines.
2. Au multimètre, carte hors tension : pas de court-circuit entre +5V et GND, ni entre +3V3 et GND.
3. Rien sur les sorties : ni vanne, ni flash, ni servo, ni appareil photo. Aucun capteur sur les entrées.

## 1. Alimentation

1. Brancher le +5V seul, USB débranché. Mesurer +5V puis +3V3 : attendu 5 V et 3,3 V (à 5 % près).
2. Mesurer IO8 (milieu du pont R107/R109) : attendu environ 3,0 V. Le firmware considère le +5V présent à partir de 2,4 V sur IO8.
3. Débrancher le +5V.

## 2. Flash par l'USB natif (IO19/IO20)

Pas de pont USB-série sur la carte : seul le port natif existe, et il ne passe pas toujours en mode bootloader tout seul.

1. +5V débranché, brancher l'USB.
2. Maintenir BOOT (SW102), appuyer sur EN (SW101), relâcher BOOT. Un nouveau port COM apparaît.
3. Flasher la configuration V3 (le même fichier `sdkconfig.board_v3`) depuis `firmware/hal/esp32s3/example_app` :
   `idf.py -B build_v3 -D SDKCONFIG=build_v3/sdkconfig -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.board_v3" -p COMxx flash`
4. Appuyer sur EN. Le port CDC du programme apparaît.
5. Plan B si le bootloader ne se présente pas : barrette UART J133 (1 GND, 2 RXD0, 3 TXD0) avec un adaptateur USB-série 3,3 V.

## 3. Démarrage USB seul (sans +5V)

Ouvrir le journal série. Attendu : `+5V absent at boot (… mV on IO8): USB-only mode`. Pas de plantage, pas de redémarrage en boucle. L'éditeur se connecte et `GET_INFO` répond.

## 4. Mise sous +5V

Brancher le +5V avec l'USB. Le journal doit afficher dans l'ordre :

1. `+5V present: chips up`
2. aucune des erreurs : `I2C bus init failed`, `MCP23017 not answering`, `I2C device registration failed`, `SPI init failed`
3. `second MCP4728 not at 0x61, moving it there (one-time)` seulement au tout premier démarrage. Ensuite il ne doit plus apparaître. S'il revient à chaque démarrage, le changement d'adresse ne tient pas. Si `address change failed` s'affiche, les seuils 5 et 6 suivent 1 et 2.
4. Une ligne `input N: <capteur> (… mV)` par entrée, quand le code change. Entrée vide : capteur « absent » (tension d'ID au-dessus de 2400 mV).

Si l'étape 1 échoue : sonder SDA (IO10) et SCL (IO9) à l'oscilloscope. Chaque ligne doit monter à 3,3 V par son rappel de 4,7 kΩ.

## 5. Contrôle des puces, une par une

Commande `GET_SENSORS` de l'éditeur : `powered` à vrai, `supply_mv` proche de 5000, six entrées listées.

1. **MCP23017 (0x20)** : état de repos 0x5455 = bits 0, 2, 4, 6, 10, 12, 14 à 1. Soit les six CS hauts (GPA0, GPA2, GPA4, GPB2, GPB4, GPB6) et SERVO_OFF haut (GPA6, servo coupé) ; les six PU_EN, le relais et la réserve sont bas.
   - Mesurer `CS_1` sur GPB2 (bit 10) : haut au repos ; `PU_EN_1` sur GPB3 : bas.
2. **MCP4728 (0x60 et 0x61)** : régler un seuil depuis l'onglet des entrées et mesurer `THR_1` puis `THR_5` au multimètre. Attendu : tension = seuil demandé (à 1 % près, plus la tolérance du convertisseur).
3. **ADS7828 (0x48)** : mettre une résistance d'identification connue sur l'entrée 1, lire `id_mv`, comparer au nominal du code.
4. **MCP6S91 (SPI)** : changer le gain d'une entrée et vérifier à l'oscilloscope le signal en sortie du MCP6S91 (injecter un signal connu de 100 mV).

## 6. Entrées (signal de test, sans capteur réel)

Pour chaque entrée 1 à 6 :

1. Appliquer un signal 0 à 3,3 V à basse fréquence sur l'entrée capteur et vérifier que `TLV_OUT_n` change d'état au franchissement du seuil.
2. Utiliser `PROBE_INPUT` puis `WATCH_INPUT` de l'éditeur : les niveaux mesurés doivent suivre le signal.
3. Tester `PU_EN_n` : le rappel doit changer le niveau au repos d'une entrée ouverte.

## 7. Sorties (charges factices seulement)

Toujours avec une LED + résistance en charge, jamais la vraie vanne au premier essai.

1. Vannes 1 à 6 (IO48, IO47, IO21, IO14, IO13, IO12) : `SET_OUTPUT` sur chaque canal, vérifier le bon canal.
2. Flashs 1 à 4 (IO42, IO41, IO40, IO39) et appareil photo (IO2 déclencheur, IO1 mise au point) : une impulsion, vérifier largeur et canal à l'oscilloscope.
3. Relais (GPA7) : clic audible et contact fermé au multimètre.
4. Servo : son alimentation 6 V (LM2596) suit le signal. Au repos `SERVO_OFF` (GPA6) est haut et le 6 V est coupé ; en lançant un bloc servo, GPA6 passe bas, le 6 V apparaît et `SERVO_PWM` (IO38) sort le signal du programme. À l'arrêt, GPA6 repasse haut.
5. Retrait du +5V en marche : le journal affiche `+5V lost: program stopped`, toutes les sorties sont à l'état sûr.

## 8. Mesure de gigue (puis remplir `docs/09-strategie-test-timing.md` côté firmware)

Entrée → sortie : un front sur une entrée, une sortie qui répond via un programme `PHOTOGATE` → `FLASH_TRIGGER`. Mesurer à l'oscilloscope sur 1000 déclenchements : moyenne, minimum, maximum, écart-type. Faire la mesure sans USB actif, puis avec l'éditeur connecté et `GET_STATUS` chaque seconde, pour voir l'effet des verrous et des ISR déplacées sur le cœur 1.
