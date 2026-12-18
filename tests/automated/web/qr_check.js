// Writes QR pictures (PGM images) of many texts into the folder given as the first argument, plus a list of the texts.
// tests/automated/web/qr_check.sh then decodes them with OpenCV and compares. The encoder is read from web/app.js.
const fs = require('fs');
const path = require('path');
const source = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'app.js'), 'utf8');
const part = source.split('// ---- QR encoder begin ----')[1].split('// ---- QR encoder end ----')[0];
const qrMatrix = new Function(part + '; return qrMatrix;')();
const out = process.argv[2] || '/tmp/qr';
fs.mkdirSync(out, { recursive: true });
const texts = [];
for (let i = 0; i < 40; i++) texts.push([...Array(12)].map(() => '0123456789ABCDEF'[Math.floor(Math.random() * 16)]).join(''));   // like the real codes
for (let length = 1; length <= 84; length += 3) texts.push('Q'.repeat(length - 1) + String(length % 10));                           // every version, 1 to 5
texts.push('9EE705EE8905', 'Hello, parking!', 'a/b?c=d&e');
const list = [];
texts.forEach((text, index) => {
  const m = qrMatrix(text), scale = 8, quiet = 4, side = (m.length + 2 * quiet) * scale;
  const pixels = Buffer.alloc(side * side, 255);
  m.forEach((row, y) => row.forEach((dark, x) => { if (dark) for (let dy = 0; dy < scale; dy++) for (let dx = 0; dx < scale; dx++) pixels[((y + quiet) * scale + dy) * side + (x + quiet) * scale + dx] = 0; }));
  fs.writeFileSync(`${out}/q${index}.pgm`, Buffer.concat([Buffer.from(`P5\n${side} ${side}\n255\n`), pixels]));
  list.push(text);
});
fs.writeFileSync(`${out}/list.json`, JSON.stringify(list));
console.log('wrote', list.length, 'codes');
