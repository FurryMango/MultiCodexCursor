"""Run exactly one disposable local browser demo on a private MCC desktop.
No OS input injection. Start two copies with different --agent-id values for a pair.
"""
import argparse
import ctypes
import threading
import json
import re
import subprocess
import time
import uuid
from pathlib import Path


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--app', choices=['chrome', 'edge'], required=True)
    cli.add_argument('--agent-id', required=True)
    cli.add_argument('--exe', type=Path, default=Path(__file__).resolve().parents[1] / 'bin' / 'MultiCodexCursor.exe')
    cli.add_argument('--duration', type=int, default=90)
    opt = cli.parse_args()
    if not 6 <= opt.duration <= 1800 or not re.fullmatch('[a-zA-Z0-9_-]{1,32}', opt.agent_id):
        cli.error('Use a unique agent ID and 6 to 1800 seconds.')
    name = opt.app.title()
    slot = int(opt.app == 'edge')
    proc = subprocess.Popen([opt.exe.resolve()], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            encoding='utf-8', creationflags=subprocess.CREATE_NO_WINDOW)
    seq = 0

    def rpc(method, **params):
        nonlocal seq
        seq += 1
        proc.stdin.write(json.dumps(dict(jsonrpc='2.0', id=seq, method=method, params=params)) + '\n')
        proc.stdin.flush()
        reply = json.loads(proc.stdout.readline())
        if reply.get('id') != seq or 'error' in reply:
            raise RuntimeError(reply.get('error', 'unexpected reply'))
        return reply['result']

    def call(tool, **args):
        result = rpc('tools/call', name=tool, arguments=dict(args, agent_id=opt.agent_id))
        if result.get('isError'):
            raise RuntimeError((tool, result['content'][0]['text'][:580]))
        return json.loads(result['content'][0]['text'])

    def log(**data):
        print(json.dumps(dict(agent=opt.agent_id, **data)), flush=True)

    def counter():
        w = next(w for w in call('windows') if w['hwnd'] == hwnd and w['pid'] == pid and w['enabled'])
        match = re.match('^MCC ' + name + r' (\d+)\b', w['title'])
        if not match:
            raise RuntimeError('No longer on the test page')
        return int(match[1])

    def button():
        tree = call('find_element', name='Test ' + name, max_nodes=240)
        matches = [b for b in tree['matches'] if b['name'] == 'Test ' + name and b['enabled']]
        if len(matches) != 1:
            raise RuntimeError('Missing or ambiguous demo button')
        return tree['state_id'], matches[0]

    def wait_for_user():
        waiting = False
        while call('mirror_status')['takeover']:
            if not waiting:
                log(event='manual control, waiting for handback')
                waiting = True
            time.sleep(.45)
        return waiting

    # Sample only the demo and its own mirror. Never log other window identities.
    user32 = ctypes.windll.user32
    user32.GetForegroundWindow.restype = ctypes.c_void_p
    user32.GetWindowThreadProcessId.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_ulong)]
    stopped = threading.Event()
    activated = set()

    def monitor():
        while not stopped.wait(.06):
            owner = ctypes.c_ulong()
            window = user32.GetForegroundWindow()
            if window:
                user32.GetWindowThreadProcessId(window, ctypes.byref(owner))
                if owner.value == pid:
                    activated.add('browser')
                if owner.value == proc.pid:
                    activated.add('mirror')

    created = bound = False
    hits = 0
    try:
        version = rpc('initialize', protocolVersion='2025-03-26', capabilities={},
                      clientInfo={'name': 'mcc-demo', 'version': '1'})['serverInfo']['version']
        available = {t['name'] for t in rpc('tools/list')['tools']}
        if not {'mirror_status', 'set_mirror'}.issubset(available):
            raise RuntimeError('MCC server has no native mirrors')
        desktop = call('create_desktop')['desktop']
        created = True
        launch = call('desktop_launch', app=opt.app, confirm=True, demo=True)
        pid = launch['pid']
        threading.Thread(target=monitor, daemon=True).start()
        if not (launch['guest_requested'] and launch['sync_disabled_requested'] and launch['desktop'] == desktop):
            raise RuntimeError('Guest isolation unavailable')
        for _ in range(150):
            candidates = [w for w in call('windows') if w['pid'] == pid and not w['owner'] and w['enabled']
                          and w['title'].startswith('MCC ' + name + ' 0')]
            if len(candidates) == 1:
                break
            time.sleep(.1)
        else:
            raise RuntimeError('Demo did not load')
        w = candidates[0]
        hwnd = w['hwnd']
        call('bind', hwnd=hwnd, pid=pid, background_policy='strict', tray=False,
             task=name + ' · 实时镜像', color=['4285F4', '10A37F'][slot], mirror='window',
             slot=slot, mirror_backend='print')
        bound = True
        call('probe_capabilities', max_nodes=160)
        for _ in range(100):
            s = call('mirror_status')
            if s['frame_available'] and s['draws']:
                break
            time.sleep(.1)
        else:
            raise RuntimeError('Mirror unavailable')
        if call('status')['input']['foreground_alert']:
            raise RuntimeError('Strict foreground guard')
        log(event='ready', version=version, desktop=desktop, pid=pid, hwnd=hwnd, mirror=s,
            guest=launch['guest_requested'], sync_off=launch['sync_disabled_requested'])
        deadline = time.monotonic() + opt.duration
        step = 0
        while time.monotonic() < deadline:
            try:
                if wait_for_user():
                    step = 0
                state = call('status')
                if state['paused']:
                    time.sleep(.6)
                    continue
                if time.monotonic() >= deadline:
                    break
                before = counter()
                key, node = button()
                x, y, width, height = node['rect']
                cx, cy = int(x + width / 2), int(y + height / 2)
                points = [(cx, cy - 122), (cx + 122, cy - 110), (cx, cy), (cx, cy)]
                px, py = points[step % 4]
                call('pointer', action='preview', x=max(3, min(px, w['width'] - 3)),
                     y=max(3, min(py, w['height'] - 3)))
                if step % 4 == 3:
                    key, node = button()
                    result = call('invoke_element', action='invoke', element_id=node['element_id'],
                                  state_id=key, request_id=uuid.uuid4().hex,
                                  verify=dict(condition='title_contains', contains='MCC ' + name + ' ' + str(before + 1),
                                              timeout_ms=2300))
                    tx = result['transaction']
                    if not (tx['dispatched'] and tx['effect_verified']) or tx.get('foreground_changed') or counter() != before + 1:
                        raise RuntimeError(('Effect uncertain, stopping', tx))
                    hits += 1
                    s = call('mirror_status')
                    log(event='verified', count=before + 1, hits=hits, fps=s['fps'], frames=s['frames'],
                        backend=s['backend'], draw=s['draws'], rejected=s['rejected'], forwarded=s['forwarded'],
                        foreground_changed=tx.get('foreground_changed'), activated=sorted(activated))
                step += 1
                time.sleep(1.12)
            except RuntimeError as e:
                # Do not replay an action whose outcome is uncertain, even after a handback.
                if 'takeover' not in str(e).lower():
                    raise
                wait_for_user()
                if step % 4 == 3:
                    log(event='interrupted near an action, observing only')
                    while time.monotonic() < deadline:
                        time.sleep(.5)
                    break
                step = 0
        log(event='done', verified=hits, mirror=call('mirror_status'))
    finally:
        try:
            if bound:
                wait_for_user()
                call('status')
                released = call('bind', hwnd=0, pid=0)
                if released != 'unbound' or call('status')['bound']:
                    raise RuntimeError('Release failed')
                log(event='unbound')
            if created:
                close = call('close_desktop', confirm=True)
                log(event='close', result=close, activated=sorted(activated))
                if not close['closed'] or not close['profile_cleanup_ok']:
                    raise RuntimeError('Temporary guest cleanup incomplete')
        finally:
            stopped.set()
            proc.stdin.close()
            proc.wait(timeout=15)


if __name__ == '__main__':
    main()
