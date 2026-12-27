"""Controlled benchmark. Run a pair with one unique agent per app, same fresh --out.
Only creates disposable guest windows. No input injection into the user desktop.
"""
import argparse
import ctypes as C
from ctypes import wintypes as W
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import secrets
import subprocess
import threading
import time
from statistics import median

ROOT = Path(__file__).resolve().parents[1]
now = time.perf_counter
u, g = C.windll.user32, C.windll.gdi32
u.SetThreadDpiAwarenessContext(C.c_void_p(-4))
u.GetForegroundWindow.restype = W.HWND
u.GetClientRect.argtypes = [W.HWND, C.POINTER(W.RECT)]
u.PostMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
u.GetWindowThreadProcessId.argtypes = [W.HWND, C.POINTER(W.DWORD)]
u.PrintWindow.argtypes = [W.HWND, W.HDC, W.UINT]
g.CreateCompatibleDC.restype = W.HDC
g.CreateCompatibleBitmap.restype = W.HBITMAP
g.SelectObject.restype = W.HANDLE
g.GetPixel.restype = W.DWORD
for fn, types in [(g.CreateCompatibleDC,[W.HDC]), (g.CreateCompatibleBitmap,[W.HDC,C.c_int,C.c_int]),
                  (g.SelectObject,[W.HDC,W.HANDLE]), (g.GetPixel,[W.HDC,C.c_int,C.c_int]),
                  (g.DeleteObject,[W.HANDLE]), (g.DeleteDC,[W.HDC])]:
    fn.argtypes = types
u.GetDC.restype = W.HDC
u.ReleaseDC.argtypes = [W.HWND,W.HDC]

PAGE = '''<!doctype html><meta charset="utf-8"><title>MCC APPNAME 0</title>
<style>
body{margin:0;background:#101316;color:white;font:16px "Segoe UI","Microsoft YaHei UI",sans-serif;display:grid;place-items:center;height:100vh}
main{width:min(78vw,620px)}small{letter-spacing:3px;color:ACCENT;font-weight:600}
h1{font-size:40px;font-weight:550;letter-spacing:-1px;margin:12px 0 24px}
article{border:1px solid #ffffff20;background:#1c2025;border-radius:22px;padding:24px 30px;position:relative}
b{font:500 80px/1.2 "Segoe UI"}p{color:#afb9c7;margin:8px 0}canvas{position:absolute;right:6%;top:8%;width:150px;height:150px}
button{width:100%;margin-top:25px;background:#417cf2;border:0;color:white;border-radius:15px;padding:16px;font:600 18px "Segoe UI"}
</style><main><small>MULTICODEXCURSOR &nbsp; / &nbsp; LIVE</small><h1>APPNAME · 镜像性能测试</h1>
<article><b>0</b><p>已确认点击</p><canvas width="300" height="300"></canvas></article>
<button>Test APPNAME</button></main>
<script>
const ctx=document.querySelector('canvas').getContext('2d')
let n=0
function paint(t){
 ctx.clearRect(0,0,300,300)
 for(let j=0;j<42;j++){
 let a=(t*.003+j*.1496), x=150+115*Math.cos(a),y=150+115*Math.sin(a)
 ctx.beginPath();ctx.arc(x,y,3+j/6,0,Math.PI*2);ctx.fillStyle='ACCENT';ctx.globalAlpha=.12+.88*j/42;ctx.fill()
 }
 ctx.globalAlpha=1;ctx.fillStyle='ACCENT';ctx.font='600 38px Segoe UI';ctx.textAlign='center';ctx.fillText((t/1000).toFixed(2),150,164)
 requestAnimationFrame(paint)
}
requestAnimationFrame(paint)
document.querySelector('button').onclick=e=>{
 n++; document.title='MCC APPNAME '+n;document.querySelector('b').textContent=n
 e.currentTarget.style.background=n%2?'#df6333':'#417cf2'
 fetch('/TOKEN/'+n,{method:'POST',cache:'no-store'})
}
</script>'''


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


