"""Exercise concurrent clients through one MCP stdio connection."""
import asyncio
import ctypes as c
from ctypes import wintypes as w
import json
import os
from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client
from test_mcp import server_path, state, u

async def run():
    exe=server_path()
    params=StdioServerParameters(command=str(exe),args=[],env={k:v for k,v in os.environ.items() if k in ("MCC_HOME","MCC_NO_PANEL")})
    async with stdio_client(params) as (r,s), ClientSession(r,s) as client:
        await client.initialize()
        assert all("agent_id" in t.inputSchema["properties"] for t in (await client.list_tools()).tools)
        ids=["one","two","three"]
        windows=[]
        events=[]
        samples=[]
        async def pump():
            m=w.MSG()
            while True:
                while u.PeekMessageW(c.byref(m),None,0,0,1):
                    events.append((m.hWnd,m.message,m.lParam))
                    u.TranslateMessage(c.byref(m))
                    u.DispatchMessageW(c.byref(m))
                samples.append(state())
                await asyncio.sleep(.005)
        async def send(i,name,fail=False,**args):
            res=await asyncio.wait_for(client.call_tool(name,dict(agent_id=i,**args)),8)
            assert res.isError==fail,(i,name,res.content[0].text)
            if not fail:return json.loads(res.content[0].text)
        async def statuses():
            return await asyncio.gather(*(send(i,"status") for i in ids))
        task=asyncio.create_task(pump())
        try:
            for j,i in enumerate(ids):
                h=u.CreateWindowExW(0x08000080,"STATIC","MCC "+i,0x80000000,
                    60+350*j,110,325,220,None,None,None,None)
                assert h
                windows.append(h)
                u.ShowWindow(h,8)
            await asyncio.gather(*(send(i,"bind",hwnd=h,pid=os.getpid()) for i,h in zip(ids,windows)))
            await send("conflict","bind",True,hwnd=windows[0],pid=os.getpid())
            assert [v["hwnd"] for v in await statuses()]==windows
            await asyncio.gather(*(send(i,"pointer",x=70,y=90) for i in ids))
            await asyncio.sleep(.15)
            assert all(v["cursor_visible"] for v in await statuses())
            u.FindWindowW.restype=w.HWND
            def pos(i):
                h=u.FindWindowW("MultiCodexCursor","ChatGPT · "+i+"  ·  Esc 暂停")
                rect=w.RECT()
                assert h and u.IsWindowVisible(h) and u.GetWindowRect(h,c.byref(rect))
                return rect.left+65,rect.top+65
            assert [pos(i) for i in ids]==[(130+350*j,200) for j in range(3)]
            await send("one","pointer",x=270,y=90)
            await asyncio.sleep(.05)
            assert 130<pos("one")[0]<330
            await asyncio.sleep(.16)
            assert pos("one")[0]==330
            await asyncio.gather(*(send(i,"drag",x=70,y=90,to_x=200+j*20,to_y=160,steps=50)
                                   for j,i in enumerate(ids)))
            await asyncio.sleep(.1)
            mouse=[(h,m,l) for h,m,l in events if h in windows and m in (513,514)]
            assert len(mouse)==6 and all(m==513 for h,m,l in mouse[:3]),mouse
            for j,h in enumerate(windows):
                assert (h,514,(160<<16)+200+j*20) in mouse
            await send("two","bind",hwnd=0,pid=0)
            a,b,d=await statuses()
            assert a["cursor_visible"] and not b["bound"] and d["cursor_visible"]
            await send("one","scroll",x=80,y=80,steps=1)
            await asyncio.sleep(3.2)
            assert not any(v["cursor_visible"] for v in await statuses())
            # Policy and request ledgers are per lane, even in one process.
            await send("two","bind",hwnd=windows[1],pid=os.getpid(),tray=False,background_policy="strict")
            assert [s["input"]["background_policy"] for s in await statuses()]==["compatible","strict","compatible"]
            posted,_,other=await asyncio.gather(
                send("one","pointer",x=75,y=100,click=True,request_id="shared"),
                send("two","pointer",True,x=75,y=100,click=True,request_id="shared"),
                send("three","pointer",x=75,y=100,click=True,request_id="shared"))
            assert all(v["transaction"]["dispatched"] for v in (posted,other))
            await asyncio.sleep(.15)
            assert not any(h==windows[1] and m==513 and l==(100<<16)+75 for h,m,l in events)
            await asyncio.gather(*(send(i,"bind",hwnd=0,pid=0) for i in ids))
            await send("one","bind",hwnd=windows[0],pid=os.getpid())
            waiting=[]
            for agent,priority in (("low",1),("high",8)):
                waiting.append(asyncio.create_task(send(agent,"bind",hwnd=windows[0],pid=os.getpid(),queue_ms=4000,priority=priority)))
                await asyncio.sleep(.15)
            assert not any(job.done() for job in waiting)
            await send("one","bind",hwnd=0,pid=0)
            await asyncio.wait_for(waiting[1],2)
            assert not waiting[0].done()
            await send("high","bind",hwnd=0,pid=0)
            await asyncio.wait_for(waiting[0],2)
            await send("low","bind",hwnd=0,pid=0)
            print("PASS priority queue and exclusive handoff")
            print("PASS parallel drag, ownership, motion, hotspot, release, fade. Samples:",len(samples),
                "cursor stable",len(set(v[:2] for v in samples))==1,"focus stable",len(set(v[2] for v in samples))==1)
        finally:
            task.cancel()
            for h in windows:u.DestroyWindow(h)

if __name__=="__main__":asyncio.run(run())
