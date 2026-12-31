// Draw poses to ../../sprites and update manifest.json.   npm i @napi-rs/canvas ; node bake.js purr yawn
// node bake.js --check   redraws every pose and compares it with the PNGs already there.
const fs = require('fs'), path = require('path'), { createCanvas, loadImage } = require('@napi-rs/canvas');
globalThis.document = { createElement: () => createCanvas(8, 8) };
const CAT = require('./cat_source.js'), DIR = path.join(__dirname, '../../sprites'), MF = path.join(DIR, 'manifest.json');
(async () => {
  const mf = JSON.parse(fs.readFileSync(MF));
  if (process.argv[2] === '--check') {
    for (const p of mf.poses) {
      const b = CAT.bake(p.pose); let worst = 0;
      for (let f = 0; f < p.frames; f++) {
        const im = await loadImage(path.join(DIR, `${p.pose}_${f}.png`)), c = createCanvas(p.w, p.h), g = c.getContext('2d');
        g.drawImage(im, 0, 0); const A = g.getImageData(0, 0, p.w, p.h).data, B = b.frames[f].getContext('2d').getImageData(0, 0, p.w, p.h).data;
        let n = 0; for (let i = 0; i < A.length; i += 4) if (Math.abs(A[i + 3] - B[i + 3]) > 40 || (A[i + 3] > 200 && Math.abs(A[i] - B[i]) > 40)) n++;
        worst = Math.max(worst, n / (p.w * p.h));
      }
      console.log(p.pose, b.w === p.w && b.h === p.h && b.ax === p.anchor_x && b.ay === p.anchor_y ? 'size+anchor ok' : `SIZE ${b.w}x${b.h}`, (worst * 100).toFixed(2) + '% pixels differ');
    }
    return;
  }
  for (const name of process.argv.slice(2)) {
    const b = CAT.bake(name);
    b.frames.forEach((c, f) => fs.writeFileSync(path.join(DIR, `${name}_${f}.png`), c.toBuffer('image/png')));
    mf.poses = mf.poses.filter(p => p.pose !== name);
    mf.poses.push({ pose: name, frames: b.n, fps: b.fps, w: b.w, h: b.h, anchor_x: b.ax, anchor_y: b.ay, bytes_rgb565a8: b.w * b.h * 3 * b.n });
  }
  mf.total_bytes_rgb565a8 = mf.poses.reduce((a, p) => a + p.bytes_rgb565a8, 0);
  fs.writeFileSync(MF, JSON.stringify(mf, null, 1));
})();
