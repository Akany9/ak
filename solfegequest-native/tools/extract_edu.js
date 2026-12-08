// Extrait le contenu pédagogique de la 1.6 (leçons en blocs, morceaux, données des outils) vers assets/edu.json.
// La page 1.6 doit être servie localement (lanceur de test : solfegequest-cpp/dist/solfegequest-test --no-browser).
//   node tools/extract_edu.js http://127.0.0.1:47213/ assets/edu.json
const { chromium } = require('playwright');
const fs = require('fs');
(async () => {
  const b = await chromium.launch();
  const p = await b.newPage();
  await p.goto(process.argv[2]);
  await p.waitForTimeout(2500);
  const d = await p.evaluate(() => {
    // copie JSON : les fonctions (blocs « raw ») sont retirées
    const plain = (x) => JSON.parse(JSON.stringify(x, (k, v) => (typeof v === 'function' ? undefined : v)));
    const chapters = EDU_CH.map((c) => ({
      id: c.id, n: c.n, ic: c.ic, c: c.c, d: c.d,
      lessons: c.lessons.map((l) => ({ id: l.id, n: l.n, min: l.min, b: plain((typeof l.b === 'function' ? l.b() : l.b) || []).filter((x) => x && x.t !== 'raw') })),
    }));
    const drills = EduReg.drills.map((x) => ({ id: x.id, n: x.n, sub: x.sub, ic: x.ic, tip: x.tip || '', auto: !!x.auto, opts: plain(x.opts || []) }));
    const tools = EduReg.tools.map((x) => ({ id: x.id, n: x.n, sub: x.sub, ic: x.ic }));
    const g = (name) => { try { return plain(eval(name)); } catch (e) { return null; } };
    return {
      chapters, drills, tools, pieces: plain(EduReg.pieces),
      dyns: g('DYNS'), rhyLib: g('RHY_LIB'), rhyTs: g('RHY_TS'), gtrShapes: g('GTR_SHAPES'),
      circMaj: g('CIRC_MAJ'), circMin: g('CIRC_MIN'), circKs: g('CIRC_KS'), tempoT: g('TEMPO_T'), secs: g('SECS'),
      pedals: g('PEDALS'), amps: Object.fromEntries(Object.entries(AMPS).map(([k, v]) => [k, { n: v.n, sub: v.sub, col: v.col, knobs: v.knobs || v.k || null }])),
    };
  });
  fs.writeFileSync(process.argv[3], JSON.stringify(d));
  console.log(process.argv[3], Math.round(fs.statSync(process.argv[3]).size / 1024), 'Ko',
    d.chapters.reduce((n, c) => n + c.lessons.length, 0), 'leçons', d.pieces.length, 'morceaux');
  await b.close();
})();
