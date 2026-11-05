# Contrôle des exports de fabrication du 03/11/2026

Fichiers contrôlés (Téléchargements) : `BOM_TriggerFlow_V3_TriggerFlow_2026-11-03.xlsx`, `PickAndPlace_TriggerFlow_2026_11_03.xlsx`, `Gerber_TriggerFlow_2026-11-03.zip` (généré par EasyEDA Pro 3.2.209 à 23:43). Les Gerber ont été extraits dans un dossier à part et lus par script (rien n'a été ouvert dans un viewer graphique).

## 1. Nomenclature (BOM) et placement (CPL)

| Contrôle | Résultat |
|---|---|
| Composants | 334 dans la BOM, 334 dans le CPL, mêmes désignateurs, aucun doublon |
| Lignes de BOM | 62 références, toutes avec une référence LCSC et une référence fabricant, aucune référence LCSC en double |
| Quantité de chaque ligne | égale au nombre de désignateurs de la ligne |
| Face | tous les composants sont sur la face dessus (assemblage sur un seul côté) |
| Composants traversants | 25 (6 RJ45, relais, B0505S, USB-C, 5 jacks, JST, prise DC, barrettes). Décision du 29/10 : JLCPCB les monte tous |
| Ajouts de la dernière série | R77, R78, R813 à R816 (pull-down de 10 kΩ), C139 à C141 (tantale 22 µF) présents |
| Différences avec la BOM du 31/10 | `R1` ajouté, `R113` retiré (renumérotation), aucune référence LCSC changée sur les autres |

À vérifier à la main, que je ne peux pas faire d'ici : stock LCSC de chaque ligne au moment de la commande, pièces de base ou étendues (frais par pièce étendue), rotation et face de chaque composant dans l'aperçu de placement de JLCPCB (circuits à broche 1 repérée, diodes, tantales, module ESP32). `R133` (3,9 kΩ, C23018) avait été signalée en rupture de stock dans un ancien README.

## 2. Gerber

Fichiers présents : contour, 4 couches de cuivre (dessus, dessous, intérieure 1 et 2), masque dessus et dessous, sérigraphie dessus et dessous, pâte dessus seulement (tout est sur le dessus), 3 fichiers de perçage (PTH, vias, NPTH), plus un fichier de test à sonde.

| Contrôle | Résultat |
|---|---|
| Contour | 175 x 125 mm, coins de 2 mm, encoche d'antenne présente |
| Vias | 546, perçage exporté à 0,20 mm (le 0,198 mm de l'éditeur est arrondi à 0,20 mm) |
| Trous plaqués | 0,2 mm (546 vias), 0,8 à 1,8 mm pour les composants traversants, 3,2 mm (3 trous de fixation reliés à la masse) |
| Trous non plaqués | 0,6 mm (2, ergots USB-C), 1,7 mm (1), 3,2 mm (2 trous de fixation sans réseau), 3,5 mm (12) |
| Plus petite ouverture ronde de cuivre | 0,2 mm (dessus, dessous), 0,2032 mm (intérieures) |
| Fiduciales | **conformes** : cuivre rond de 1 mm, ouverture de masque de 2 mm, **aucune ouverture de pâte**, aux trois positions prévues |
| Zone sans cuivre autour des fiduciales | FID1 et FID3 : aucun cuivre à moins de 3 mm. FID2 : un bord de cuivre coulé à environ 1,8 mm du centre (0,8 mm de la limite du masque) |

## 3. Points à noter

- **Sérigraphie sous 0,15 mm :** 69 traits de sérigraphie dessus font 0,076 à 0,13 mm de large (contours des diodes et TVS des entrées, du fusible `F11` à `F61`, des tantales `C139` à `C141`, de `D132`, `U134`). JLCPCB imprime à 0,15 mm au moins : ces traits risquent de ne pas sortir ou de sortir épais. Sans effet électrique.
- **Fichier de test à sonde :** `FlyingProbeTesting.json` est fourni par EasyEDA pour le test électrique de JLCPCB, normal.
- **Non vérifié :** lecture visuelle dans un viewer (cuivre, masque, isolement autour des optocoupleurs), correspondance exacte de chaque rotation du CPL, DFM de JLCPCB.

## 4. Contrôle du Gerber du 04/11/2026 à 00:37 (après vias de couture et zones des fiduciales)

Seul `Gerber_TriggerFlow_2026-11-04.zip` (00:37) est encore dans Téléchargements : la BOM et le CPL du 04/11 n'y sont plus, ils n'ont donc pas pu être recontrôlés (ceux du 03/11, déjà contrôlés, restent valables tant que la liste des composants ne change pas : les vias de couture ne les modifient pas).

| Contrôle | Résultat |
|---|---|
| Contour | 175 x 125 mm |
| Vias | 689, tous percés à 0,20 mm (fichier de perçage des vias et plaqué : même nombre) |
| Trous traversants des composants | inchangés : 130 trous (0,8 à 1,8 mm) et 3 trous de fixation plaqués de 3,2 mm |
| Trous non plaqués | 17, inchangés |
| Plus petites ouvertures de cuivre | 0,2 mm (dessus, dessous), 0,2032 mm (intérieures) |
| Fiduciales | cuivre 1 mm, masque 2 mm, aucune pâte, carré de 3,6 mm sans cuivre autour de chacune (vérifié sur un rendu du cuivre dessus) |
| Sérigraphie sous 0,15 mm | 69 traits, inchangé (voir plus haut) |

Les vias de couture : trois vias placés par erreur dans les zones des fiduciales ont été retirés. La carte compte 689 vias au lieu des 709 que j'avais laissés, les autres retraits viennent de l'utilisateur.

## 5. BOM et CPL du 04/11/2026 (00:42)

Mêmes résultats que ceux du 03/11 : 334 composants dans la BOM et dans le CPL, mêmes désignateurs, aucun doublon, 62 références LCSC toutes renseignées et sans doublon, tous les composants sur la face dessus, aucun composant hors de la carte, 25 composants traversants. Par rapport à la BOM du 31/10 : `R1` ajouté, `R113` retiré, aucune référence LCSC changée. Les deux fichiers font exactement la même taille que ceux du 03/11.
