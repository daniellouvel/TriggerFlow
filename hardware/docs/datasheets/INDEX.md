# Index des datasheets (mis à jour le 29/10/2026)

49 PDF. Chaque fichier a été ouvert et son contenu comparé à son nom et à la BOM (`baseline_2026-10-29/fabrication/Export_BOM.xlsx`). Convention de nommage : `<référence>_<numéro LCSC>.pdf` quand le fichier vient de LCSC, sinon `<référence>_<fabricant ou version>.pdf`.

Toutes les références non passives de la BOM ont maintenant une datasheet. Seules les résistances et les condensateurs céramiques standards n'en ont pas (valeurs lisibles dans la BOM).

## Correspondance fichier, contenu et BOM

| Fichier | Contenu vérifié | Composant de la BOM |
|---|---|---|
| `ADS7828.pdf` | TI SBAS181, ADC 12 bits 8 voies I2C | U114 ADS7828E/250 |
| `AMS1117.pdf` | Advanced Monolithic Systems AMS1117 | U103, U122, U124 AMS1117-3.3 |
| `HCPL-063L-500E_C188704.pdf` | Broadcom HCPL-260L/060L/263L/063L, 19 pages | U71, U81, U83 |
| `TLV3501_TLV3502_SBOS321D.pdf` | TI SBOS321 rév. D (renommé : il s'appelait `HCPL-063L.pdf`) | U11 à U61 TLV3501AIDR |
| `MCP6S91.pdf` | Microchip DS21908A, MCP6S91/2/3 | U12 à U62 |
| `MCP23017.pdf` | Microchip DS20001952D | U111 |
| `MCP4728.pdf` | Microchip DS22187E | U112, U113 |
| `ESP32-S3-WROOM-1_datasheet_en_v1.8.pdf` | Espressif, version 1.8, anglais, 53 pages | U101 ESP32-S3-WROOM-1-N16R8 |
| `ESP32-S3-WROOM-1_datasheet_zh_v1.3.pdf` | Espressif, version 1.3, chinois, 37 pages (ancienne copie, gardée) | idem |
| `LM2596.pdf` | UMW LM2596 / LM2596HV, juin 2025 | U121, U131 |
| `B0505S-1WR3_C7465178.pdf` | Mornsun série B_S-1WR3, 5 pages, en chinois | U123 |
| `SN74LVC2G04_RevN.pdf` | TI SN74LVC2G04, rév. N | U72, U82, U84 |
| `SN74AHCT1G125.pdf` | TI SN74AHCT1G125 | U134 |
| `USBLC6-2SC6_C7519.pdf` | ST USBLC6-2, 14 pages (2011) | U102 |
| `2N7002_CJ_C8545.pdf` | Changjiang (CJ) 2N7002, comme la BOM | Q71, Q72, Q81 à Q84 |
| `AO3400A_AOS.pdf` | Alpha & Omega AO3400A | Q91 à Q96, Q131 |
| `AO4407A_AOS.pdf` | Alpha & Omega AO4407A | Q121 |
| `BAT54S_UTD_C545549.pdf` | UTD Semiconductor BAT54/A/C/S, 6 pages | D13, D23… (6 pièces) |
| `BAT54_BAT54A_BAT54C_BAT54S_Diodes_ds11005.pdf` | Diodes Inc. BAT54/A/C/S (référence complémentaire) | idem |
| `PESD5V0S1BB_C97640.pdf` | Nexperia PESD5V0S1BB, 14/04/2023 | D11, D14… (13 pièces), D132 |
| `1N4148WS_C2128.pdf` | Changjiang BAV16WS/1N4148WS | D12, D22… (6 pièces) |
| `SMF24A_C169430.pdf` | TVS 200 W SMF24A | D71, D72, D81 à D84 |
| `SMBJ15A_C83846.pdf` | Littelfuse SMBJ 600 W | D121 |
| `SS14_C2480.pdf` | Microdiode SS12 à SS1200 | D101, D102, D133 |
| `SS34_C8678.pdf` | Microdiode SS32 à SS3200 | D91 à D96 |
| `SS54_C22452.pdf` | Microdiode SS52 à SS5200 | D122, D131 |
| `SMD1206P020TF_C20984.pdf` | Série PTC SMD1206 | F11 à F61 |
| `mSMD110-33V_C70119.pdf` | Sea&Land mSMD110-33V | F91 à F96 |
| `TA3VT6.3_C3014144.pdf` | Fusible CMS série TA3VT, 6,3 A | F121 |
| `SMDRI129-330MT_C2924828.pdf` | Shunxiangnuo SMDRI129, inductances blindées | L121, L131 |
| `HF32F.pdf` | Hongfa HF32F, relais 1A/1C | RELAY131 HF32F/012-ZS3 |
| `RJ456-TH_HX-RJ45-90-5631-1X1-8P8C.pdf` | Dessin Hanxia HX-RJ45 90 5631-1x1 | J11 à J61 |
| `XKB Connection PJ-325M.pdf` | Dessin XKB PJ-325M | J71, J81 à J84 |
| `TYPE-C-31-M-12_C165948.pdf` | Dessin HRO TYPE-C-31-M-12, 5 A, 20 V | J101 |
| `HC-DC-007B-2.5_C3010538.pdf` | Dessin HCTL HC-DC-007B-2.5, 30 V, 10 A | J121 |
| `PZ254V-11-03P_C2937625.pdf` | Dessin barrette 3 broches PZ254V-11-03P | J133 |
| `B2B-XH-A_C158012.pdf` | JST série XH (même fichier que B3B-XH-A) | CN91 à CN96 |
| `B3B-XH-A_C144394.pdf` | JST série XH | CN131 |
| `B3P-VH_C160316.pdf` | JST série VH, pas de 3,96 mm | CN132 |
| `JST_XH_B2B-XH-A_B3B-XH-A_officiel_eXH.pdf` | JST, fiche officielle de la série XH (eXH), 9 pages, citant B2B-XH et B3B-XH | CN91 à CN96, CN131 |
| `JST_VH_B3P-VH_officiel_eVH.pdf` | JST, fiche officielle de la série VH (eVH), 6 pages, citant B3P-VH | CN132 |
| `2541WV-02P_C5383111.pdf` | Dessin barrette 2 broches 2541WV | CN111 |
| `TS-1187A-B-A-B_C318884.pdf` | XKB TS-1187A, bouton tactile 50 mA, 12 V DC | SW101, SW102 |
| `RVT1E471M1010_C970707.pdf` | Série RVT, électrolytique | C121, C137 (470 µF) |
| `EEEFK1E331P_C178543.pdf` | Panasonic EEE-FK, électrolytique | C125, C135 (330 µF) |

## Ce que les datasheets ont répondu aux questions de l'audit

- **HCPL-063L** : sortie à collecteur ouvert (résistance de rappel requise : les 10 kΩ du schéma conviennent), alimentation 3,3 V ou 5 V, courant d'entrée de 5 mA suffisant. Avec 180 Ω depuis un GPIO à 3,3 V, le courant est d'environ 10 mA.
- **AMS1117** : la datasheet demande un condensateur tantale solide de 22 µF en sortie pour garantir la stabilité (page 4). Le schéma n'a que des céramiques de 10 µF.
- **Prise DC HC-DC-007B-2.5** : 30 V, 10 A. Le courant de 5 A prévu est couvert.
- **Inductance SMDRI129-330M** : 33 µH, résistance 0,052 Ω, courant de saturation 4,25 A, courant efficace 3,60 A. Convient aux 3 A des LM2596, avec une marge réduite face à la limite de courant du circuit.
- **PTC SMD1206P020TF** : courant de maintien 0,20 A, déclenchement 0,46 A, tension max 24 V. Les capteurs ne doivent pas dépasser 0,20 A en continu à 25 °C, moins à chaud.
- **PTC mSMD110-33V** : maintien 1,10 A, déclenchement 2,20 A, 33 V. Conforme à l'usage des vannes.
- **Fusible TA3VT6.3** : 6,3 A, 300 VAC, résistance à froid 0,011 Ω.
- **B0505S-1WR3** : isolation 1500 VDC, courant de sortie 200 mA en charge pleine et 20 mA en charge minimale, courant d'entrée à vide 6 mA. La précharge de 440 Ω seule fait environ 11 mA ; le reste de la charge VISO (optos, régulateur AMS1117) doit compléter jusqu'à 20 mA.
- **USB-C TYPE-C-31-M-12** : 5 A, 20 V.

## Origine des fichiers : fabricant ou distributeur

Obtenus directement chez le fabricant : Espressif (ESP32-S3-WROOM-1 en anglais), Texas Instruments (SN74LVC2G04, SN74AHCT1G125, TLV3501, ADS7828), Microchip (MCP6S91, MCP23017, MCP4728), Alpha & Omega (AO3400A, AO4407A), Hongfa (HF32F), JST (XH et VH, ajoutés le 29/10 sous `JST_*_officiel_*.pdf`), Advanced Monolithic Systems (AMS1117), UMW (LM2596).

Copies de distributeur (LCSC) du document du fabricant : HCPL-063L (Broadcom), B0505S-1WR3 (Mornsun), PESD5V0S1BB (Nexperia, daté du 14/04/2023), USBLC6-2SC6 (ST, Doc ID 11265 rév. 5, 2011), SMBJ15A (Littelfuse), 2N7002 et 1N4148WS (Changjiang), BAT54S (UTD), SS14/SS34/SS54 (Microdiode), PTC (Sea&Land et série SMD1206), fusible TA3VT6.3, inductance (Shunxiangnuo), électrolytiques (Panasonic, série RVT), TS-1187A (XKB), connecteurs (HRO, HCTL).

Ajoutés à la main le 29/10 après échec du téléchargement automatique, puis contrôlés et renommés (ils portaient le suffixe « new ») :

| Fichier | Contenu vérifié | Verdict |
|---|---|---|
| `HCPL-063L_Broadcom_AV02-0616EN.pdf` | Broadcom AV02-0616EN du 1er mars 2021, HCPL-260L/060L/263L/063L, 23 pages | Correct, officiel |
| `PESD5V0S1BB_Nexperia_2026-09-14.pdf` | Nexperia, fiche produit du 14 septembre 2026, 11 pages | Correct, officiel, plus récent que la copie LCSC d'avril 2023 |
| `B0505S-1WR3L_Mornsun_EN_2024-09-09.pdf` | Mornsun, en anglais, 3 pages, **pour la variante B0505S-1WR3L** (le « L » est dans le titre et dans le tableau) | **Pas exactement la pièce de la BOM** (B0505S-1WR3). Valeurs identiques sur l'essentiel : 200 mA en charge pleine, 20 mA en charge minimale, 1500 VDC pendant 1 minute, 3000 VDC pendant 1 seconde, 20 pF. Rendement 77/81 % au lieu de 78/82 %. La fiche chinoise `B0505S-1WR3_C7465178.pdf` reste la référence de la pièce exacte |
| `USBLC6-2SC6Y_ST_automobile_DocID023201.pdf` | ST, Doc ID 023201 rév. 2 de septembre 2012, **USBLC6-2SC6Y (variante automobile)**, 9 pages | **Pas exactement la pièce de la BOM** (USBLC6-2SC6, LCSC C7519). La fiche `USBLC6-2SC6_C7519.pdf` (Doc ID 11265 rév. 5) reste la référence de la pièce exacte |
| `AQY21xS_Panasonic.pdf` | Panasonic GU SOP 1 Form A (AQY21xS : AQY212S, AQY210S, AQY214S), 3 pages, copie chipdip | Fiche du Safe-Sync (voir `SAFE_SYNC.md`), pas une pièce de la BOM. AQY214S : 400 V, 100 mA, 25 ohms, turn-on 0,21 ms typique / 0,5 ms maximum à IF = 5 mA, VF 1,14 V à 5 mA, IF recommandé 5 mA |

Les noms d'origine (`HCPL-063L new.pdf`, `PESD5V0S1BB new.pdf`, `B0505S-1WR3 new.pdf`, `USBLC6-2SC6_C7519 new.pdf`) ont été remplacés par les noms ci-dessus. Le dernier se nommait `USBLC6-2SC6_C7519`, ce qui laissait croire à tort que c'était la fiche de la pièce de la BOM.

## À savoir

- Plusieurs datasheets de connecteurs sont des dessins mécaniques sans tableau de caractéristiques lisible en texte (RJ45, PJ-325M, TYPE-C, HC-DC, PZ254V, 2541WV, TS-1187A). Leur contenu a été vérifié sur image.
- Les datasheets de LCSC sont des copies de distributeur du document fabricant. En cas de doute sur une valeur critique, la version du fabricant fait foi.
- Le fichier B0505S est en chinois. Les valeurs ci-dessus sont celles du tableau du document.
