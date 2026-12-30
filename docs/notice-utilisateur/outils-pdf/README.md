# Refabriquer le PDF de la notice

Ces scripts transforment les chapitres `01-…md` à `10-…md` du dossier `docs/notice-utilisateur` en un seul PDF, avec couverture et sommaire. À relancer après chaque modification d'un chapitre ou d'une image.

## Ce qu'il faut sur l'ordinateur

| Logiciel | Version utilisée |
|---|---|
| Windows | 11 (police Segoe UI, fournie avec Windows) |
| [Node.js](https://nodejs.org) | 24.17.0 |
| [Python](https://www.python.org) | 3.14.4 (cocher « Add python.exe to PATH » à l'installation) |
| Google Chrome | 159.0.8154.113 |

Une autre version de Chrome peut déplacer légèrement le texte : dans ce cas, bien relire le PDF.

## Installation, une seule fois

Ouvrir PowerShell dans le dossier du projet TriggerFlow, puis taper ces deux commandes (connexion Internet nécessaire) :

```powershell
npm.cmd ci --prefix docs/notice-utilisateur/outils-pdf
```

```powershell
python -m pip install -r docs/notice-utilisateur/outils-pdf/requirements.txt
```

## Fabriquer le PDF

Toujours depuis le dossier du projet :

```powershell
node docs/notice-utilisateur/outils-pdf/fabriquer.mjs
```

Le PDF sort ici : `docs/notice-utilisateur/outils-pdf/sortie/TriggerFlow-notice-utilisateur.pdf`.

Le PDF officiel, dans `docs/notice-utilisateur`, n'est pas touché. Le dossier `sortie` est vidé à chaque fabrication et n'est pas enregistré dans git.

## Contrôles

La commande vérifie seule les numéros de page, les liens du sommaire et les titres isolés en bas de page. Avant de remplacer le PDF officiel, vérifier :

1. que l'affichage se termine par « PDF fabriqué », sans « ÉCHEC » ni « PROBLÈME » ;
2. que les « Pages au rendu différent » sont bien celles que l'on a modifiées, ou celles qui se sont décalées après elles ;
3. à l'œil, dans le PDF, ces pages-là, la couverture et le sommaire.

Les lignes « À regarder » signalent une page qui finit par du texte en gras. C'est souvent normal, par exemple dans un tableau.

Si tout est bon, remplacer le PDF officiel :

```powershell
Copy-Item docs/notice-utilisateur/outils-pdf/sortie/TriggerFlow-notice-utilisateur.pdf docs/notice-utilisateur/
```

## À savoir

- La date de la couverture (« Décembre 2026 ») est écrite dans `build.mjs` : la changer à la main.
- Si Chrome n'est pas à son emplacement habituel, indiquer son chemin avant de lancer : `$env:CHROME = "chemin\vers\chrome.exe"`.
