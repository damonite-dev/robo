# robo for the m5stack sticks3

his face on the little screen, your voice in, his voice out.

## putting him on a stick

get this repo, plug the stick into a computer, then:

```
pip install esptool
python m5stick/flash.py
```

that puts the newest build on and keeps the wifi and settings he already has. if it can't connect, hold the power button while he's plugged in until the green light blinks, then try again.

using your own flasher? the file is `robo-<number>.bin` in [this folder](https://github.com/damonite-dev/robo/tree/main/m5stick), and it goes at 0x0. that way resets his settings, but he keeps a spare copy of your wifi.

on the first start he asks for your wifi: scan the code on his screen with your phone. 2.4 GHz only.

## buttons

| button | what it does |
|---|---|
| big button, hold | talk, let go when you're done |
| big button, quick press | poke him |
| side button | menu (next thing). the big button picks it. colors, eyes and the rest are on his page |
| side button, hold | wifi setup |
| power button | on. two quick presses = off |
| move or push him | his eyes go that way |
| shake him a lot | dizzy |
| pick him up, turn him over, drop him | he notices |
| put him on his face | he sleeps, screen off, not listening |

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

### fans, lights and other stuff

same thing under "other remotes" on his page: name it ("fan"), name a button ("power"), press it on the real one. then say "turn on the fan" or "press speed on the fan twice". air conditioner remotes usually send too much at once for him to copy.

### roku tvs

if your tv is a roku tv on the same wifi, he presses its buttons over the wifi, so you don't have to point him at it. if his page says the tv won't let him in: on the tv, go to settings, system, advanced system settings, control by mobile apps, network access, and pick enabled (or permissive).

## hey robo and the clock

- **hey robo:** pick "hey robo: teach" in his menu and say it 3 times with a little break in between. after that, "hey robo, what time is it" works without the button, on battery too. that uses more battery, so you can set it to only listen while he's plugged in. he learns your voice on the stick, and nothing gets sent unless you said his name and then something.
- **clock mode:** say "go into clock mode" and the clock takes the whole screen. tap the big button or say "leave clock mode" to get him back. set your city on his page and he shows the weather too.
- **battery:** the little picture in the corner. he warns you at 20%, 10% and 5%.

## building

you need [arduino-cli](https://github.com/arduino/arduino-cli) with the esp32 boards and M5Unified. the commands are at the top of `build.py`.

```
python m5stick/build.py
```

that makes `m5stick/robo-<build>.bin`, which goes at 0x0.
