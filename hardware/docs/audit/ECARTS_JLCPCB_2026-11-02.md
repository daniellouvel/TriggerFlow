# Écarts entre la carte TriggerFlow V3 et les règles JLCPCB 4 couches

Date : 2 novembre 2026. Référence : les documents du dossier `docs/Documentation_JLCPCB` (règles 4 couches, règles PCBA, checklist). Rien n'a été modifié sur la carte pour établir cette liste : les mesures viennent d'une lecture des pistes, vias et pastilles dans EasyEDA.

État de la carte au moment de la mesure : 888 vias (745 en 0,3/0,6 mm, 143 en 0,2/0,45 mm), 1941 pistes, 334 composants, tous sur la face dessus.

## 1. Écarts mesurés (la carte est en dessous de la valeur recommandée)

| N° | Règle du document | Valeur recommandée | Ce que la carte a | Nombre |
|---|---|---|---|---|
| E1 | Largeur de piste | 0,20 mm | 0,15 mm (le bus : I2C, SPI, CS, ADC, TLV, commandes) | 534 pistes sur 1941 |
| E2 | Clearance piste / via | 0,20 mm | minimum mesuré 0,132 mm | 164 paires sous 0,20 mm (124 sous 0,15 mm), 33 dessus et 131 dessous |
| E3 | Clearance piste / piste | 0,20 mm | minimum mesuré 0,143 mm | 8 paires sous 0,20 mm |
| E4 | Clearance piste / pastille | 0,20 mm | minimum mesuré 0,158 mm | 8 paires sous 0,20 mm |
| E5 | Clearance pastille / via | 0,20 mm | minimum mesuré 0,182 mm | 1 paire |
| E6 | Clearance pastille / pastille (réseaux différents) | 0,20 mm | minimum mesuré 0,193 mm (pas des empreintes, autour de l'I2C et des THR) | 12 paires |
| E7 | Clearance via / via | 0,20 mm | minimum mesuré 0,161 mm | 22 paires |
| E8 | Via : perçage / diamètre | 0,30 / 0,60 mm | 0,20 / 0,45 mm, anneau 0,127 mm | 143 vias |
| E9 | Couronne annulaire de via | 0,20 mm | 0,152 mm sur les vias 0,3/0,6 mm, 0,127 mm sur les 0,2/0,45 mm | les 888 vias |
| E10 | Fiduciales PCBA | 3 pastilles de 1 mm, masque 2 mm, à ≥ 3,5 mm du bord | aucune | 0 sur 3 |
| E11 | Composants CMS à moins de 3 mm du bord : rails de 5 mm obligatoires | pas de CMS à moins de 3 mm, ou rails | 8 pastilles CMS entre 1,98 et 2,13 mm du bord ; 3 composants (R101, R104, C132) dont le centre est à 2,4 à 2,7 mm | 3 composants |
| E12 | Plan de masse L2 « ininterrompu sous toute la carte » | plan continu | coupé par la barrière d'isolement GND / VISO (bande d'environ 3 mm, plus une bande verticale) | voulu, pour l'isolement galvanique |

Les écarts E2 à E7 sont des distances entre éléments de réseaux différents, mesurées sur chaque face. Les distances comptées sont de bord à bord.

## 2. Points conformes

- Cuivre / bord de carte (0,30 mm) : aucune piste, via ni pastille à moins de 0,30 mm. Les pastilles les plus proches sont à 0,49 mm (VISO_GND).
- Largeur de piste minimale absolue (0,09 mm) : respectée partout.
- Sérigraphie : 169 textes, hauteur minimale 1,016 mm (≥ 1,0 mm), trait 0,152 mm (≥ 0,15 mm).
- Perçages métallisés des pastilles : le plus petit fait 0,36 mm (≥ 0,30 mm).
- Distances minimales de fabrication (0,09 mm) : aucune paire en dessous.

## 3. Non mesuré

- Distances entre le cuivre coulé (zones de cuivre) et les pistes, vias et trous. Le DRC d'EasyEDA ne l'a pas signalé avant les changements de vias.
- Dégagement perçage / plan interne (0,30 mm) et isolement des trous non métallisés (0,50 mm).
- Ponts de masque (0,10 mm) et dégagement de masque (0,05 mm).
- Espacement entre composants (0,30 / 0,40 / 0,50 mm selon le boîtier).
- Les 4 pastilles de forme polygone (connecteur USB) : exclues de la mesure de clearance.
- Références LCSC de la nomenclature (BOM) et rotation dans l'aperçu 3D.

## 4. À savoir sur les documents de référence

- Le document 4 couches annonce un perçage de via de 0,30 mm avec un diamètre de 0,60 mm, ce qui donne un anneau de 0,15 mm, et en même temps un anneau recommandé de 0,20 mm (qui demanderait un diamètre de 0,70 mm). Les deux valeurs ne vont pas ensemble.
- Le document PCBA indique que l'offre Economic ne prend pas les composants traversants. La carte en contient (connecteurs, relais, convertisseur), donc l'offre Standard est nécessaire ou ces pièces seront soudées à la main. À confirmer.
- Le README cite un dossier `Profils_DRC` qui n'existe pas dans le dossier fourni.
- Les mesures sont celles de l'état actuel de la carte. Les vias du bus ont été passées de 0,4 mm à 0,45 mm pendant cette session ; ce changement a lui-même fait apparaître des erreurs du DRC d'EasyEDA, qui n'ont pas été corrigées.
