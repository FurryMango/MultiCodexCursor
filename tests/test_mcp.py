import asyncio
import ctypes as c
from ctypes import wintypes as w
import os
import sys
from pathlib import Path
from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client
u = c.WinDLL("user32")
u.SetProcessDpiAwarenessContext(c.c_void_p(-4))
u.GetForegroundWindow.restype = w.HWND

u.CreateWindowExW.restype = w.HWND
u.CreateWindowExW.argtypes = [w.DWORD,w.LPCWSTR,w.LPCWSTR,w.DWORD,c.c_int,c.c_int,
                              c.c_int,c.c_int,w.HWND,w.HMENU,w.HINSTANCE,c.c_void_p]


def state():
    pt = w.POINT()
    assert u.GetCursorPos(c.byref(pt))
    return pt.x, pt.y, u.GetForegroundWindow()



import base64
import json
import io
from PIL import Image

def indicator():
    u.FindWindowW.restype=w.HWND
    return u.FindWindowW("MultiCodexIndicator","ChatGPT 正在使用此窗口  ·  按 Esc 暂停")

def server_path():
    if len(sys.argv) > 1:
        return Path(sys.argv[1]).resolve()
    return Path(__file__).resolve().parents[1] / 'bin' / 'MultiCodexCursor.exe'


async def test():
    exe = server_path()
    params = StdioServerParameters(command=str(exe),args=[],env={k:v for k,v in os.environ.items() if k in ("MCC_HOME","MCC_NO_PANEL")})
    async with stdio_client(params) as (r,s), ClientSession(r,s) as client:
        print((await client.initialize()).serverInfo)
        names={t.name for t in (await client.list_tools()).tools}
        assert names>=set("bind windows pointer screenshot drag scroll key type_text get_ui_tree status".split())
        parent=u.CreateWindowExW(0x08000080,"STATIC","AI mouse test",0x80000000,
                                 30,30,300,160,None,None,None,None)
        box=u.CreateWindowExW(0,"BUTTON","Background test",0x50000003,10,10,210,40,parent,None,None,None)
        edit=u.CreateWindowExW(0,"EDIT","",0x50800080,10,60,210,30,parent,None,None,None)
        assert parent and box and edit
        u.ShowWindow(parent,8)
        events=[]
        samples=[]
        async def pump():
            m=w.MSG()
            while True:
                while u.PeekMessageW(c.byref(m),None,0,0,1):
                    events.append((m.hWnd,m.message,m.wParam,m.lParam))
                    u.TranslateMessage(c.byref(m))
                    u.DispatchMessageW(c.byref(m))
                samples.append(state())
                await asyncio.sleep(.005)
        task=asyncio.create_task(pump())
        async def call(name,fail=False,**kw):
            res=await asyncio.wait_for(client.call_tool(name,kw),10)
            assert res.isError==fail,(name,str(res.content)[:200])
            if fail: return
            if name=='screenshot':
                return Image.open(io.BytesIO(base64.b64decode(res.content[0].data,validate=True)))
            return json.loads(res.content[0].text)
        def value():
            buf=c.create_unicode_buffer(256)
            u.GetWindowTextW(edit,buf,256)
            return buf.value
        try:
            assert not (await call('status'))['bound']
            assert any(v['hwnd']==parent for v in await call('windows'))
            await call('bind',hwnd=parent,pid=os.getpid())
            assert (await call('status'))['valid']
            status=await call('status')
            assert status['indicator_visible']
            overlay=indicator()
            assert overlay and u.IsWindowVisible(overlay)
            assert u.GetWindowLongW(overlay,-20)&0x08000020==0x08000020
            assert u.GetWindowLongW(overlay,-20)&0x80000
            u.ShowWindow(parent,0)
            await asyncio.sleep(.15)
            assert not u.IsWindowVisible(overlay)
            u.SetWindowPos(parent,None,55,65,340,180,0x14)
            u.ShowWindow(parent,8)
            await asyncio.sleep(.15)
            rect=w.RECT()
            assert u.IsWindowVisible(overlay) and u.GetWindowRect(overlay,c.byref(rect))
            assert (rect.left,rect.top,rect.right,rect.bottom)==(55,65,395,245)
            assert not (await call('status'))['valid']
            u.SetWindowPos(parent,None,30,30,300,160,0x14)
            await asyncio.sleep(.10)
            tree=await call('get_ui_tree')
            print('tree',tree)
            assert 'Background test' in str(tree)
            image=await call('screenshot')
            assert image.size==(300,160) and any(a!=b for a,b in image.convert('RGB').getextrema())
            await call('pointer',True,x=-1,y=30,click=True)
            await call('pointer',x=30,y=30)
            assert not u.SendMessageW(box,240,0,0)
            await call('pointer',x=30,y=30,click=True)
            await asyncio.sleep(.05)
            assert u.SendMessageW(box,240,0,0)==1
            await call('type_text',x=20,y=75,text='Hello中文Z')
            await asyncio.sleep(.05)
            print('Unicode text',ascii(value()))
            assert value()=='Hello中文Z'
            await call('key',x=20,y=75,key='backspace')
            await asyncio.sleep(.05)
            assert value()=='Hello中文'
            await call('key',True,x=20,y=75,key='invalid')
            events.clear()
            await call('scroll',x=40,y=120,steps=-2)
            await call('drag',x=30,y=110,to_x=100,to_y=130,steps=6)
            await asyncio.sleep(.05)
            assert any(h==parent and m==522 and c.c_short(k>>16).value==-240 for h,m,k,l in events)
            assert len([1 for h,m,k,l in events if h==parent and m==512 and k==1])>=6
            assert any(h==parent and m==514 and l==100+(130<<16) for h,m,k,l in events)
            await call('drag',True,x=30,y=110,to_x=300,to_y=130)
            await call('bind',hwnd=0,pid=0)
            assert not u.IsWindow(overlay)
            for name in ['pointer','screenshot','get_ui_tree']:
                await call(name,True,x=10,y=10) if name=='pointer' else await call(name,True)
            await call('bind',hwnd=parent,pid=os.getpid())
        finally:
            task.cancel()
            u.DestroyWindow(parent)
        assert not (await call('status'))['valid']
        await call('pointer',True,x=20,y=20,click=True)
        print('PASS',len(names),'tools',len(samples),'samples cursor stable',len(set(p[:2] for p in samples))==1,
              'foreground stable',len(set(p[2] for p in samples))==1)

if __name__=='__main__':
    asyncio.run(test())
