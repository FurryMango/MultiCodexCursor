"""Regression for worker teardown, independent processes and interruptible waits."""
import json
import subprocess
from test_mcp import server_path

def submit(p,i,agent,tool,**args):
    req=dict(jsonrpc="2.0",id=i,method="tools/call",
             params=dict(name=tool,arguments=dict(agent_id=agent,**args)))
    p.stdin.write(json.dumps(req).encode()+b'\n')
    p.stdin.flush()

def result(p):
    data=json.loads(p.stdout.readline())
    assert "error" not in data,data.get("error")
    return data["id"],data["result"]

def call(p,agent,tool,**args):
    submit(p,0,agent,tool,**args)
    _,reply=result(p)
    assert not reply.get("isError"),reply
    return json.loads(reply["content"][0]["text"])

if __name__=='__main__':
    assert server_path().name=='test_control.exe', 'Use the CTest control harness'
    workers=[subprocess.Popen([str(server_path())],stdin=subprocess.PIPE,stdout=subprocess.PIPE) for _ in range(2)]
    a,b=workers
    try:
        for i in range(200):
            name='slot'+str(i%2)
            assert call(a,name,'status')['agent_id']==name
        assert not call(b,'test','status')['emergency']
        # Use the test-only named event so the desktop's installed service is unaffected.
        try:
            assert call(a,'test','pause',all=True)['emergency']
            assert call(b,'test','status')['emergency']
        finally:
            call(a,'test','resume',all=True)
        assert not call(b,'test','status')['emergency']
        print('PASS 200 agent switches and two-process emergency pause')
    finally:
        for p in workers:
            p.stdin.close()
            assert p.wait(timeout=8)==0
