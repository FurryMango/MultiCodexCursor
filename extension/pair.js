for (const action of ['connect','disconnect']) {
  document.getElementById(action).onclick=async()=>{
    const agent=document.querySelector('#agent')
    if (!agent.reportValidity())return
    const [tab]=await chrome.tabs.query({active:true,currentWindow:true})
    const result=await chrome.runtime.sendMessage({action,agent:agent.value,id:tab.id})
    document.querySelector('#status').textContent=result?.message||'连接失败'
  }
}
