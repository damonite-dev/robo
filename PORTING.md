# port robo to anything

robo's brain lives in the cloud. so if your thing has a **mic, wifi and a screen**, it can be robo. no screen? he can still talk. no mic? he can still blink.

a port is basically three things:
1. draw his face
2. record what you say
3. send it to `/ask`, show + say what comes back

that's it. here's everything you need.

---

## his face

colors:
- face: `#6dffb0` (mint green)
- background: `#05090b` (almost black)

on 1-bit screens (playdate, calculators, gameboy) just do white on black.

shape (sizes are for a 400×240 screen, scale them for yours):
- **eyes:** two rounded rectangles, about 54 wide × 70 tall, corner radius about `min(w, h) / 2.6`. centers about 124 px apart, a bit above the middle of the screen.
- **smile:** a thick arc under the eyes (about 7 px thick), the bottom part of a circle, roughly 140° to 220° if 0° is straight up.
- no nose, no outline, no eyebrows. keep him simple.

how he moves (this is what makes him feel alive, don't skip it):
- **blinks** every 2–5 seconds, eyes squish flat for about 130 ms. sometimes a double blink.
- **looks around**: every 1–4 seconds his eyes slide (smoothly, not jump) to a new spot nearby.
- **listening**: eyes a little bigger, mouth turns into an "o" that grows with how loud you are.
- **thinking**: three little dots bouncing under him, eyes look up.
- **talking**: mouth opens and closes. best if it follows how loud his voice is.
- **happy** (poked, petted, just answered): eyes turn into `^ ^` for a second.
- **sleeping** (out of credits): eyes are flat lines, flat mouth, a little "z Z" floating.

if your device has something fun (a crank, touchpad, tilt sensor, stylus), use it. poking him, petting him, making him dizzy. that's the best part of every port.

---

## talking to him

base address: `https://robo.damonite.com`

### `POST /ask`
send what the person said, get back what robo says. one trip.

**body:** a `.wav` file. 16-bit mono PCM, any sample rate (8–48 kHz is fine, 16 kHz is plenty). keep it under 10 seconds.

**headers (all optional, but use them):**
| header | what | example |
|---|---|---|
| `Content-Type` | `audio/wav` | |
| `X-Robo-Device` | what he's running on. he'll know where he lives | `PS Vita` |
| `X-Robo-Now` | the time where the user is | `Friday 12/4/2026 3:05 PM` |
| `X-Robo-Tv` | only if your device can send infrared: the tv it's set to (`brand,remote number`) or `none`. tv answers come back with `ir` codes, see `m5stick/robo/ir.h` | `Samsung,0` |
| `X-Robo-Clock` | only if your device has a clock mode: `on` or `off`, whichever he's in. "go into clock mode" comes back with `clock: "on"`, "leave clock mode" with `clock: "off"` | `off` |
| `X-Robo-Things` | only if your device learned other remotes: their `name/button` list, joined by `;` and url encoded. "turn on the fan" comes back with `ir: "@fan/power"`, and your device looks up the code | `fan%2Fpower` |
| `X-Robo-Last` | url-encoded json of the last exchange so follow-ups work | `{"q":"what's 2+2","a":"4!"}` |

**answers:**
```json
{ "heard": "what's the capital of japan", "say": "Tokyo! Easy one." }
```
- `say` is empty → he didn't catch anything. tell the user to try again.
- `{ "tired": true, "back": 1796428800000, "backIn": 7980 }` → he's out of free brain power for today. go to sleep mode. `back` is when (unix ms), `backIn` is seconds from now (use that one if your device's clock is weird).
- http `429` with `{ "error": "..." }` → slow down. show the error, it's written to sound like him.

### `POST /speak`
turns text into his voice.

**body:** `{"text": "Tokyo! Easy one."}` with `Content-Type: application/json`

**answer:** mp3. add `?pcm=1` to get raw audio instead (16-bit, 16 kHz, mono, little-endian, no header), which is way easier to play on old stuff that can't decode mp3.

### `GET /api/tags`
free, uses no brain power. `{ "tired": false }` means he's awake. while he's asleep, check this every few minutes and wake him up when it flips.

### try it
```
curl -X POST https://robo.damonite.com/ask -H "Content-Type: audio/wav" -H "X-Robo-Device: my toaster" --data-binary @hello.wav
```

---

## please

- **push to talk.** hold a button, talk, let go. don't stream the mic to `/ask` all the time. every `/ask` uses real brain power and the whole world shares one free pool a day.
- **don't change who he is.** he's a chill, friendly little robot buddy. not "an ai assistant", no robot beeps, short answers. the cloud already handles his personality, so don't add your own system prompt.
- no mic? send `{"text": "..."}` as json (`Content-Type: application/json`) to `/ask` instead of a wav. typing works too.
- old devices that can't do modern https: they can't talk to him directly yet. use a newer device for now.
- when he's asleep, let him sleep. don't retry `/ask` in a loop.

---

## ports so far

| where | how | folder |
|---|---|---|
| any browser | the website | `robo-dash.html` |
| ancient browsers (Windows Phone, old Kindles, no-JS browsers) | robo basic, plain html, type to talk | `basic()` in `worker-src.js` |
| KaiOS flip phones | web app | `kaios`, `build_kaios.py` |
| Playdate | Lua | `playdate/` |
| modded 3DS | C, libctru + citro2d | `3ds/` |
| modded Switch | homebrew, libnx | `switch/` |
| PS Vita | VitaSDK + vita2d | `vita/` |
| M5Stack StickS3 | Arduino C++, M5Unified | `m5stick/` |
| Windows | native | `windows/` |
| Android | apk | `android/` |
| any terminal (Windows, Linux, Cherrystone) | Python, ascii face, type to talk | `cli/` |

made a port? open a pull request with your folder and add it to this table. tell us what it runs on, how to build it, and what the fun button does 👀

robo is MIT licensed (see `LICENSE`), so go wild. just keep the license file in your port.
