// Fabrique le PDF de la notice dans outils-pdf/sortie/, puis lance les contrôles.
// Deux passes : la première sert à relever les numéros de page du sommaire.
// Usage : node fabriquer.mjs   (depuis n'importe quel dossier)
import { spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

const ici = path.dirname(fileURLToPath(import.meta.url));
const notice = path.dirname(ici);
const logo = path.join(notice, "..", "assets", "triggerflow-logo-clair.png");
const sortie = path.join(ici, "sortie");
const NOM = "TriggerFlow-notice-utilisateur.pdf";
const s = (f) => path.join(sortie, f);

function arreter(message) {
  console.error(`\nÉCHEC : ${message}`);
  process.exit(1);
}

function lancer(quoi, programme, args, options = {}) {
  const r = spawnSync(programme, args, { stdio: "inherit", env: { ...process.env, PYTHONUTF8: "1" }, ...options });
  if (r.error) arreter(`${quoi} : ${r.error.message}`);
  if (r.status !== 0) arreter(`${quoi} (code ${r.status}).`);
}

const chrome = [
  process.env.CHROME, // chemin de chrome.exe s'il n'est pas à un emplacement habituel
  ...[process.env.ProgramFiles, process.env["ProgramFiles(x86)"], process.env.LOCALAPPDATA]
    .filter(Boolean)
    .map((d) => path.join(d, "Google", "Chrome", "Application", "chrome.exe")),
].find((c) => c && fs.existsSync(c));
if (!chrome) arreter("Google Chrome est introuvable.");
if (!fs.existsSync(path.join(ici, "node_modules", "marked"))) arreter("il manque « marked » : faire d'abord l'installation décrite dans README.md.");

fs.rmSync(sortie, { recursive: true, force: true });
fs.mkdirSync(sortie);

const html = (...pages) => lancer("Mise en page", process.execPath, [path.join(ici, "build.mjs"), notice, s("notice.html"), logo, ...pages]);
const imprimer = (pdf) => {
  lancer("Impression par Chrome", chrome, [
    "--headless=new", "--disable-gpu", "--no-pdf-header-footer", "--allow-file-access-from-files",
    `--print-to-pdf=${s(pdf)}`, pathToFileURL(s("notice.html")).href,
  ], { stdio: "ignore" });
  if (!fs.existsSync(s(pdf))) arreter(`Chrome n'a pas produit ${pdf}.`);
};
const relever = (pdf, json) => lancer("Relevé des pages", "python", [path.join(ici, "pages.py"), s(pdf), s("notice.html.entries.json"), s(json)]);

console.log("Première passe…");
html();
imprimer("passe1.pdf");
relever("passe1.pdf", "pages.json");
console.log("Deuxième passe…");
html(s("pages.json"));
imprimer(NOM);
relever(NOM, "pages2.json");
if (fs.readFileSync(s("pages.json"), "utf8") !== fs.readFileSync(s("pages2.json"), "utf8")) arreter("les numéros de page du sommaire ont bougé entre les deux passes.");

console.log("\nContrôles…");
lancer("Contrôles", "python", [path.join(ici, "controler.py"), s(NOM), path.join(notice, NOM)]);
console.log(`\nPDF fabriqué : ${s(NOM)}`);
