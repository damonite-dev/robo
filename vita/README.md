# robo for ps vita

his face fills the screen, what he says goes under it (word by word, as he says it). same face as the website.

- hold ✕ to talk (uses the vita's own mic), let go when you're done
- ◯ makes him stop talking
- △ turns his voice on/off
- left stick moves his eyes, tap the screen to poke him
- START quits

## build (windows)
1. vitasdk in `C:\vitasdk`, then `vdpm install libvita2d curl-mbedtls zlib libpng freetype libjpeg-turbo zstd bzip2`
2. in a bash with make (the devkitPro msys one works): `export VITASDK=/c/vitasdk PATH=/c/vitasdk/bin:$PATH`, then `make` here
3. you get `robo.vpk`. copy it to the vita and install it with VitaShell

## heads up
- no self-update yet: the worker is already near cloudflare's 3 MB limit, so new versions = install the new vpk
- he needs wifi. he talks to robo.damonite.com (same brain as the website)
