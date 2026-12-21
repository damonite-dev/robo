# Robo: read this first

## Who you're working with
- Be chill, not professional. Call them "bro". They're fine with honest criticism, so say it straight.
- Short answers. Don't over-explain. They move fast and jump between ideas.
- They make stuff for old computers, flip phones and the web: Robo, Cherrystone (a tiny browser-based OS, cherrystone.damonite.com), and damonite.com.

## What Robo is
Robo is a friendly robot face you can talk to. Mint green (`#6dffb0`) eyes and smile on a near-black background (`#05090b`).

His personality (keep this, everywhere he runs):
- A chill, kind, cheerful little robot buddy. Talks like a relaxed friend at school.
- He is a **robot**, never "a program", "software", "a model" or "an AI assistant".
- Honest that he's not alive, and fine with it. No claiming real feelings.
- No robot jokes, no beeps, no talk about circuits or being charged.
- One or two short sentences, under ~35 words. Plain text, no emoji.
- Jokes: one real, complete, clean joke with the punchline. That's it.
- Never pretends he did something (played a song, changed a setting) — the app does those.
- Made by damonite. He only says so when someone asks who made him (no "with help from Claude": the user asked for that to go).

The full system prompt lives in `robo-dash.html` (search `You are Robo`). The Playdate one is `PD_PROMPT` in `worker-src.js`. If you change his personality, change both.

### Rules the user set (don't break these)
- **Cloud only.** Never add a fallback to the PC/home server. The user said: never switch to the PC version, the cloud one is better.
- **Disco mode is a secret.** No button, no menu item, don't mention it on any page. It only turns on by saying it.
- Save credits wherever possible (see below). Out of credits should look like Robo taking a nap, not an error.
- The landing page and any text should sound like a person wrote it: lowercase, plain, short. No cheesy marketing lines, no "AI-sounding" copy. Flat design: no shadows, glows, or fancy cards.