class MirrorProbe:
    """Read the color marker from the test mirror only, without desktop screenshots."""
    def __init__(self, hwnd, pid):
        self.h = hwnd
        self.pid = pid
        self.r = W.RECT()
        self.validate(initial=True)
        desktop = u.GetDC(None)
        self.dc = g.CreateCompatibleDC(desktop)
        self.bmp = g.CreateCompatibleBitmap(desktop, self.r.right, self.r.bottom)
        u.ReleaseDC(None, desktop)
        self.old = g.SelectObject(self.dc, self.bmp)
        self.dpi = u.GetDpiForWindow(hwnd) / 96

    def validate(self, initial=False):
        r, owner = W.RECT(), W.DWORD()
        u.GetWindowThreadProcessId(self.h, C.byref(owner))
        require(owner.value == self.pid and u.GetClientRect(self.h,C.byref(r))
                and not u.IsIconic(self.h), 'Mirror changed or minimized')
        if initial:
            self.r = r
        require(self.r.right == r.right and self.r.bottom == r.bottom, 'Mirror resized')

    def click(self, x, y):
        self.validate()
        t = now()
        for msg in (0x201, 0x202):
            require(u.PostMessageW(self.h, msg, int(msg == 0x201), (round(y)<<16)+round(x)), 'Post failed')
        return t

    def toggle(self):
        return self.click(self.r.right-50*self.dpi,23*self.dpi)

    def marker(self, x, y):
        self.validate()
        require(u.PrintWindow(self.h,self.dc,3), 'No mirror image')
        rgb = g.GetPixel(self.dc,round(x),round(y))
        self.pixel=rgb & 0xffffff
        return ((rgb & 255) - ((rgb >> 16) & 255))

    def close(self):
        g.SelectObject(self.dc,self.old)
        g.DeleteObject(self.bmp)
        g.DeleteDC(self.dc)


