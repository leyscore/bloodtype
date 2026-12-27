// logo.js : writes app/logo_data.blood from the pictures of `logo/`. Needs Playwright and its Chromium.
const { chromium } = require('playwright')
const fs = require('fs'), path = require('path'), zlib = require('zlib')
const here = path.join(__dirname, '../logo')

// The picture's pixels, multiplied by their alpha, `w` wide.
async function pixels(page, file, w) {
  const kind = file.endsWith('.svg') ? 'image/svg+xml' : 'image/png'
  const url = `data:${kind};base64,` + fs.readFileSync(path.join(here, file)).toString('base64')
  const [h, all] = await page.evaluate(async ([url, w]) => {
    const i = new Image(); i.src = url; await i.decode()
    const h = Math.round((w * i.naturalHeight) / i.naturalWidth)
    const c = document.createElement('canvas'); c.width = w; c.height = h
    const x = c.getContext('2d'); x.imageSmoothingQuality = 'high'; x.drawImage(i, 0, 0, w, h)
    return [h, Array.from(x.getImageData(0, 0, w, h).data)]
  }, [url, w])
  for (let i = 0; i < all.length; i += 4) for (let k = 0; k < 3; k++) all[i + k] = Math.round((all[i + k] * all[i + 3]) / 255)
  return { w, h, all }
}
const packed = (bytes) => zlib.gzipSync(Buffer.from(bytes), { level: 9 }).toString('base64')

;(async () => {
  const browser = await chromium.launch(), page = await browser.newPage()
  const side = await pixels(page, 'logo-relief.svg', 332)
  const white = await pixels(page, 'logo-blanc.svg', 720)
  const bars = []
  for (const n of [16, 20, 24, 32, 36]) bars.push(`(${n}, "${packed((await pixels(page, `bar-${n}.png`, n)).all.filter((_, i) => i % 4 === 3))}")`)
  const one = (name, p, bytes) => `const ${name}: (u64, u64, str) = (${p.w}, ${p.h}, "${packed(bytes)}")\n`
  fs.writeFileSync(path.join(here, '../app/logo_data.blood'), `/// The logo, written by \`tools/logo.js\` from the pictures of \`logo/\`: width, height, and pixels as gzip in base64.
namespace dictation.app

/// In colours, multiplied by their alpha.
${one('LOGO', side, side.all)}/// In white, for the red of the opening: how much of it there is in each pixel.
${one('WHITE_LOGO', white, white.all.filter((_, i) => i % 4 === 3))}/// The drop alone, drawn for each size of a bar: its side, and how much of it there is in each pixel.
const DROPS: [(u64, str); ${bars.length}] = [${bars.join(', ')}]
`)
  await browser.close()
})()
