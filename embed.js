// put robo on your website: <script src="https://robo.damonite.com/embed.js" async></script>
// default: his little face floats in the corner, click it and he opens like the windows app.
// data-robo="inline" puts him right where the script tag is instead (data-height="480" sets the size).
// data-side="left" puts the corner face on the left.
(function () {
  var me = document.currentScript, origin = 'https://robo.damonite.com';
  try { if (me && me.src) origin = new URL(me.src).origin; } catch (e) {}
  var site = location.hostname.toLowerCase();
  var src = origin + '/?site=' + encodeURIComponent(site);
  var frame = function (h) {
    var f = document.createElement('iframe');
    f.src = src; f.title = 'robo';
    f.allow = 'microphone; autoplay';
    f.style.cssText = 'border:0;width:100%;height:' + h + ';display:block;background:#05090b;color-scheme:dark;';
    return f;
  };
  var mode = me && me.getAttribute('data-robo');
  if (mode === 'inline') {
    var box = document.createElement('div');
    box.style.cssText = 'border-radius:12px;overflow:hidden;background:#05090b;max-width:100%;';
    box.appendChild(frame((parseInt(me.getAttribute('data-height'), 10) || 480) + 'px'));
    me.parentNode.insertBefore(box, me);
    return;
  }
  var left = me && me.getAttribute('data-side') === 'left';
  var host = document.createElement('div');
  host.style.cssText = 'position:fixed;z-index:2147483000;bottom:0;' + (left ? 'left:0;' : 'right:0;');
  var root = host.attachShadow ? host.attachShadow({ mode: 'open' }) : host;
  var side = left ? 'left' : 'right';
  root.innerHTML = '<style>' +
    '.b{position:fixed;bottom:16px;' + side + ':16px;width:60px;height:60px;border-radius:50%;background:#05090b;border:2px solid #6dffb0;cursor:pointer;padding:0;}' +
    '.b:focus-visible{outline:2px solid #fff;outline-offset:2px}' +
    '.e{position:absolute;top:13px;width:9px;height:13px;border-radius:5px;background:#6dffb0;animation:k 5s infinite}' +
    '.e.l{left:15px}.e.r{right:15px}' +
    '.m{position:absolute;left:18px;top:32px;width:20px;height:10px;border:3px solid #6dffb0;border-top:0;border-radius:0 0 12px 12px;box-sizing:border-box}' +
    '@keyframes k{0%,94%,100%{transform:scaleY(1)}97%{transform:scaleY(.1)}}' +
    '.p{position:fixed;bottom:88px;' + side + ':16px;width:380px;height:600px;max-width:calc(100vw - 32px);max-height:calc(100vh - 110px);border-radius:16px;overflow:hidden;background:#05090b;border:2px solid #6dffb059;display:none;flex-direction:column}' +
    '.p.o{display:flex}' +
    '.t{position:fixed;bottom:30px;' + side + ':88px;background:#05090b;color:#6dffb0;border:1px solid #6dffb059;border-radius:8px;padding:6px 11px;font:13px system-ui,sans-serif;cursor:pointer;opacity:0;transition:opacity .4s;pointer-events:none;white-space:nowrap}' +
    '.t.s{opacity:1;pointer-events:auto}' +
    '.h{display:flex;align-items:center;justify-content:space-between;height:34px;padding:0 6px 0 14px;color:#6dffb0;font:600 14px system-ui,sans-serif;flex:none}' +
    '.h a{color:#9bb8ad;font-weight:400;font-size:12px;text-decoration:none;margin-left:auto;margin-right:8px}' +
    '.x{background:none;border:0;color:#9bb8ad;font:20px system-ui,sans-serif;cursor:pointer;width:30px;height:30px}' +
    '.f{flex:1;min-height:0}.f iframe{height:100%!important}' +
    '@media (max-width:500px){.p{bottom:0;' + side + ':0;width:100vw;height:100%;max-width:none;max-height:none;border-radius:0;border:0}.p.o~.b{display:none}}' +
    '</style>' +
    '<div class="p" role="dialog" aria-label="robo"><div class="h">robo<a href="' + origin + '/about" target="_blank" rel="noopener">what is this</a><button class="x" aria-label="close robo">&times;</button></div><div class="f"></div></div>' +
    '<div class="t" aria-hidden="true">hi! tap me to talk</div>' +
    '<button class="b" aria-label="talk to robo"><span class="e l"></span><span class="e r"></span><span class="m"></span></button>';
  var panel = root.querySelector('.p'), body = root.querySelector('.f'), loaded = false;
  var toggle = function (open) {
    if (open && !loaded) { body.appendChild(frame('100%')); loaded = true; }   // nothing loads until someone clicks him
    panel.className = open ? 'p o' : 'p';
    if (open) hint(false);
  };
  // a little "tap me" next to his face, once per visit, so people know he's clickable
  var tip = root.querySelector('.t'), seen = false;
  try { seen = sessionStorage.getItem('roboTip') === '1'; } catch (e) {}
  var hint = function (on) { tip.className = on ? 't s' : 't'; if (!on) try { sessionStorage.setItem('roboTip', '1'); } catch (e) {} };
  if (!seen) { setTimeout(function () { if (panel.className === 'p') hint(true); }, 1500); setTimeout(function () { hint(false); }, 12000); }
  tip.onclick = function () { toggle(true); };
  root.querySelector('.b').onclick = function () { toggle(panel.className === 'p'); };
  root.querySelector('.x').onclick = function () { toggle(false); };
  (document.body || document.documentElement).appendChild(host);
})();