## How it's built
- `robo-dash.html`: Robo's whole face/app (one big HTML file). Flags at the top: `KAI` (KaiOS build), `CLOUD_PAGE` (cloud build), `FACE_ONLY` (`?face` = just the face, no talking/mic/menus, used on the landing page).
- `worker-src.js`: the Cloudflare Worker source (his brain, ears, voice, pages).
- `build_worker.py`: builds `robo-worker.js` from `worker-src.js` + `robo-dash.html` + `landing.html` + KaiOS files. **Always run it after editing those, and commit `robo-worker.js` too.** Then `node --check robo-worker.js`.
- `landing.html`: landing page, served at `/about`.
- `faces.html`: test page at `/faces`, a grid of every face (`/?face&mood=NAME` in iframes). Add new faces to its list.
- Faces (web): the `looks` table in robo-dash.html. `moodOf(text, question)` picks a face from his answer by word-spotting (free, no ai) and holds it the whole time he talks. New in dec 2026: laughing (bounces), confused ("?"), smug, determined, grateful. Idle moods are livelier; bored only after 2+ min alone. Touch (`touched()`/`poke()`): tapping his eyes pokes him (no text, no sound, just faces) (flinch >_<, then suspicious, annoyed "hey.", angry "quit it!", then he sulks and looks away for 6s), tapping his mouth tickles (laughing); calms down 1 level per 4s; 8 fast pokes = dizzy. Taps anywhere else still start tap-to-talk. Phones (`pointer: coarse`, not face/kai/embed) get a flat `#talk` button at the bottom (talk / listening / stop) since holding was finicky; touch holds also allow more wobble (26px) and start after 550ms. Full screen: iPhones have no fullscreen API, so the button just says to add him to the home screen (never call requestFullscreen without checking). Rubbing side to side = petting (love). He stares at the mouse while it moves (and where your finger lifted) for ~1.5-2s (`stareAt`, `follow`), then goes back to glancing around. Idle acts (`ACTS`, `idle()`): when nobody's talking he does little face-only things every 12-26s: stretch, sneeze, peek, spin, doze (jolts awake), doubletake, hum (silent), lookaround, hiccup, sigh, bop, zoneout. `actPool()` weights them by time of day (mornings stretch, nights doze). **Face only on purpose**: the user wants him to just be a face, so no props (the old butterfly/shades/ufo/santa drawings stay unused), no idle sounds. Other ports still have the older, smaller set.
- **Hey robo (web):** computers with Google speech (`googleEars()`) listen through that, free. Everywhere else (phones, Firefox) it's **on-device**: the first time you turn hey robo on, he asks you to say "hey robo" 3 times (`teachWake`, saved as `roboWakeVoice` in localStorage), then `Wake` (MFCC + DTW, in robo-dash.html, no ai, no upload) checks every voice clip right on the device. Only a match gets uploaded (and only if you kept talking: "hey robo what time is it" goes up as one clip; just "hey robo" gives "yeah?" with no upload). Retrain: settings "hey robo voice: teach", or say "learn my voice". It also catches "hey robo" while he talks (interrupts) with no cloud clips. Tested with espeak voices: 0 false wakes on 20 other phrases. The old cloud `?wake=1` path is only used if no voice is trained.
- Voices (web, cloud): `voicePick` = `free` (device text-to-speech, default where it sounds good) or `cloud` (aura, uses credits). A babble voice (animal crossing style) was tried in dec 2026 and **removed** on purpose: the user said it only saved credits and didn't sound like an assistant. `babble()` is only the mumble fallback when no voice works at all.
- Memory (`learn()`, on the device, no ai): "remember ...", events with a day ("i have a test friday", he asks how it went within 3 days), likes, birthday (`roboBday`, "my birthday is march 5th", says happy birthday on the day, "how many days until my birthday"), people/pets ("my dog's name is biscuit", saying it again replaces the old one), what you're up to ("i'm working on...", "i just got..."). All of it goes to the brain via `factsForBrain()`. "what do you know about me", "forget that", "forget everything". Robo is a **buddy first**, assistant second (the user picked that): memory is friend stuff, not a task manager.
- iPhone silent switch mutes web audio (the cloud voice). Don't force `navigator.audioSession.type = 'playback'` to get around it: that was tried in dec 2026 and broke the mic on iOS ("couldn't start the mic"), since Safari's speech recognition can't start in a playback-only session. The device voice (default) isn't affected.
- Instant replies: `command()` + the `CHAT` list answer lots of stuff with no ai (time, timers, weather, jokes, small talk...). Add common questions there, they're instant and free. The fake "thinking" pause before canned answers is short on purpose (250-500ms).
- `basic/` + `basic()` in worker-src: Robo Basic at `/basic` (`/lite` redirects there). Plain HTML 3.2: no JS, no CSS, no cookies, for ancient browsers/consoles/e-readers. Form POST -> answer page; last q/a ride in hidden fields; voice via `<audio autoplay>` with a `/basic/voice.mp3?t=` link inside as the fallback (checkbox turns it off). Faces are animated GIFs in `basic/*.gif`, made by `python basic/faces.py` from `windows/Face.cs`.
- `build_kaios.py` / `build_launcher.py`: KaiOS app builds. KaiOS needs all JS in `app.js` (strict CSP, no inline scripts). The launcher app's service worker grabs the newest Robo from the cloud (`/kai/`), so KaiOS updates itself.
- `playdate/`: Robo for Playdate (Lua). Hold A to talk, crank slow = happy, crank fast = dizzy, B = stop talking.
- `3ds/`: Robo for modded 3DS (C, libctru + citro2d + curl). Top screen face, bottom screen text. Hold A to talk, B stop, Y voice on/off, circle pad moves his eyes, touch = poke. Build with devkitPro: `make` in `3ds/` (needs `3ds-dev 3ds-curl 3ds-mbedtls 3ds-zlib`). Voice needs `/3ds/dspfirm.cdc` (DSP1).
  - **3DS updates itself from the worker.** `make` stamps each build (`3ds/robo.build`, `ROBO_BUILD`). `build_worker.py` packs the newest `3ds/robo.3dsx` and `switch/robo.nro` into the worker (`APPS`: `/<device>/version`, `/<device>/<file>`). Worker is ~1.8 MB gzipped; Cloudflare free limit is 3 MB, so watch it when adding devices. On launch the app compares, downloads, swaps its own .3dsx and says to reopen. So to ship a 3DS update: `make` in `3ds/`, then `python build_worker.py`, commit `robo-worker.js`, push. (On Windows run build_worker with `PYTHONUTF8=1`.)
