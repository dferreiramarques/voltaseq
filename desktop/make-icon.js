// Renders build/icon.svg to build/icon.png (256 px) and build/icon.ico (16 to 256 px).
// Run with: npm run icon
const { app, BrowserWindow } = require('electron');
const fs = require('node:fs');
const path = require('node:path');

const SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256];
const dir = path.join(__dirname, 'build');
const svg = fs.readFileSync(path.join(dir, 'icon.svg'), 'utf8');

// Each size is drawn from the vector, so small sizes stay sharp.
async function renderAll(sizes) {
  const win = new BrowserWindow({ show: false });
  await win.loadURL('about:blank');
  const urls = await win.webContents.executeJavaScript(`(async () => {
    const img = new Image();
    img.src = 'data:image/svg+xml;base64,${Buffer.from(svg).toString('base64')}';
    await img.decode();
    return ${JSON.stringify(sizes)}.map(size => {
      const c = document.createElement('canvas'); c.width = c.height = size;
      const g = c.getContext('2d'); g.imageSmoothingQuality = 'high'; g.drawImage(img, 0, 0, size, size);
      return c.toDataURL('image/png');
    });
  })()`);
  win.destroy();
  return urls.map(u => Buffer.from(u.split(',')[1], 'base64'));
}

// An ICO whose entries are PNG images (supported since Windows Vista).
function ico(pngs) {
  const header = Buffer.alloc(6 + 16 * pngs.length);
  header.writeUInt16LE(0, 0); header.writeUInt16LE(1, 2); header.writeUInt16LE(pngs.length, 4);
  let offset = header.length;
  pngs.forEach(({ size, png }, i) => {
    const e = 6 + 16 * i;
    header.writeUInt8(size >= 256 ? 0 : size, e); header.writeUInt8(size >= 256 ? 0 : size, e + 1);
    header.writeUInt8(0, e + 2); header.writeUInt8(0, e + 3);
    header.writeUInt16LE(1, e + 4); header.writeUInt16LE(32, e + 6);
    header.writeUInt32LE(png.length, e + 8); header.writeUInt32LE(offset, e + 12);
    offset += png.length;
  });
  return Buffer.concat([header, ...pngs.map(p => p.png)]);
}

app.disableHardwareAcceleration();
app.whenReady().then(async () => {
  const pngs = (await renderAll(SIZES)).map((png, i) => ({ size: SIZES[i], png }));
  fs.writeFileSync(path.join(dir, 'icon.png'), pngs.at(-1).png);
  fs.writeFileSync(path.join(dir, 'icon.ico'), ico(pngs));
  console.log(`Wrote build/icon.png and build/icon.ico (${SIZES.join(', ')} px).`);
  app.quit();
});
