# Fichiers de commande JLCPCB (04/11/2026)

Fichiers à envoyer à JLCPCB. Ils remplacent un export de 0 h 37 (périmé : remplissage du cuivre ancien, D143 et F93 à l'ancienne place), qui n'a pas été repris dans ce dépôt. Les rapports JLCDFM PDF (V3 de 17 h 00, V6 de 17 h 36) ne sont pas gardés : les régénérer depuis JLCPCB si besoin.

| Carte | Dossier | Exporté | Contrôle |
|---|---|---|---|
| V3, carte principale (PCB `TriggerFlow`, 175 x 125 mm, 4 couches) | `V3_carte_principale/` | 16 h 56 | DRC 0 ; JLCDFM PCB + SMT de 17 h 00 relu point par point, tout accepté |
| V6, carte capteur (PCB15 `universel_v6_compact`, 30,6 x 33 mm, 2 couches) | `V6_carte_capteur/` | 17 h 32 / 17 h 33 | DRC 0 ; JLCDFM PCB + SMT de 17 h 36 relu, tout accepté |

Détail des points DFM acceptés : `../docs/audit/CONTROLE_COMPLET_2026-11-04.md`, section 6 (vias de masse sous l'ESP32 et près des blindages RJ45, ponts de masque au pas fin, sérigraphie rognée, écarts des modèles 3D JLCPCB).

## Changements par rapport à l'export de 0 h 37 (V3)
- D93 / D143 : les corps se touchaient (collision SMT). D143 déplacée à y = 67,77 mm, F93 à y = 63,5 mm.
- Zones de cuivre reconstruites avant export.

## À vérifier au moment de payer
1. V3 : quantité 3 ; stock de chaque ligne (R133 3,9 kΩ en rupture : secours 39 kΩ / 10 kΩ ; D101 SS14).
2. V6 : sur la page BOM de JLCPCB, **aucun pont JP4 à JP17** (ils sont exclus de la BOM ; le fichier de placement les liste encore, sans effet). Accepter les rails de bord proposés (pas de fiducials, CMS près du bord).
   Le fichier de placement liste aussi J2 (JST XH, C144394) et RID (barrette 2 broches, C541849) : ils sont hors BOM et soudés à la main, ne pas les ajouter à la commande.
3. Les deux : aperçu 3D, sens des composants polarisés (diodes, tantales, électrolytiques, CI).
