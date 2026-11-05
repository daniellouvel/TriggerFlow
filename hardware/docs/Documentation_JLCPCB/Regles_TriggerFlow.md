# Règles de conception TriggerFlow pour JLCPCB (4 couches, cuivre 1 oz)

Date : 2 novembre 2026. Ces règles s'appliquent à tous les projets futurs. Elles prennent la valeur recommandée par JLCPCB, jamais le minimum absolu. Toute exception doit être décidée par écrit par le concepteur.

Sources : [capacités PCB JLCPCB](https://jlcpcb.com/capabilities/pcb-capabilities), [guide des règles de conception](https://jlcpcb.com/blog/a-comprehensive-guide-for-optimal-results), et les documents du dossier `Documentation_JLCPCB`. Les capacités de JLCPCB évoluent : revérifier la page avant chaque commande.

## 1. Valeurs à saisir dans EasyEDA (règles de conception)

| Paramètre | Règle TriggerFlow | Minimum JLCPCB (ne pas utiliser) |
|---|---|---|
| Largeur de piste de signal | 0,20 mm | 0,09 mm |
| Largeur de piste d'alimentation | calculée selon le courant, au moins 0,25 mm | |
| Distance entre deux éléments de réseaux différents (piste, pastille, via) | 0,20 mm | 0,09 mm |
| Distance pastille CMS / pastille CMS | 0,15 mm (limite publiée de JLCPCB ; impose le pas fin des empreintes comme le MCP4728, MSOP-10 au pas de 0,5 mm) | 0,15 mm |
| Via : trou / diamètre | 0,20 / 0,50 mm | 0,15 / 0,25 mm |
| Anneau de via | 0,15 mm (minimum absolu de JLCPCB, choisi pour tenir dans le bus dense) | 0,15 mm |
| Trou de via à une piste | 0,25 mm | 0,20 mm |
| Trou métallisé (pastille) à une piste | 0,35 mm | 0,28 mm |
| Trou de pastille métallisée | 0,30 mm ou plus | 0,15 mm |
| Cuivre au bord fraisé | 0,30 mm | 0,20 mm |
| Cuivre au trait de coupe en V | 0,50 mm | 0,40 mm |
| Trou non métallisé | 1 mm ou plus ; cuivre à 0,50 mm | 0,50 mm |

Ces valeurs sont enregistrées dans EasyEDA sous le profil de règles `TriggerFlow_JLCPCB_4L`, défini comme profil par défaut des nouveaux projets. Il ajoute aussi un écart de 0,45 mm entre deux trous. La carte V3 garde son profil `Custom Config`.

Aucune via sous 0,20/0,50 mm. Une via de 0,20 mm avec un diamètre sous 0,45 mm coûte un supplément chez JLCPCB. Ce choix met l'anneau au minimum absolu (0,15 mm) : en dehors du bus dense, préférer 0,30/0,70 mm (anneau 0,20 mm, recommandé).

## 2. Masque et sérigraphie

- Pont de masque : 0,10 mm au minimum (0,13 mm si le masque est noir ou blanc, 0,20 mm en cuivre 2 oz).
- Dégagement de masque autour du cuivre : au moins 0,09 mm.
- Texte de sérigraphie : 1,0 mm de haut au minimum (viser 1,0 à 1,2 mm), trait de 0,15 mm au minimum.
- Distance entre sérigraphie et pastille : 0,15 mm au minimum.

## 3. Assemblage chez JLCPCB (PCBA)

- 3 fiduciales rondes de 1 mm de cuivre, avec une ouverture de masque de 2 mm, à 3,5 mm ou plus du bord, sur la face assemblée.
- Aucun composant CMS à moins de 3 mm du bord. Sinon, prévoir des rails de 5 mm.
- Espacement entre composants : 0,30 mm (passifs), 0,40 mm (SOIC, TSSOP), 0,50 mm (QFN, QFP).
- Offre Standard dès qu'une pièce traversante est présente (l'offre Economic ne les prend pas).
- Nomenclature : une référence LCSC valide et en stock pour chaque ligne. Vérifier la rotation dans l'aperçu 3D avant de payer.

## 4. Méthode de travail

1. Régler les règles et les classes de réseaux dans EasyEDA avant de dessiner la première piste.
2. Respecter le plan d'empilage : L1 signaux, L2 masse, L3 alimentation, L4 signaux. Toute coupure d'un plan (isolement galvanique par exemple) est notée dans la documentation du projet.
3. Avant chaque export : DRC à 0 erreur, puis contrôle DFM de JLCPCB, puis lecture de la checklist `Checklist_avant_fabrication`.
4. Après tout changement du PCB : refaire le remplissage des zones de cuivre, relancer le DRC et exporter de nouveaux fichiers Gerber.

## 5. Points à surveiller dans les documents du dossier

- Le tableau du document 4 couches donne une via 0,30/0,60 mm (anneau 0,15 mm), qui est le minimum absolu et non la valeur recommandée. La règle de ce document est 0,20/0,50 mm (anneau 0,15 mm, minimum absolu), choisie le 2 novembre 2026 pour tenir dans le bus dense.
- Le README cite un dossier `Profils_DRC` absent.
