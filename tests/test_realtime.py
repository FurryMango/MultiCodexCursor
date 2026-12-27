"""Exercise plans, frame reuse and guards on non-activating disposable windows."""
import asyncio
import ctypes as c
from ctypes import wintypes as w
import json
import os
from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client
from test_mcp import server_path, state, u


async def test():
    params = StdioServerParameters(command=str(server_path()), args=[],env={k:v for k,v in os.environ.items() if k in ("MCC_HOME","MCC_NO_PANEL")})
    async with stdio_client(params) as (r, s), ClientSession(r, s) as client:
        await client.initialize()
        windows, events, samples = [], [], []

        async def pump():
            m = w.MSG()
            while True:
                while u.PeekMessageW(c.byref(m), None, 0, 0, 1):
                    events.append((m.hWnd, m.message, m.wParam))
                    u.TranslateMessage(c.byref(m))
                    u.DispatchMessageW(c.byref(m))
                samples.append(state())
                u.MsgWaitForMultipleObjects(0,None,0,2,0x04ff)
                await asyncio.sleep(0)

        async def send(tool, /, agent="one", fail=False, **kw):
            result = await asyncio.wait_for(client.call_tool(tool, dict(agent_id=agent, **kw)), 15)
            text = result.content[0].text
            assert result.isError == fail, (tool, text[:1000])
            if fail and not text.startswith("{"):
                return text
            if len(result.content) > 1:
                assert result.content[1].type == "image"
            return json.loads(text)

        def plan(key, *steps, **kw):
            return send("execute_plan", request_id=key, steps=list(steps), **kw)

        async def later(t, fn):
            await asyncio.sleep(t)
            fn()

        def field():
            buf = c.create_unicode_buffer(256)
            u.GetWindowTextW(edit, buf, 256)
            return buf.value

        pump_task = asyncio.create_task(pump())
        try:
            for i, agent in enumerate(("one", "two")):
                h = u.CreateWindowExW(0x08000080, "STATIC", "MCC live "+agent, 0x80000000,
                                      40+i*510, 30, 500, 250, None, None, None, None)
                assert h
                windows.append(h)
                u.ShowWindow(h, 8)
            h, other = windows
            edit = u.CreateWindowExW(0, "EDIT", "alpha", 0x50800080, 10, 75, 220, 36, h, None, None, None)
            label = u.CreateWindowExW(0, "STATIC", "HELLO 2048", 0x50000000, 25, 125, 300, 60, h, None, None, None)
            secret = u.CreateWindowExW(0, "EDIT", "private", 0x508000A0, 255, 75, 200, 36, h, None, None, None)
            assert edit and label and secret
            gdi=c.WinDLL("gdi32")
            gdi.CreateFontW.restype=w.HANDLE
            font=w.HANDLE(gdi.CreateFontW(-28,0,0,0,700,0,0,0,1,0,0,4,0,"Arial"))
            assert font
            u.SendMessageW(label, 0x30, font, 1)
            for agent, win in zip(("one", "two"), windows):
                await send("bind", agent, hwnd=win, pid=os.getpid(), tray=False, speed="fast")
                assert (await send("status", agent))["speed"] == "fast"
            region = dict(x=20, y=120, width=225, height=36)
            auto = dict(backend="wgc", region=region, auto_delta=True, include_image=True)
            first = await send("inspect_frame", watch=True, **auto)
            assert first["reset"] and first["origin"] == [20, 120]
            await asyncio.sleep(.2)
            identical = await send("inspect_frame", **auto)
            assert identical["changed_tiles"] == 0
            stats = await send("performance")
            assert stats["watching"] and stats["idle_samples"] and stats["prepared_hits"], stats
            assert stats["reply_bytes"] and stats["request_bytes"]
            assert not (await send("performance", "two"))["watching"]
            await send("inspect_frame", watch=False, **auto)
            assert not (await send("performance"))["watching"]
            await send("inspect_frame", fail=True, since="bad", **auto)
            frame = await send("inspect_frame", backend="wgc", region=region, save_template=True)
            assert frame["redacted"] and frame["session"] == 1, frame
            same = await send("inspect_frame", backend="wgc", region=region, since=frame["frame_id"], include_image=True)
            assert not same["reset"] and not same["changed_tiles"], same
            matched = await send("inspect_frame", backend="wgc", template_id=frame["template_id"], points=[dict(x=260, y=80)])
            assert matched["match"]["matched"] and matched["rgb"] == [[0,0,0]], matched
            await send("inspect_frame", "two", True, template_id=frame["template_id"])
            if os.getenv("MCC_TEST_OCR") == "1":
                captured = await send("inspect_frame", language="en-US", region=region, ocr=True)
                assert "2048" in captured["ocr"]["text"], captured
                again = await send("inspect_frame", language="en-US", region=region, ocr=True)
                assert again["ocr"] == captured["ocr"] and (await send("performance"))["ocr_hits"]
                print("OCR:", captured["ocr"])
                assert (await send("wait_for", condition="ocr_contains", contains="2048", language="en-US", region=region))["matched"]
            # Full-window template search replaced the regional baseline.
            # Restore it explicitly even when optional OCR is disabled.
            restored = await send("inspect_frame", backend="wgc", region=region)
            assert restored["frame_id"] == frame["frame_id"]
            asyncio.create_task(later(.15, lambda: u.SetWindowTextW(label, "NEW 1024")))
            r = await send("wait_for", condition="image_changed", region=region, baseline=frame["frame_id"],
                           backend="wgc", interval_ms=1900, timeout_ms=3000)
            assert r["matched"] and r["event_wakes"] and r["elapsed_ms"] < 1500, r
            print("WGC wait:", r)
            diff = await send("inspect_frame", backend="wgc", region=region, since=frame["frame_id"], include_image=True)
            assert 0 < diff["changed_tiles"] < frame["changed_tiles"] and not diff["reset"], diff
            assert (await send("performance"))["wgc_starts"] == 1
            static = await send("wait_for", condition="animation_finished", timeout_ms=150,
                                stable_ms=40, region=region)
            assert not static["matched"]
            for j in range(4):
                asyncio.create_task(later(.15+j*.12, lambda j=j: u.SetWindowTextW(label, "loading"+str(j))))
            finished = await send("wait_for", condition="animation_finished", timeout_ms=3000, stable_ms=200, region=region)
            assert finished["matched"] and finished["changes"]>=2, finished
            assert (await send("wait_for", condition="image_stable", region=region, stable_ms=90))["matched"]
            asyncio.create_task(later(.2, lambda: u.SetWindowTextW(label, "READY")))
            r = await send("wait_for", condition="element_exists", name="READY", interval_ms=2000, timeout_ms=3500)
            assert r["matched"] and r["event_wakes"] and r["elapsed_ms"] < 1800, r
            print("UIA wait:", r)
            click = dict(action="click", x=375, y=210)
            condition = dict(condition="element_exists", name="READY", timeout_ms=50)
            setter = dict(action="set_value", selector=dict(automation_id="887"), value="done")
            # Password fields are always anonymous. Use a distinct automation ID.
            u.SetWindowLongW(edit, -12, 887)
            async def short(key, rows, **kw):
                return await send("execute_plan", request_id=key, a=rows, response="minimal", **kw)

            await send("type_text", x=40, y=90, text="draft", qq_chat="test", fail=True)
            await plan("wrong-app", click, dict(action="type_text", x=40, y=90, text="draft", qq_chat="test"), fail=True)
            assert field()=="alpha"
            await short("invalid-short", [["c",375,210],["k","left"]], fail=True)
            await short("both", [["c",375,210]], steps=[click], fail=True)
            await short("ref-no-state", [["ref",0]], fail=True)
            await short("bad-nested", [["if",condition,[],[["unknown"]]]], fail=True)
            result = await short("short", [["if",condition,[["delay",1]],[]]])
            assert result["ok"] and result["n"]==2 and result["steps"][0]["condition"]["matched"]
            await short("short", [["delay",1]], fail=True)
            timed = await short("failed-short", [["w",dict(condition="element_exists",name="absent",timeout_ms=30)]], fail=True)
            assert timed["stopped_at"]==1 and not timed["operation_may_be_partial"]
            stable = await send("wait_for",condition="image_stable",adaptive=True,region=region)
            assert stable["matched"] and 80<=stable["stable_ms"]<=400
            btn = u.CreateWindowExW(0,"BUTTON","Execute",0x50000000,310,125,100,36,h,None,None,None)
            assert btn
            tree = await send("get_ui_tree",compact=True)
            ref = next(row[0] for row in tree["rows"] if row[2]=="Execute")
            assert all(row[2]!="private" for row in tree["rows"])
            assert (await short("invoke-ref", [["ref",ref]], state_id=tree["state_id"]))["ok"]
            await short("expired", [["ref",ref]], state_id=tree["state_id"], fail=True)
            u.DestroyWindow(btn)
            result = await plan("branch", dict(action="if", condition=condition, then=[setter],
                                **{"else": [dict(action="stop")]}), click, dict(action="screenshot", region=region))
            assert result["ok"] and field()=="done", (result,field())
            duplicate = await plan("branch", click, fail=True)
            assert "Duplicate" in duplicate["error"] and not duplicate["transaction"]["dispatched"]
            wrong = dict(action="wait_for", condition=dict(condition="element_exists",name="missing",timeout_ms=35), retries=1)
            bad = await plan("timeout", wrong, click, fail=True)
            assert bad["steps"][0]["condition"]["attempts"]==2
            await plan("invalid", click, dict(action="launch_app"), fail=True)
            await plan("nested", dict(action="if", condition=condition, then=[click, dict(action="resume")]), fail=True)
            await plan("sensitive", dict(action="type_text", x=270,y=80,text="x"),fail=True)
            await plan("stale", dict(**click, require=dict(condition="image_equals", baseline="invalid", timeout_ms=25)),fail=True)
            await asyncio.sleep(.05)
            downs = lambda win: sum(hwnd==win and msg==513 for hwnd,msg,_ in events)
            assert downs(h)==1, downs(h)
            popup = u.CreateWindowExW(0x08000080, "STATIC", "unexpected", 0x80000000, 10,10,100,100,h,None,None,None)
            u.ShowWindow(popup,8)
            try:
                assert (await send("wait_for", condition="popup_appears"))["matched"]
                assert "popup" in (await plan("popup", click, fail=True))["error"]
            finally:
                u.DestroyWindow(popup)
            pause_plan = asyncio.create_task(plan("pause",dict(action="delay",duration_ms=3300),click,fail=True))
            await asyncio.sleep(.1)
            peer = await plan("peer",*([click]*10),agent="two",speed="instant")
            assert peer["ok"] and not pause_plan.done()
            await send("pause")
            assert not (await asyncio.wait_for(pause_plan,1))["ok"]
            await asyncio.sleep(.1)
            assert downs(h)==1 and downs(other)==10, (downs(h),downs(other))
            assert not (await send("status","two"))["paused"]
            await send("resume")
            await plan("deadline",dict(action="delay",duration_ms=200),click,timeout_ms=40,fail=True)
            assert downs(h)==1
            # An unsuccessful postcondition must not replay the click.
            fail = await plan("no-repeat",dict(**click,verify=dict(condition="title_contains",
                              contains="NEVER",timeout_ms=70)),click,fail=True)
            assert fail["operation_may_be_partial"] and fail["stopped_at"]==1 and downs(h)==2,fail
            fallback = await plan("fallback",dict(action="activate",selector=dict(name="READY")))
            assert fallback["ok"] and fallback["steps"][0]["result"]["posted"]
            await send("bind",hwnd=0,pid=0)
            assert not (await send("performance"))["stream_open"]
            await send("bind",hwnd=h,pid=os.getpid(),tray=False)
            await send("inspect_frame", fail=True, template_id=frame["template_id"])
            # Two simultaneous local models. An unchanged example cannot
            # authorize another click, even while another lane completes.
            roi = dict(x=305,y=199,width=16,height=16)
            point = [dict(x=310,y=200)]
            async def model(agent):
                data = await send("inspect_frame",agent,backend="wgc",points=point,region=roi)
                return dict(points=point,region=roi,examples=[dict(rgb=data["rgb"][0],action=0)],
                            max_actions=0,actions=[])
            a,b = await asyncio.gather(model("one"),model("two"))
            assert all(r["ok"] for r in await asyncio.gather(
                send("run_policy","one",request_id="watch",**a),
                send("run_policy","two",request_id="watch",**b)))
            await send("run_policy",fail=True,request_id="watch",**a)
            bad = dict(a,examples=[dict(rgb=[0],action=0)])
            await send("run_policy",fail=True,request_id="bad",**bad)
            secret_test = dict(a,region=dict(x=260,y=80,width=12,height=12),
                               points=[dict(x=265,y=85)],timeout_ms=500)
            r = await send("run_policy",fail=True,request_id="private",**secret_test)
            assert "Private sample" in r["error"],r
            n = downs(h)
            opts = dict(a,actions=[dict(action="click",x=310,y=200)],max_actions=3,
                        examples=[dict(a["examples"][0],action=1)])
            # Equidistant labels disagree. Never guess which input to send.
            conflict = dict(opts,examples=opts["examples"]+a["examples"],timeout_ms=300)
            r = await send("run_policy",fail=True,request_id="tie",**conflict)
            assert r["posted"]==0 and downs(h)==n,r
            staged = dict(opts,examples=[dict(a["examples"][0],after=1),
                                         dict(opts["examples"][0],after=0)])
            r = await send("run_policy",request_id="stage",**staged)
            assert r["posted"]==1 and [e["action"] for e in r["events"]]==[1,0],r
            await asyncio.sleep(.05)
            n = downs(h)
            job = asyncio.create_task(send("run_policy",fail=True,request_id="once",**opts))
            for _ in range(100):
                if downs(h)>n:break
                await asyncio.sleep(.015)
            assert (await send("run_policy","two",request_id="peer2",**b))["ok"]
            await asyncio.sleep(.15)
            await send("pause")
            r = await job
            assert r["posted"]==1 and r["backoffs"]>0 and downs(h)==n+1,r
            await send("resume")
            print("PASS frame diff, masks, match, events, plan validation, pause, deadline, parallel lanes",
                  len(samples), "cursor stable",len(set(s[:2] for s in samples))==1,
                  "foreground stable",len(set(s[2] for s in samples))==1)
        finally:
            for agent in ("one","two"):
                await send("bind",agent,hwnd=0,pid=0)
            pump_task.cancel()
            for h in windows:
                u.DestroyWindow(h)
            if "font" in locals():gdi.DeleteObject(font)

if __name__ == "__main__":
    asyncio.run(test())
