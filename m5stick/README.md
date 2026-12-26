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

## building

you need [arduino-cli](https://github.com/arduino/arduino-cli) with the esp32 boards and M5Unified. the commands are at the top of `build.py`.

```
python m5stick/build.py
```

that makes `m5stick/robo-<build>.bin`, which goes at 0x0.
