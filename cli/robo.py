#!/usr/bin/env python3
# robo in a terminal. type to talk, his face is ascii.
# same api as every other port: POST /ask with {"text"} -> {say} or {tired, backIn}.
# python 3.6+, stdlib only. runs on windows (powershell, cmd) and linux (cherrystone too).

import datetime
import json
import os
import platform
import random
import re
import sys
import threading
import time
import urllib.error
import urllib.parse
import urllib.request

HOST = os.environ.get("ROBO_HOST", "https://robo.damonite.com")
UA = "robo-cli/1.0"

# ---------- terminal ----------

def setup_terminal():
    """utf-8 out, and ansi codes on if the terminal can take them. returns True if ansi works."""
    for s in (sys.stdout, sys.stdin):
        try:
            s.reconfigure(encoding="utf-8", errors="replace")
        except Exception:
            pass
    if os.environ.get("NO_COLOR") or not sys.stdout.isatty() or os.environ.get("TERM") == "dumb":
        return False
    if os.name != "nt":
        return True
    try:  # windows 10+: turn on vt processing for this console
        import ctypes
        k = ctypes.windll.kernel32
        h = k.GetStdHandle(-11)
        mode = ctypes.c_uint32()
        if not k.GetConsoleMode(h, ctypes.byref(mode)):
            return False
        return bool(k.SetConsoleMode(h, mode.value | 0x0004))
    except Exception:
        return False


ANSI = False
TRUECOLOR = False
GREEN = DIM = RESET = ""     # GREEN is his face color, whatever it is right now


def truecolor_ok():
    if os.name == "nt":  # windows 10+ consoles and windows terminal do 24-bit
        return True
    return os.environ.get("COLORTERM", "").lower() in ("truecolor", "24bit")


# ---------- his color ----------
# same 7 as the website, plus a few more people ask for. (hex, closest basic terminal color)

COLORS = {
    "green":  ("#6dffb0", 92), "blue":   ("#6dd3ff", 96), "pink":   ("#ff8fd1", 95),
    "orange": ("#ffb15c", 33), "purple": ("#b99bff", 35), "yellow": ("#ffe46d", 93),
    "white":  ("#e8f0f2", 97), "red":    ("#ff6d6d", 91), "cyan":   ("#6dfff0", 96),
    "teal":   ("#4fd8c4", 36), "gold":   ("#ffd24a", 93), "lime":   ("#b4ff5c", 92),
    "mint":   ("#6dffb0", 92), "grey":   ("#b8c4c8", 37), "gray":   ("#b8c4c8", 37),
}


def color_code(name):
    hexc, basic = COLORS.get(name, COLORS["green"])
    if TRUECOLOR:
        r, g, b = int(hexc[1:3], 16), int(hexc[3:5], 16), int(hexc[5:7], 16)
        return "\x1b[38;2;%d;%d;%dm" % (r, g, b)
    return "\x1b[%dm" % basic


def settings_file():
    if os.name == "nt":
        base = os.path.join(os.environ.get("APPDATA") or os.path.expanduser("~"), "Robo")
    else:
        base = os.path.join(os.environ.get("XDG_CONFIG_HOME") or os.path.expanduser("~/.config"), "robo")
    return os.path.join(base, "cli.txt")


def load_color():
    try:
        with open(settings_file(), encoding="utf-8") as f:
            for line in f:
                k, _, v = line.strip().partition("=")
                if k == "color" and v in COLORS:
                    return v
    except Exception:
        pass
    return "green"


def save_color(name):
    try:
        path = settings_file()
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write("color=%s\n" % name)
    except Exception:
        pass


def set_color(name):
    global GREEN
    if ANSI:
        GREEN = color_code(name)
    save_color(name)


LOOK_START = re.compile(r"^(?:can you |could you |please |robo,? )*(turn|change|make|switch|go|be|paint)\b")


def color_request(s):
    """'turn blue', 'make your face pink', 'go back to normal' -> (color or None, reply). None if it's not a color ask."""
    s = s.lower().strip(" ?!.")
    if not LOOK_START.match(s):
        return None
    if re.search(r"\beyes?\b", s) and not re.search(r"\bcolou?r\b", s):
        return None
    mentions = re.search(r"\b(you|your|yourself|color|colour|face)\b", s)
    if re.search(r"\b(default|normal|original|regular|usual)\b", s) or re.search(r"\b(turn|change|go) back\b", s):
        return ("green", "Back to my usual green.")
    words = re.findall(r"[a-z]+", s)
    if not mentions and len(words) > 3:  # "make me a red velvet cake" isn't about him
        return None
    for w in reversed(words):
        if w in COLORS:
            return (w, random.choice(["Ooh, %s. I like it." % w, "How do I look?", "New look!"]))
    if mentions:
        return (None, "Hmm, I don't know that color. Try blue, pink, orange, purple, yellow, white or red.")
    return None


