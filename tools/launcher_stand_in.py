#!/usr/bin/env python3
"""Stands in for RecompLauncher's side of the Recomp Achievements channel.

Starts the game with RL_SESSION set to a socket this script listens on, as the launcher does, and
prints every line the game sends: hello, each achievement event (with its title from
achievements/sb2020.json) and the saved games it restores. After hello it answers "quiet" (the
launcher shows the toast, so the game's own pop-up stays away), unless --no-quiet. Linux only: on
Windows the launcher's end is a named pipe.

    tools/launcher_stand_in.py build/sb2020 --headless --disc GAME.chd --frames 30000
    tools/launcher_stand_in.py --no-quiet build/sb2020

The game's own output goes where this script's does. The exit code is the game's.
"""
import argparse
import json
import os
import socket
import subprocess
import sys
import tempfile
import threading
import time

LIST = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "achievements", "sb2020.json")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--no-quiet", action="store_true", help="don't answer hello with \"quiet\"")
    parser.add_argument("command", nargs=argparse.REMAINDER, help="the game and its arguments")
    args = parser.parse_args()
    if not args.command:
        parser.error("give the game to start")
    with open(LIST, encoding="utf-8") as f:
        titles = {a["event"]: a["title"] for a in json.load(f)["achievements"]}

    folder = tempfile.mkdtemp(prefix="launcher-stand-in-")
    path = os.path.join(folder, "rl.sock")
    server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    server.bind(path)
    server.listen(1)
    started = time.monotonic()

    def say(text):
        print("[launcher %7.2f s] %s" % (time.monotonic() - started, text), flush=True)

    def serve():
        connection, _ = server.accept()
        say("the game connected")
        with connection, connection.makefile("rwb") as channel:
            for raw in channel:
                text = raw.decode("utf-8", "replace").rstrip("\n")
                try:
                    message = json.loads(text)
                except ValueError:
                    say("NOT JSON: " + text)
                    continue
                kind = message.get("t")
                if kind == "event":
                    name = message.get("name")
                    say("%s   (%s)" % (text, titles.get(name, "NOT IN THE LIST")))
                else:
                    say(text)
                if kind == "hello" and not args.no_quiet:
                    channel.write(b'{"t":"quiet"}\n')
                    channel.flush()
                    say("answered: quiet")
        say("the game closed the channel")

    thread = threading.Thread(target=serve, daemon=True)
    thread.start()
    try:
        code = subprocess.run(args.command, env=dict(os.environ, RL_SESSION=path)).returncode
    finally:
        thread.join(2)
        server.close()
        try:
            os.unlink(path)
            os.rmdir(folder)
        except OSError:
            pass
    return code


if __name__ == "__main__":
    sys.exit(main())
