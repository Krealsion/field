"""bot.py: plays the field through a session's desk, by a build order, and says how each wave went.

A designer's tool for balance: the same order played against changed numbers says whether a change
made the game harder or easier. It drives a running field with WeaverOS's `kit/guest/guest.py`, as a person
at the desk would: it reads the screen, clicks tiles, presses keys.

    python bot.py --weaveros C:/src/WeaverOS --as ada [--home <a session's>] [--plan plan.txt] [--map "Open ground"] [--runs 1]

Start it with the field in the command (it starts a run on --map, or presses Enter for the first
map) or in a run before its first wave. Each
wave it takes the next steps of the plan while there is money for them, then sends the wave at
speed x3 and waits for it to end. It writes a line a wave and a last line for the run, to the
screen and to build/logs/bot-<time>.txt, and goes back to the command at the end.

A plan is lines, # for comments:
    build archer 8 3   a recruit of that kind hired at the base and sent to column 8, row 3
    up 8 3 u           the recruit posted there takes its first upgrade on offer (i: its second)
    wall 3 5           a wall on column 3, row 5 (on a map where defenses are built); moat, tar and
                       spikes the same
Plans for the maps are in plans/. Without --home it plays in the session that runs on this PC.
Exit: 0 when every run was played to its end, 1 when the desk would not answer.
"""
import argparse
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))

# The board: 56-pixel tiles from (24, 60), as in field.cpp.
def center(col, row):
    return 24 + 56 * col + 28, 60 + 56 * row + 28

KEYS = {"archer": "1", "grenadier": "2", "frostcaller": "3", "alchemist": "4", "mage": "5", "warden": "6"}
DEFENSE_KEYS = {"wall": "7", "moat": "8", "tar": "9", "spikes": "0"}

# Without --plan: the plan for The bend, in plans/.
DEFAULT_PLAN = open(os.path.join(HERE, "plans", "the-bend.txt"), encoding="utf-8").read()


class Desk:
    def __init__(self, weaveros, home, name, piece):
        self.guest = [os.path.join(weaveros, "kit", "guest", "guest.py"), "--as", name, *(["--home", home] if home else [])]
        self.piece = piece

    def ask(self, *args):
        # The door now and then admits no one for a while; a refusal of the field's own is final.
        for tries in range(3):
            r = subprocess.run([sys.executable, *self.guest, *args],
                               capture_output=True, text=True)
            if r.returncode == 0:
                return r.stdout
            if "did not admit" not in r.stderr and "not answered" not in r.stdout + r.stderr:
                break
            time.sleep(1)
        raise RuntimeError(f"guest.py {' '.join(args)}: {r.stdout.strip()} {r.stderr.strip()}")

    def read(self):
        return self.ask("read", self.piece)

    def do(self, *doings):
        return self.ask("do", self.piece, *doings)


def number(screen, label):
    m = re.search(rf"^{label} (\d+)", screen, re.M)
    return int(m.group(1)) if m else None


def steps(text):
    out = []
    for line in text.splitlines():
        line = line.split("#")[0].split()
        if line:
            out.append(line)
    return out


def act(desk, step):
    """Tries one step: "spent", "wait" (not money enough yet) or "skip" (it can never be taken)."""
    screen = desk.read()
    money = number(screen, "Money") or 0
    if step[0] == "build":
        cost = re.search(rf"{KEYS[step[1]]} {step[1].capitalize()}: (\d+)", screen, re.I)
        if cost and money < int(cost.group(1)):
            return "wait"
        x, y = center(int(step[2]), int(step[3]))
        desk.do("press:escape", "press:" + KEYS[step[1]], f"click:{x},{y}", "press:escape")
    elif step[0] in DEFENSE_KEYS:
        key = DEFENSE_KEYS[step[0]]
        cost = re.search(rf"{key} {step[0].capitalize()}: (\d+)", screen)
        if not cost:
            return "skip"
        if money < int(cost.group(1)):
            return "wait"
        x, y = center(int(step[1]), int(step[2]))
        desk.do("press:escape", "press:" + key, f"click:{x},{y}", "press:escape")
    elif step[0] == "up":
        x, y = center(int(step[1]), int(step[2]))
        desk.do("press:escape", f"click:{x},{y}")
        offer = re.search(rf"\({step[3].upper()}\) [^:]+: (\d+)", desk.read())
        if not offer:
            desk.do("press:escape")
            return "skip"
        if money < int(offer.group(1)):
            desk.do("press:escape")
            return "wait"
        desk.do("press:" + step[3], "press:escape")
    else:
        raise ValueError(f"'{' '.join(step)}' is not build, up, or a defense (wall, moat, tar, spikes)")
    after = number(desk.read(), "Money")
    return "spent" if after is not None and after < money else "skip"