def run(opt):
    name = opt.app.title()
    token = secrets.token_hex(16)
    slot = int(opt.app=='edge')
    accent = ['#7daeff','#51ddc0'][slot]
    page = PAGE.replace('APPNAME',name).replace('ACCENT',accent).replace('TOKEN',token).encode()
    if opt.privacy_test:
        # Public test marker only. The input contains no secret.
        page=page.replace(b'fetch(\'/'+token.encode(),b'''if(n===1){
            let r=e.currentTarget.getBoundingClientRect()
            let input=document.createElement('input')
            input.type='password';input.id='private';input.value='demo'
            input.style.cssText='position:fixed;background:#ee6633;border:0;height:48px;width:100px;left:'+(r.left+r.width*.8-50)+'px;top:'+(r.top+r.height/2-24)+'px'
            document.body.append(input)
        }else if(n===2){document.getElementById('private').remove()}
        fetch(\''''+token.encode())
    received = {}

    class Site(BaseHTTPRequestHandler):
        def log_message(self,*args):
            pass

        def do_GET(self):
            if self.path != '/'+token:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header('Content-Type','text/html; charset=utf-8')
            self.send_header('Cache-Control','no-store')
            self.send_header('Content-Length',str(len(page)))
            self.end_headers()
            self.wfile.write(page)

        def do_POST(self):
            if re.fullmatch('/'+token+r'/\d+',self.path):
                received.setdefault(int(self.path.rsplit('/',1)[1]),now())
            self.send_response(204)
            self.end_headers()

    server = ThreadingHTTPServer(('127.0.0.1',0),Site)
    threading.Thread(target=server.serve_forever,daemon=True).start()
    url = 'http://127.0.0.1:%d/%s' % (server.server_port,token)
    proc = subprocess.Popen([opt.exe.resolve()],stdin=subprocess.PIPE,stdout=subprocess.PIPE,
                            encoding='utf8',creationflags=subprocess.CREATE_NO_WINDOW,
                            env=dict(os.environ,MCC_NO_PANEL='1'))
    created = bound = ours = False
    probe = None
    seq = 0
    events = set()
    finished = threading.Event()
    stats = dict(agent=opt.agent_id,app=name,ready_ms=[],page_ms=[],visible_ms=[],back_ms=[])
    def call(tool,**kw):
        nonlocal seq
        seq += 1
        req = dict(jsonrpc='2.0',id=seq,method='tools/call',
                   params=dict(name=tool,arguments=dict(kw,agent_id=opt.agent_id)))
        proc.stdin.write(json.dumps(req)+'\n')
        proc.stdin.flush()
        result = json.loads(proc.stdout.readline())['result']
        require(not result.get('isError'), (tool, str(result)[:450]))
        return json.loads(result['content'][0]['text'])

    def until(fn, limit=6, interval=.008):
        end = now()+limit
        while now()<end:
            val = fn()
            if val:
                return val
            time.sleep(interval)
        raise RuntimeError('Timed out waiting for '+fn.__name__+' '+repr(stats))

    def status():
        return call('mirror_status')

    def monitor():
        while not finished.wait(.025):
            owner = W.DWORD()
            u.GetWindowThreadProcessId(u.GetForegroundWindow(),C.byref(owner))
            if owner.value in (proc.pid,pid):
                events.add('browser' if owner.value==pid else 'mirror')

    def sample(key,t):
        stats[key].append(round((now()-t)*1000,2))

    def title_is(n):
        return any(w['hwnd']==hwnd and w['pid']==pid and re.match('MCC '+name+' '+str(n)+r'\b',w['title'])
                   for w in call('windows'))

    def barrier(label):
        if opt.solo:
            return
        f = opt.out/(opt.app+'.'+label)
        f.write_text(str(time.time()),encoding='ascii')
        other = opt.out/(('chrome' if slot else 'edge')+'.'+label)
        def other_ready():
            if other.exists() and other.stat().st_size:
                return True
            require(not other.with_suffix('.json').exists(),'Paired agent finished early')
            require(not events,'User intervention while waiting for peer')
            return False
        until(other_ready,85,.1)
        start = max(float(p.read_text()) for p in (f,other))+.6
        time.sleep(max(0,start-time.time()))

    try:
        stats['desktop'] = call('create_desktop')['desktop']
        created = True
        state = call('status')
        stats['version'] = state['version']
        require(not state['bound'] and state['agent_id']==opt.agent_id, 'Unexpected agent')
        start = call('desktop_launch',app=opt.app,confirm=True,url=url)
        pid = start['pid']
        require(start['guest_requested'] and start['sync_disabled_requested'],'Not a guest')
        threading.Thread(target=monitor,daemon=True).start()
        def loaded():
            return next((w for w in call('windows') if w['pid']==pid and not w['owner'] and
                         w['enabled'] and w['title'].startswith('MCC '+name+' 0')),None)
        w = until(loaded,18,.14)
        hwnd = w['hwnd']
        stats['size'] = [w['width'],w['height']]
        call('bind',pid=pid,hwnd=hwnd,background_policy='strict',mirror='window',task=name+' · 镜像测试',
             mirror_backend=opt.backend,slot=slot,color=accent[1:],tray=False)
        bound = True
        call('probe_capabilities',max_nodes=200)
        until(lambda:status()['frame_available'] and status()['draws'],12,.1)
        m = status()
        probe = MirrorProbe(m['window'],proc.pid)
        tree = call('find_element',name='Test '+name,max_nodes=240)
        require(len(tree['matches'])==1,'Button not unique')
        node = tree['matches'][0]
        x,y,bw,bh = node['rect']
        bar = round(46*probe.dpi)
        stats['mirror_image_area'] = [probe.r.right,probe.r.bottom-bar]
        print('PIXELS',stats['size'],stats['mirror_image_area'],flush=True)
        k = min(10.0 if stats['version']=='2.0.0-mirror.1' else 1.0, probe.r.right/w['width'],(probe.r.bottom-bar)/w['height'])
        xx = (probe.r.right-w['width']*k)/2+(x+bw*.3)*k
        yy = bar+(probe.r.bottom-bar-w['height']*k)/2+(y+bh/2)*k
        require(probe.marker(xx,yy)<-60,'Unexpected initial color')
        print('READY',opt.agent_id,stats['desktop'],stats['version'],m['backend'],flush=True)
        barrier('start')
        first = status()
        t = now()
        step = 0
        while now()-t < opt.seconds:
            require(not status()['takeover'] and not events,'User intervention')
            call('pointer',action='preview',x=int(x+bw*(.18+.64*(step%2))),y=int(y+bh/2-75))
            step+=1
            time.sleep(.44)
        end = status()
        elapsed = now()-t
        stats['active_seconds']=round(elapsed,2)
        stats['frames']=end['frames']-first['frames']
        stats['capture_fps']=round(stats['frames']/elapsed,2)
        for key in ('distinct_frames','video_draws','cursor_draws','draws'):
            if key in end:
                stats[key]=end[key]-first[key]
        print('ACTIVE',stats['capture_fps'],end,flush=True)
        barrier('click')
        for n in range(1,opt.rounds+1):
            require(not events and not status()['takeover'] and not call('status')['paused'] and title_is(n-1),'User change')
            t = probe.toggle()
            ours = True
            until(lambda: status()['manual_ready'])
            sample('ready_ms',t)
            require(not events and call('status')['paused'] and status()['manual_ready'],'Missing guard')
            t = probe.click(xx,yy)
            until(lambda:n in received,5,.003)
            stats['page_ms'].append(round((received[n]-t)*1000,2))
            until(lambda:probe.marker(xx,yy)*(1 if n%2 else -1)>60,5,.008)
            sample('visible_ms',t)
            if opt.privacy_test and n in (1,2):
                def privacy():
                    shade=probe.marker(xx+.5*bw*k,yy)
                    return probe.pixel==0 if n==1 else shade < -60
                until(privacy,4,.08)
                print('PASS password mask', 'present' if n==1 else 'removed',flush=True)
            require(not events and status()['manual_ready'],'Manual intervention')
            t=probe.toggle()
            until(lambda:not status()['takeover'])
            ours=False
            sample('back_ms',t)
            after = call('status')
            require(not after['paused'],('Paused after handback',after,status()))
            until(lambda: title_is(n),2,.04)
            print('CLICK',n,*(stats[j][-1] for j in ('ready_ms','page_ms','visible_ms','back_ms')),flush=True)
            time.sleep(.3 + (n%3)*.047)
        if opt.hold:
            barrier('hold')
            require(not events and not status()['takeover'] and title_is(opt.rounds),'User change before hold')
            probe.toggle()
            ours = True
            until(lambda: status()['manual_ready'])
            initial = status()
            t = now()
            time.sleep(opt.hold)
            final = status()
            dt = now()-t
            require(not events and final['manual_ready'],'Hold interrupted')
            stats['manual_fps'] = round((final['frames']-initial['frames'])/dt,2)
            stats['manual_interval'] = final.get('interval_ms')
            print('MANUAL FPS',stats['manual_fps'],flush=True)
            probe.toggle()
            until(lambda:not status()['takeover'])
            ours = False
            call('status')
        stats['last']=status()
        require(len(received)==opt.rounds and not events,'Unexpected extra clicks or activations')
        stats['medians']={k:round(median(v),2) for k,v in stats.items() if k.endswith('_ms')}
        stats['complete']=True
    finally:
        try:
            if bound:
                if ours and not events and status()['manual_ready']:
                    probe.toggle()
                while status()['takeover']:
                    time.sleep(.3)
                call('status')
                require(call('bind',hwnd=0,pid=0)=='unbound','Unbind')
                require(not call('status')['bound'],'Still bound')
            if created:
                stats['close']=call('close_desktop',confirm=True)
                require(stats['close']['profile_cleanup_ok'],'Guest residue')
        finally:
            finished.set()
            if probe:
                probe.close()
            proc.stdin.close()
            proc.wait(timeout=12)
            server.shutdown()
            server.server_close()
            stats['activations']=sorted(events)
            (opt.out/(opt.app+'.json')).write_text(json.dumps(stats,indent=2),encoding='utf8')
    print('PASS',opt.app,stats['medians'],stats['activations'],flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe',type=Path,default=ROOT/'bin/MultiCodexCursor.exe')
    parser.add_argument('--app',choices=['chrome','edge'],required=True)
    parser.add_argument('--agent-id',required=True)
    parser.add_argument('--out',type=Path,required=True)
    parser.add_argument('--seconds',type=float,default=8)
    parser.add_argument('--rounds',type=int,default=7)
    parser.add_argument('--backend',choices=['auto','print'],default='auto')
    parser.add_argument('--hold',type=float,default=0)
    parser.add_argument('--privacy-test',action='store_true')
    parser.add_argument('--solo',action='store_true')
    opts=parser.parse_args()
    opts.out.mkdir(parents=True,exist_ok=True)
    require(not (opts.out/(opts.app+'.start')).exists(),'Use a fresh output directory')
    run(opts)
