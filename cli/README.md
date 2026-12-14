# robo in a terminal

robo with an ascii face, right in your shell. type to talk, he answers. same brain as every other port.

python 3.6+, stdlib only. no pip, nothing to install. works in powershell, cmd, and any linux terminal (cherrystone too).

## run it

```
python3 robo.py
```

or ask one thing and quit:

```
python3 robo.py whats the capital of japan
```

in a chat:
- just type and press enter to talk
- say "turn blue" (or pink, orange, purple, yellow, white, red...) to change his color, "go back to normal" for green. it happens on your computer, costs no credits, and he remembers it next time (`%APPDATA%\Robo\cli.txt` on windows, `~/.config/robo/cli.txt` on linux)
- `/new` forgets the last thing you said (fresh start)
- `/quit` leaves (ctrl+c works too)

## settings (optional)

- `ROBO_HOST` — point him somewhere else (default `https://robo.damonite.com`)
- `ROBO_KEY` — the owner key, to skip the daily limits on your own machine
- `NO_COLOR` — turn off the green/animation, just plain text

no mic and no voice here, it's a terminal, so you type and he writes back. if he's out of free brain power for the day he naps and tells you when he's back.
