// keep the keypad pointed at robo, and show a message if there's no internet
const frame = document.getElementById('robo'), off = document.getElementById('off');
const focusRobo = () => { try { frame.focus(); frame.contentWindow && frame.contentWindow.focus(); } catch (e) {} };
frame.addEventListener('load', () => { off.hidden = true; focusRobo(); });
addEventListener('focus', focusRobo);
addEventListener('visibilitychange', () => { if (!document.hidden) focusRobo(); });
function check() { if (!navigator.onLine) off.hidden = false; }
addEventListener('offline', check); check();
addEventListener('online', () => { off.hidden = true; frame.src = frame.src; });
// if the keys land here instead of in robo: middle key reloads him, everything else gets passed along
addEventListener('keydown', e => {
  if (!off.hidden && e.key === 'Enter') { off.hidden = true; frame.src = frame.src; return; }
  focusRobo();
});
