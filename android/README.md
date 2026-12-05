# robo for android

robo, native: his face drawn with android's canvas (same face code as every other port), the phone mic, and the same brain (`/ask`, `/speak?pcm=1`).

- hold anywhere to talk, tap to poke him or stop him talking, drag and he looks at your finger
- can be the phone's assistant (settings, default apps, digital assistant app). opened that way he listens right away and stops when you stop talking
- home screen widget: his face, a different mood each refresh, asleep while he naps
- when he naps, an alarm checks when he's back and pings you

## build (windows, no android studio)
- JDK 17 in `C:\android\jdk`, android sdk in `C:\android\sdk` with `platforms;android-35` and `build-tools;35.0.0`
- `python build.py` here gives `robo.apk`
- then `python build_worker.py` in the repo to put it on the site (`/android/robo.apk`), commit `robo-worker.js`, push

## signing key
`C:\android\robo-release.jks` (password in `robo-keystore-pass.txt` next to it). made on the first build.
never commit it, and back it up: android only installs an update over robo if it's signed with the same key.
bump `versionCode` in AndroidManifest.xml when you ship a new apk.
