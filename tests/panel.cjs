// Runs only against a temporary local-home panel and an isolated fixture.
const {chromium}=require('playwright'), cp=require('child_process'),fs=require('fs'),path=require('path'),os=require('os'),rl=require('readline'),assert=require('assert/strict')
const folder=path.resolve(process.argv[2]),tmp=fs.mkdtempSync(path.join(os.tmpdir(),'mcc-panel-'))
const env={...process.env,MCC_HOME:tmp}
function setAppearance(mode){
 // Temporary file in the fixture home. Never touch the actual Codex database.
 const sql="import sys,sqlite3,json; c=sqlite3.connect(sys.argv[1]);c.execute('create table if not exists settings (scope text,key text primary key,value text)'); v=dict(configuredMode=sys.argv[2],uiFontSizePx=16,codeFontSizePx=13,contentFontSizePx=15); c.execute('insert or replace into settings values(?,?,?)',('fixture','appearance-analytics-snapshots-v1',json.dumps([dict(fingerprint=json.dumps(v))])));c.commit()"
 cp.execFileSync(process.env.MCC_THEME_PYTHON,['-c',sql,path.join(tmp,'.codex-global-state.sqlite'),mode],{windowsHide:true})
}
if(process.env.MCC_THEME_PYTHON){env.CODEX_HOME=tmp;setAppearance('MODE_LIGHT')}
const run=(name,args=[])=>cp.spawn(path.join(folder,name+'.exe'),args,{windowsHide:true,env})
const panel=run('MCCPanel',['--test']),mcp=run('MultiCodexCursor')
const output=rl.createInterface({input:mcp.stdout})[Symbol.asyncIterator]()
let number=0
async function call(name,args={}){
 mcp.stdin.write(JSON.stringify({id:++number,method:'tools/call',params:{name,arguments:{agent_id:'main',...args}}})+'\n')
 const r=JSON.parse((await output.next()).value).result
 if(r.isError)throw Error(JSON.stringify(r))
 return JSON.parse(r.content[0].text)
}
let browser
;(async()=>{
 let url=(await rl.createInterface({input:panel.stdout})[Symbol.asyncIterator]().next()).value
 assert(url.startsWith('http://127.0.0.1:'))
 const base=url.split('#')[0]
 assert.equal((await fetch(base+'state')).status,403)
 assert.equal((await fetch(base+'state',{headers:{'X-MCC':url.split('#')[1],Origin:'https://example.invalid'}})).status,403)
 browser=await chromium.launch({channel:'msedge',headless:true})
 const page=await browser.newPage({viewport:{width:1320,height:860}})
 page.on('pageerror',e=>console.error('UI error',e.message))
 page.setDefaultTimeout(6000)
 await page.goto(url)
 await page.getByText('还没有绑定窗口').waitFor()
 if(process.env.MCC_THEME_PYTHON){
   assert(await page.locator('html').evaluate(el=>el.classList.contains('light')&&el.style.fontSize==='16px'))
   setAppearance('MODE_DARK')
   await page.waitForFunction(()=>!document.documentElement.classList.contains('light'),null,{timeout:8500})
   console.log('PASS live appearance refresh using isolated fixture')
 }else await page.screenshot({path:'build/panel-idle.png'})
 await page.locator('#settings').click()
 console.log(await page.locator('#body').innerText())
 await page.locator('[data-nav=overview]').click()
 await call('create_desktop')
 const {pid}=await call('desktop_launch',{app:'fixture',confirm:true})
 await page.waitForTimeout(350)
 const {hwnd}=(await call('windows')).find(w=>w.pid===pid)
 await call('bind',{hwnd,pid,task:'独立窗口验证'})
 await call('smart_action',{intent:'fill',value:'123',expected_value:'',selector:{automation_id:'101'},request_id:'abc'})
 await page.locator('[data-op=pause]').waitFor()
 await page.locator('[data-op=mirror-preview]').click()
 await page.locator('canvas[data-ready="1"]').waitFor({timeout:12500})
 assert(await page.locator('canvas').evaluate(c=>c.width>100&&c.height>100&&c.getContext('2d').getImageData(10,10,1,1).data[3]===255))
 const preview=await call('mirror_status')
 assert(preview.frame_available&&preview.mode==='preview')
 await page.screenshot({path:'build/panel-mirror.png'})
 // Reconfigure a privacy rectangle while frames are being published.
 const settingsPath=path.join(tmp,'settings.json')
 const original=fs.existsSync(settingsPath)?JSON.parse(fs.readFileSync(settingsPath,'utf8')):{}
 const pixel=async dark=>page.waitForFunction(d=>{
   const c=document.querySelector('canvas[data-ready="1"]')
   if(!c)return false
   const [r,g,b,a]=c.getContext('2d').getImageData(50,61,1,1).data
   return a===255&&(d?r+g+b<35:r+g+b>350)
 },dark,{timeout:6000})
 await pixel(false)
 const masks={'multicodexcursor.exe':[[18,28,150,120]]}
 fs.writeFileSync(settingsPath,JSON.stringify({...original,masks}))
 await pixel(true)
 fs.writeFileSync(settingsPath,JSON.stringify(original))
 await pixel(false)
 console.log('PASS active privacy mask add / remove verified on canvas pixels')
 await page.locator('[data-op=mirror-hidden]').click()
 await page.locator('canvas').waitFor({state:'detached'})
 console.log('PASS authenticated WebSocket, masked JPEG and hidden mode')
 if(!process.env.MCC_THEME_PYTHON)await page.screenshot({path:'build/panel-running.png'})
 await page.locator('[data-op=pause]').click()
 await page.locator('[data-op=resume]').waitFor()
 assert((await call('status')).paused)
 await page.locator('[data-op=resume]').click()
 await page.locator('[data-op=pause]').waitFor()
 assert(!(await call('status')).paused)
 await page.locator('article [data-op=agent]').click()
 await page.selectOption('#access','observe');await page.locator('[data-op=save]').click()
 await page.locator('dialog').waitFor({state:'hidden'})
 assert.equal(JSON.parse(fs.readFileSync(settingsPath,'utf8')).agents.main.access,'observe')
 await assert.rejects(call('pointer',{action:'click',x:48,y:130}),/Permission denied/)
 await page.locator('article [data-op=agent]').click()
 await page.selectOption('#access','approve');await page.locator('[data-op=save]').click()
 await page.locator('dialog').waitFor({state:'hidden'})
 await page.locator('[data-op=once]').click()
 await page.waitForTimeout(300)
 await call('pointer',{action:'click',x:48,y:130})
 await assert.rejects(call('pointer',{action:'click',x:48,y:130}),/Approve this action/)
 await page.locator('[data-op=stop]').click()
 await page.waitForTimeout(700);assert(!(await call('status')).bound)
 await call('close_desktop',{confirm:true})
 console.log('PASS panel: loopback auth, rendering, pause/resume, permissions, one-shot grant, stop')
})().catch(e=>{console.error(e);process.exitCode=1}).finally(async()=>{
 mcp.stdin.end();panel.kill();if(browser)await browser.close()
 fs.rmSync(tmp,{force:true,recursive:true,maxRetries:4})
})
