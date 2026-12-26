# robo for the m5stack sticks3

his face on the little screen, your voice in, his voice out.

to put him on a stick, open [robo.damonite.com/m5stick](https://robo.damonite.com/m5stick) in chrome on a computer or an android phone or tablet. he asks for your wifi on the first start: scan the code on his screen with your phone. 2.4 GHz wifi only.

| button | what it does |
|---|---|
| big button, hold | talk, let go when you're done |
| big button, quick press | poke him |
| side button | menu (next thing). the big button changes it |
| side button, hold | wifi setup |
| shake | dizzy |

he dims after a minute, and turns off after 10 if he's on battery. new versions install by themselves when he turns on.

plug him in and a little electricity runs into his face.

## his page

while he's on your wifi he has his own page at `http://robo.local`. pick "my page" in his menu and scan the code, or open the address and type the pin he shows. each browser only needs the pin once, and he remembers the last 4. if `robo.local` doesn't open (some android phones), use the numbers on his screen.

the page shows his face live (tap it to poke him), and you can type to him, change his settings and use the tv remote. the big button hides the pin.

## tv remote

he can be your tv remote. tell him the brand once: "my tv is a samsung". then say "turn off the tv", "volume up 5", "mute", "channel 25" or "put on netflix". if nothing happens, say "try the next remote", because some brands have a few. the same buttons are in his menu under "tv remote", and those work without wifi.

he knows 105 brands. the codes are in `tv.json`, made by `tv_codes.py` from [flipper-irdb](https://github.com/Lucaslhm/Flipper-IRDB) (public domain).

### teaching him yours

on his page, set "your remote" to "one i teach him". pick a button there, point your real remote at him from about a foot away and press the same button. after that the page, his menu and your voice all use what he learned. it's kept on the stick.

## building

you need [arduino-cli](https://github.com/arduino/arduino-cli) with the esp32 boards and M5Unified. the commands are at the top of `build.py`.

```
python m5stick/build.py
```

that makes `m5stick/robo-<build>.bin`, which goes at 0x0.
