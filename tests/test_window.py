"""Exercise launch and window management using only the local disposable test app."""
from pathlib import Path
import subprocess
import json
import sys
import time
from test_lifecycle import call, submit, result
from test_mcp import server_path

if __name__ == '__main__':
    exe=server_path()
    fixture=Path(sys.argv[2]).resolve()
    assert fixture.name=='test_window_fixture.exe' and fixture.is_file()
    p=subprocess.Popen([str(exe)],stdin=subprocess.PIPE,stdout=subprocess.PIPE)
    def request(tool,**kwargs):
        return call(p,"fixture",tool,**kwargs)
    try:
        pid=request('launch_app',app=str(fixture))['pid']
        assert pid and request('wait_for',condition='window_appears',pid=pid,title='MCC application fixture')['matched']
        candidates=[w for w in request('windows') if w['pid']==pid and w['title']=='MCC application fixture']
        assert len(candidates)==1
        hwnd=candidates[0]['hwnd']
        request('bind',hwnd=hwnd,pid=pid,tray=False)
        related=request('get_related_windows')
        assert any(w['pid']==pid and w['title']=='MCC owned popup' for w in related)
        meta=request('get_window_state',backend='print',include_related=True)
        assert meta['screenshot']['redacted']>=1 and 'fixture-only' not in str(meta)
        assert 'image_index' in meta['related'][0]
        request('window_action',action='move',x=60,y=70)
        time.sleep(.2)
        assert request('window_action',action='inspect')['origin']==[60,70]
        request('window_action',action='resize',width=400,height=190)
        time.sleep(.2)
        assert not request('status')['valid']
        request('bind',hwnd=hwnd,pid=pid,tray=False)
        # A cancellation must preempt the correct running lane, even with a
        # long fallback interval. It must not release or pause the binding.
        submit(p,10,'fixture','wait_for',condition='window_closed',timeout_ms=10000,interval_ms=2000)
        time.sleep(.1)
        start=time.perf_counter()
        notice=dict(jsonrpc="2.0",method="notifications/cancelled",params=dict(requestId=10))
        p.stdin.write(json.dumps(notice).encode()+b'\n')
        p.stdin.flush()
        i,cancelled=result(p)
        assert i==10 and cancelled['isError'] and "cancelled" in cancelled["content"][0]["text"]
        assert time.perf_counter()-start<1.5 and request("status")["valid"]
        submit(p,1,'fixture','wait_for',condition='window_closed',timeout_ms=10000)
        time.sleep(.2)
        submit(p,2,'fixture','pause')
        assert result(p)[1]['isError']
        assert not result(p)[1]['isError']
        request('resume')
        request('window_action',action='close',confirm=True)
        assert request('wait_for',condition='window_closed')['matched']
        print("PASS launch, owned windows, masked password, move, resize, pause interrupt, close")
    finally:
        p.stdin.close()
        assert p.wait(timeout=10)==0
