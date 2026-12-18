#!/usr/bin/env python3
"""drive.py -- connect to the Haiku remote app_server screen (port 10900),
optionally inject a scripted sequence of input events, capture the framebuffer
to a PNG. Reuses rdcapture.py's protocol + framebuffer so the capture is the
same measuring instrument the project already trusts.

Event script: a text file, one step per line, '#'-comments allowed:
    sleep <sec>
    move  <x> <y>
    click <x> <y> [button=1] [clicks=1]
    rclick <x> <y>            # right button (button=2)
    key   <name-or-char>      # a single printable char, or a named special key
    chord <mods> <char>       # mods: comma/plus list of SHIFT,COMMAND; e.g. COMMAND+SHIFT
    type  <text...>           # type a run of characters
    wheel <dx> <dy>
Named special keys for 'key': enter esc tab up down left right space bksp
Steps are scheduled back-to-back with small gaps; 'sleep' inserts extra time.
The framebuffer is captured continuously; the PNG is the state at the end.
"""
import sys, os, time, struct, argparse
sys.path.insert(0, "/boot/home")
import rdcapture as R

# (bytes, raw, keycode) triples for Haiku special keys.
B_ENTER = 0x0a; KEY_ENTER = 0x47
B_ESCAPE = 0x1b; KEY_ESCAPE = 0x01
B_TAB = 0x09; KEY_TAB = 0x26
B_UP = 0x1e; KEY_UP = 0x57
B_DOWN = 0x1f; KEY_DOWN = 0x62
B_LEFT = 0x1c; KEY_LEFT = 0x61
B_RIGHT = 0x1d; KEY_RIGHT = 0x63
B_SPACE = 0x20; KEY_SPACE = 0x5e
B_BKSP = 0x08; KEY_BKSP = 0x1e

SPECIAL = {
    "enter": (bytes([B_ENTER]), B_ENTER, KEY_ENTER),
    "esc":   (bytes([B_ESCAPE]), B_ESCAPE, KEY_ESCAPE),
    "tab":   (b"\t", B_TAB, KEY_TAB),
    "up":    (bytes([B_UP]), B_UP, KEY_UP),
    "down":  (bytes([B_DOWN]), B_DOWN, KEY_DOWN),
    "left":  (bytes([B_LEFT]), B_LEFT, KEY_LEFT),
    "right": (bytes([B_RIGHT]), B_RIGHT, KEY_RIGHT),
    "space": (b" ", B_SPACE, KEY_SPACE),
    "bksp":  (bytes([B_BKSP]), B_BKSP, KEY_BKSP),
}

def _keydown(tok):
    if tok in SPECIAL:
        b, raw, kc = SPECIAL[tok]
        return R.f_key(True, b, raw, kc), R.f_key(False, b, raw, kc)
    ch = tok
    return R.f_key(True, ch, ord(ch)), R.f_key(False, ch, ord(ch))

