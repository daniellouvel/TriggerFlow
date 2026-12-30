// Génère notice.html (couverture, sommaire paginé, chapitres) depuis les chapitres Markdown.
// Appelé par fabriquer.mjs. Usage : node build.mjs <dossier notice> <sortie.html> <logo.png> [pages.json]
import fs from "node:fs";
import path from "node:path";
import { pathToFileURL } from "node:url";
import { marked } from "marked";

const [src, out, logo, pagesFile] = process.argv.slice(2);
const pages = pagesFile && fs.existsSync(pagesFile) ? JSON.parse(fs.readFileSync(pagesFile, "utf8")) : {};
const files = fs.readdirSync(src).filter((f) => /^\d\d-.*\.md$/.test(f)).sort();
const esc = (t) => t.replace(/&/g, "&amp;").replace(/</g, "&lt;");
const strip = (t) => t.replace(/<[^>]+>/g, "").replace(/&amp;/g, "&").replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&quot;/g, '"').replace(/&#39;/g, "'");

const entries = []; // {id, level, label, title}
let body = "";
let n = 0;
for (const f of files) {
  let md = fs.readFileSync(path.join(src, f), "utf8");
  md = md.replace(/\[([^\]]+)\]\((?!https?:)[^)]*\.md[^)]*\)/g, "$1");
  let html = marked.parse(md);
  n++;
  const chId = `c${n}`;
  let h2n = 0;
  html = html.replace(/<h1>(.*?)<\/h1>/, (_, h) => {
    const text = strip(h);
    const m = text.match(/^(Chapitre \d+|Annexe)\s+—\s+(.*)$/);
    const kicker = m ? m[1] : "";
    const title = m ? m[2] : text;
    entries.push({ id: chId, level: 1, label: kicker === "Annexe" ? "A" : kicker.replace("Chapitre ", ""), title });
    return `<div class="kicker">${esc(kicker)}</div><h1 id="${chId}">${esc(title)}</h1>`;
  });
  html = html.replace(/<h2>(.*?)<\/h2>/g, (_, h) => {
    const text = strip(h);
    const id = `${chId}-${++h2n}`;
    entries.push({ id, level: 2, label: "", title: text });
    return `<h2 id="${id}">${h}</h2>`;
  });
  // Un paragraphe qui finit par « : » introduit une liste, un tableau ou une image : on le garde avec la suite.
  html = html.replace(/<p>((?:(?!<\/p>).)*?:)<\/p>/gs, '<p class="lead">$1</p>');
  // Un paragraphe entièrement en gras sert d'intertitre : on le garde avec la suite.
  html = html.replace(/<p>(<strong>[^<]*<\/strong>)<\/p>/g, '<p class="lead">$1</p>');
  html = html.replace(/<li>((?:(?!<\/li>).)*?:)\n?<ul>/gs, '<li class="lead">$1\n<ul>');
  body += `<section class="chapter">${html}</section>\n`;
}

const tocLine = (e) => {
  const p = pages[e.id] ?? "";
  const cls = e.level === 1 ? "t1" : "t2";
  return `<a class="${cls}" href="#${e.id}"><span class="num">${esc(e.label)}</span><span class="tt">${esc(e.title)}</span><span class="dots"></span><span class="pg">${p}</span></a>`;
};
// Un chapitre et ses sections forment un groupe qui n'est jamais coupé entre deux pages.
const groups = [];
for (const e of entries) {
  if (e.level === 1) groups.push([e]);
  else groups[groups.length - 1].push(e);
}
const tocRows = groups.map((g) => `<div class="grp">${g.map(tocLine).join("")}</div>`).join("");

const logoUri = "data:image/png;base64," + fs.readFileSync(logo).toString("base64");
const base = pathToFileURL(path.resolve(src) + path.sep).href;

