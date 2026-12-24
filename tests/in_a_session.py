"""The field in a session of its own, headless: boxed first, and then its native build goes on where that was.

    python tests/in_a_session.py <a WeaverOS whose session is built> <the build folder> [port]

WeaverOS's kit/checks/try_piece.py does it, twice: from new, with a run begun, a recruit hired, sent and grown and a wave
sent; and with what the old build kept in the session it comes from, in the fifth wave of a run (old/field.held).
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
weaveros, build = (os.path.abspath(p) for p in sys.argv[1:3])
port = sys.argv[3] if len(sys.argv) > 3 else "7834"


def tried(*how):
    return subprocess.run([sys.executable, "-B", os.path.join(weaveros, "kit", "checks", "try_piece.py"), "field",
                           os.path.join(build, "pieces", "field.wasm"), "--native", os.path.join(build, "Release", "field.dll"),
                           "--assets", os.path.join(HERE, "..", "assets"), "--port", port, *how]).returncode


def tile(col, row):
    return "click:%d,%d" % (24 + 56 * col + 28, 60 + 56 * row + 28)


# Its words stand on what it keeps, whatever the wave does to it meanwhile.
failed = tried("--says", "Stars 0", "--says", "Foes: The Horde (F)", "--says", "Start a run on The Realm (Enter)",
               "--do=click:Start a run on The bend", "--do=press:1", "--do=" + tile(8, 3), "--do=press:U", "--do=press:Space",
               "--then", "Wave 1 of 15, The Horde", "--then", "Keep 100", "--then", "(1 of 4 upgrades)", "--then", "(U) Marksman: 55")
failed |= tried("--held", os.path.join(HERE, "old", "field.held"),
                "--says", "Wave 5 of 15, The Order", "--says", "1 Archer: 43", "--says", "Z Heal", "--says", "Buildings (B)",
                "--then", "of 15, The Order", "--then", "1 Archer: 43", "--then", "Z Heal")
sys.exit(1 if failed else 0)