- `switch/`: Robo for modded Switch (C, libnx + freetype + curl, no SDL: the face is drawn straight into the framebuffer by a tiny rasterizer so the .nro stays ~2 MB). Hold A to talk (needs a headset/USB mic), B stop, Y voice, left stick eyes, touch = poke, + quits/restarts into an update. `make` in `switch/`. Updates itself like the 3DS (`/switch/version`, `/switch/robo.nro`).
- `vita/`: Robo for modded PS Vita (C, VitaSDK + vita2d + curl-mbedtls). Shares the face/brain code with the switch port (copied, not linked). Hold X to talk (built-in mic), O stop, triangle voice, left stick eyes, touch = poke, START quits. `make` in `vita/` with `VITASDK=/c/vitasdk` gives `robo.vpk`. No self-update (worker size limit).
- `android/`: native Android app (Java, no Gradle: `android/build.py` with plain SDK tools). `Face.java` = the face port, `RoboView` = screen/touch/talking, `Brain` = worker calls, `Sound` = mic + voice. Extras: ASSIST intent (default assistant), home widget (`WidgetProvider`), nap alarm + "robo's back" notification (`Nap`, `BackReceiver`). Bump `versionCode` when shipping. Served from the worker at `/android/robo.apk`. Signing key lives outside the repo in `C:\android\robo-release.jks`: never commit it. No iOS app (no Mac); iPhone users use the website.
- `windows/`: native Windows app (C#, built by `python windows/build.py` with the csc.exe that ships with Windows, .NET 4.8, nothing to install). Same split as android: `Face.cs`, `Brain.cs`, `Sound.cs` (winmm mic/voice), `Robo.cs` (borderless floating window, tray, ctrl+alt+space hotkey, menu, settings in %APPDATA%\Robo). Packed into the worker like the 3ds/switch (`/windows/version`, `/windows/robo.exe`) and updates itself (renames the running exe to .old, drops the new one in). Unsigned, so SmartScreen asks once.
- `cli/`: Robo in a terminal (Python 3.6+, stdlib only, no deps). `cli/robo.py` = ascii face, type to talk, no mic/voice. One-shot `python robo.py <words>` or interactive (`/new`, `/quit`). ANSI redraw with a plain fallback for piping/`NO_COLOR`. Env: `ROBO_HOST`, `ROBO_KEY`, `NO_COLOR`. Device name detects Windows/Linux/WSL/Cherrystone. Runs anywhere, Cherrystone included.
- Homebrew port menus: 3DS SELECT (or tap "menu"), Switch -, Vita SELECT, Playdate system menu. Voice, color, eyes (same 7 colors / 5 styles as the website), weather city (system keyboard), clock + weather at the top of the menu, like the website's, plus "clean look" = just his face (3DS/Switch/Vita; Playdate: on the pause menu image, and the "hold A" hint only shows until the first talk). Saved as `settings.txt` next to `seen` on the SD card (Playdate: datastore; it only gets 3 menu items, and it's 1-bit so no color). Weather comes from the worker's `GET /weather?q=city` (free, no ai).
- All the homebrew ports (3DS, Switch, Vita, Playdate) show his words word by word in step with his voice (`showWords`/`shownText`), and hide them 6s after he stops talking. The 3DS top screen is stereo 3D in two layers (follows the 3D slider): a faint dot grid set back behind the screen, his face a little in front.
- `robo-server.py`: the old home/PC server. Legacy. Don't build new stuff on it.
- `robo-dash-v*.html`, `worker-src-v*.js`: old backups. Make a new backup before big changes.

