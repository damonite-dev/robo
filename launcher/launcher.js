// keep the keypad pointed at robo, and show a message if there's no internet
const CLOUD = 'https://robo.damianthegenius.workers.dev';
const frame = document.getElementById('robo'), off = document.getElementById('off'), diag = document.getElementById('diag');
const focusRobo = () => { try { frame.focus(); frame.contentWindow && frame.contentWindow.focus(); } catch (e) {} };
let loaded = false;
frame.addEventListener('load', () => { loaded = true; off.hidden = true; focusRobo(); });
addEventListener('focus', focusRobo);
addEventListener('visibilitychange', () => { if (!document.hidden) focusRobo(); });
function check() { if (!navigator.onLine) off.hidden = false; }
addEventListener('offline', check); check();
addEventListener('online', () => { off.hidden = true; frame.src = frame.src; });
addEventListener('keydown', e => {
  if (!off.hidden && e.key === 'Enter') { off.hidden = true; frame.src = frame.src; return; }
  focusRobo();
});
// checkup: can this app reach the cloud? shows for a few seconds so we can see what kaios blocks
const say = t => { diag.textContent = t; diag.hidden = false; };
(async () => {
  const t0 = Date.now();
  let net;
  try {
    const r = await Promise.race([fetch(CLOUD + '/api/tags', { cache: 'no-store' }), new Promise((_, no) => setTimeout(() => no(new Error('timeout 10s')), 10000))]);
    net = 'cloud ' + r.status + ' in ' + (Date.now() - t0) + 'ms';
  } catch (e) { net = 'cloud FAIL: ' + (e.name || '') + ' ' + (e.message || e); }
  let mic = 'mic ?';
  try { const s = await navigator.mediaDevices.getUserMedia({ audio: true }); s.getTracks().forEach(t => t.stop()); mic = 'mic ok'; }
  catch (e) { mic = 'mic FAIL: ' + e.name; }
  say('v2.0.1 · ' + net + ' · ' + mic + ' · frame ' + (loaded ? 'loaded' : 'not loaded') + ' · online ' + navigator.onLine);
  setTimeout(() => diag.hidden = true, 9000);
})();
