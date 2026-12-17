// Copies the web studio into web/ for the desktop app, with the fonts and JSZip it loads from
// the internet replaced by local copies, so the app works offline. The web files are not changed.
import { cpSync, copyFileSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const root = join(here, '..');
const web = join(here, 'web');
const mods = join(here, 'node_modules');

rmSync(web, { recursive: true, force: true });
mkdirSync(join(web, 'vendor', 'fonts'), { recursive: true });

for (const f of ['voltaseq.html', 'studio.css', 'studio.js', 'LICENSE', 'THIRD-PARTY-NOTICES.md']) copyFileSync(join(root, f), join(web, f));
cpSync(join(root, 'instruments'), join(web, 'instruments'), { recursive: true });
cpSync(join(root, 'compose'), join(web, 'compose'), { recursive: true });

// Fonts: the families and weights the Google Fonts links ask for, Latin subsets only.
function fontCss(pkg, weights) {
  let css = '';
  for (const w of weights) for (const subset of ['latin-ext', 'latin']) {
    const file = join(mods, '@fontsource', pkg, `${subset}-${w}.css`);
    css += readFileSync(file, 'utf8').replace(/url\(\.\/files\/([^)]+\.woff2)\) format\('woff2'\)(, url\([^)]+\.woff\) format\('woff'\))?/g, (_, name) => {
      copyFileSync(join(mods, '@fontsource', pkg, 'files', name), join(web, 'vendor', 'fonts', name));
      return `url(fonts/${name}) format('woff2')`;
    }) + '\n';
  }
  if (/\.woff\)/.test(css)) throw new Error(`unexpected font CSS in @fontsource/${pkg}`);
  return css;
}
writeFileSync(join(web, 'vendor', 'fonts.css'),
  fontCss('ibm-plex-sans', [400, 500, 600]) + fontCss('ibm-plex-mono', [400, 500]) +
  fontCss('inter', [400, 500, 600, 700, 800]) + fontCss('jetbrains-mono', [400, 500, 600]));
writeFileSync(join(web, 'vendor', 'vt323.css'), fontCss('vt323', [400]));
copyFileSync(join(mods, 'jszip', 'dist', 'jszip.min.js'), join(web, 'vendor', 'jszip.min.js'));
mkdirSync(join(web, 'vendor', 'licenses'), { recursive: true });
copyFileSync(join(mods, 'jszip', 'LICENSE.markdown'), join(web, 'vendor', 'licenses', 'jszip-LICENSE.md'));
for (const pkg of ['ibm-plex-sans', 'ibm-plex-mono', 'inter', 'jetbrains-mono', 'vt323'])
  copyFileSync(join(mods, '@fontsource', pkg, 'LICENSE'), join(web, 'vendor', 'licenses', `${pkg}-OFL.txt`));

function replaceOnce(file, from, to) {
  const path = join(web, file), text = readFileSync(path, 'utf8');
  if (text.split(from).length !== 2) throw new Error(`${file}: expected exactly one ${from.slice(0, 60)}`);
  writeFileSync(path, text.replace(from, to));
}
replaceOnce('voltaseq.html', '<link rel="preconnect" href="https://fonts.googleapis.com">', '');
replaceOnce('voltaseq.html', '<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>', '');
replaceOnce('voltaseq.html',
  '<link href="https://fonts.googleapis.com/css2?family=IBM+Plex+Sans:wght@400;500;600&family=IBM+Plex+Mono:wght@400;500&family=Inter:wght@400;500;600;700;800&family=JetBrains+Mono:wght@400;500;600&display=swap" rel="stylesheet">',
  '<link href="vendor/fonts.css" rel="stylesheet">');
// Electron has no window.prompt(); the preload provides one.
replaceOnce('voltaseq.html', '<title>VoltaSeq — Loop Sequencer</title>',
  '<title>VoltaSeq — Loop Sequencer</title>\n<script>if (window.voltaDesktop) window.prompt = (message, value) => window.voltaDesktop.prompt(message, value);</script>');
replaceOnce('voltaseq.html', 'https://cdnjs.cloudflare.com/ajax/libs/jszip/3.10.1/jszip.min.js', 'vendor/jszip.min.js');
replaceOnce('instruments/sidstation.js', 'https://fonts.googleapis.com/css2?family=VT323&display=swap', 'vendor/vt323.css');

// Nothing left that needs the internet.
for (const f of ['voltaseq.html', 'studio.js', 'studio.css', 'instruments/craft.js', 'instruments/microfreak.js', 'instruments/sidstation.js', 'instruments/td3.js', 'instruments/volca.js']) {
  const hit = readFileSync(join(web, f), 'utf8').match(/(?:src|href)\s*=\s*["']https?:|\.href\s*=\s*["']https?:/);
  if (hit) throw new Error(`${f} still loads from the internet: ${hit[0]}`);
}
console.log('Prepared web/ for the desktop app.');
