# robo

a little robot buddy with a face. talks, listens, tells jokes, flips coins.

- **website:** https://robo.damianthegenius.workers.dev
- **kaios app:** https://robo.damianthegenius.workers.dev/kai/

## how it's put together

| file | what it is |
| --- | --- |
| `robo-dash.html` | his face and everything he does (one page) |
| `worker-src.js` | the cloud part: ears (whisper), brain (llama), voice (deepgram aura) on cloudflare workers ai |
| `build_worker.py` | packs the page, the kaios app and the cloud part into `robo-worker.js` |
| `build_kaios.py` | makes the kaios version (zip, and the `/kai/` app the worker serves) |
| `robo-server.py` | the home version that runs on a pc (whisper + ollama + piper) |
| `wrangler.jsonc` | tells cloudflare how to deploy |

## updating

change stuff, run `python build_worker.py`, push. cloudflare deploys `robo-worker.js` by itself.

## cloudflare variables (optional, set in the dashboard)

- `SPEAKER`: voice name (orion, arcas, zeus...)
- `VOICE_MODEL`: `2` for the newer aura 2 voices
- `VOICE`: `device` to use the phone's own voice and save credits
- `ROBO_KEY`: secret, makes robo private

_auto-deploys from github via cloudflare workers builds._

## port him
want robo on your weird device? see [PORTING.md](PORTING.md).
