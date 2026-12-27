"""Native Messaging/pipe handshake using a fake browser, no extension installation."""
from pathlib import Path
import json,sys,struct,tempfile,subprocess,os,time
base=Path(sys.argv[1]).resolve().parent
with tempfile.TemporaryDirectory() as tmp:
    env=dict(os.environ,MCC_HOME=tmp)
    host=subprocess.Popen([base/'MCCPanel.exe','chrome-extension://test/'],env=env,stdin=subprocess.PIPE,stdout=subprocess.PIPE)
    mcp=subprocess.Popen([base/'MultiCodexCursor.exe'],env=env,stdin=subprocess.PIPE,stdout=subprocess.PIPE)
    def post(req):
        raw=json.dumps(req).encode()
        host.stdin.write(struct.pack('<I',len(raw))+raw);host.stdin.flush()
    def receive():
        n=struct.unpack('<I',host.stdout.read(4))[0]
        return json.loads(host.stdout.read(n))
    def submit(n,agent,**a):
        name='browser_action' if a else 'browser_tabs'
        req=dict(id=n,method='tools/call',params=dict(name=name,arguments=dict(a,agent_id=agent)))
        mcp.stdin.write(json.dumps(req).encode()+b'\n');mcp.stdin.flush()
    def result():
        r=json.loads(mcp.stdout.readline())['result']
        assert not r.get('isError'),r
        return json.loads(r['content'][0]['text'])
    try:
        post(dict(agent_id='main',origin='https://example.invalid'))
        tab=receive()['tab']
        submit(1,'other');assert not result()
        submit(2,'main');assert result()[0]['tab']==tab
        for i in range(3):
            submit(3+i,'main',tab=tab,action='read',selector='h1',request_id=str(i))
            assert receive()['selector']=='h1'
            post(dict(text='fixture'))
            assert result()['text']=='fixture'
            time.sleep(.05)
        print('PASS paired tab, wrong agent excluded, 3 piped reads')
    finally:
        host.stdin.close();mcp.stdin.close()
        assert host.wait(timeout=5)==0
        assert mcp.wait(timeout=5)==0
