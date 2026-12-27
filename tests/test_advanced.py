"""Integration checks against a disposable native window. No real input is injected."""
import asyncio
import base64
import ctypes as c
from ctypes import wintypes as w
import json
import os
from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client
from test_mcp import server_path, u

async def run():
    params=StdioServerParameters(command=str(server_path()),args=[],env={k:v for k,v in os.environ.items() if k in ("MCC_HOME","MCC_NO_PANEL")})
    async with stdio_client(params) as (r,s), ClientSession(r,s) as client:
        print((await client.initialize()).serverInfo)
        tools={t.name for t in (await client.list_tools()).tools}
        print(len(tools), sorted(tools))
        assert tools==set(("windows bind status screenshot get_ui_tree pointer scroll drag type_text key "
            "list_apps launch_app window_action get_related_windows get_window_state find_element get_text "
            "invoke_element set_value perform_secondary_action wait_for pause resume list_agents capture_audio performance execute_plan inspect_frame run_policy chat_control probe_capabilities create_desktop desktop_launch close_desktop set_mirror mirror_status open_panel get_profiles smart_action watch_window next_event get_changes stop_watch list_operations get_operation_status cancel_task start_recording recording_preview stop_recording list_workflows save_workflow delete_workflow run_workflow resume_task browser_tabs browser_action visual_state").split())
        h=u.CreateWindowExW(0x08000080,"STATIC","MCC advanced test",0x80000000,30,30,420,210,None,None,None,None)
        edit=u.CreateWindowExW(0,"EDIT","initial",0x50800080,10,60,210,30,h,None,None,None)
        box=u.CreateWindowExW(0,"BUTTON","Toggle",0x50000003,10,10,210,40,h,None,None,None)
        assert h and edit and box
        u.ShowWindow(h,8)
        messages=[]
        testing_chat=True
        controls=[]
        async def pump():
            m=w.MSG()
            while True:
                while u.PeekMessageW(c.byref(m),None,0,0,1):
                    messages.append((m.hWnd,m.message,m.wParam))
                    if testing_chat and m.hWnd==h and m.message==273 and len(controls)==5:
                        if m.wParam==101:u.SetWindowTextW(controls[2],"Alex")
                        if m.wParam==104:u.SetWindowTextW(controls[3],"")
                    u.TranslateMessage(c.byref(m))
                    u.DispatchMessageW(c.byref(m))
                await asyncio.sleep(0 if testing_chat else .003)
        task=asyncio.create_task(pump())
        async def send(name,/,fail=False,**kw):
            res=await asyncio.wait_for(client.call_tool(name,dict(agent_id='integration',**kw)),15)
            assert res.isError==fail,(name,str(res.content)[:200])
            if fail:return res.content[0].text
            return json.loads(res.content[0].text)
        try:
            await send("bind",hwnd=h,pid=os.getpid(),tray=False,task="tests")
            probe=await send("probe_capabilities")
            assert probe["native_edit"] and probe["uia_value"] and probe["background_policy"]=="compatible"
            await send("bind",hwnd=0,pid=0)
            await send("bind",hwnd=h,pid=os.getpid(),tray=False,background_policy="strict")
            assert (await send("status"))["input"]["background_policy"]=="strict"
            blocked=json.loads(await send("pointer",True,x=355,y=155,click=True))
            assert blocked["transaction"]["status"]=="blocked" and not blocked["transaction"]["dispatched"]
            before=await send("find_element",control_type_id=50004)
            args=dict(state_id=before["state_id"],element_id=before["matches"][0]["element_id"])
            # A sibling repaints while the original edit and parent remain identical.
            u.SetWindowTextW(box,"Other label")
            updated=await send("set_value",**args,value="initial",expected_value="initial")
            assert updated["transaction"]["locally_revalidated"] and updated["transaction"]["effect_verified"]
            before=await send("find_element",control_type_id=50004)
            args=dict(state_id=before["state_id"],element_id=before["matches"][0]["element_id"])
            failure=json.loads(await send("set_value",True,**args,value="never",expected_value="wrong"))
            assert not failure["transaction"]["dispatched"]
            u.SetWindowTextW(box,"Toggle")
            await send("chat_control",True,action="send",request_id="no-confirm",title="test",text="123")
            await send("chat_control",True,action="search",request_id="no-selector",query="abc")
            # An independent native UIA client with no app-specific class names.
            for i,(kind,label) in enumerate([("EDIT",""),("BUTTON","Alex (contact)"),
                    ("BUTTON","Before"),("EDIT",""),("BUTTON","Submit draft")]):
                win=u.CreateWindowExW(0,kind,label,0x50000000,230,10+i*37,165,30,h,100+i,None,None)
                assert win
                controls.append(win)
            async def chat(action,request,fail=False,**kwargs):
                return await send("chat_control",fail,action=action,request_id=request,**kwargs)
            search=dict(search_selector=dict(automation_id="100"),result_selector=dict(name="Alex (contact)"),
                        query="Alex")
            assert (await chat("search","q1",**search))["results"]==["Alex (contact)"]
            common=dict(title="Alex",header_selector=dict(name="Alex"))
            assert (await chat("switch","q2",result_name="Alex (contact)",**search,**common))["verified"]
            draft=dict(**common,editor_selector=dict(automation_id="103"),text="test")
            assert (await chat("draft","q3",**draft))["verified"]
            await chat("draft","q4",True,**draft)
            dispatch=dict(**draft,send_selector=dict(name="Submit draft"),confirm=True)
            await chat("send","q5",True,**dict(dispatch,text="wrong"))
            await chat("send","q6",True,**dict(dispatch,title="wrong"))
            result=await chat("send","q7",**dispatch)
            assert result["invoked"] and result["draft_cleared"],result
            assert result["transaction"]["dispatch_count"]==1 and not result["transaction"]["retry_safe"]
            await chat("send","q7",True,**dispatch)
            assert sum(hwnd==h and msg==273 and wp==104 for hwnd,msg,wp in messages)==1
            testing_chat=False
            for win in controls:u.DestroyWindow(win)
            # End the monitored chat session before the legacy UIA toggle test.
            await send("bind",hwnd=0,pid=0)
            await send("bind",hwnd=h,pid=os.getpid(),tray=False,task="tests")
            assert len((await send("list_agents"))["agents"])==1
            assert (await send("window_action",action="inspect"))["pid"]==os.getpid()
            assert (await send("get_related_windows"))==[]
            assert (await send("wait_for",condition="element_exists",name="Toggle"))["matched"]
            assert (await send("wait_for",condition="ui_stable",stable_ms=100))["matched"]
            print('apps',len(await send("list_apps",query="Notepad")))
            await send("launch_app",True,app="missing-nonexistent-app-for-test")
            obs=await send('get_window_state',region=dict(x=10,y=10,width=160,height=60),max_width=80)
            print('capture',obs['screenshot'])
            assert obs['screenshot']['width']==80 and obs['screenshot']['height']==30
            found=await send("find_element",control_type_id=50004)
            eid=found['matches'][0]['element_id']
            args=dict(element_id=eid,state_id=found['state_id'])
            assert (await send('get_text',**args))['text']=='initial'
            await send('set_value',**args,value="new content")
            await send('set_value',True,**args,value="stale")
            buf=c.create_unicode_buffer(256)
            u.GetWindowTextW(edit,buf,256)
            assert buf.value=="new content",buf.value
            found=await send('find_element',name='Toggle')
            await send('perform_secondary_action',state_id=found['state_id'],element_id=found['matches'][0]['element_id'],action='toggle')
            await asyncio.sleep(.1)
            assert u.SendMessageW(box,240,0,0)==1
            xy=dict(x=250,y=130)
            await send("capture_audio",True,confirm=False,duration_ms=100)
            if os.getenv("MCC_TEST_PROCESS_AUDIO")=="1":
                # Only the disposable fixture process tree. No microphone or global fallback.
                rec=await client.call_tool('capture_audio',dict(agent_id='integration',confirm=True,duration_ms=150))
                assert not rec.isError,rec.content[0].text
                raw=base64.b64decode(rec.content[0].data)
                assert raw[:4]==b"RIFF" and raw[8:12]==b"WAVE" and len(raw)==26504
                print('PASS isolated fixture audio container')
            await send('pause')
            await send('pointer',True,**xy,click=True)
            assert (await send('status'))['manual_pause']
            await send('resume')
            await send('pointer',**xy,action='click',button='right',click_count=2,request_id='one')
            await send('pointer',True,**xy,action='click',request_id='one')
            await send('pointer',**xy,action='down',button='middle')
            await send('pointer',**xy,action='move')
            await send('pointer',**xy,action='up')
            await send('pointer',**xy,action='hover')
            await send('scroll',**xy,steps=2,axis='horizontal')
            await send('key',**xy,key='F9')
            await send('key',x=20,y=65,key='Ctrl+A')
            await send('key',x=20,y=65,key='Ctrl+C')
            await send('key',x=20,y=65,key='Ctrl+X')
            u.GetWindowTextW(edit,buf,256)
            assert buf.value==""
            await send('key',x=20,y=65,key='Ctrl+V')
            u.GetWindowTextW(edit,buf,256)
            assert buf.value=="new content"
            await send('key',True,**xy,key='Ctrl+Shift+S')
            await send('drag',**xy,to_x=290,to_y=160,path=[dict(x=275,y=120)])
            await asyncio.sleep(.15)
            seen={m for hwnd,m,k in messages if hwnd==h}
            assert {516,517,519,520,673,526,256,257}<=seen,seen
            assert (await send('wait_for',condition='element_exists',name='absent',timeout_ms=150))['timed_out']
            check=await send("pointer",**xy,action="hover",verify=dict(condition="window_appears",title="MCC advanced test"))
            assert check["verification"]["matched"]
            async def mode(value, remember=False):
                await send("bind",hwnd=h,pid=os.getpid(),tray=False,input_mode=value,remember_mode=remember)
                return (await send("status"))["input"]
            await send("bind",True,hwnd=h,pid=os.getpid(),input_mode="invalid")
            assert (await mode("pseudo_focus",True))["monitor_ready"]
            info=await mode("auto")
            assert info["cached"] and info["route"]=="pseudo_focus"
            create=c.windll.kernel32.CreateMutexW
            create.restype=c.c_void_p
            lease=create(None,False,"Local\\MultiCodexCursor.Focus."+str(os.getpid()))
            assert lease
            try:
                reason=await send("key",True,x=330,y=130,key="left")
                diag=(await send("status"))["input"]
                assert diag["failure"]=="conflict",(reason,diag)
            finally:
                c.windll.kernel32.CloseHandle(c.c_void_p(lease))
            messages.clear()
            res=await send("key",x=330,y=130,key="left")
            assert res["input_method"]=="pseudo_focus"
            await asyncio.sleep(.08)
            received=[m for hwnd,m,_ in messages if hwnd==h and m in (7,8,256,257)]
            assert received==[7,256,257,8],received
            assert (await send("status"))["input"]["pulses"]==1
            await send("pointer",True,x=330,y=130,action="down")
            await mode("accessibility")
            await send("pointer",True,x=330,y=130,action="click")
            button=u.CreateWindowExW(0,"BUTTON","Invoke focus test",0x50000000,12,112,185,32,h,None,None,None)
            assert button
            found=await send("find_element",name="Invoke focus test")
            resp=await send("pointer",element_id=found["matches"][0]["element_id"],
                            state_id=found["state_id"],action="click")
            assert resp["accepted"] and (await send("status"))["input"]["last_method"]=="accessibility"
            assert (await mode("background",True))["route"]=="background"
            assert (await mode("auto"))["route"]=="background"
            await send("window_action",action="minimize")
            await asyncio.sleep(.25)
            assert (await send("window_action",action="inspect"))["minimized"]
            await send("window_action",action="restore")
            await asyncio.sleep(.35)
            assert (await send("status"))["valid"]
            print('PASS UIA, screenshot, stale actions, wait, input, pause, agent visibility')
        finally:
            await send('bind',hwnd=0,pid=0)
            task.cancel()
            u.DestroyWindow(h)

if __name__=='__main__':asyncio.run(run())
