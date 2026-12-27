"""A real private desktop. No hooks, foreground input, browser login or user files."""
import ctypes as C, json, os, pathlib, subprocess, sys, tempfile, time
u=C.windll.user32
exe=pathlib.Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as tmp:
    server=subprocess.Popen([exe],env=dict(os.environ,MCC_HOME=tmp),stdin=subprocess.PIPE,stdout=subprocess.PIPE,encoding='utf-8')
    seq=0
    def call(tool,agent='main',**args):
        global seq
        seq+=1
        m={'jsonrpc':'2.0','id':seq,'method':'tools/call','params':{'name':tool,'arguments':dict(args,agent_id=agent)}}
        server.stdin.write(json.dumps(m)+'\n');server.stdin.flush()
        reply=json.loads(server.stdout.readline())
        assert 'result' in reply,reply
        r=reply['result']
        if agent=='main':print(tool,r['content'][0].get('text','image')[:350],flush=True)
        assert not r.get('isError'),r
        if r['content'][0]['type']=='text':return json.loads(r['content'][0]['text'])
        return r['content'][0]['data']
    try:
        fg=u.GetForegroundWindow()
        space=call('create_desktop')
        pid=call('desktop_launch',app='fixture',confirm=True)['pid']
        time.sleep(.4)
        w=next(w for w in call('windows') if w['pid']==pid)
        assert not any(x['pid']==pid for x in call('windows','outside'))
        call('bind',pid=pid,hwnd=w['hwnd'])
        call('status')
        call('screenshot',backend='print')
        call('watch_window',interval_ms=120,elements=True)
        call('smart_action',intent='fill',selector={'automation_id':'101'},value='MCC private test',expected_value='',request_id='fill')
        time.sleep(.4)
        changes=call('get_changes')
        assert changes['events']
        call('stop_watch')
        data=call('get_ui_tree',include_text=True)
        assert call('get_text',state_id=data['state_id'],element_id=1)['text']=='MCC private test'
        area=dict(x=5,y=5,width=90,height=38)
        call('visual_state',mode='learn',label='header',region=area,backend='print',confirm=True)
        assert call('visual_state',mode='classify',region=area,backend='print')['matched']
        assert call('visual_state',mode='progress',rgb='ffffff',region=area,backend='print')['fraction']>=0
        steps=[dict(action='set_value',selector=dict(automation_id='101'),expected_value='$'+'{before}',value='$'+'{after}')]
        call('save_workflow',name='fill',steps=steps,confirm=True)
        assert call('run_workflow',name='fill',request_id='view',preview=True)['steps']==steps
        out=call('run_workflow',name='fill',request_id='run',confirm=True,parameters=dict(before='MCC private test',after='done'))
        assert call('get_operation_status',operation_id=out['operation_id'])['completed']==1
        call('delete_workflow',name='fill',confirm=True)
        # Interrupt a non-mutating, guarded delay. Recovery must recheck the target.
        guard=dict(condition='title_contains',contains='MCC private',timeout_ms=500)
        call('save_workflow',name='recover',steps=[dict(action='delay',duration_ms=1400,require=guard)],confirm=True)
        def submit(tool,**args):
            global seq
            seq+=1
            server.stdin.write(json.dumps(dict(id=seq,method='tools/call',params=dict(name=tool,arguments=dict(args,agent_id='main'))))+'\n')
            server.stdin.flush()
        submit('run_workflow',name='recover',request_id='delayed',confirm=True)
        for attempt in range(100):
            time.sleep(.01)
            entry=json.loads((pathlib.Path(tmp)/'operations.json').read_text())[-1]
            if entry.get('step')==0 and entry['status']=='running':break
        assert entry['tool']=='run_workflow' and entry['status']=='running'
        time.sleep(.12)
        submit('cancel_task',operation_id=entry['id'])
        assert json.loads(server.stdout.readline())['result']['isError']
        receipt=json.loads(json.loads(server.stdout.readline())['result']['content'][0]['text'])
        assert receipt['status']=='paused',receipt
        assert call('resume_task',operation_id=entry['id'],name='recover',request_id='resumed',confirm=True)['completed']==1
        call('delete_workflow',name='recover',confirm=True)
        call('pointer',x=55,y=130,action='click')
        assert u.GetForegroundWindow()!=w['hwnd']
        print('FG unchanged:',fg==u.GetForegroundWindow())
        assert 'MCC private test' not in (pathlib.Path(tmp)/'operations.json').read_text()
        call('bind',hwnd=0,pid=0)
        call('close_desktop',confirm=True)
    finally:
        server.stdin.close()
        code=server.wait(timeout=10);assert code==0,hex(code)