def out(s=""):
    sys.stdout.write(s)
    sys.stdout.flush()


# ---------- his face ----------
# 11 lines tall, 34 wide. eyes are rounded blocks, smile is an arc.

W = 34
EYE_L, EYE_R = 7, 21          # left edge of each eye (6 wide)

EYES = {
    "open":   [" #### ", "######", "######", "######", " #### "],
    "big":    ["######", "######", "######", "######", "######"],
    "blink":  ["      ", "      ", "======", "      ", "      "],
    "happy":  ["      ", "  /\\  ", " /  \\ ", "/    \\", "      "],
    "sleep":  ["      ", "      ", "------", "      ", "      "],
}

MOUTHS = {
    "smile":  ["  \\            /  ", "   '-.______.-'   "],
    "open":   ["      .------.    ", "      '------'    "],
    "o":      ["        .--.      ", "        '--'      "],
    "flat":   ["                  ", "     ________     "],
}


def face(eyes="open", mouth="smile", look=0, up=0, under=""):
    """returns the face as a list of lines. look = -1/0/1 (left/right), up = 0/1 (eyes up)."""
    rows = [" " * W for _ in range(11)]

    def put(r, c, s):
        line = rows[r]
        rows[r] = line[:c] + s + line[c + len(s):]

    e = EYES[eyes]
    top = 1 - up
    for i, part in enumerate(e):
        put(top + i, EYE_L + look * 2, part)
        put(top + i, EYE_R + look * 2, part)
    m = MOUTHS[mouth]
    put(7, 8, m[0])
    put(8, 8, m[1])
    if eyes == "sleep":
        put(0, 27, "z Z")
    if under:
        put(10, (W - len(under)) // 2, under)
    return rows


class Screen:
    """draws the face and redraws it in place when ansi works."""

    def __init__(self):
        self.drawn = 0
        self.lock = threading.Lock()

    def show(self, rows):
        with self.lock:
            if ANSI and self.drawn:
                out("\x1b[%dA" % self.drawn)
            for r in rows:
                out(GREEN + "  " + r.rstrip() + RESET + ("\x1b[K" if ANSI else "") + "\n")
            self.drawn = len(rows)

    def done(self):
        """the next thing printed goes under the face; stop redrawing over it."""
        self.drawn = 0


screen = Screen()


# ---------- talking to the cloud ----------

def device_name():
    if os.name == "nt":
        return "terminal on a Windows PC"
    try:
        with open("/etc/os-release") as f:
            rel = f.read().lower()
        if "cherrystone" in rel:
            return "terminal on Cherrystone, a small Linux for old PCs"
        if "microsoft" in platform.release().lower():
            return "terminal on Linux inside Windows"
    except Exception:
        pass
    return "terminal on a Linux PC"


def now_text():
    t = datetime.datetime.now()
    hour = t.hour % 12 or 12
    return "%s %d/%d/%d %d:%02d %s" % (t.strftime("%A"), t.month, t.day, t.year,
                                       hour, t.minute, "AM" if t.hour < 12 else "PM")


def http(path, body=None, headers=None, timeout=45):
    """returns (status, parsed json or {}). status -1 = no connection."""
    h = {"User-Agent": UA, "X-Robo-Device": DEVICE}
    key = os.environ.get("ROBO_KEY", "")
    if key:
        h["X-Robo-Key"] = key
    if headers:
        h.update(headers)
    data = None
    if body is not None:
        data = json.dumps(body).encode("utf-8")
        h["Content-Type"] = "application/json"
    req = urllib.request.Request(HOST + path, data=data, headers=h)
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            status, raw = r.status, r.read()
    except urllib.error.HTTPError as e:
        status, raw = e.code, e.read()
    except Exception:
        return -1, {}
    try:
        return status, json.loads(raw.decode("utf-8"))
    except Exception:
        return status, {}


def ask(text, last):
    hdr = {"X-Robo-Now": now_text()}
    if last:
        hdr["X-Robo-Last"] = urllib.parse.quote(json.dumps({"q": last[0], "a": last[1]}))
    return http("/ask", {"text": text}, hdr)


def back_at(seconds):
    t = datetime.datetime.now() + datetime.timedelta(seconds=seconds or 0)
    return "%d:%02d %s" % (t.hour % 12 or 12, t.minute, "AM" if t.hour < 12 else "PM")


# ---------- moods ----------

def think_while(job):
    """bounce the dots under him while job() runs in the background. returns job's result."""
    box = {}
    th = threading.Thread(target=lambda: box.update(r=job()))
    th.daemon = True
    th.start()
    if not ANSI:  # can't redraw, so draw once and wait
        screen.show(face("open", "o", look=1, up=1, under=". . ."))
        th.join()
        return box.get("r")
    dots = ["o . .", ". o .", ". . o", ". o ."]
    i = 0
    while th.is_alive():
        screen.show(face("open", "o", look=1, up=1, under=dots[i % 4]))
        i += 1
        th.join(0.25)
    return box.get("r")


def say(text):
    """mouth moves while his words come out one by one."""
    words = text.split()
    if not ANSI:
        screen.show(face("happy", "open"))
        out("\n  robo: " + text + "\n\n")
        return
    screen.show(face("open", "open"))
    screen.done()
    out("\n  " + GREEN + "robo:" + RESET + " ")
    line = 8
    for i, w in enumerate(words):
        if line + len(w) > 70:
            out("\n        ")
            line = 8
        out(w + " ")
        line += len(w) + 1
        time.sleep(0.12 + 0.02 * min(len(w), 8))
    out("\n\n")


def idle():
    screen.show(face("open", "smile", look=random.choice((-1, 0, 0, 1))))


def nap(back_in):
    screen.show(face("sleep", "flat"))
    screen.done()
    out("\n  robo's napping. he's out of free brain power for today.\n"
        "  back around %s.\n\n" % back_at(back_in))


# ---------- main ----------

HELP = """  type and press enter to talk to robo.
  say something like "turn blue" to change his color.
  /new   forget the last thing you said (start fresh)
  /quit  leave (ctrl+c works too)
"""


def reply_to(text, last):
    """one round trip. returns the new last (q, a) or None. returns 'nap' if he's asleep."""
    status, j = think_while(lambda: ask(text, last))
    if status == -1:
        screen.show(face("blink", "flat"))
        screen.done()
        out("\n  can't reach robo. check your internet and try again.\n\n")
        return None
    if j.get("tired"):
        nap(j.get("backIn"))
        return "nap"
    if status == 401:
        screen.show(face("open", "flat"))
        screen.done()
        out("\n  robo's private right now. set ROBO_KEY and try again.\n\n")
        return None
    if status != 200 or j.get("error"):
        screen.show(face("open", "flat"))
        screen.done()
        out("\n  " + (j.get("error") or "something went wrong (%s). try again in a bit." % status) + "\n\n")
        return None
    answer = (j.get("say") or "").strip()
    if not answer:
        screen.show(face("open", "o"))
        screen.done()
        out("\n  he didn't catch that. try again?\n\n")
        return None
    say(answer)
    return (text, answer)


def blink_once():
    if not ANSI:
        return
    screen.show(face("blink", "smile"))
    time.sleep(0.13)
    idle()
    screen.done()


def main():
    global ANSI, TRUECOLOR, GREEN, DIM, RESET, DEVICE
    ANSI = setup_terminal()
    if ANSI:
        TRUECOLOR = truecolor_ok()
        GREEN, DIM, RESET = color_code(load_color()), "\x1b[2m", "\x1b[0m"
    DEVICE = device_name()

    args = sys.argv[1:]
    if args and args[0] in ("-h", "--help"):
        out("usage: robo [something to say]\n\n" + HELP)
        return 0
    if args:  # one question, one answer, then quit
        r = reply_to(" ".join(args), None)
        return 0 if r else 1

    out("\n")
    screen.show(face("happy", "smile"))
    time.sleep(0.6 if ANSI else 0)
    idle()
    screen.done()
    out("\n" + DIM + "  type to talk. /quit to leave." + RESET + "\n\n")

    last = None
    while True:
        try:
            text = input("  you: ").strip()
            if not sys.stdin.isatty():  # piped in: show what was "typed"
                out(text + "\n")
        except (EOFError, KeyboardInterrupt):
            out("\n  later!\n")
            return 0
        if not text:
            continue
        cmd = text.lower()
        if cmd in ("/quit", "/exit", "/q", "quit", "exit"):
            out("  later!\n")
            return 0
        if cmd in ("/help", "/?"):
            out(HELP + "\n")
            continue
        look = color_request(text)
        if look:
            if look[0]:
                set_color(look[0])
                out("\n")
                screen.show(face("happy", "smile"))
                screen.done()
            out("\n  " + GREEN + "robo:" + RESET + " " + look[1] + "\n\n")
            continue
        if cmd == "/new":
            last = None
            out("  fresh start.\n\n")
            continue
        out("\n")
        try:
            r = reply_to(text, last)
        except KeyboardInterrupt:
            screen.done()
            out("\n  ok, never mind.\n\n")
            continue
        if r == "nap":
            return 0  # let him sleep, don't keep asking
        if r:
            last = r
            screen.show(face("happy", "smile"))
            time.sleep(0.8 if ANSI else 0)
            blink_once()
            out("\n")
        else:
            screen.done()


DEVICE = "terminal"

if __name__ == "__main__":
    sys.exit(main())
