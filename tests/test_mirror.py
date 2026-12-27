"""Exercise the visible no-activate mirror using only messages to this test's own HWND."""
import ctypes as C
from ctypes import wintypes as W
import base64,json,os,subprocess,sys,tempfile,time
from pathlib import Path
u=C.windll.user32
u.SetThreadDpiAwarenessContext(C.c_void_p(-4))
u.GetForegroundWindow.restype=W.HWND
u.PostMessageW.argtypes=[W.HWND,W.UINT,W.WPARAM,W.LPARAM]
u.GetClientRect.argtypes=[W.HWND,C.POINTER(W.RECT)]
u.GetDpiForWindow.argtypes=[W.HWND]
exe=Path(sys.argv[1]).resolve()
seq=0
def call(tool,fail=False,**args):
    global seq
    seq+=1
    req=dict(id=seq,method='tools/call',params=dict(name=tool,arguments=dict(args,agent_id='main')))
    server.stdin.write(json.dumps(req)+'\n');server.stdin.flush()
    reply=json.loads(server.stdout.readline())
    r=reply['result']
    assert bool(r.get('isError'))==fail,(tool,r)
    if tool=='screenshot':
        return base64.b64decode(next(p['data'] for p in r['content'] if p['type']=='image'))
    return json.loads(r['content'][0]['text'])
def wait(test):
    for _ in range(110):
        s=call('mirror_status')
        if test(s):return s
        time.sleep(.05)
    raise AssertionError(s)
def click(h,x,y):
    for m in (0x201,0x202):assert u.PostMessageW(h,m,int(m==0x201),(round(y)<<16)+round(x))
def run():
    fg=u.GetForegroundWindow()
    call('create_desktop')
    app=sys.argv[2] if len(sys.argv)>2 else 'fixture'
    pid=call('desktop_launch',app=app,confirm=True,demo=app!='fixture')['pid']
    for _ in range(90):
        time.sleep(.1)
        candidates=[w for w in call('windows') if w['pid']==pid and not w['owner'] and w['enabled']]
        if candidates and (app=='fixture' or 'MCC' in candidates[0]['title']):break
    w=candidates[0]
    assert app=='fixture' or 'MCC' in w['title']
    print('Private',pid,w['title'],flush=True)
    call('bind',hwnd=w['hwnd'],pid=pid,mirror='window',task='MCC mirror self-test',background_policy='strict')
    s=wait(lambda a:a['frame_available'] and a['draws']>0)
    print('Ready',s,flush=True)
    h=s['window']
    assert u.GetForegroundWindow()!=h
    r=W.RECT()
    assert u.GetClientRect(h,C.byref(r))
    dpi=u.GetDpiForWindow(h)/96
    bar=round(46*dpi)
    def takeover():click(h,r.right-50*dpi,bar/2)
    def at(x,y):
        k=min(1.0,r.right/w['width'],(r.bottom-bar)/w['height'])
        click(h,(r.right-w['width']*k)/2+x*k,bar+(r.bottom-bar-w['height']*k)/2+y*k)
    if app!='fixture' and os.environ.get('MCC_TEST_ZOOM'):
        width,height=w['width'],w['height']
        print('Native',width,height,'image area',r.right,r.bottom-bar)
        assert (r.right,r.bottom-bar)==(width,height)
        for pct in (75,50,100):
            right=229 if r.right>=525*dpi else 155
            click(h,r.right-(right+30)*dpi,bar/2)
            time.sleep(.3)
            u.GetClientRect(h,C.byref(r))
            print('Zoom',pct,r.right,r.bottom-bar)
            assert abs(r.right-width*pct/100)<=1 and abs(r.bottom-bar-height*pct/100)<=1
    if app!='fixture':
        controls=call('find_element',name='Test '+app.title(),max_nodes=240)
        node=controls['matches'][0]
        x,y,width,height=node['rect'];x+=width/2;y+=height/2
    else:x,y=80,65
    at(x,y);time.sleep(.15);assert not call('mirror_status')['forwarded']
    takeover()
    wait(lambda a:a['manual_ready'])
    assert call('status')['paused']
    assert 'takeover' in str(call('pointer',True,x=60,y=70,action='click')).lower()
    call('resume',True)
    at(x,y)
    if app!='fixture':
        time.sleep(.75)
        state=call('status')
        print('Input state',state['foreground'],state['manual_pause'],state['input']['foreground_alert'],call('mirror_status'),flush=True)
        if not state['paused']:print('Result titles', [v['title'][:40] for v in call('windows') if v['pid']==pid])
    result=wait(lambda a:a['forwarded']>=2)
    print('Takeover',result,flush=True)
    takeover()
    wait(lambda a:not a['takeover'])
    call('pointer',True,x=40,y=130,action='click')
    assert not call('status')['paused']
    if app!='fixture':
        time.sleep(.4)
        title=next(v['title'] for v in call('windows') if v['hwnd']==w['hwnd'])
        print('After manual input',title)
        assert 'MCC '+app.title()+' 1' in title
        if os.environ.get('MCC_TEST_FRAME'):
            # Only the disposable local counter page belonging to this job.
            png=call('screenshot',backend='print',redact_passwords=True)
            assert len(png)>8000, 'Suspiciously small demo frame'
            Path(os.environ['MCC_TEST_FRAME'],app+'-counter.png').write_bytes(png)
    call('set_mirror',mode='pip',slot=1,click_through=True)
    time.sleep(.4)
    assert call('mirror_status')['mode']=='pip'
    call('set_mirror',mode='hidden')
    wait(lambda a:not a['frame_available'])
    assert u.GetForegroundWindow()!=h
    print('Foreground stable',u.GetForegroundWindow()==fg)
    call('bind',hwnd=0,pid=0)
    close=call('close_desktop',confirm=True)
    if not close['profile_cleanup_ok']:
        left=list(Path(tmp).rglob('*'))
        print('Max path',max(map(lambda x:len(str(x)),left)));print('Guest cleanup info',len(left),[str(x.relative_to(tmp)) for x in left[:8]],[(x.name,x.lstat().st_file_attributes) for x in left if x.lstat().st_file_attributes&1025][:8])
        raise AssertionError(close)
    assert not u.IsWindow(h)
    print('PASS native mirror, guarded takeover, return, PiP, hidden and cleanup')
with tempfile.TemporaryDirectory() as tmp:
    server=subprocess.Popen([exe],env=dict(os.environ,MCC_HOME=tmp),stdin=subprocess.PIPE,stdout=subprocess.PIPE,encoding='utf-8')
    try:run()
    finally:
        server.stdin.close()
        assert server.wait(timeout=10)==0
