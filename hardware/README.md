# TriggerFlow V3

Dossier de travail de la version 3 du boîtier TriggerFlow : déclenchement haute vitesse pour la photographie (6 entrées capteurs, 4 flashs, 1 appareil photo, 6 électrovannes, 1 servo, 1 relais), piloté par un ESP32-S3-WROOM-1-N16R8 (module nu) en USB, Wi-Fi et BLE.

Ce dossier ne garde que la **dernière version validée (04/11/2026)**. Pour reprendre le travail dans une nouvelle session, lire d'abord `SESSION.md`, puis `todo/CORRECTIONS.md`.

## Source de référence

La référence est le projet **EasyEDA** `TriggerFlow_V3` (identifiant `aed24908bc194096b1f061e6a548d16d`, espace Personal ; carte `TriggerFlow_V3`, schéma `Schematic1`, PCB `TriggerFlow`). Son instantané validé est dans `projet_easyeda/`.

## Contenu

| Dossier ou fichier | Contenu |
|---|---|
| `projet_easyeda/TriggerFlow_V3_valide_2026-11-04.epro` | Instantané complet du projet EasyEDA au 04/11/2026 (archive restaurable par import dans EasyEDA) : carte principale, Safe-Sync, cartes capteur, schémas capteur seuls |
| `fabrication/2026-11-04/` | Gerber, BOM et Pick-and-Place de la carte principale (V3) et de la carte capteur (V6), exportés le 04/11 en fin d'après-midi. **Seuls fichiers valables pour la commande.** Les rapports DFM PDF de JLCPCB ne sont pas gardés (régénérables) |
| `docs/audit/` | Audits du 02/11 et du 03/11 (schéma, PCB, contrôle des exports, écarts aux règles JLCPCB) |
| `docs/datasheets/` | Fiches techniques en PDF et `INDEX.md` |
| `docs/Documentation_JLCPCB/` | Règles de fabrication JLCPCB (2 et 4 couches, assemblage) et règles retenues pour TriggerFlow |
| `docs/` (autres fichiers) | Polarités, Safe-Sync, boîtier, tests du prototype, consommation des capteurs, carte capteur universelle, rapport de situation du 31/10 |
| `docs/archive_cartes_separees/` | Cartes filles Adaptateur, Photo et Audio (fiche, tableaux de montage, exports). Le choix entre ces cartes et la carte universelle n'est pas encore fait |
| `todo/CORRECTIONS.md` | Corrections classées par gravité et journal horodaté des modifications |
| `simulation/` | Fichiers LTspice `.cir`, journaux, courbes `.png` et `RESULTATS.md`. Les résultats bruts `.raw` et `.db` ne sont pas gardés : relancer le `.cir` pour les recréer |

## État au 04/11/2026

- Carte principale : 13 pages de schéma, 334 composants, PCB 175 × 125 mm, 4 couches, 689 vias. ERC et DRC à zéro.
- Fichiers de fabrication du 04/11 contrôlés ; carte jugée prête à commander par l'utilisateur.
- Commande JLCPCB : non passée (reste : vérification de fabrication, stock, aperçu de placement, quantité de 3 cartes).

## Nettoyages

- 01/11/2026 (commit b5f16b9) : export périmé `fabrication_2026-10-29_v3/`, archive de l'ancienne carte universelle à 8 variantes, rendus des versions 3 à 5, 339 Mo de résultats bruts de simulation.
- 04/11/2026 (sauvegarde préalable : commit e4df17d) : instantanés intermédiaires `baseline_2026-10-29/` (17 `.epro`, exports et JSON du 29/10), exports du 31/10, copies des branches GitHub `main` et `v2-wroom`, audits du 29/10, et à la racine les anciens essais KiCad (`TriggerFlow/`, `TriggerFlow_V2/`, `Claude outputs/`, `.copperhead/`) et trois PDF en double. Les journaux (`todo/CORRECTIONS.md`, audits) citent encore ces chemins : pour les retrouver, revenir au commit e4df17d.

## Règle de travail

Chaque modification est montrée à l'utilisateur et validée avant d'être appliquée. Pour revenir en arrière : importer `projet_easyeda/TriggerFlow_V3_valide_2026-11-04.epro` dans EasyEDA. Attention : l'import d'un projet fait basculer EasyEDA sur le projet importé.
