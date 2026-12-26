# robo

a little robot you can talk to. he's got a face, a microphone, and somehow runs on a 3ds.

you can talk to him at https://robo.damonite.com. everything else he runs on is at https://robo.damonite.com/about, and if you wanna put him on something new, read [PORTING.md](PORTING.md).

## what's in here

- `robo-dash.html` is his face and pretty much everything he does. yes it's all one giant html file
- `worker-src.js` is the part that runs on cloudflare. it does the listening (whisper), the thinking (llama) and the talking (deepgram aura)
- `build_worker.py` squishes all of that into `robo-worker.js`, which is what cloudflare actually runs
- `build_kaios.py` makes the version for kaios flip phones
- `3ds`, `switch`, `vita`, `m5stick`, `playdate`, `android`, `windows` and `cli` are the versions for those. most of them have their own readme with the buttons and how to build it
- `robo-server.py` is the old version that ran on a pc at home. it's not used anymore

## changing stuff

edit whatever, run `python build_worker.py`, then commit `robo-worker.js` too and push. when it gets to main, cloudflare puts it on the site by itself.

these are optional, and you set them in the cloudflare dashboard:

- `SPEAKER` is which voice he uses (`arcas` if you don't set it)
- `VOICE_MODEL` set to `2` uses the newer aura 2 voices, but they cost more credits
- `VOICE` set to `device` uses the voice your phone or computer already has, so it doesn't use any credits
- `ROBO_KEY` is a secret, and if you set it then only people with the key can use him

he's MIT licensed, see [LICENSE](LICENSE).