const html = `<!doctype html>
<html lang="fr"><head><meta charset="utf-8">
<title>TriggerFlow — Notice utilisateur</title>
<base href="${base}">
<style>
  :root { --navy: #14213a; --blue: #1f9fe0; --blue-soft: #e8f4fc; --grey: #5a6678; --line: #d5dce6; }
  @page { size: A4; margin: 22mm 18mm 20mm 18mm;
    @top-left { content: "TriggerFlow"; font: 600 8.5pt "Segoe UI", Arial, sans-serif; color: var(--navy); border-bottom: 0.6pt solid var(--line); padding-bottom: 2mm; }
    @top-right { content: "Notice utilisateur"; white-space: nowrap; font: 8.5pt "Segoe UI", Arial, sans-serif; color: var(--grey); border-bottom: 0.6pt solid var(--line); padding-bottom: 2mm; }
    @bottom-center { content: counter(page); font: 9pt "Segoe UI", Arial, sans-serif; color: var(--grey); }
  }
  @page :first { margin: 0; @top-left { content: none; border: 0; } @top-right { content: none; border: 0; } @bottom-center { content: none; } }
  html { -webkit-print-color-adjust: exact; print-color-adjust: exact; }
  body { font-family: "Segoe UI", Arial, sans-serif; font-size: 10.5pt; line-height: 1.5; color: #1c2230; }

  /* Couverture */
  .cover { height: 292mm; overflow: hidden; box-sizing: border-box; padding: 38mm 24mm 0; text-align: center; background: linear-gradient(#fff 0, #fff 70%, var(--blue-soft) 100%); break-after: page; }
  .cover img { width: 150mm; height: auto; border: 0; margin: 0 auto; display: block; }
  .cover .rule { width: 40mm; height: 3pt; background: var(--blue); margin: 14mm auto 10mm; }
  .cover h1 { font-size: 30pt; color: var(--navy); border: 0; margin: 0 0 4mm; padding: 0; letter-spacing: 0.3pt; }
  .cover .sub { font-size: 13pt; color: var(--grey); margin: 0 0 4mm; }
  .cover .date { font-size: 11pt; color: var(--grey); margin-top: 26mm; }

  /* Sommaire */
  .toc { break-after: page; }
  .toc h1 { font-size: 24pt; color: var(--navy); border: 0; margin: 0 0 4mm; }
  .toc h1::after { content: ""; display: block; width: 24mm; height: 3pt; background: var(--blue); margin-top: 3mm; }
  .toc a { display: flex; align-items: baseline; gap: 3mm; text-decoration: none; color: inherit; }
  .toc .grp { break-inside: avoid; }
  .toc { line-height: 1.3; }
  .toc a.t1 { margin-top: 2.4mm; font-weight: 700; font-size: 11pt; color: var(--navy); }
  .toc a.t2 { font-size: 8.8pt; color: #3a4558; padding-left: 9mm; margin-top: 0; }
  .toc .num { width: 6mm; color: var(--blue); flex: none; }
  .toc a.t2 .num { display: none; }
  .toc .dots { flex: 1; border-bottom: 1pt dotted #9aa6b8; transform: translateY(-1pt); min-width: 6mm; }
  .toc .pg { min-width: 7mm; text-align: right; font-variant-numeric: tabular-nums; }

  /* Chapitres : chacun commence sur une nouvelle page */
  section.chapter { break-before: page; page-break-before: always; }
  .kicker { text-transform: uppercase; letter-spacing: 2pt; font-size: 9.5pt; font-weight: 700; color: var(--blue); margin: 0 0 2mm; }
  h1 { font-size: 24pt; line-height: 1.15; color: var(--navy); margin: 0 0 6mm; padding-bottom: 3mm; border-bottom: 3pt solid var(--blue); }
  h2 { font-size: 14.5pt; color: var(--navy); margin: 9mm 0 3mm; padding-left: 3mm; border-left: 3pt solid var(--blue); break-after: avoid; }
  h3 { font-size: 11.5pt; color: var(--navy); margin: 6mm 0 2mm; break-after: avoid; }
  p { margin: 0 0 3mm; orphans: 3; widows: 3; }
  p:has(> img) { break-after: avoid; text-align: center; margin-bottom: 1mm; }
  img { max-width: 100%; max-height: 125mm; height: auto; border: 0.6pt solid var(--line); border-radius: 2pt; break-inside: avoid; }
  img[src$=".svg"] { border: 0; }
  p:has(> img) + p { break-inside: avoid; }
  p:has(> img) + p > em:only-child { display: block; text-align: center; font-size: 9pt; color: var(--grey); }
  p.lead, p:has(+ ul), p:has(+ ol), p:has(+ table), p:has(+ pre), p:has(+ blockquote), p:has(+ p > img) { break-after: avoid; }
  li:has(> ul), li:has(> ol) { break-inside: avoid; }
  h1, h2, h3 { break-after: avoid; break-inside: avoid; }
  h2 + *, h3 + * { break-before: avoid; }
  /* Chaque sous-chapitre commence sur une nouvelle page, sauf s'il suit directement le titre du chapitre. */
  section.chapter h2 { break-before: page; }
  section.chapter h1 + h2 { break-before: auto; }
  hr:has(+ h2) { display: none; }
  ul, ol { margin: 0 0 3mm; padding-left: 6mm; }
  li { margin: 0.8mm 0; }
  table { border-collapse: collapse; width: 100%; margin: 3mm 0 5mm; font-size: 9.3pt; }
  th, td { border: 0.6pt solid var(--line); padding: 1.6mm 2.4mm; vertical-align: top; text-align: left; }
  th { background: var(--navy); color: #fff; font-weight: 600; }
  tbody tr:nth-child(even) td { background: #f5f8fb; }
  tr { break-inside: avoid; }
  blockquote { margin: 4mm 0; padding: 2.5mm 4mm; border-left: 3pt solid var(--blue); background: var(--blue-soft); border-radius: 0 3pt 3pt 0; break-inside: avoid; }
  blockquote p:last-child { margin-bottom: 0; }
  code { font-family: Consolas, "Courier New", monospace; font-size: 9.2pt; background: #eef1f5; padding: 0 1.2mm; border-radius: 2pt; }
  pre { background: #eef1f5; padding: 3mm; border-radius: 3pt; font-size: 9pt; break-inside: avoid; }
  hr { border: 0; border-top: 0.6pt solid var(--line); margin: 6mm 0; }
  strong { color: #0e1830; }
  em { color: #3a4558; }
</style></head><body>

<div class="cover">
  <img src="${logoUri}" alt="TriggerFlow">
  <div class="rule"></div>
  <h1>Notice utilisateur</h1>
  <p class="sub">Déclencher flashs, vannes et appareil photo<br>au bon instant</p>
  <p class="date">Décembre 2026</p>
</div>

<div class="toc"><h1>Sommaire</h1>
${tocRows}
</div>

${body}
</body></html>`;
fs.writeFileSync(out, html, "utf8");
fs.writeFileSync(out + ".entries.json", JSON.stringify(entries, null, 1), "utf8");
console.log("chapitres:", files.length, "entrées:", entries.length);
