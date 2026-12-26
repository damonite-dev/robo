// the page your phone shows while robo is in wifi setup
#pragma once
static const char SETUP_PAGE[] = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>robo wifi</title>
<style>body{font:17px/1.5 ui-monospace,Menlo,monospace;background:#05090b;color:#d9ffec;margin:0 auto;padding:22px;max-width:440px}h1{font-size:22px;color:#6dffb0;margin:0 0 6px}p{margin:0 0 18px;color:#9bb8ad}
label{display:block;margin:0 0 16px}select,input{display:block;box-sizing:border-box;width:100%;margin-top:4px;font:inherit;padding:11px;background:#0c1418;color:#d9ffec;border:1px solid #3a5a4c;border-radius:6px}
button{font:inherit;width:100%;padding:13px;border:0;border-radius:6px;background:#6dffb0;color:#05090b}</style></head><body>
<h1>robo needs wifi</h1><p>pick your wifi and type its password. he only works on 2.4 GHz wifi, so 5 GHz ones don't show up.</p>
<form method="post" action="/save"><label>wifi<select name="s">%LIST%</select></label>
<label>or type the name (hidden wifi)<input name="h" maxlength="32" autocapitalize="off" autocorrect="off"></label>
<label>password<input name="p" type="text" maxlength="63" autocapitalize="off" autocorrect="off" autocomplete="off" spellcheck="false"></label>
<input type="hidden" name="tz" id="tz"><button>connect</button></form>
<script>
// tells robo your time zone, clock changes included
(function(){var y=new Date().getFullYear(),a=-new Date(y,0,1).getTimezoneOffset(),b=-new Date(y,6,1).getTimezoneOffset(),s=Math.min(a,b),d=Math.max(a,b);
function f(m){var n=-m,k=Math.abs(n);return(n<0?'-':'')+Math.floor(k/60)+(k%60?':'+('0'+k%60).slice(-2):'')}
var r='STD'+f(s);if(s!==d)r+='DST'+f(d)+(a>b?',M10.1.0,M4.1.0/3':s<0?',M3.2.0,M11.1.0':',M3.5.0/'+(1+s/60)+',M10.5.0/'+(1+d/60));
document.getElementById('tz').value=r})();
</script></body></html>)HTML";
static const char SAVED_PAGE[] = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>robo wifi</title>
<style>body{font:17px/1.5 ui-monospace,Menlo,monospace;background:#05090b;color:#d9ffec;margin:0 auto;padding:22px;max-width:440px}h1{font-size:22px;color:#6dffb0;margin:0}</style></head><body><h1>saved</h1><p>robo is restarting, look at his screen. you can close this.</p></body></html>)HTML";