def play(desk, plan, log, map_name=None, faction=None):
    screen = desk.read()
    if "Start a run" in screen and faction:
        for _ in range(8):
            if f"Foes: {faction} (F)" in screen:
                break
            desk.do("press:f")
            screen = desk.read()
        else:
            raise RuntimeError(f"no faction called {faction} in the command")
    if "Start a run" in screen:
        desk.do(f"click:Start a run on {map_name}" if map_name else "press:enter")
        time.sleep(0.5)
        screen = desk.read()
    lives_were = number(screen, "Keep")
    log(f"run begins{' on ' + map_name if map_name else ''}{' against ' + faction if faction else ''}: money {number(screen, 'Money')}, keep {lives_were}")
    todo = list(plan)
    speed_set = False
    while True:
        screen = desk.read()
        if "Back to the command" in screen:
            held = re.search(r"(\d+) waves held: (\d+) stars", screen)
            fell = "The keep fell" in screen
            log(f"run ends: {'the keep fell' if fell else 'every wave held'}; "
                f"{held.group(1)} waves held, {held.group(2)} stars; {len(todo)} plan steps left")
            desk.do("click:Back to the command")
            return
        if "Send wave" not in screen:
            time.sleep(1)
            continue
        while todo:
            done = act(desk, todo[0])
            if done == "wait":
                break
            if done == "skip":
                log(f"  skipped: {' '.join(todo[0])}")
            todo.pop(0)
        if not speed_set:
            while "Speed x3" not in desk.read():
                desk.do("press:f")
            speed_set = True
        desk.do("press:space")
        time.sleep(1)
        while True:
            screen = desk.read()
            if "Send wave" in screen or "Back to the command" in screen:
                break
            time.sleep(1)
        wave, lives = number(screen, "Wave"), number(screen, "Keep")
        log(f"wave {wave}: keep {lives_were} -> {lives}, money {number(screen, 'Money')}, "
            f"next step: {' '.join(todo[0]) if todo else 'none'}")
        lives_were = lives


def main():
    ap = argparse.ArgumentParser(description="Plays the field by a build order, through the desk.")
    ap.add_argument("--weaveros", default=os.path.join(HERE, "..", "WeaverOS"), help="a clone of WeaverOS that is built")
    ap.add_argument("--home", default=os.environ.get("GUEST_HOME", ""), help="a session's home; without it, that of the one that runs on this PC")
    ap.add_argument("--as", dest="name", default=os.environ.get("GUEST_AS", ""), help="who plays: a guest that the session knows")
    ap.add_argument("--piece", default="field")
    ap.add_argument("--plan", help="a plan file; without it, the plan written in bot.py")
    ap.add_argument("--map", default="The bend", help="the map to start runs on, by name; The bend if not given")
    ap.add_argument("--faction", help="the foes, by name (The Horde, The Swarm...); without it, the command's")
    ap.add_argument("--runs", type=int, default=1)
    args = ap.parse_args()
    plan = steps(open(args.plan, encoding="utf-8").read() if args.plan else DEFAULT_PLAN)
    os.makedirs("build/logs", exist_ok=True)
    path = time.strftime("build/logs/bot-%Y%m%d-%H%M%S.txt")
    with open(path, "w", encoding="utf-8") as out:
        def log(words):
            line = time.strftime("%H:%M:%S ") + words
            print(line, flush=True)
            out.write(line + "\n")
            out.flush()
        desk = Desk(args.weaveros, args.home, args.name, args.piece)
        try:
            for _ in range(args.runs):
                play(desk, plan, log, args.map, args.faction)
        except RuntimeError as e:
            log(f"the desk would not answer: {e}")
            return 1
    print(f"written to {path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
