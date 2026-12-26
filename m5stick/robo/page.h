// the page at http://robo.local (site.h sends it). tv brands come from brands.h, which build.py makes from tv.json
#pragma once
#include "brands.h"
static const char ROBO_PAGE[] = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><meta name="theme-color" content="#05090b"><title>robo</title><link rel="icon" href="data:,">
<style>:root{--c:#6dffb0}*{box-sizing:border-box}body{font:16px/1.5 ui-monospace,Menlo,Consolas,monospace;background:#05090b;color:#d9ffec;margin:0 auto;padding:16px 18px 40px;max-width:560px}
canvas{display:block;width:100%;aspect-ratio:240/135;cursor:pointer;touch-action:manipulation}canvas.off{opacity:.25}
p{margin:0 0 14px;color:#9bb8ad}h2{font-size:16px;font-weight:400;color:var(--c);margin:30px 0 8px}#note{min-height:24px;margin:4px 0 10px;position:sticky;top:0;background:#05090b}
form{display:flex;gap:8px;margin:0}input[type=text]{flex:1;min-width:0}input[type=text],select{font:inherit;padding:10px;background:#0c1418;color:#d9ffec;border:1px solid #3a5a4c;border-radius:6px}
button{font:inherit;padding:10px 14px;border:0;border-radius:6px;background:#12201c;color:#d9ffec;cursor:pointer;touch-action:manipulation}button:active,form button{background:var(--c);color:#05090b}button:disabled{opacity:.35}button.has{box-shadow:inset 0 0 0 1px var(--c)}button.on{background:var(--c);color:#05090b;opacity:1}
:focus-visible{outline:2px solid var(--c);outline-offset:2px}.row{display:flex;align-items:center;justify-content:space-between;gap:16px;min-height:48px}.row>:last-child{width:190px;flex:none}
input[type=range],input[type=checkbox]{accent-color:var(--c)}input[type=checkbox]{width:22px!important;height:22px;margin:0}
#color{display:flex;justify-content:space-between}#color button{width:24px;height:36px;padding:0;border-radius:4px}#color [aria-pressed=true]{outline:2px solid #fff;outline-offset:2px}
.row #cf{width:auto;flex:1;min-width:0}h3{font-size:16px;font-weight:400;margin:14px 0 8px}.btns{display:flex;flex-wrap:wrap;gap:8px}#tf{margin:14px 0 4px}#heynote{margin:0 0 8px}#keys{display:grid;grid-template-columns:repeat(3,1fr);gap:8px;margin:8px 0}#pinbox input{font-size:28px;letter-spacing:.4em;text-align:center;width:150px;flex:none}[hidden]{display:none!important}</style></head><body>
<canvas id="face" width="240" height="135" role="img" aria-label="robo's face, live" class="off"></canvas>
<p id="note" role="status">looking for robo...</p>
<div id="pinbox" hidden><p>there's a pin on robo's screen. type it here so he knows it's you.</p>
<form id="pf"><input type="text" id="pin" inputmode="numeric" maxlength="4" autocomplete="off" aria-label="pin"><button>let me in</button></form></div>
<div id="main" hidden>
<form id="sf"><input type="text" id="say" maxlength="200" autocomplete="off" placeholder="say something to him" aria-label="say something to robo"><button>say</button></form>
<h2>settings</h2>
<label class="row">voice<input type="checkbox" id="voice"></label>
<label class="row">volume<input type="range" id="volume" min="1" max="4"></label>
<label class="row">brightness<input type="range" id="bright" min="1" max="4"></label>
<div class="row"><span>color</span><div id="color"></div></div>
<label class="row">eyes<select id="eyes"><option value="0">classic<option value="1">round<option value="2">tall<option value="3">wide<option value="4">pixel</select></label>
<label class="row">just his face, no hints<input type="checkbox" id="clean"></label>
<label class="row">flip the screen<input type="checkbox" id="flip"></label>
<h2>hey robo and the clock</h2>
<label class="row">hey robo<input type="checkbox" id="hey"></label>
<p id="heynote"></p><button id="learnme">teach him your voice</button>
<label class="row">hey robo on battery too<input type="checkbox" id="heybat"></label>
<label class="row">clock mode (the whole screen)<input type="checkbox" id="big"></label>
<div class="row"><label for="city">weather</label><form id="cf"><input type="text" id="city" maxlength="40" autocomplete="off" placeholder="your city"><button>set</button></form></div>
<h2>tv</h2>
<label class="row">your remote<select id="brand"><option value="">not set<option value="mine">one i teach him</select></label>
<div id="remote" hidden><label class="row" id="teachrow">teach him buttons<input type="checkbox" id="teach"></label><p id="which"></p><div id="keys"></div><button id="next">try the next remote</button></div>
<h2>other remotes</h2>
<p id="tnote"></p><div id="things"></div>
<form id="tf"><input type="text" id="tname" maxlength="12" autocomplete="off" autocapitalize="off" placeholder="fan" aria-label="what the remote is for"><input type="text" id="tbtn" maxlength="12" autocomplete="off" autocapitalize="off" placeholder="power" aria-label="name of the button"><button>teach</button></form>
<label class="row" id="trow">remove buttons<input type="checkbox" id="tdel"></label>
<h2>about</h2><p id="about"></p></div>
<script>
var BRANDS=)HTML" TV_BRANDS R"HTML(;
var $=function(i){return document.getElementById(i)},COLORS=['green #6dffb0','blue #6dd3ff','pink #ff8fd1','orange #ffb15c','purple #b99bff','yellow #ffe46d','white #e8f0f2'];
var KEYS=[['power','power'],['volup','vol +'],['chup','ch +'],['mute','mute'],['voldown','vol -'],['chdown','ch -'],['input','input'],['up','up'],['menu','menu'],['left','left'],['ok','ok'],['right','right'],['back','back'],['down','down'],['home','home'],['play','play'],['pause','pause'],['netflix','netflix'],['1','1'],['2','2'],['3','3'],['4','4'],['5','5'],['6','6'],['7','7'],['8','8'],['9','9'],['youtube','youtube'],['0','0']],teaching=false;
var g=$('face').getContext('2d'),img=g.createImageData(240,135),px=new Uint32Array(img.data.buffer),now=null,gone=false,drawn=null,stop=null,again=0,noteAt=0;
function note(t,ms){clearTimeout(noteAt);$('note').textContent=t;if(ms)noteAt=setTimeout(function(){$('note').textContent=''},ms)}
function post(path,body){return fetch(path,{method:'POST',headers:{'X-Robo':'1','Content-Type':'text/plain'},body:body||''}).then(function(r){return r.text().then(function(t){return{ok:r.ok,code:r.status,text:t}})})}
function tell(k,v){return post('/do',k+'='+v).then(function(r){if(r.code==401)return knock();if(!r.ok)note(r.text,3000);return r},function(){note("that didn't reach him. try again?",3000)})}

// ---------- his screen: how many pixels, which color, over and over ----------
function draw(b){for(var i=0,o=0;i+2<b.length;i+=3){var c=b[i+1]<<8|b[i+2],r=c>>11,e=c>>5&63,l=c&31,v=c==0x41?0xff0b0905:(255<<24|(l<<3|l>>2)<<16|(e<<2|e>>4)<<8|(r<<3|r>>2))>>>0;px.fill(v,o,o+=b[i])}g.putImageData(img,0,0)}
function show(s){
  var before=now;now=s;var q=function(id,v){var e=$(id);if(document.activeElement!==e||e.type=='checkbox')e.type=='checkbox'?e.checked=!!v:e.value=v};
  q('voice',s.voice);q('volume',s.volume);q('bright',s.bright);q('eyes',s.eyes);q('clean',s.clean);q('flip',s.flip);q('brand',s.tv);q('hey',s.hey);q('heybat',s.heybat);q('big',s.big);q('city',s.city);
  [].forEach.call($('color').children,function(b,i){b.setAttribute('aria-pressed',i==s.color)});
  document.documentElement.style.setProperty('--c',COLORS[s.color].split(' ')[1]);
  var mine=s.tv=='mine',has=function(k){return s.keys.indexOf(' '+k+' ')>=0};if(!mine)teaching=false;else if(!before||before.tv!='mine')teaching=s.keys.trim()=='';
  $('teach').checked=teaching;$('teachrow').hidden=!mine;$('remote').hidden=!s.tv;
  [].forEach.call($('keys').children,function(b,i){var r=i-i%3,row=KEYS.slice(r,r+3).some(function(k){return has(k[0])});b.hidden=!teaching&&!row;b.style.visibility=teaching||has(b.name)?'':'hidden';b.disabled=teaching&&!!s.learn;b.className=teaching&&s.learn==b.name?'on':teaching&&has(b.name)?'has':''});
  $('which').textContent=teaching?(s.learn?'he\'s watching. point your remote at him from about a foot away and press it.':'pick a button here, then press the same one on your remote. outlined ones he knows.'):mine&&s.keys.trim()==''?'he doesn\'t know any buttons yet.':s.roku==200?'he found it on your wifi, so you don\'t have to point him at it.':(s.roku==403?'your roku tv won\'t let him in over wifi, so you have to point him. to fix that, on the tv: settings, system, advanced system settings, control by mobile apps, network access, then enabled or permissive. ':'')+'point him at the tv. '+(s.of>1?'nothing happening? this is remote '+(s.set+1)+' of '+s.of+'.':'');$('next').hidden=s.of<2;
  $('heynote').textContent=s.teach?'he\'s listening. say "hey robo" 3 times, with a little break in between.':s.heyok?'say "hey robo", then ask. no button needed. he only knows your voice.':'say it 3 times and he learns your voice. it stays on the stick.';
  $('learnme').textContent=s.heyok?'teach him again':'teach him your voice';$('learnme').disabled=!!s.teach;
  $('tnote').textContent=s.learn.indexOf('/')>0?'he\'s watching. point the remote at him from about a foot away and press '+s.learn.split('/')[1]+'.':'fan, lights, anything with a remote that blinks infrared. name it, name a button, then press that button on the real one. after that, "turn on the fan" works too.';
  if(s.things+'|'+gone!==drawn){drawn=s.things+'|'+gone;things(s.things?s.things.split(';'):[])}
  $('about').textContent=(s.bat<0?'':'battery '+s.bat+'%'+(s.charging?', charging':'')+'. ')+(s.plugged?'':s.big?'':'he turns off after '+(s.hey&&s.heybat?30:10)+' minutes alone when he isn\'t plugged in. ')+'version '+s.build+'.';
}
function watch(){
  clearTimeout(again);if(stop)stop.abort();
  var mine=stop=new AbortController(),later=function(){if(stop!==mine)return;stop=null;$('face').className='off';if(document.hidden)return;note("can't find robo. is he on?");again=setTimeout(watch,2500)};
  fetch('/screen',{signal:mine.signal}).then(function(r){
    if(r.status==401)return knock();
    if(!r.ok)return r.text().then(function(t){later();note(t)});
    $('pinbox').hidden=true;$('main').hidden=false;note('');
    var rd=r.body.getReader(),buf=new Uint8Array(0);
    return rd.read().then(function step(x){
      if(stop!==mine)return;if(x.done)return later();
      var b=new Uint8Array(buf.length+x.value.length);b.set(buf);b.set(x.value,buf.length);var at=0,last=null;
      while(b.length-at>=4){var n=b[at+1]|b[at+2]<<8|b[at+3]<<16;if(b.length-at-4<n)break;var part=b.subarray(at+4,at+4+n);if(b[at]==74)show(JSON.parse(new TextDecoder().decode(part)));else last=part;at+=4+n}
      if(last){draw(last);$('face').className=''}
      buf=b.slice(at);return rd.read().then(step)})
  }).catch(later)}

// ---------- getting in ----------
function knock(){
  if(stop){stop.abort();stop=null}
  $('main').hidden=true;$('face').className='off';
  return post('/knock').then(function(r){if(r.text=='in')return watch();if(!r.ok){note(r.text);again=setTimeout(watch,10000);return}
    var h=location.hash.slice(1);if(/^\d{4}$/.test(h)){history.replaceState(null,'','/');return enter(h)}
    if($('pinbox').hidden){note('');$('pinbox').hidden=false;$('pin').focus()}},function(){note("can't find robo. is he on?");again=setTimeout(watch,2500)})}
function enter(p){return post('/pin',p).then(function(r){$('pin').value='';if(r.ok)return watch();
  if(r.code==410)return knock().then(function(){note('that pin ran out, there\'s a new one on his screen.')});
  $('pinbox').hidden=r.code==429;note(r.text);if(r.code==429)again=setTimeout(watch,61000);else $('pin').focus()},function(){note("that didn't reach him. try again?")})}
$('pf').onsubmit=function(e){e.preventDefault();var p=$('pin').value.trim();if(/^\d{4}$/.test(p))enter(p);else note('it\'s 4 numbers.')};

// ---------- the buttons ----------
function things(list){var box=$('things'),by={};box.textContent='';$('trow').hidden=!list.length;
  list.forEach(function(k){var a=k.split('/');(by['_'+a[0]]=by['_'+a[0]]||[]).push(a[1])});
  Object.keys(by).forEach(function(n){var name=n.slice(1),h=document.createElement('h3'),d=document.createElement('div');h.textContent=name;d.className='btns';
    by[n].forEach(function(w){var b=document.createElement('button');b.textContent=gone?'remove '+w:w;b.onclick=function(){tell(gone?'forget':'key',name+'/'+w)};d.appendChild(b)});box.appendChild(h);box.appendChild(d)})}
function tidy(x){return x.toLowerCase().replace(/[^a-z0-9]+/g,' ').trim().slice(0,12).trim()}
$('tf').onsubmit=function(e){e.preventDefault();var a=tidy($('tname').value),b=tidy($('tbtn').value);if(!a||!b)return note('it needs a name and a button.',4000);if(/^(tv|robo)$/.test(a))return note(a=='tv'?'tvs go in the tv part up there.':'that\'s him.',4000);tell('teach',a+'/'+b).then(function(r){if(r&&r.ok)$('tbtn').value=''})};
$('tdel').onchange=function(){gone=this.checked;show(now)};
$('cf').onsubmit=function(e){e.preventDefault();$('city').blur();tell('city',$('city').value.trim())};
$('learnme').onclick=function(){tell('learnme','1')};
COLORS.forEach(function(c,i){var b=document.createElement('button');c=c.split(' ');b.style.background=c[1];b.setAttribute('aria-label',c[0]);b.onclick=function(){tell('color',i)};$('color').appendChild(b)});
KEYS.forEach(function(k){var b=document.createElement('button');b.name=k[0];b.textContent=k[1];b.onclick=function(){tell(teaching?'teach':'key',k[0])};$('keys').appendChild(b)});
BRANDS.forEach(function(b){var o=document.createElement('option');o.value=b[0];o.textContent=b[0].replace(/([a-z])([A-Z])/g,'$1 $2');$('brand').appendChild(o)});
['voice','clean','flip','hey','heybat','big'].forEach(function(k){$(k).onchange=function(){tell(k,+this.checked)}});
['volume','bright','eyes'].forEach(function(k){$(k).onchange=function(){tell(k,this.value)}});
$('brand').onchange=function(){var v=this.value,b=BRANDS.filter(function(x){return x[0]==v})[0];this.blur();tell('brand',b?b[0]+',0,'+b[1]:v)};
$('teach').onchange=function(){teaching=this.checked;show(now)};
$('next').onclick=function(){tell('next','1')};
$('face').onclick=function(){if(!$('main').hidden)tell('poke','1')};
$('sf').onsubmit=function(e){e.preventDefault();var t=$('say').value.replace(/\s+/g,' ').trim();while(new TextEncoder().encode(t).length>300)t=t.slice(0,-1);if(t)tell('say',t).then(function(r){if(r&&r.ok)$('say').value=''})};
document.addEventListener('visibilitychange',function(){if(document.hidden){if(stop){stop.abort();stop=null}clearTimeout(again)}else if($('pinbox').hidden)watch()});
watch();
</script></body></html>)HTML";
