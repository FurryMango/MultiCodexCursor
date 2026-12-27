'use strict'
const $=s=>document.querySelector(s), root=document.documentElement
const token=location.hash.slice(1)||sessionStorage.getItem('mcc')
if(token)sessionStorage.setItem('mcc',token)
history.replaceState(null,'','/')
const icons={
 overview:'M3 4h8v7H3z M15 4h6v7h-6z M3 15h8v5H3z M15 15h6v5h-6z',
 history:'M3 5v5h5 M3 10a9 9 0 1 1 1 7 M12 7v5l3 2',
 profiles:'M4 4h16v16H4z M4 9h16 M9 9v11', shield:'M12 3 4 6v5q0 7 8 10 8-3 8-10V6z M8 12l3 3 5-6',
 flows:'M4 3h6v6H4z M14 15h6v6h-6z M10 6h4a3 3 0 0 1 3 3v6',
 settings:'M4 6h8 M16 6h4 M4 12h3 M11 12h9 M4 18h9 M17 18h3 M16 6a2 2 0 1 1-4 0 2 2 0 1 1 4 0 M11 12a2 2 0 1 1-4 0 2 2 0 1 1 4 0 M17 18a2 2 0 1 1-4 0 2 2 0 1 1 4 0',
 pause:'M8 5v14 M16 5v14',resume:'M6 4v16l14-8Z',stop:'M5 5h14v14H5z',fold:'M3 5q0-2 2-2h14q2 0 2 2v14q0 2-2 2H5q-2 0-2-2z M9 3v18',
 mouse:'M5 3l15 10-7 1-4 7Z',ok:'M4 12l5 5L20 6', close:'M6 6l12 12 M6 18L18 6',more:'M5 12h.3 M12 12h.3 M19 12h.3',plus:'M12 5v14 M5 12h14'
}
const icon=(name,size=18)=>`<svg width="${size}" height="${size}" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="${name==='more'?3.6:1.65}" stroke-linecap="round" stroke-linejoin="round"><path d="${icons[name]}"/></svg>`
const pages={overview:'概览',history:'操作记录',flows:'工作流',profiles:'应用配置',shield:'权限与隐私',settings:'设置'}
const access={allow:'允许',observe:'仅观察',approve:'操作前确认',deny:'禁止访问'}
const status={completed:'已完成',running:'执行中',dispatched:'待核实',paused:'已暂停',uncertain:'结果未知',failed:'未完成',resumed:'已恢复',cancelled:'已取消'}
const reasons={takeover:'用户接管中',manual:'手动暂停',global:'全局暂停',foreground:'窗口在前台',input:'用户操作中'}
const esc=v=>String(v??'').replace(/[&<>"']/g,c=>'&#'+c.charCodeAt(0)+';')
const options=(values,current)=>Object.entries(values).map(([k,v])=>`<option value="${esc(k)}" ${current===k?'selected':''}>${esc(v)}</option>`).join('')
const btn=(op,id,label,cls='',title='')=>`<button class="${cls}" data-op="${op}" data-id="${esc(id)}" title="${esc(title)}" aria-label="${esc(title||label)}">${label}</button>`
const no=(title,hint)=>`<div class="empty"><h3>${title}</h3><p>${hint}</p></div>`
const line=(title,hint,action)=>`<div class="line"><div class="grow">${title}<div class="hint">${hint}</div></div><div class="right">${action}</div></div>`
let data,page='overview',busy=false,timer,save
const dialog=$('dialog')
const toast=s=>{clearTimeout(timer);$('#toast').textContent=s;$('#toast').hidden=false;timer=setTimeout(()=>$('#toast').hidden=true,3000)}
async function api(payload){
 const r=await fetch(payload?'/action':'/state',{method:payload?'POST':'GET',headers:{'X-MCC':token||'','Content-Type':'application/json'},body:payload?JSON.stringify(payload):undefined,cache:'no-store'})
 if(!r.ok)throw Error('请求被拒绝，请检查设置或用快捷键重新打开')
 return r.json()
}
async function send(payload){
 await api(payload);dialog.close();await refresh();toast('已更新')
}
function theme(){
 const t=data.settings.sync!==false?data.appearance:{}
 const dark=t.mode==='dark'||(t.mode!=='light'&&matchMedia('(prefers-color-scheme: dark)').matches)
 const name=dark?'dark':'light', base=dark?24:255
 root.classList.toggle('light',!dark);root.classList.toggle('reduce',t.motion==='reduce')
 root.style.fontSize=(t.uiFontSizePx||14)+'px'
 const y=t[name+'Theme']?.contrast??(dark?60:45)
 const c=Math.max(0,Math.min(255,base+Math.round((dark?60-y:y-45)*.36)))
 root.style.setProperty('--bg',`rgb(${c} ${c} ${c})`)
 const accent={blue:dark?'#65aaff':'#0875dc',green:'#16ad79',orange:'#e88437',pink:'#ee76a6',purple:'#a481f4',red:'#f57070',yellow:'#eeb649',teal:'#19bbae'}[t[name]]
 root.style.setProperty('--accent',accent||'')
 root.style.setProperty('--mono',(t.codeFontSizePx||12)+'px')
 root.style.setProperty('--content',(t.contentFontSizePx||15)+'px')
 root.style.setProperty('--pointer',t.pointer===false?'default':'pointer')
 root.style.setProperty('--zoom',t.zoom||1);document.body.style.zoom=t.zoom||1
}
function historyList(n){
 const rows=data.operations.slice(-n).reverse()
 if(!rows.length)return no('暂无操作记录','代理执行操作后，可在这里查看方式、耗时和结果。')
 return rows.map(o=>`<div class="line"><time>${new Date(o.at).toLocaleTimeString('zh-CN',{hour12:false})}</time><div class="grow">${esc(o.tool)} <small>· ${esc(o.agent)} ${esc(o.app)}</small>${n>5?`<div class="dim"><code>${esc(o.id)}</code> · ${esc(o.route||'—')}</div>`:''}</div><code class="dim">${o.duration??'—'} ms</code><span class="tag ${o.status==='completed'?'good':o.status==='failed'?'red':'warn'}">${status[o.status]||'—'}</span></div>`).join('')
}
const feeds=new Map()
const mirrors={hidden:'隐藏',preview:'面板预览',window:'独立窗口',pip:'画中画'}
function mirrorRow(a){
 const m=a.mirror
 if(!m)return ''
 const mode=m.mode
 const buttons=Object.entries(mirrors).map(([k,label])=>btn('mirror-'+k,a.id,label,k===mode?'selected':'')).join('')
 const onTop=mode==='pip'||m.topmost
 const floating=mode==='pip'||mode==='window'
 return `<section class="mirror"><div class="mirrorbar">
 ${m.takeover?'<b class="warn">用户已接管 · 在镜像中交还 AI</b>':`<div class="switch">${buttons}</div>
 ${floating?`<div class="right">${mode==='pip'?'':btn('pin',a.id,onTop?'取消置顶':'置顶','flat')}${btn('pass',a.id,m.click_through?'取消穿透':'鼠标穿透','flat')}</div>`:''}`}</div>
 ${mode==='hidden'?'':`<div class="feed"><canvas width="640" height="360" data-feed="${esc(a.binding)}" aria-label="${esc(a.agent)} 的实时预览"></canvas><span>正在连接预览…</span></div>
 <div class="detail"><span title="采集速率，不含光标重绘">采集 ${m.fps} FPS · ${esc(m.backend.toUpperCase())} · ${m.transport==='dxgi-shared'?'D3D11 共享纹理':m.transport==='cpu-dib'?'CPU':'待机'}</span><span>${m.click_through?'已启用鼠标穿透，在此取消后可接管':floating?'点击独立窗口右上角接管，Esc 交还':'只读预览，选择独立窗口可接管'}</span></div>`}
 </section>`
}
function drawFrame(canvas,feed){
 const f=feed.bitmap
 if(!f||performance.now()-feed.received>2400){
   canvas.dataset.ready='0'
   canvas.getContext('2d').clearRect(0,0,canvas.width,canvas.height)
   return
 }
 const [w,h,x,y,rgb]=feed.meta
 canvas.width=f.width;canvas.height=f.height
 const ctx=canvas.getContext('2d')
 ctx.drawImage(f,0,0)
 if(x<w&&y<h){
   ctx.translate(x*f.width/w,y*f.height/h)
   const path=new Path2D('M0 0L4 20L9 14L13 22L16 20L12 12L20 12Z')
   ctx.strokeStyle='white';ctx.lineWidth=2.5;ctx.stroke(path)
   ctx.fillStyle='#'+(rgb&0xffffff).toString(16).padStart(6,'0')
   ctx.fill(path)
 }
 canvas.dataset.ready='1'
}
function syncPreviews(){
 const wanted=new Map()
 if(!document.hidden)document.querySelectorAll('[data-feed]').forEach(canvas=>wanted.set(canvas.dataset.feed,canvas))
 for(const [id,f] of feeds)if(!wanted.has(id)){
   feeds.delete(id);f.socket.close();f.bitmap?.close()
 }
 for(const [id,canvas] of wanted){
   if(feeds.has(id)){
     const f=feeds.get(id);f.canvas=canvas;drawFrame(canvas,f);continue
   }
   const socket=new WebSocket('ws://'+location.host+'/preview/'+id,'mcc-'+token)
   socket.binaryType='arraybuffer'
   const f={socket,canvas,serial:0}
   feeds.set(id,f)
   socket.onclose=()=>{if(feeds.get(id)===f){f.bitmap?.close();f.bitmap=null;drawFrame(f.canvas,f);feeds.delete(id)}}
   socket.onmessage=async({data})=>{
     const version=++f.serial
     if(data.byteLength<=20){f.bitmap?.close();f.bitmap=null;drawFrame(f.canvas,f);return}
     const meta=new Uint32Array(data,0,5)
     let frame
     try{frame=await createImageBitmap(new Blob([data.slice(20)],{type:'image/jpeg'}))}catch{return}
     if(version!==f.serial||feeds.get(id)!==f){frame.close();return}
     f.bitmap?.close();f.bitmap=frame;f.meta=meta;f.received=performance.now();drawFrame(f.canvas,f)
   }
 }
}
document.addEventListener('visibilitychange',syncPreviews)
function agentRow(a){
 const id=a.id
 return `<div class="item"><div class="row"><div class="icon" style="color:#${esc(a.color)}">${icon('mouse',23)}</div><div class="grow"><h3>${esc(a.agent)} <small> / ${esc(a.app||'独立桌面')}</small></h3><span class="hint">${esc(a.task||a.action||'等待操作')} · ${a.desktop?'独立桌面':a.strict?'严格后台':'兼容模式'} · HWND ${a.hwnd}</span></div><div class="right">
 <span class="${a.paused?'warn':'good'}"><i class="dot"></i>${reasons[a.reason]||'已连接'}</span>
 ${a.hwnd&&!a.mirror?.takeover?btn(a.paused?'resume':'pause',id,icon(a.paused?'resume':'pause'),'square',a.paused?'恢复':'暂停')+btn('stop',id,icon('stop'),'square red','停止并解绑'):''}
 ${btn('agent',id,icon('settings'),'square','代理设置')}</div></div>
 <div class="detail"><code>${a.x}, ${a.y}</code><span>路径 · ${esc(a.route||'—')}</span><span>排队 · ${a.queue}</span><span>P95 · ${Math.round(a.p95)} ms</span>${a.action?'<span class="blue">'+esc(a.action)+'</span>':''}${a.risk?'<span class="warn">焦点风险</span>':''}${a.watch?'正在观察':''}${a.record?'正在记录点击':''}</div>
 ${mirrorRow(a)}
 ${a.hwnd&&(data.settings.approve_send||data.settings.apps?.[a.app]==='approve'||data.settings.agents?.[a.agent]?.access==='approve')?`<div class="row actions">${btn('once',id,'允许下一次操作')}${btn('minute',id,'允许 60 秒')}</div>`:''}</div>`
}
const idle=`<div class="empty"><svg viewBox="0 0 136 85" width="136" height="85" fill="none" stroke="var(--muted)" stroke-width="1.4"><g opacity=".55" transform="rotate(-9 57 40)"><rect x="24" y="10" width="73" height="49" rx="8"/><path d="M25 21h71"/></g><rect x="38" y="20" width="77" height="52" rx="8" fill="var(--side)"/><path d="M38 33h77 M46 27h2m3 0h2m3 0h2 M48 43h27M48 50h18" stroke-linecap="round"/><path d="M85 44l28 19-13 2-7 13z" stroke="var(--bg)" stroke-width="2.5" fill="var(--accent)" stroke-linejoin="round"/></svg>
<h3>还没有绑定窗口</h3><p>在 Codex 中让代理操作一个应用，绑定后就能在这里查看或暂停任务。</p></div>`
function render(){
 theme()
 const a=data.agents,s=data.settings,r=data.resources
 $('#running').innerHTML=a.length?'<small>当前代理</small>'+a.map(v=>`<button data-op="agent" data-id="${esc(v.id)}"><i class="dot ${v.paused?'warn':'good'}"></i>${esc(v.agent)}</button>`).join(''):''
 $('#connection').innerHTML='<i class="dot good"></i>本地服务已连接'
 $('#crumb').textContent=pages[page]
 $('#panic').disabled=false
 $('#panic').innerHTML=data.paused?icon('resume',15)+'恢复全部':icon('pause',15)+'全部暂停'
 $('#keys').innerHTML=data.registered?['Ctrl','Shift','Alt',data.hotkey].map(x=>'<kbd>'+esc(x)+'</kbd>').join(''):'快捷键未注册'
 document.querySelectorAll('[data-nav]').forEach(b=>b.classList.toggle('chosen',b.dataset.nav===page))
 let html=`<h1>${page==='overview'?'代理活动':pages[page]}</h1>`
 if(data.paused)html+='<div class="alert">所有代理已暂停。恢复后，手动暂停的代理仍会保持暂停。</div>'
 if(page==='overview'){
   const stats=[['已绑定窗口',a.filter(x=>x.hwnd).length,''],['暂停中',a.filter(x=>x.paused).length,''],['CPU 占用',r.cpu.toFixed(1),'%'],['内存占用',r.memory.toFixed(1),'MiB']]
   html+=`<div class="stats box">${stats.map(([label,value,unit])=>`<div class="stat"><span class="dim">${label}</span><strong>${value}<em>${unit}</em></strong></div>`).join('')}</div><h2>当前代理</h2>${a.length?'<div class="box">'+a.map(agentRow).join('')+'</div>':idle}<div class="row"><h2>最近操作</h2><div class="right">${btn('history','','查看全部','flat')}</div></div>${historyList(5)}`
 }
 if(page==='history')html+='<p>最近 100 条操作。待核实的操作请先检查实际结果，避免重复执行。</p><h2>时间线</h2>'+historyList(100)
 if(page==='flows')html+='<p>模板按应用版本和窗口尺寸匹配。通过 Codex 预览并确认后运行。</p><h2>本地模板</h2>'+(Object.entries(data.templates).map(([name,t])=>line(esc(name),t.steps.length+' 步 · '+t.width+' × '+t.height,btn('edit',name,'编辑')+btn('delete',name,'删除','flat red'))).join('')||no('暂无工作流','在 Codex 中开始录制窗口点击，或保存带参数的步骤。'))
 if(page==='profiles')html+=`<p>按版本和窗口类区分应用。新版本会重新积累结果。</p><div class="row actions">${btn('export','','导出配置')}${btn('import','','导入配置')}</div>`+(Object.entries(data.profiles).map(([k,v])=>{
   const stats=Object.values(v.routes||{}).flatMap(x=>Object.values(x))
   const sum=k=>stats.reduce((n,s)=>n+(s[k]||0),0)
   return line(esc(v.app)+' · '+esc(v.version),esc(v.class)+'　已核验 '+sum('verified')+'　焦点风险 '+sum('focus_risk'),btn('profile',k,({auto:'自动选择',accessibility:'辅助功能',background:'后台消息'})[v.preferred]||'自动选择')+btn('reset',k,'重置','flat'))
 }).join('')||no('暂无应用配置','首次绑定窗口后自动创建。'))
 if(page==='shield'){
   const names=new Set([...Object.keys(s.apps||{}),...Object.values(data.profiles).map(v=>v.app),'browser'])
   html+=line('发送聊天消息前确认','作用于 chat_control 的发送操作。',checkbox('approve_send',s.approve_send))
   html+=`<div class="row"><h2>应用权限</h2><div class="right">${btn('app','',icon('plus')+'添加应用')}</div></div>`
   for(const name of names)html+=line(esc(name),name==='browser'?'扩展已授权的标签页':(s.masks?.[name]?.length||0)+' 个截图遮挡区域',btn('app',name,access[s.apps?.[name]]||'允许'))
 }
 if(page==='settings'){
   const t=data.appearance
   html+='<h2>外观</h2>'+line('同步 Codex 个性化设置',t.mode?`${({dark:'深色',light:'浅色',system:'跟随系统'})[t.mode]} · 界面 ${t.uiFontSizePx}px · 代码 ${t.codeFontSizePx}px · 缩放 ${Math.round(100*(t.zoom||1))}%`:'未读取到外观配置，使用系统主题',checkbox('sync',s.sync!==false))
   html+='<h2>键盘快捷键</h2>'+line('打开控制面板',data.registered?'已注册':'未注册，请尝试其他按键',btn('shortcut','','Ctrl + Shift + Alt + '+esc(data.hotkey)))+line('紧急暂停所有代理',data.panicKey?'已注册':'未注册','<code>Ctrl + Shift + Alt + X</code>')
   html+='<h2>关于</h2>'+line('MultiCodexCursor','仅监听本机回环地址 · '+location.host,'<code>v'+esc(data.version)+'</code>')+line('本地数据','%LOCALAPPDATA%\\MultiCodexCursor','')
 }
 const target=$('#body')
 if(target.dataset.view!==page||target._markup!==html){
   const f=target.contains(document.activeElement)?document.activeElement.dataset:null
   target.innerHTML=html;target.dataset.view=page;target._markup=html
   if(f?.op)Array.from(target.querySelectorAll('[data-op]')).find(x=>x.dataset.op===f.op&&x.dataset.id===f.id)?.focus({preventScroll:true})
 }
 syncPreviews()
}
function checkbox(op,v){return `<input type="checkbox" aria-label="${op}" data-op="${op}" ${v?'checked':''}>`}
function form(title,body,cb){
 $('#modal').innerHTML=`<h2>${esc(title)}</h2>${body}<div id="error" class="red"></div><div class="row actions"><button data-op="dismiss">取消</button><button data-op="save" class="main">保存</button></div>`
 save=cb;dialog.showModal()
}
const select=(k,label,values,v)=>`<label for="${k}">${label}</label><select id="${k}">${options(values,v)}</select>`
const field=(k,label,v,type='text')=>`<label for="${k}">${label}</label><input id="${k}" value="${esc(v)}" type="${type}">`
function navigate(key){
 page=key;document.activeElement?.blur();$('main').scrollTop=0
 if(matchMedia('(max-width:750px)').matches)document.body.classList.remove('folded')
 render()
}
async function action(b){
 const {op,id}=b.dataset
 if(b.dataset.nav)return navigate(b.dataset.nav)
 if(op==='dismiss')return dialog.close()
 if(op==='save')return save()
 if(!data)return
 const agent=data.agents.find(v=>v.id===id),s=data.settings
 if(op==='history')return navigate('history')
 if(op?.startsWith('mirror-')||op==='pin'||op==='pass'){
   const m=agent.mirror
   const mode=op.startsWith('mirror-')?op.slice(7):m.mode
   return send({op:'mirror',id,binding:agent.binding,mode,slot:m.slot,
     topmost:op==='pin'?!m.topmost:mode==='pip'||(m.mode===mode&&m.topmost),
     click_through:op==='pass'?!m.click_through:mode===m.mode&&m.click_through})
 }
 if(['once','minute'].includes(op))return send({op:'grant',id,binding:agent.binding,once:op==='once'})
 if(['pause','resume','stop'].includes(op))return send({op:'control',id,binding:agent.binding,value:{pause:0,resume:1,stop:2}[op]})
 if(op==='sync'||op==='approve_send')return send({op,value:b.checked})
 if(op==='profile'){
 const p=data.profiles[id];return form(p.app,select('mode','下次绑定时优先使用',{auto:'自动选择',accessibility:'辅助功能',background:'后台消息'},p.preferred),()=>send({op:'profiles',id,value:$('#mode').value}))
 }
 if(op==='reset'&&confirm('重置这个版本的配置和历史统计？'))return send({op:'profiles',id,value:'reset'})
 if(op==='export'){
 const a=document.createElement('a');a.download='MCC-profiles.json';a.href=URL.createObjectURL(new Blob([JSON.stringify(data.profiles,null,2)],{type:'application/json'}));a.click();setTimeout(()=>URL.revokeObjectURL(a.href),500)
 }
 if(op==='import')return form('合并应用配置','<p>只导入你信任的配置。相同版本的本地统计将被覆盖。</p><input id="file" type="file" accept=".json">',async()=>send({op:'profiles',import:JSON.parse(await $('#file').files[0].text())}))
 if(op==='delete'&&confirm('删除此模板？'))return send({op:'template',id,value:null})
 if(op==='edit')return form(id,`<p>用参数替代输入文本。保存后仍需通过代理确认执行。</p><textarea id="steps" rows="15">${esc(JSON.stringify(data.templates[id].steps,null,2))}</textarea>`,()=>send({op:'template',id,value:JSON.parse($('#steps').value)}))
 if(op==='shortcut')return form('打开控制面板',field('key','Ctrl + Shift + Alt + 字母（X 已保留）',data.hotkey),()=>send({op:'hotkey',value:$('#key').value.toUpperCase()}))
 if(op==='app')return form('应用权限',field('exe','进程文件名',id)+select('access','权限',access,s.apps?.[id])+`<label for="mask">截图遮挡区域 · 客户区物理像素 [x, y, 宽, 高]</label><textarea id="mask">${esc(JSON.stringify(s.masks?.[id]||[]))}</textarea><small>示例　[[10,20,160,40]]　仅影响截图和视觉分析，不遮挡辅助功能文本。</small>`,()=>send({op,id:$('#exe').value.trim().toLowerCase(),value:{access:$('#access').value,masks:JSON.parse($('#mask').value)}}))
 if(op==='agent'){
 const v=s.agents?.[agent.agent]||{}
 return form(agent.agent,select('access','此代理的权限',access,v.access)+'<div class="pair"><div>'+select('speed','动画速度',{smooth:'平滑',fast:'快速',instant:'即时'},agent.speed)+'</div><div>'+field('color','光标颜色','#'+agent.color,'color')+'</div></div>'+field('budget','计划最多步骤（1–64）',v.max_steps||64,'number')+field('idle','空闲后解绑（秒，0 为关闭）',v.idle_seconds||0,'number'),()=>send({op,id:agent.agent,value:{access:$('#access').value,speed:$('#speed').value,color:$('#color').value.slice(1),max_steps:+$('#budget').value,idle_seconds:+$('#idle').value}}))
 }
}
async function refresh(){
 if(busy)return
 busy=true
 try{data=await api();render()}catch{ $('#connection').textContent='本地服务未连接';$('#panic').disabled=true;if(!data)$('#body').innerHTML=no('无法连接本机服务','请按 Ctrl + Shift + Alt + C 重新打开。') }
 finally{busy=false}
}
$('nav').innerHTML=Object.keys(pages).filter(k=>k!=='settings').map(k=>`<button data-nav="${k}">${icon(k)}${pages[k]}</button>`).join('')
$('#settings').innerHTML=icon('settings')+'设置'
$('#fold').innerHTML=icon('fold')
$('#fold').onclick=()=>document.body.classList.toggle('folded')
$('#panic').onclick=()=>send({op:'panic',value:!data.paused}).catch(e=>toast(e.message))
document.addEventListener('click',async e=>{
 const b=e.target.closest('[data-op],[data-nav]')
 if(!b)return
 try{await action(b);b.blur()}catch(err){if(dialog.open)$('#error').textContent=err.message;else toast(err.message)}
})
refresh();setInterval(refresh,1200)
