# robo for switch

his face fills the screen, what he says goes under it. same face as the website.

- hold Ⓐ to talk, let go when you're done (needs a headset with a mic in the headphone jack, or a usb mic)
- Ⓑ makes him stop talking
- Ⓨ turns his voice on/off
- left stick moves his eyes, tap the screen to poke him
- ➕ quits (or restarts into a new version when one's downloaded)

## build (on windows, with devkitPro)
1. in the devkitPro MSYS2 terminal: `pacman -S switch-dev switch-curl switch-mbedtls switch-zlib switch-freetype switch-harfbuzz switch-libpng switch-bzip2`
2. `cd` into this folder and run `make`
3. you get `robo.nro`. put it in `/switch/` on the sd card and open it from the homebrew menu

## updates
he checks robo.damonite.com when he opens. if there's a newer robo he downloads it over his own .nro and you press ➕ to restart into it.
ship one: `make` here, then `python build_worker.py` in the repo, commit `robo-worker.js`, push.

## heads up
- open him with the homebrew menu from a game (hold R while opening a game), not the album. album mode has less memory and the mic might not open
- he needs wifi. he talks to robo.damonite.com (same brain as the website)
- drawn by hand into the framebuffer (no sdl), so the .nro stays small enough for the worker to carry
