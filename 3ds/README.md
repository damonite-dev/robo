# robo for 3ds

top screen: robo. bottom screen: what he says.

- hold Ⓐ to talk, let go when you're done
- Ⓑ makes him stop talking
- Ⓨ turns his voice on/off
- circle pad moves his eyes, tap the bottom screen to poke him
- START quits

## build (on windows, with devkitPro)
1. install devkitPro (pick the 3DS stuff in the installer)
2. in the devkitPro MSYS2 terminal:
   `pacman -S 3ds-dev 3ds-curl 3ds-mbedtls 3ds-zlib`
3. `cd` into this folder and run `make`
4. you get `robo.3dsx`. put it in `/3ds/` on the sd card and open it from the Homebrew Launcher

## heads up
- he needs wifi. he talks to robo.damonite.com (same brain as the website)
- for his voice the 3ds needs its dsp firmware dumped. if he says "no sound", run **DSP1** once (it makes `/3ds/dspfirm.cdc`). without it he still writes his answers
