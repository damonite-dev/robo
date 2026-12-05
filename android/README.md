# robo for android

his website (robo.damonite.com) full screen in a tiny app, with the mic hooked up. it loads the live site, so robo himself never needs an app update.

## build (windows, no android studio)
- JDK 17 in `C:\android\jdk`, android sdk in `C:\android\sdk` with `platforms;android-35` and `build-tools;35.0.0`
- `python build.py` here gives `robo.apk`
- then `python build_worker.py` in the repo to put it on the site (`/android/robo.apk`), commit `robo-worker.js`, push

## signing key
`C:\android\robo-release.jks` (password in `robo-keystore-pass.txt` next to it). made on the first build.
never commit it, and back it up: android only installs an update over robo if it's signed with the same key.
bump `versionCode` in AndroidManifest.xml when you ship a new apk.
