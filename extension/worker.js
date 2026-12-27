// One activeTab grant and native process per tab. No host permissions.
const links=new Map()
function revoke(id){
  const port=links.get(id)
  links.delete(id)
  if(port) port.disconnect()
}
chrome.tabs.onRemoved.addListener(revoke)
chrome.tabs.onUpdated.addListener((id,change)=>{
  if(change.status==='loading'||change.url)revoke(id)
})
chrome.runtime.onMessage.addListener((m,sender,reply)=>{
  if(sender.url!==chrome.runtime.getURL('pair.html'))return false
  revoke(m.id)
  if(m.action==='disconnect'){reply({message:'授权已撤销'});return false}
  ;(async()=>{
    const [tab]=await chrome.tabs.query({active:true,lastFocusedWindow:true})
    if(tab?.id!==m.id||!/^https?:/.test(tab.url)||!/^[\w-]{1,32}$/.test(m.agent))throw Error()
    const target={tabId:m.id}
    const [{documentId}]=await chrome.scripting.executeScript({target,func:()=>true})
    const port=chrome.runtime.connectNative('org.multicodexcursor.bridge')
    links.set(m.id,port)
    let ready=false
    port.onDisconnect.addListener(()=>{
      void chrome.runtime.lastError
      if(links.get(m.id)===port)links.delete(m.id)
      if(!ready)reply({message:'本机服务未连接，请检查扩展注册。'})
    })
    port.onMessage.addListener(async request=>{
      if(request.ready){
        ready=true
        reply({message:'已授权给 '+m.agent})
        return
      }
      try{
        const current=await chrome.tabs.get(m.id)
        if(current.url!==tab.url||links.get(m.id)!==port||request.agent_id!==m.agent)throw Error()
        if(current.active&&(await chrome.windows.get(current.windowId)).focused)throw Error()
        const [{result}]=await chrome.scripting.executeScript({
          target:{tabId:m.id,documentIds:[documentId]},func:operate,args:[request,tab.url]
        })
        port.postMessage(result||{error:'No result'})
      }catch{
        if(links.get(m.id)===port)port.postMessage({error:'Foreground, navigation or disconnected tab'})
      }
    })
    port.postMessage({agent_id:m.agent,origin:new URL(tab.url).origin})
  })().catch(()=>reply({message:'请在普通网页上授权。'}))
  return true
})
async function operate(r,url){
  const safe=()=>!document.hasFocus()&&location.href===url
  if(!safe()||typeof r.selector!=='string'||r.selector.length>512)return {error:'Unavailable'}
  function lookup(){
    const list=document.querySelectorAll(r.selector)
    if(list.length!==1)return null
    const el=list[0]
    if(!el.isConnected||el.closest('[inert],[hidden],[aria-hidden=true],iframe,object,embed,script,style,template')||
       !el.getClientRects().length||getComputedStyle(el).visibility!=='visible')return null
    const privateFields='input[type=password],input[type=file],input[autocomplete*=password],input[autocomplete*=cc-],input[autocomplete=one-time-code]'
    if(el.matches(privateFields)||el.querySelector(privateFields)||el.closest('form')?.querySelector(privateFields))return null
    return el
  }
  let e=lookup()
  if(r.action==='wait'&&!e){
    e=await new Promise(resolve=>{
      const end=value=>{clearTimeout(timer);observer.disconnect();resolve(value)}
      const observer=new MutationObserver(()=>{const n=lookup();if(n)end(n)})
      const timer=setTimeout(()=>end(null),Math.min(10000,r.timeout_ms??2500))
      observer.observe(document,{childList:true,subtree:true,attributes:true})
    })
  }
  if(!e||!safe())return {error:'Missing, ambiguous or private control'}
  if(r.action==='wait')return {matched:true}
  if(r.action==='read')return {tag:e.tagName,text:(e.innerText||'').slice(0,8000)}
  if(r.action==='table'&&e instanceof HTMLTableElement)return {rows:Array.from(e.rows).slice(0,50).map(row=>Array.from(row.cells).slice(0,16).map(c=>c.innerText.slice(0,100)))}
  if(e.matches(':disabled,[aria-disabled=true]'))return {error:'Disabled control'}
  if(r.action==='click'&&e.matches('button,[role=button],input[type=button],input[type=checkbox],a[href^="https://"],a[href^="/"]')){
    e.click()
    return {dispatched:true,verified:false}
  }
  if(r.action==='fill'&&(e instanceof HTMLTextAreaElement||(e instanceof HTMLInputElement&&['text','search'].includes(e.type)))&&!e.readOnly&&
     typeof r.value==='string'&&r.value.length<=4096&&e.value===r.expected_value&&
     !/pass|secret|otp|token|card|pin|cvc|code|user|login/i.test([e.name,e.id,e.autocomplete].join(' '))){
    const proto=e instanceof HTMLInputElement?HTMLInputElement.prototype:HTMLTextAreaElement.prototype
    Object.getOwnPropertyDescriptor(proto,'value').set.call(e,r.value)
    for(const event of ['input','change'])e.dispatchEvent(new Event(event,{bubbles:true}))
    return {dispatched:true,verified:e.isConnected&&e.value===r.value}
  }
  return {error:'Unsupported control or stale value'}
}
