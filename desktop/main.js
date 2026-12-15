// VoltaSeq desktop: the web studio in its own window, offline, with Web MIDI and SysEx allowed.
const { app, BrowserWindow, Menu, dialog, ipcMain, net, protocol, session, shell } = require('electron');
const fs = require('node:fs');
const path = require('node:path');
const { pathToFileURL } = require('node:url');

const SCHEME = 'voltaseq';
const ORIGIN = `${SCHEME}://app`;
const WEB = path.join(__dirname, 'web');
const PRIVACY = 'https://dferreiramarques.github.io/voltaseq/privacy.html';

// A secure, standard origin: Web MIDI needs a secure context, and localStorage needs a stable origin.
protocol.registerSchemesAsPrivileged([{ scheme: SCHEME, privileges: { standard: true, secure: true, supportFetchAPI: true } }]);

// One copy at a time: on Windows a MIDI port can be open in only one program.
if (!app.requestSingleInstanceLock()) app.quit();

let win = null;

function documentsDir() { return path.join(app.getPath('documents'), 'VoltaSeq'); }

function uniquePath(dir, name) {
  fs.mkdirSync(dir, { recursive: true });
  const ext = path.extname(name), base = path.basename(name, ext);
  let p = path.join(dir, name);
  for (let i = 2; fs.existsSync(p); i++) p = path.join(dir, `${base} (${i})${ext}`);
  return p;
}

function serveApp() {
  protocol.handle(SCHEME, req => {
    const url = new URL(req.url);
    const file = path.normalize(path.join(WEB, decodeURIComponent(url.pathname)));
    if (url.host !== 'app' || !file.startsWith(WEB + path.sep)) return new Response('Not found', { status: 404 });
    return net.fetch(pathToFileURL(file).toString());
  });
}

function allowMidi() {
  const ses = session.defaultSession;
  const ok = (perm, origin) => (perm === 'midi' || perm === 'midiSysex') && String(origin || '').startsWith(ORIGIN);
  ses.setPermissionRequestHandler((wc, perm, done, details) => done(ok(perm, details.requestingUrl)));
  ses.setPermissionCheckHandler((wc, perm, origin) => ok(perm, origin));
}

// The browser saves files to Downloads; here each save asks where, in Documents\VoltaSeq.
// TD-3 backups, which are written without asking on every live write, go straight to its Backups folder.
function handleDownloads() {
  session.defaultSession.on('will-download', (event, item) => {
    const name = item.getFilename();
    if (/^td3-(backup|before-restore)/.test(name)) {
      item.setSavePath(uniquePath(path.join(documentsDir(), 'Backups'), name));
      return;
    }
    fs.mkdirSync(documentsDir(), { recursive: true });
    const ext = path.extname(name).slice(1);
    item.setSaveDialogOptions({ defaultPath: path.join(documentsDir(), name), filters: ext ? [{ name: ext.toUpperCase(), extensions: [ext] }, { name: 'All files', extensions: ['*'] }] : [] });
  });
}