def build_steps(path):
    steps = []
    snaps = []   # (t, png_path) in-session snapshots
    t = 0.6  # let the first frame arrive
    GAP = 0.25
    if not path or not os.path.exists(path):
        return steps, snaps, t
    for raw in open(path):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        op = parts[0]
        if op == "sleep":
            t += float(parts[1]); continue
        if op == "snap":
            snaps.append((t, parts[1])); continue
        if op == "move":
            x, y = float(parts[1]), float(parts[2])
            steps.append((t, R.f_move(x, y))); t += GAP
        elif op in ("click", "rclick"):
            x, y = float(parts[1]), float(parts[2])
            btn = 2 if op == "rclick" else (int(parts[3]) if len(parts) > 3 else 1)
            clicks = int(parts[4]) if len(parts) > 4 else 1
            steps.append((t, R.f_move(x, y))); t += 0.12
            steps.append((t, R.f_down(x, y, btn, clicks))); t += 0.08
            steps.append((t, R.f_up(x, y, 0))); t += GAP
        elif op == "key":
            dn, up = _keydown(parts[1])
            steps.append((t, dn)); t += 0.06
            steps.append((t, up)); t += GAP
        elif op == "chord":
            mods = 0
            for m in parts[1].replace("+", ",").split(","):
                if m:
                    mods |= getattr(R, "B_%s_KEY" % m.upper(), 0)
                    mods |= getattr(R, "B_LEFT_%s_KEY" % m.upper(), 0)
            tok = parts[2]
            steps.append((t, R.f_modifiers(mods))); t += 0.06
            dn, up = _keydown(tok)
            steps.append((t, dn)); t += 0.06
            steps.append((t, up)); t += 0.06
            steps.append((t, R.f_modifiers(0))); t += GAP
        elif op == "type":
            for ch in " ".join(parts[1:]):
                steps.append((t, R.f_key(True, ch, ord(ch)))); t += 0.04
                steps.append((t, R.f_key(False, ch, ord(ch)))); t += 0.04
            t += GAP
        elif op == "wheel":
            steps.append((t, R.f_wheel(float(parts[1]), float(parts[2])))); t += GAP
    return steps, snaps, t

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--png", required=True)
    ap.add_argument("--script", default=None)
    ap.add_argument("--seconds", type=float, default=0.0,
                    help="total capture seconds; default = script end + 2.5")
    ap.add_argument("--width", type=int, default=1200)
    ap.add_argument("--height", type=int, default=760)
    ap.add_argument("--port", type=int, default=10900)
    args = ap.parse_args()

    steps, snaps, tend = build_steps(args.script)
    snaps = sorted(snaps)
    seconds = args.seconds if args.seconds > 0 else (tend + 2.5)

    cookie = open("/boot/system/settings/remote_desktop/session_cookie.%d" % args.port).read().strip()
    glyphs = None
    try:
        fonts = R.FontSet().scan()
        glyphs = R.GlyphRasteriser(fonts)
    except Exception as e:
        sys.stderr.write("glyph rasteriser unavailable: %s\n" % e)

    cap = R.Capture(args.width, args.height, glyphs=glyphs, clip=True)
    deadline = time.monotonic() + seconds
    conn = R.Connection("127.0.0.1", args.port, deadline, connect_timeout=5.0,
                        capabilities=0, cookie=cookie)
    conn.send(R.frame(R.RP_INIT_CONNECTION))
    driver = R.WorkloadDriver(conn, steps) if steps else None
    t0 = time.monotonic()
    if driver:
        driver.start()
    snap_i = 0
    snap_done = []
    stop = "deadline"
    while time.monotonic() < deadline:
        item = conn.next_message()
        if item is None:
            break
        code, payload = item
        cap.handle(code, payload)
        if cap.outbox:
            pending = cap.outbox; cap.outbox = []
            conn.send(b"".join(R.frame(c, pl) for c, pl in pending))
        now = time.monotonic() - t0
        while snap_i < len(snaps) and now >= snaps[snap_i][0]:
            spath = snaps[snap_i][1]
            R.write_png(spath, cap.width, cap.height, bytes(cap.fb.buf))
            snap_done.append(spath)
            snap_i += 1
        if code == R.RP_CLOSE_CONNECTION:
            stop = "server_closed"; break
    # flush any remaining snapshots (deadline reached before their time)
    while snap_i < len(snaps):
        spath = snaps[snap_i][1]
        R.write_png(spath, cap.width, cap.height, bytes(cap.fb.buf))
        snap_done.append(spath); snap_i += 1
    conn.close()
    R.write_png(args.png, cap.width, cap.height, bytes(cap.fb.buf))
    print("wrote %s stop=%s steps=%d snaps=%d%s" %
          (args.png, stop, driver.sent if driver else 0, len(snap_done),
           " SENDFAIL" if (driver and driver.failed) else ""))

if __name__ == "__main__":
    sys.exit(main())
