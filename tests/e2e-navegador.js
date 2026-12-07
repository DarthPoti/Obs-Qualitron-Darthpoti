// Qualitron by DarthPoti - prueba de punta a punta con un navegador real:
// servidor del plugin + pagina del comprobador + reproductor oficial de Twitch.
// Uso: node tests/e2e-navegador.js ./servidor_prueba canal1 canal2 ...
// Copyright (C) 2026 DarthPoti. SPDX-License-Identifier: GPL-3.0-or-later
const { chromium } = require('playwright');
const { spawn } = require('child_process');
(async () => {
  const [srv, ...canales] = process.argv.slice(2);
  const b = await chromium.launch({ args: ['--autoplay-policy=no-user-gesture-required'] });
  for (const c of canales) {
    const s = spawn(srv, ['data/comprobador.html']);
    let out = '';
    const fin = new Promise(r => s.on('close', r));
    s.stdout.on('data', d => { out += d; });
    while (!/PUERTO (\d+)/.test(out)) await new Promise(r => setTimeout(r, 50));
    const port = out.match(/PUERTO (\d+)/)[1];
    const pg = await b.newPage();
    const t0 = Date.now();
    await pg.goto(`http://localhost:${port}/comprobador.html?canal=${c}&id=1&limite=40&reintentar=${process.env.REINTENTAR || 0}`);
    await fin;
    const r = (out.match(/AVISO.*\n/) ? '(avisó esperando) ' : '') + (out.match(/RESULTADO.*/) || ['SIN RESULTADO'])[0];
    console.log(`${c}: ${r} (${((Date.now() - t0) / 1000).toFixed(1)} s)`);
    await pg.close();
  }
  await b.close();
})();