// Electron has no window.prompt(); the page's prompt() calls this through the preload.
ipcMain.on('prompt', (event, message, value) => {
  const parent = BrowserWindow.fromWebContents(event.sender);
  const box = new BrowserWindow({
    parent, modal: true, width: 440, height: 190, resizable: false, minimizable: false, maximizable: false,
    title: 'VoltaSeq', backgroundColor: '#1a1d20', autoHideMenuBar: true, show: false,
    webPreferences: { preload: path.join(__dirname, 'preload.js'), sandbox: true, contextIsolation: true },
  });
  box.setMenu(null);
  let answered = false;
  const answer = v => { if (answered) return; answered = true; event.returnValue = v; };
  const onReply = (e, v) => { if (e.sender === box.webContents) { answer(v); box.close(); } };
  ipcMain.on('prompt-reply', onReply);
  box.on('closed', () => { ipcMain.removeListener('prompt-reply', onReply); answer(null); });
  const data = JSON.stringify({ message, value }).replace(/</g, '\\u003c');
  box.loadURL('data:text/html;charset=utf-8,' + encodeURIComponent(`<!DOCTYPE html><html><head><meta charset="utf-8"><style>
:root { --bg: #1a1d20; --fg: #f8fafc; --muted: #94a3b8; --field: #141719; --line: #343a40; --accent: #b7ed82; --on-accent: #182014; }
@media (prefers-color-scheme: light) { :root { --bg: #f8fafc; --fg: #0f1419; --muted: #475569; --field: #ffffff; --line: #cbd5e1; --accent: #b7ed82; --on-accent: #182014; } }
* { box-sizing: border-box; } body { margin: 0; padding: 16px; font: 13px 'Segoe UI', sans-serif; background: var(--bg); color: var(--fg); }
p { margin: 0 0 10px; color: var(--muted); } input { width: 100%; padding: 7px 8px; font: inherit; color: var(--fg); background: var(--field); border: 1px solid var(--line); border-radius: 4px; outline: none; }
input:focus { border-color: var(--accent); } .row { display: flex; justify-content: flex-end; gap: 8px; margin-top: 14px; }
button { padding: 6px 14px; font: inherit; border-radius: 4px; border: 1px solid var(--line); background: transparent; color: var(--fg); cursor: pointer; }
button.ok { background: var(--accent); border-color: var(--accent); color: var(--on-accent); font-weight: 600; }
</style></head><body><p id="m"></p><input id="v"><div class="row"><button id="c">Cancel</button><button class="ok" id="o">OK</button></div>
<script>const d=${data};m.textContent=d.message;v.value=d.value;v.select();
o.onclick=()=>voltaDesktop.promptReply(v.value);c.onclick=()=>voltaDesktop.promptReply(null);
addEventListener('keydown',e=>{if(e.key==='Enter')o.click();if(e.key==='Escape')c.click();});</script></body></html>`));
  box.once('ready-to-show', () => box.show());
});

function openExternal(url) { if (/^https?:\/\//.test(url)) shell.openExternal(url); }

function createWindow() {
  win = new BrowserWindow({
    width: 1440, height: 900, minWidth: 1024, minHeight: 640, show: false,
    title: 'VoltaSeq', backgroundColor: '#111315', autoHideMenuBar: true, icon: path.join(__dirname, 'build', 'icon.ico'),
    webPreferences: { preload: path.join(__dirname, 'preload.js'), sandbox: true, contextIsolation: true, spellcheck: false },
  });
  win.webContents.setWindowOpenHandler(({ url }) => { openExternal(url); return { action: 'deny' }; });
  win.webContents.on('will-navigate', (e, url) => { if (!url.startsWith(ORIGIN + '/')) { e.preventDefault(); openExternal(url); } });
  win.once('ready-to-show', () => { win.maximize(); win.show(); });
  win.loadURL(`${ORIGIN}/voltaseq.html`);
}

function buildMenu() {
  const load = q => win && win.loadURL(`${ORIGIN}/voltaseq.html${q}`);
  const askNew = q => {
    const r = dialog.showMessageBoxSync(win, { type: 'question', buttons: ['Cancel', 'Continue'], defaultId: 1, cancelId: 0, message: 'Anything not saved in the current project will be lost.', title: 'VoltaSeq' });
    if (r === 1) load(q);
  };
  Menu.setApplicationMenu(Menu.buildFromTemplate([
    { label: 'File', submenu: [
      { label: 'New Session', click: () => askNew('') },
      { label: 'Open Demo', click: () => askNew('?demo=1') },
      { type: 'separator' },
      { label: 'Show Saved Files', click: () => { fs.mkdirSync(documentsDir(), { recursive: true }); shell.openPath(documentsDir()); } },
      { type: 'separator' },
      { role: 'quit' },
    ] },
    { label: 'View', submenu: [
      { role: 'resetZoom' }, { role: 'zoomIn' }, { role: 'zoomOut' }, { type: 'separator' },
      { role: 'togglefullscreen' }, { type: 'separator' }, { role: 'toggleDevTools' },
    ] },
    { label: 'Help', submenu: [
      { label: 'Privacy Policy', click: () => openExternal(PRIVACY) },
      { label: 'monco.io', click: () => openExternal('https://monco.io') },
      { type: 'separator' },
      { label: `About VoltaSeq ${app.getVersion()}`, click: () => dialog.showMessageBox(win, { title: 'VoltaSeq', message: `VoltaSeq ${app.getVersion()}`, detail: 'Multi-track MIDI loop sequencer.\nMade by David Marques · MIT license.' }) },
    ] },
  ]));
}

app.on('second-instance', () => { if (win) { if (win.isMinimized()) win.restore(); win.focus(); } });
app.whenReady().then(() => {
  serveApp();
  allowMidi();
  handleDownloads();
  buildMenu();
  createWindow();
});
app.on('window-all-closed', () => app.quit());
