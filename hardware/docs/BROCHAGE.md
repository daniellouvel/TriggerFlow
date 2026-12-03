# Brochage de la carte TriggerFlow V3 (référence pour le firmware)

**Fiche de référence unique.** Toute valeur de broche, d'adresse I2C ou de bit d'expandeur utilisée par le firmware (`D:\dev\photo\TriggerFlow`, dépôt `daniellouvel/TriggerFlow`, fichiers `firmware/hal/esp32s3/board_v3.c`, `board_v3.h`, `board_pins.c`) doit correspondre à cette fiche.

- Source : schéma EasyEDA du projet `TriggerFlow_V3`, pages MCU et I2C, lues broche par broche le 04/11/2026 (réseaux tels que relevés par l'outil `get_schematic`).
- Version de carte : étiquette git `carte-v3-validee-2026-11-04` de ce dépôt ; instantané `projet_easyeda/TriggerFlow_V3_valide_2026-11-04.epro`.
- Si le schéma change, mettre à jour cette fiche **avant** le firmware.

## 1. ESP32-S3-WROOM-1-N16R8 (U101)

| GPIO | Broche module | Réseau | Fonction |
|---|---|---|---|
| IO4 | 4 | `TLV_OUT_1` | Entrée capteur 1 (sortie du comparateur TLV3501) |
| IO5 | 5 | `TLV_OUT_2` | Entrée capteur 2 |
| IO6 | 6 | `TLV_OUT_3` | Entrée capteur 3 |
| IO7 | 7 | `TLV_OUT_4` | Entrée capteur 4 |
| IO15 | 8 | `TLV_OUT_5` | Entrée capteur 5 |
| IO16 | 9 | `TLV_OUT_6` | Entrée capteur 6 |
| IO17 | 10 | `SPI_SCK` | Horloge SPI des six MCP6S91 |
| IO18 | 11 | `SPI_MOSI` | Données SPI des six MCP6S91 |
| IO8 | 12 | `$41N299` | Surveillance du +5V : pont 10 kΩ (R107, vers +5V) / 15 kΩ (R109, vers GND), 100 nF (C101). Rapport 0,6 : 5 V donne 3,0 V |
| IO19 | 13 | `USB_DN` | USB natif D- (via USBLC6-2SC6) |
| IO20 | 14 | `USB_DP` | USB natif D+ |
| IO9 | 17 | `I2C_SCL` | Bus I2C, rappel 4,7 kΩ (R115) vers +3V3 |
| IO10 | 18 | `I2C_SDA` | Bus I2C, rappel 4,7 kΩ (R114) vers +3V3 |
| IO11 | 19 | `DAC2_LDAC` | LDAC du second MCP4728 (U113), rappel 10 kΩ (R112) vers GND |
| IO48 | 25 | `GPIO_VALVE_1` | Électrovanne 1 |
| IO47 | 24 | `GPIO_VALVE_2` | Électrovanne 2 |
| IO21 | 23 | `GPIO_VALVE_3` | Électrovanne 3 |
| IO14 | 22 | `GPIO_VALVE_4` | Électrovanne 4 |
| IO13 | 21 | `GPIO_VALVE_5` | Électrovanne 5 |
| IO12 | 20 | `GPIO_VALVE_6` | Électrovanne 6 |
| IO38 | 31 | `SERVO_PWM` | Signal du servo (tampon SN74AHCT1G125) |
| IO42 | 35 | `FLASH_1_CMD` | Flash 1 (rappel 10 kΩ vers GND) |
| IO41 | 34 | `FLASH_2_CMD` | Flash 2 (rappel 10 kΩ vers GND) |
| IO40 | 33 | `FLASH_3_CMD` | Flash 3 (rappel 10 kΩ vers GND) |
| IO39 | 32 | `FLASH_4_CMD` | Flash 4 (rappel 10 kΩ vers GND) |
| IO2 | 38 | `SHUTTER_CMD` | Déclencheur de l'appareil photo (rappel 10 kΩ vers GND) |
| IO1 | 39 | `FOCUS_CMD` | Mise au point de l'appareil photo (rappel 10 kΩ vers GND) |
| IO0 | 27 | `IO0_BOOT` | Bouton BOOT (SW102), rappel 10 kΩ (R110) vers 3V3_MCU |
| EN | 3 | `EN` | Bouton EN (SW101), 10 kΩ (R108) + 1 µF (C102) |
| RXD0 / TXD0 | 36 / 37 | `RXD0` / `TXD0` | Barrette UART J133 (1 GND, 2 RXD0, 3 TXD0) |

Libres (non câblées) : IO3, IO45, IO46 (broches de démarrage, à laisser libres), IO35, IO36, IO37 (réservées à la PSRAM octale, ne jamais utiliser).

## 2. Bus I2C (IO9 = SCL, IO10 = SDA)

| Composant | Adresse | Brochage d'adresse | Rôle |
|---|---|---|---|
| U111 MCP23017 | 0x20 | A0, A1, A2 à GND ; RESET par 10 kΩ (R1) vers +3V3 ; INTA, INTB non câblées | Expandeur 16 sorties |
| U112 MCP4728 | 0x60 | LDAC à GND | Seuils `THR_1` à `THR_4` (VOUTA à VOUTD) |
| U113 MCP4728 | 0x60 d'usine, **à reprogrammer en 0x61** | LDAC sur IO11 (`DAC2_LDAC`) | Seuils `THR_5` (VOUTA) et `THR_6` (VOUTB) ; VOUTC et VOUTD libres |
| U114 ADS7828 | 0x48 | A0, A1 à GND ; référence interne 2,5 V (C115 1 µF sur REFIN/REFOUT) ; COM à GND | Lecture des lignes ID : `ID_ADC_1` à `ID_ADC_6` sur CH0 à CH5 ; CH6, CH7 à GND |

## 3. Sorties du MCP23017 (U111)

Numéro de bit au sens du registre 16 bits : GPA0 à GPA7 = bits 0 à 7, GPB0 à GPB7 = bits 8 à 15.

| Broche | Bit | Réseau | Fonction |
|---|---|---|---|
| GPA0 | 0 | `CS_4` | Sélection SPI du MCP6S91 de l'entrée 4 |
| GPA1 | 1 | `PU_EN_4` | Rappel du capteur de l'entrée 4 |
| GPA2 | 2 | `CS_5` | Sélection SPI, entrée 5 |
| GPA3 | 3 | `PU_EN_5` | Rappel, entrée 5 |
| GPA4 | 4 | `CS_6` | Sélection SPI, entrée 6 |
| GPA5 | 5 | `PU_EN_6` | Rappel, entrée 6 |
| GPA6 | 6 | `SERVO_OFF` | Coupure de l'alimentation du servo (niveau haut = coupé) |
| GPA7 | 7 | `RELAY_CMD` | Relais |
| GPB0 | 8 | (libre) | Non câblée |
| GPB1 | 9 | `$44N82` | Sortie de réserve : 1 kΩ (R111) vers la barrette CN111 (1 signal, 2 GND) |
| GPB2 | 10 | `CS_1` | Sélection SPI, entrée 1 |
| GPB3 | 11 | `PU_EN_1` | Rappel, entrée 1 |
| GPB4 | 12 | `CS_2` | Sélection SPI, entrée 2 |
| GPB5 | 13 | `PU_EN_2` | Rappel, entrée 2 |
| GPB6 | 14 | `CS_3` | Sélection SPI, entrée 3 |
| GPB7 | 15 | `PU_EN_3` | Rappel, entrée 3 |

Les sélections et les rappels sont **entrelacés** (CS puis PU_EN pour chaque entrée), et les entrées 1 à 3 sont sur le port B, les entrées 4 à 6 sur le port A.

## 4. Écart avec le firmware : corrigé le 04/11/2026

`board_v3.h` et `board_v3.c` supposaient GPA0 à GPA5 = `CS_1` à `CS_6` et GPB2 à GPB7 = `PU_EN_1` à `PU_EN_6`. Ce n'était pas le câblage de la carte (section 3). Corrigé dans le dépôt firmware, commit `ef8fb07` : tables `EXP_CS_BIT` et `EXP_PU_BIT`, état de repos `EXPANDER_REST` = 0x5455. Le reste concordait déjà : GPIO de `board_pins.c`, adresses 0x20, 0x60, 0x61, 0x48, LDAC sur IO11, SERVO_OFF sur GPA6, relais sur GPA7, réserve sur GPB1.
