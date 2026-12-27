// Exercise the real extension function in a disposable local page, without a browser grant.
const {chromium}=require('playwright'),fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict')
const src=fs.readFileSync(path.resolve(__dirname,'../extension/worker.js'),'utf8')
const operate=src.slice(src.indexOf('async function operate'))
;(async()=>{
 const b=await chromium.launch({channel:'msedge',headless:true})
 try{
  const c=await b.newContext(),page=await c.newPage()
  await page.setContent('<form><input type=password></form><input id=q><h1>Ready</h1><table><tr><td>row</td></tr></table><button onclick="this.textContent=\'ok\'">Run</button>')
  await page.addScriptTag({content:operate})
  const call=(action,selector,opts={})=>page.evaluate(r=>operate(r,location.href),{action,selector,...opts})
  // Focus is emulated in this unit test because Playwright's headless pages always report focus.
  await page.evaluate(()=>{document.hasFocus=()=>true})
  assert((await call('read','h1')).error)
  await page.evaluate(()=>{document.hasFocus=()=>false})
  assert((await call('read','input[type=password]')).error)
  assert.equal((await call('read','h1')).text,'Ready')
  assert((await call('fill','#q',{expected_value:'',value:'demo'})).verified)
  assert((await call('fill','#q',{expected_value:'',value:'other'})).error)
  assert((await call('click','button')).dispatched)
  assert.equal(await page.textContent('button'),'ok')
  assert.deepEqual((await call('table','table')).rows,[['row']])
  await page.evaluate(()=>{setTimeout(()=>document.body.append(document.createElement('address')),250)})
  assert((await call('wait','address')).matched)
  console.log('PASS DOM lookup, private field refusal, focus guard, fill, click, table and mutation wait')
 }finally{await b.close()}
})().catch(e=>{console.error(e);process.exitCode=1})
