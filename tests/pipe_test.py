"""Runs hud over real pipes. A reply must arrive before stdin is closed,
because that is what a host depends on."""
import subprocess
import sys
import threading

TIMEOUT = 20

hud = subprocess.Popen([sys.argv[1], "--headless"], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
timer = threading.Timer(TIMEOUT, hud.kill)
timer.start()


def fail(message):
    hud.kill()
    sys.exit("pipe_test: " + message)


def ask(line, expect):
    hud.stdin.write(line + b"\n")
    hud.stdin.flush()
    reply = hud.stdout.readline().strip()
    if expect not in reply:
        fail("sent %r, expected %r in the reply, got %r" % (line, expect, reply))


ask(b'{"jsonrpc":"2.0","id":1,"method":"hud.initialize","params":{"protocol":1,"app":{"id":"t","name":"T"}}}',
    b'"result"')
ask(b'{"jsonrpc":"2.0","id":2,"method":"window.open","params":{"window":"main","title":"T","width":10,"height":10}}',
    b'"result"')

hud.stdin.close()
if hud.wait() != 0:
    fail("exit code %d, expected 0" % hud.returncode)
timer.cancel()