### Deploying
Push to `main` on GitHub (damonite-dev/robo) and Cloudflare Workers Builds deploys it in about a minute. The worker is **robo3** (https://robo3.damianthegenius.workers.dev), on https://robo.damonite.com. The old worker "robo" (robo.damianthegenius.workers.dev) got blocked by Cloudflare on dec 14 2026 for serving the KaiAds SDK: never put that SDK (or other obfuscated third-party js) in the worker. It only goes in the KaiStore zip.

### Worker routes
- Pages: `/` (Robo), `/about` (landing), `/privacy`, `/voices`, `/kai/*` (KaiOS app), `/kai/robo-kaios.zip`, `/pics/*`.
- Brain: `GET /api/tags` (free; says `tired` + `back` time), `POST /api/chat` (NDJSON stream), `/transcribe` (`?wake=1` = cheap tiny model for "hey robo"), `/speak` (mp3, cached forever per line), `/play`, `/ask` (any device: WAV in, `{heard, say}` out, or `{tired, back, backIn}`; send `X-Robo-Device: <name>` so he knows where he lives, `X-Robo-Now` for the time, `X-Robo-Last` for the last exchange), `/pd/ask` (same, for the Playdate). `/speak?pcm=1` = raw 16-bit 16kHz mono instead of mp3 (for devices that can't decode mp3).
- Porting Robo to a new device = draw his face + record audio + POST it to `/ask`. That's it. The public guide for other people is `PORTING.md`: keep it in sync when `/ask`, `/speak` or his face change, and add new ports to its table.
- Discord: `POST /discord` = the Discord app's Interactions Endpoint (slash command `/robo say:`, text only, answered by the worker, no bot server). Checks Discord's Ed25519 signature with `DISCORD_PUBLIC_KEY`; replies "thinking" then edits in an embed with his face gif. Same daily points as everything else (per Discord user). `GET /discord/setup?key=<OWNER_KEY>` registers the command (needs `DISCORD_APP_ID`, `DISCORD_TOKEN` in Cloudflare). Never commit the token.
- Alexa: `POST /alexa` = the Alexa custom skill endpoint ("alexa, open robo buddy"). Model to paste in the skill's JSON editor: `alexa/model.json` (catch-all `{text}` slot). Checks Amazon's RSA signature (cert from s3.amazonaws.com/echo.api/), the timestamp, and `ALEXA_SKILL_ID` (Cloudflare variable) if set. Answers with `<audio>` of his real voice (aura mp3 already matches Alexa's format) via `GET /alexa/voice.mp3?t=&s=` (HMAC-signed links only); each sentence is voiced in parallel (one `<audio>` per sentence) and falls back to Alexa's voice if his isn't ready in time (Alexa waits 8s). **Endpoint SSL type must be the wildcard option** (Cloudflare's cert has `*.robo.damonite.com`); with "trusted CA" Amazon silently never sends the request. Points per Alexa user, time zone from the Alexa settings API, last q/a in session attributes.
- Embed: `/embed.js` (source `embed.js`, packed by build_worker) puts Robo on any website: a corner face button that opens a panel, or `data-robo="inline"`. The iframe loads `/?site=<host>`: robo-dash's embed mode (just face + hold to talk + type box, no curtain/config/clock/timers/voice card) and sends `X-Robo-Site`. The worker gives each site `SITE_DAILY` points a day on top of the per-IP limit (damonite.com/workers.dev don't count).
- Diagnostics: `/aitest`, `/voicetest`.

### Cloudflare Workers AI
- Brain: llama-3.1-8b-instruct-fp8-fast (falls back to llama-3.2-3b). Ears: whisper-large-v3-turbo (+ whisper-tiny-en for wake checks). Voice: Deepgram aura-1, speaker `arcas` (the cheapest voice on the free credits; the user asked for cheapest. `VOICE_MODEL=2` brings back aura-2 `odysseus`, which they picked before).
- Free tier: 10k neurons/day, resets 00:00 UTC (4pm Pacific). Out of credits = error `4006` → worker remembers "tired" until reset → Robo naps with a "back around 4:00 PM" card and a notify-me button.
- Credit savers already in place: free device voice by default where it sounds good, voice cache, max_tokens 80 / two sentences, cheap wake-word checks, and `VOICE_BUDGET` (fresh voice stops at ~6500 neurons/day so the rest stays for chatting; past it `/speak` gives 503 `resting` and apps fall back to device voice / alexa voice / text).
- Spam guard: per-IP rate limit (LIMITER binding) + daily points per IP (`DAILY`, `COST`). 1 point ≈ 10 neurons: text is ~1-2 points, his voice is the expensive part (`VOICE_COST`, only charged when the line isn't cached yet). The whole free day is only ~60 fresh voiced chats total (aura-1), ~1000 typed ones. Owner bypasses with the `OWNER_KEY` secret via the `X-Robo-Key` header.

## Secrets: never commit or print
`OWNER_KEY`, `ROBO_KEY`, the robo key, any API keys, phone IMEIs. They live in Cloudflare secrets / the user's head, not the repo.

## Playdate build (Windows, on the Ally)
The SDK is in OneDrive Documents, so `pdc` isn't on PATH and can't find CoreLibs by itself:
```
$env:PLAYDATE_SDK_PATH = "$HOME\OneDrive\Documents\PlaydateSDK"
& "$env:PLAYDATE_SDK_PATH\bin\pdc.exe" playdate\source Robo.pdx
& "$env:PLAYDATE_SDK_PATH\bin\PlaydateSimulator.exe" Robo.pdx
```
Playdate notes: `sample:save("x.wav")` writes WAV (the Playdate can't read it back, that's fine, it's uploaded). MP3 plays through `fileplayer`, not `sampleplayer`. Networking needs `playdate.network.http.new(host, 443, true, reason)` and asks the user for permission the first time. In drawText, `*` and `_` are formatting, so escape them.

## KaiOS
KaiOS 4 app, in KaiStore testing. Sideloading the launcher zip is the working path (the PWA listing installs silently fail on KaiOS 4). KaiOS won't load remote iframes inside apps.
