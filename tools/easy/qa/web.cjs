// Chrome + Playwright. Only an in-memory SLIP peer is exposed. No physical devices.
const { chromium }=require('playwright');
const fs=require('node:fs'), path=require('node:path'), http=require('node:http');
const assert=require('node:assert/strict'), crypto=require('node:crypto'), {inflateSync}=require('node:zlib');
const doc=path.resolve(process.argv[2]||path.join(__dirname,'../../../docs'));
const prefix='/Godox-Square-Remote/';
const firmware=fs.readFileSync(path.join(doc,JSON.parse(fs.readFileSync(path.join(doc,'manifest.json'))).builds[0].parts[0].path));
const digest=b=>crypto.createHash("md5").update(b).digest('hex');
const server=http.createServer((req,res)=>{
  const url=new URL(req.url,'http://127.0.0.1');
  const key=url.pathname.slice(prefix.length)||'index.html';
  const item=path.resolve(doc,key);
  if(!url.pathname.startsWith(prefix)||!item.startsWith(doc+path.sep)||!fs.existsSync(item)||fs.statSync(item).isDirectory()){
    res.writeHead(404).end();return;
  }
  const mime={'.html':'text/html; charset=utf-8','.css':'text/css','.js':'text/javascript','.json':'application/json','.svg':'image/svg+xml','.txt':'text/plain; charset=utf-8'};
  res.writeHead(200,{'Content-Type':mime[path.extname(key)]||'application/octet-stream','Cache-Control':'no-store'});
  res.end(fs.readFileSync(item));
});
const FLASH=0x400000;
const blank=digest(Buffer.alloc(FLASH,255));
const extraBlank=[
  'blank-pending','blank-enter','blank-fake','blank-uncheck','blank-retry','blank-script','blank-expiry',
  'blank-pagehide','blank-late-cancel','blank-lost-recheck','blank-late-swap','blank-final-swap',
  'blank-vid','blank-capacity','blank-check-fail','blank-check-error'
];
const beforePrompt=['blank-pre-swap','blank-pre-lost','stale-result','copied-result'];
const occupiedCases=[
  'nonempty','data-only','overwrite-cancel','uncheck','expiry','retry','swap-loaded',
  'change-loaded','remove-loaded','change-during-read','erase-fails','still-dirty',
  'lost-after-erase','switch-after-erase','capacity-changed','broken-after-erase','post-verify',
  'same','other-usb','paired','old-nvs','ble-nvs','touch','other-slot','bad-layout',
  'bad-response','bad-trailer','different-reads','read-failed','bad-app-md5'
];
// Reuse the real SLIP fault simulations with different initial flash contents.
// The original known-board cases must still leave the board untouched by default.
const known={
  same:'相同 USB 应用（V24.1）','other-usb':'USB 固件',paired:'BLE 固件',
  'old-nvs':'历史控光配置','ble-nvs':'BLE 配置','other-slot':'BLE 固件',
  'square-light':'Square Light 固件'
};
const squareCases={
  ...Object.fromEntries(Object.keys(known).map(board=>[board,{board,action:'default'}])),
  'square-board-only':{action:'board-only'},'square-erase-only':{action:'erase-only'},
  'square-fake':{action:'fake'},'square-script':{action:'script'},
  'square-uncheck':{action:'uncheck'},'square-cancel':{action:'cancel'},
  'square-expiry':{action:'expiry'},'square-disconnect':{action:'disconnect'},
  'square-late-cancel':{action:'late-cancel'},'square-late-expiry':{action:'late-expiry'},
  'square-late-revoke':{action:'late-revoke',message:'确认已失效'},
  'square-delayed-timer':{action:'delayed-timer'},
  'square-reselect':{action:'reselect'},
  'square-swap':{fault:'swap-loaded',message:'发生变化'},
  'square-changed':{fault:'change-loaded',message:'发生变化'},
  'square-capacity':{fault:'capacity-changed',message:'发生变化'},
  'square-vid':{fault:'blank-vid',message:'发生变化'},
  'square-still-dirty':{fault:'still-dirty',erase:true,message:'清空结果未确认'},
  'square-after-swap':{fault:'switch-after-erase',erase:true,message:'清空结果未确认'},
  'square-erase-fails':{fault:'erase-fails',erase:true,message:'清空结果未确认'},
  'square-ble-write':{write:true},'square-usb-write':{board:'other-usb',write:true},
  'square-same-write':{board:'same',write:true},'square-nvs-write':{board:'old-nvs',write:true},
  'square-ble-nvs-write':{board:'ble-nvs',write:true},'square-slot-write':{board:'other-slot',write:true},
  'square-16mb':{fault:'large',block:'4 MB Flash'},
  'square-c3':{fault:'c3',block:'不是 ESP32-S3'},
  'square-secure':{fault:'secure',block:'安全'},'square-encrypted':{fault:'encrypted',block:'安全'},
  'square-secure-download':{block:'安全'},
  'square-touch-slot':{board:'touch-slot',block:'方屏'},
  'square-bad-layout':{board:'bad-same',block:'原分区'},
  'square-copied-result':{fault:'copied-result',block:'已取消'},
  'square-no-consent':{block:'确认已失效'}
};
function fixture(scenario){
  const loaded=occupiedCases.includes(scenario)||['bad-same','touch-slot','square-light'].includes(scenario);
  const b=Buffer.alloc(FLASH,255);
  const desc=(off,name)=>{
    firmware.copy(b,off,0x10000,0x10100);
    b.fill(0,off+80,off+112);b.write(name,off+80,'ascii');
  };
  if(loaded){
    // A different 4MB program, with an ordinary factory image at 0x10000.
    firmware.copy(b,0,0,0x9000);
    desc(0x10000,'blink');
    b.write('arbitrary pre-existing bytes',0x20000);
    b.write('tail marker',FLASH-16);
    if(scenario==='data-only')b.fill(255,0,FLASH-16);
    if(['same','bad-same'].includes(scenario)){
      firmware.copy(b);
      b[0x9080]=19; // simulate user-changed NVS, same application
    }
    if(['other-usb','touch-slot'].includes(scenario))desc(0x10000,'square_usb');
    if(scenario==='square-light')desc(0x10000,'square_light');
    if(scenario==='paired')desc(0x10000,'square_ble_v1');
    if(scenario==='touch')desc(0x10000,'sr_txinit_probe');
    if(['old-nvs','ble-nvs'].includes(scenario)){
      firmware.copy(b,0xe000,0x9000,0xa000);
      b.write(scenario==='old-nvs'?'pad23\0':'sqble1\0',0xe048);
    }
    if(['other-slot','touch-slot'].includes(scenario)){
      b.writeUInt32LE(0x100000,0x8048);
      b.copy(b,0x8060,0x8040,0x8060);
      b.writeUInt32LE(0x110000,0x8064);
      desc(0x110000,scenario==='touch-slot'?'sr_txinit_probe':'square_ble_v1');
    }
    if(['bad-layout','bad-same'].includes(scenario))b.writeUInt32LE(0xff0000,0x8048);
  }
  const metadata={};
  for(const [off,num] of [[0x10000,256],[0x8000,0x7000],[0x110000,256]]){
    const bytes=b.subarray(off,off+num);
    metadata[off]={md5:digest(bytes),raw:bytes.toString('base64'),len:num};
  }
  return {scenario,blank,initial:loaded?digest(b):blank,ok:digest(firmware),
     app:digest(b.subarray(65536,firmware.length)),appLen:firmware.length-65536,metadata};
}
function virtualPort({scenario,blank,initial,ok,app,appLen,metadata,followups}) {
  const metrics=window.mock={writes:0,bytes:0,erase:0,opens:0,closed:0,probes:0,full:0,reads:0,
    commands:[],chunks:[],selected:0,acks:0,events:[],unexpected:[]};
  const fromHex=s=>s.match(/../g).map(x=>parseInt(x,16));
  metrics.accepted=0;
  metrics.finalIdentity=0;
  metrics.dialogs=[];
  document.addEventListener('click',e=>{
    if(e.target.id==='write' && e.isTrusted) metrics.accepted++;
  },true);
  document.addEventListener('DOMContentLoaded',()=>{
    const panel=document.getElementById('device');
    new MutationObserver(()=>{
      if(panel.dataset.mode)metrics.dialogs.push(panel.dataset.mode);
    }).observe(panel,{attributes:true,attributeFilter:['data-mode']});
  });
  if(scenario==='expiry'||scenario==='blank-expiry'){
    const timer=window.setTimeout.bind(window);
    window.setTimeout=(f,n,...args)=>timer(f,n===90000?650:n,...args);
  }
  if(['square-expiry','square-late-expiry'].includes(scenario)){
    const timer=window.setTimeout.bind(window);
    window.setTimeout=(f,n,...args)=>{
      if(n===90000)window.expireReview=f;
      return timer(f,n,...args);
    };
  }
  const toU32=(p,k)=>new DataView(p.buffer,p.byteOffset).getUint32(k,true);
  const u32=i=>[i&255,(i>>>8)&255,(i>>>16)&255,i>>>24];
  function encode(p) {
    const a=[192]; for (const b of p) b===192?a.push(219,220):b===219?a.push(219,221):a.push(b);
    return new Uint8Array([...a,192]);
  }
  function decode(p) {
    const a=[]; for(let i=1;i<p.length-1;i++)a.push(p[i]===219?(p[++i]===220?192:219):p[i]);return new Uint8Array(a);
  }
  class Port extends EventTarget {
    getInfo(){return {usbVendorId:scenario==='wrongvendor'?0x1234:0x303a,usbProductId:scenario==='wrongusb'||(scenario==='blank-vid'&&metrics.accepted)?0x999:0x1001};}
    async open(){
      metrics.opens++;
      if(scenario==='busy')throw new DOMException('Busy','NetworkError');
      this.readable=new ReadableStream({start:c=>this.inbox=c});
      this.writable=new WritableStream({write:bytes=>this.reply(decode(bytes))});
    }
    async close(){this.readable=this.writable=null;metrics.closed++;}
    async setSignals(){}
    nextPacket(){
      const q=this.pending;
      if(q.index<q.raw.length){
        const end=Math.min(q.index+4096,q.raw.length);
        this.inbox.enqueue(encode(q.raw.subarray(q.index,end)));
        q.index=end;
      }else{
        this.inbox.enqueue(encode(fromHex(scenario==='bad-trailer'?'ff'.repeat(16):q.md5)));
        this.pending=null;
      }
    }
    reply(p){
      if(this.pending){
        if(p.length!==4||toU32(p,0)!==this.pending.index)metrics.unexpected.push('READ_FLASH ACK');
        metrics.acks++;
        this.nextPacket();
        return;
      }
      let op=p[1], val=0, data=[],code=0;
      metrics.commands.push(op);
      if(op===8) val=1;
      if(op===20) data=[...u32(scenario==='secure'?1:scenario==='square-secure-download'?4:0),scenario==='encrypted'?1:0,...Array(7).fill(0),...u32(scenario==='c3'?5:9),...u32(1)];
      if(op===10){
        const reg=toU32(p,8);
        if(reg===0x60007044&&metrics.full>=2)metrics.finalIdentity++;
        const changed=(['swap','swap-loaded'].includes(scenario)&&metrics.accepted)||
          (scenario==='blank-pre-swap'&&metrics.full===1)||
          (scenario==='blank-late-swap'&&metrics.finalIdentity>=1)||
          (scenario==='blank-final-swap'&&metrics.finalIdentity>=2)||
          (scenario==='switch-after-erase'&&metrics.erase);
        val=({0x60007044:scenario==='badmac'?0:changed?2:1,0x60007048:scenario==='badmac'?0:5,
              0x60007054:scenario==='badram'?8:scenario==='no-ram'?0:16,
              0x60002058:scenario==='large'||(scenario==='blank-capacity'&&metrics.accepted)||(scenario==='capacity-changed'&&metrics.full>=2)?0x1840ef:0x1640ef,
              0x3fcef14c:3})[reg]||0;
      }
      if(op===19){
        const start=toU32(p,8),len=toU32(p,12);
        metrics.probes++;
        let value='11'.repeat(16);
        if(start===0 && len===4194304){
          metrics.full++;
          value=metrics.erase&&scenario!=='still-dirty'?blank:initial;
          if((scenario==='dirty'&&metrics.full>1)||(scenario==='change-loaded'&&metrics.full===3)||
              (scenario==='change-during-read'&&metrics.full===2))value='ab'.repeat(16);
          if(scenario==='bad-response'||(scenario==='blank-check-fail'&&metrics.full===2))value='00'.repeat(16);
          if(scenario==='blank-check-error'&&metrics.full===2)code=1;
          if((scenario==='blank-pre-lost'&&metrics.full===1)||(scenario==='blank-lost-recheck'&&metrics.full===2)){
            this.dispatchEvent(new Event('disconnect'));
          }
          metrics.events.push(value===blank?'empty':'occupied');
        }else if(start===65536&&len===appLen){
          value=scenario==='bad-app-md5'?'00'.repeat(16):app;
          metrics.events.push('check-app');
        }else if(start===0&&len===appLen+65536&&metrics.writes){
          metrics.events.push('verify');
          value=['readback','post-verify'].includes(scenario)?'11'.repeat(16):ok;
        }else if(metadata[start]?.len===len) value=metadata[start].md5;
        else metrics.unexpected.push('MD5 region');
        data=fromHex(value);
      }
      if(op===0xd2){
        const start=toU32(p,8),n=toU32(p,12),meta=metadata[start];
        metrics.reads++;
        if(!meta||meta.len!==n||toU32(p,16)!==4096)metrics.unexpected.push('read range');
        if(scenario==='read-failed')code=1;
        else{
          const raw=Uint8Array.from(atob(meta.raw),v=>v.charCodeAt(0));
          if(scenario==='different-reads'&&metrics.reads===2)raw[80]^=1;
          this.pending={raw,index:0,md5:meta.md5};
        }
      }
      if(op===16){metrics.writes++;metrics.offset=toU32(p,20);metrics.events.push('write');}
      if(op===17){
        if(['broken','broken-after-erase'].includes(scenario)) code=1;
        metrics.chunks.push(btoa(String.fromCharCode(...p.slice(24))));
        metrics.bytes+=p.length-24;
      }
      if(op===0xd0){
        metrics.erase++;
        metrics.events.push('erase');
        if(scenario==='erase-fails')code=1;
        if(scenario==='lost-after-erase')this.dispatchEvent(new Event('disconnect'));
      }
      if([0xd1,2,3].includes(op))metrics.unexpected.push('other erase/write');
      const payload=[...data,code,0],response=encode([1,op,payload.length,0,...u32(val),...payload]);
      if(op===19 && ((scenario==='blank-pending'&&metrics.full===1)||
                    (['square-late-cancel','square-late-expiry','square-late-revoke'].includes(scenario)&&metrics.full===3)||
                    (scenario==='blank-late-cancel'&&metrics.full===2))){
        window.releaseDigest=()=>{window.releaseDigest=null;this.inbox.enqueue(response);};
        return;
      }
      for(let i=0;i<(op===8?8:1);i++)this.inbox.enqueue(response);
      if(this.pending)this.nextPacket();
      if(op===6)this.inbox.enqueue(encode([79,72,65,73]));
    }
  }
  Object.defineProperty(navigator,'serial',{value:scenario==='unsupported'?undefined:{
    async requestPort(options){
      metrics.selected++;
      if(followups && metrics.selected>1)({initial,app,metadata}=followups[metrics.selected-2]);
      if(scenario==='noport')throw new DOMException('Cancelled','NotFoundError');
      const filter=options.filters[0];if(filter.usbVendorId!==0x303a||filter.usbProductId!==0x1001)throw Error('filter');
      const port=new Port();
      window.losePort=()=>port.dispatchEvent(new Event('disconnect'));
      return port;
    }}});
}
async function run(browser,origin,scenario) {
  const square=squareCases[scenario], board=square?.board||'paired';
  const fault=square?.fault||scenario;
  const p=await browser.newPage({viewport:{width:1280,height:920}});
  p.setDefaultTimeout(8000);
  const errors=[];
  let binaryRequests=0, manifests=0;
  p.on('pageerror',e=>errors.push(String(e)));
  p.on('response',r=>{if(r.status()!==200&&!(r.status()===404&&['file404','nomani'].includes(scenario)))errors.push('HTTP '+r.status()+' '+r.url())});
  await p.route('**/*',async route=>{
    const url=route.request().url();
    if(!url.startsWith(origin+prefix)){errors.push('non-local request');return route.abort()}
    if(['stale-result','copied-result','square-no-consent'].includes(fault) && url.endsWith('/connect.js')){
      const source=fs.readFileSync(path.join(doc,'flash/connect.js'),'utf8');
      const replacement=fault==='stale-result'?'request.mode':fault==='square-no-consent'?'request':'({...request})';
      const script=source.replace('request=>confirmInstall(task,request)','request=>'+replacement);
      assert.notEqual(source,script);
      return route.fulfill({contentType:'text/javascript',body:script});
    }
    if(url.endsWith('.bin'))binaryRequests++;
    if(url.endsWith('/manifest.json'))manifests++;
    if(scenario==='corrupt'&&url.endsWith('.bin')){
      const damaged=Buffer.from(firmware);
      damaged[damaged.length-256]^=0x80;
      return route.fulfill({body:damaged});
    }
    if(scenario==='truncated'&&url.endsWith('.bin'))return route.fulfill({body:firmware.subarray(0,65540)});
    if(scenario==='ble'&&url.endsWith('/manifest.json')){
      const m=JSON.parse(fs.readFileSync(path.join(doc,'manifest.json')));
      m.builds[0].parts[0].path='flash/firmware/bluetooth.bin';
      return route.fulfill({json:m});
    }
    if(scenario==='file404'&&url.endsWith('.bin'))return route.fulfill({status:404,body:'missing'});
    if(scenario==='nomani'&&url.endsWith('/manifest.json'))return route.fulfill({status:404,body:'missing'});
    if(scenario==='offset'&&url.endsWith('/manifest.json')){
      const m=JSON.parse(fs.readFileSync(path.join(doc,'manifest.json')));
      m.builds[0].parts[0].offset=65536;
      return route.fulfill({json:m});
    }
    if(scenario==='manifest'&&url.endsWith('/manifest.json'))return route.fulfill({json:{builds:[]}});
    return route.continue();
  });
  const image=fixture(square?board:scenario);
  image.scenario=fault;
  if(square?.action==='reselect') image.followups=['nonempty','ok',board].map(fixture);
  await p.addInitScript(virtualPort,image);
  try{
    await p.goto(origin+prefix);
    assert.equal(await p.evaluate(()=>window.mock.selected),0);
    assert.equal(await p.locator('#choose').isDisabled(),true);
    if(scenario==='unsupported'){
      await p.locator('[install-unsupported]').waitFor();assert.equal(await p.locator('#model').isVisible(),false);assert.deepEqual(errors,[]);console.log('PASS unsupported');return;
    }
    await p.waitForFunction(()=>['ready','error'].includes(document.getElementById('status').dataset.kind));
    const preflight={corrupt:'校验失败',truncated:'校验失败',manifest:'清单不匹配',offset:'清单不匹配',ble:'清单不匹配',nomani:'无法读取',file404:'固件下载失败'};
    assert.equal(manifests,1);
    if(preflight[scenario]){
      const message=await p.innerText('#status');
      assert.ok(message.includes(preflight[scenario]),message);
      assert.ok(await p.locator('#model').isDisabled());
      assert.ok(await p.locator('#choose').isDisabled());
      assert.equal(await p.evaluate(()=>window.mock.selected),0);
      assert.equal(binaryRequests,['file404','corrupt','truncated'].includes(scenario)?1:0);
      assert.deepEqual(errors,[]);
      console.log('PASS',scenario,'blocked before port selection');
      return;
    }
    assert.equal(await p.locator('#status').getAttribute('data-kind'),'ready');
    if(scenario==='ok'){
      await p.click('a[href="#hardware"]');
      assert.ok(await p.locator('#hardware p').isVisible());
      await p.locator('#hardware summary').click();
      await p.evaluate(()=>{history.replaceState({},'',location.pathname);scrollTo(0,0)});
    }
    if(scenario==='ok'&&process.env.SHOTS){
      await p.screenshot({path:path.join(process.env.SHOTS,'page.png'),fullPage:true});
      for(const width of [320,375,740,768,1024]){
        await p.setViewportSize({width,height:840});
        assert.equal(await p.evaluate(()=>document.documentElement.scrollWidth>innerWidth),false);
        if(width===375)await p.screenshot({path:path.join(process.env.SHOTS,'narrow.png')});
      }
      await p.setViewportSize({width:1280,height:920});
    }
    const choose=async()=>{await p.check('#model');await p.click('#choose');};
    const done=async()=>p.waitForFunction(()=>!document.getElementById('model').disabled && !document.getElementById('model').checked,{}, {timeout:25000});
    const idle=async()=>assert.deepEqual(await p.evaluate(()=>[mock.writes,mock.erase]),[0,0]);
    const write=p.locator('#write'), box=p.locator('#overwrite');
    const physical=p.locator('#squareBoard'), erase=p.locator('#squareErase');
    const squareFlow=square && !square.block;
    const blankFlow=[...extraBlank,'ok','no-ram','dirty','cancel','swap','disconnect','readback','broken'].includes(scenario);
    const replaceFlow=['nonempty','data-only','overwrite-cancel','uncheck','expiry','retry','swap-loaded','change-loaded',
      'remove-loaded','erase-fails','still-dirty','lost-after-erase','switch-after-erase','capacity-changed',
      'broken-after-erase','post-verify'].includes(scenario);
    await choose();
    if(squareFlow){
      const {action}=square;
      const fresh=async()=>{
        await physical.waitFor();await idle();
        assert.ok(await erase.isVisible() && await erase.isEnabled() && await physical.isEnabled());
        assert.ok(!await physical.isChecked() && !await erase.isChecked() && await write.isDisabled());
        assert.equal(await p.evaluate(()=>document.activeElement.id),'cancel');
        assert.equal(await write.innerText(),'清空并刷入');
        assert.ok(!await box.isVisible() && await box.isDisabled());
        assert.ok(!await p.isVisible('#blankCheck') && await p.isDisabled('#blankCheck'));
        assert.ok((await p.innerText('#squareKind')).includes(known[board]));
        assert.match(await p.innerText('#squareLoss'),/整片 4 MB Flash.*无法撤销.*固件.*CH.*ID.*预设.*配对/);
        assert.match(await p.innerText('#squareReview'),/4 MB ESP32-S3 SuperMini 无屏板.*16 MB 方屏[\s\S]*备份.*V24\.1 USB.*CH01 .*ID 关闭/);
      };
      await fresh();
      assert.deepEqual(await p.evaluate(()=>mock.events),['occupied','check-app','occupied']);
      if(scenario==='paired'){
        for(const width of [320,375,768,1024]){
          await p.setViewportSize({width,height:840});
          assert.equal(await p.evaluate(()=>document.documentElement.scrollWidth>innerWidth),false);
          if(process.env.SHOTS && width===375)await p.locator('#device').screenshot({path:path.join(process.env.SHOTS,'square-narrow.png')});
        }
        await p.setViewportSize({width:1280,height:920});
        if(process.env.SHOTS)await p.screenshot({path:path.join(process.env.SHOTS,'square.png')});
      }
      if(action==='default')await p.keyboard.press('Enter');
      else if(action==='erase-only'||action==='board-only'||action==='fake'){
        if(action==='fake')await p.evaluate(()=>{
          const el=document.getElementById('squareErase');
          el.checked=true;el.dispatchEvent(new Event('change'));
        });
        await (action==='erase-only'?erase:physical).check();
        assert.ok(await write.isDisabled());
        // Even forcing the button enabled must not count as a second trusted check.
        await write.evaluate(el=>el.disabled=false);
        await write.click();await idle();
        assert.ok(await physical.isVisible());
        await p.click('#cancel');
      }else{
        await physical.check();
        assert.ok(await write.isDisabled());
        await erase.check();
        assert.ok(await write.isEnabled());await idle();
        if(action==='uncheck'){
          for(const check of [physical,erase]){
            await check.uncheck();assert.ok(await write.isDisabled());await idle();
            await check.check();assert.ok(await write.isEnabled());
          }
          await p.click('#cancel');
        }else if(action==='script'){
          await write.evaluate(el=>el.click());await idle();
          assert.ok(await physical.isVisible());await p.click('#cancel');
        }else if(action==='cancel')await p.click('#cancel');
        else if(action==='disconnect')await p.evaluate(()=>window.losePort());
        else if(action==='expiry')await p.evaluate(()=>window.expireReview());
        else if(action==='delayed-timer'){
          // Simulate a throttled background tab before any more transport calls.
          await p.evaluate(()=>{const now=Date.now();Date.now=()=>now+90001;});
          await write.click();
        }
        else if(action==='reselect'){
          for(const id of ['overwrite','blankCheck','squareBoard']){
            await p.click('#cancel');await done();await idle();await choose();
            const check=p.locator('#'+id);
            await check.waitFor();
            assert.ok(!await check.isChecked() && await write.isDisabled());
            if(id==='squareBoard')await fresh();
            else{
              assert.ok(!await physical.isChecked() && !await erase.isChecked());
              assert.ok(await physical.isDisabled() && await erase.isDisabled());
              await check.check();assert.ok(await write.isEnabled());
            }
          }
          await p.click('#cancel');
        }else{
          await write.click();
          if(['late-cancel','late-expiry','late-revoke'].includes(action)){
            await p.waitForFunction(()=>Boolean(window.releaseDigest));
            await idle();assert.ok(await write.isDisabled());
            if(action==='late-cancel')await p.click('#cancel');
            else if(action==='late-expiry')await p.evaluate(()=>window.expireReview());
            else await erase.evaluate(el=>el.checked=false);
            await p.evaluate(()=>window.releaseDigest());
          }
        }
      }
    }else if(blankFlow){
      const check=p.locator('#blankCheck');
      if(scenario==='blank-pending'){
        await p.waitForFunction(()=>Boolean(window.releaseDigest));
        await idle();
        assert.equal(await p.locator('#confirm').isVisible(),false);
        assert.equal(await check.isVisible(),false);
        await p.evaluate(()=>window.releaseDigest());
      }
      await check.waitFor();await idle();
      assert.deepEqual(await p.evaluate(()=>mock.events),['empty']);
      assert.equal(await box.isVisible(),false);
      assert.ok(await box.isDisabled());
      assert.ok(!await check.isChecked() && await write.isDisabled());
      assert.equal(await write.innerText(),'确认刷入');
      assert.match(await p.innerText('#blankReview'),/已确认整片为空[\s\S]*全部 4 MB[\s\S]*V24.1 USB/);
      assert.equal(await p.evaluate(()=>document.activeElement.id),'cancel');
      if(scenario==='ok' && process.env.SHOTS){
        await p.screenshot({path:path.join(process.env.SHOTS,'blank.png')});
        for(const width of [320,375,768,1024]){
          await p.setViewportSize({width,height:840});
          assert.equal(await p.evaluate(()=>document.documentElement.scrollWidth>innerWidth),false);
          if(width===375)await p.locator('#device').screenshot({path:path.join(process.env.SHOTS,'blank-narrow.png')});
        }
        await p.setViewportSize({width:1280,height:920});
      }
      if(scenario==='cancel' || scenario==='blank-pending')await p.click('#cancel');
      else if(scenario==='blank-enter')await p.keyboard.press('Enter');
      else if(scenario==='blank-fake'){
        await p.evaluate(()=>{
          const el=document.getElementById('blankCheck');
          el.checked=true;
          el.dispatchEvent(new Event('change'));
          document.getElementById('write').click();
        });
        assert.ok(await write.isDisabled());
        await idle();await p.click('#cancel');
      }else{
        await check.check();
        assert.equal(await write.isDisabled(),false);
        await idle();
        if(scenario==='disconnect')await p.evaluate(()=>window.losePort());
        else if(scenario==='blank-pagehide')await p.evaluate(()=>window.dispatchEvent(new Event('pagehide')));
        else if(scenario==='blank-uncheck'){
          await check.uncheck();
          assert.ok(await write.isDisabled());
          await p.click('#cancel');
        }else if(scenario==='blank-retry'){
          await p.click('#cancel');await done();await idle();
          await choose();await check.waitFor();
          assert.ok(!await check.isChecked() && await write.isDisabled());
          await p.click('#cancel');
        }else if(scenario==='blank-script'){
          await p.evaluate(()=>document.getElementById('write').click());
          assert.ok(await check.isVisible());await idle();await p.click('#cancel');
        }else if(scenario!=='blank-expiry'){
          await write.click();
          if(scenario==='blank-late-cancel'){
            await p.waitForFunction(()=>Boolean(window.releaseDigest));
            await idle();
            assert.equal(await write.isDisabled(),true);
            await p.click('#cancel');
            await p.evaluate(()=>window.releaseDigest());
          }
        }
      }
    }else if(replaceFlow){
      await box.waitFor();await idle();
      assert.equal(await box.isChecked(),false);
      assert.equal(await write.isDisabled(),true);
      assert.equal(await write.innerText(),'清空并刷入');
      assert.match(await p.innerText('#warning'),/4 MB Flash.*无法撤销/);
      assert.equal(await p.evaluate(()=>document.activeElement.id),'cancel');
      // The irreversible operation must be legible even if global <strong> colors change.
      const contrast=await p.evaluate(()=>{
        const light=rgb=>{
          const [r,g,b]=rgb.match(/[0-9]+/g).slice(0,3).map(Number).map(v=>v/255)
            .map(v=>v<=0.04045?v/12.92:((v+0.055)/1.055)**2.4);
          return 0.2126*r+0.7152*g+0.0722*b;
        };
        const bg=light(getComputedStyle(document.getElementById('device')).backgroundColor);
        return Array.from(document.querySelectorAll('#warning h2,#warning p,#warning strong'),el=>
          (light(getComputedStyle(el).color)+0.05)/(bg+0.05));
      });
      assert.ok(contrast.length===4&&contrast.every(x=>x>=4.5));
      // A synthetic change or enabling the button without consent must not count.
      await p.evaluate(()=>{
        const el=document.getElementById('overwrite');
        el.checked=true;el.dispatchEvent(new Event('change'));
        el.checked=false;document.getElementById('write').click();
      });
      assert.equal(await write.isDisabled(),true);
      if(scenario==='nonempty'&&process.env.SHOTS){
        await p.screenshot({path:path.join(process.env.SHOTS,'overwrite.png')});
        for(const width of [320,375,768,1024]){
          await p.setViewportSize({width,height:800});
          assert.equal(await p.evaluate(()=>document.documentElement.scrollWidth>innerWidth),false);
          if(width===375)await p.locator('#device').screenshot({path:path.join(process.env.SHOTS,'confirm-narrow.png')});
        }
        await p.setViewportSize({width:1280,height:920});
      }
      if(scenario==='overwrite-cancel'){
        await p.click('#cancel');
      }else{
        await box.check();
        assert.equal(await write.isDisabled(),false);
        await idle();
        if(scenario==='uncheck'){
          await box.uncheck();
          assert.equal(await write.isDisabled(),true);
          await p.click('#cancel');
        }else if(scenario==='remove-loaded')await p.evaluate(()=>window.losePort());
        else if(scenario==='retry'){
          await p.click('#cancel'); await done();await idle();
          await choose();await box.waitFor();
          assert.equal(await box.isChecked(),false);
          assert.equal(await write.isDisabled(),true);
          await p.click('#cancel');
        }else if(scenario!=='expiry')await write.click();
      }
    }
    await done();
    const msg=await p.innerText('#status');
    const m=await p.evaluate(()=>window.mock);
    const erased=square?.erase || square?.write || ['nonempty','data-only','erase-fails','still-dirty','lost-after-erase','switch-after-erase','broken-after-erase','post-verify'].includes(scenario);
    const wrote=square?.write || ['ok','no-ram','readback','broken','nonempty','data-only','broken-after-erase','post-verify'].includes(scenario);
    assert.equal(m.erase,Number(erased));
    assert.deepEqual(m.unexpected,[]);
    const reselect=square?.action==='reselect';
    assert.equal(m.selected,reselect?4:['retry','blank-retry'].includes(scenario)?2:1);
    assert.deepEqual(m.dialogs,reselect?['square','replace','blank','square']:squareFlow?['square']:
      blankFlow?Array(m.selected).fill('blank'):replaceFlow?Array(m.selected).fill('replace'):[]);
    for(const check of [physical,erase])assert.ok(!await check.isChecked() && await check.isDisabled() && !await check.isVisible());
    assert.equal(await p.textContent('#squareKind'),'');
    assert.ok(await p.locator('#blankCheck').isDisabled());
    assert.equal(await p.locator('#blankCheck').isChecked(),false);
    assert.equal(await p.locator('#blankCheck').isVisible(),false);
    if(blankFlow && wrote){
      assert.equal(m.full,2);
      assert.equal(m.accepted,1);
      assert.deepEqual(m.events.slice(0,3),['empty','empty','write']);
      assert.ok(m.finalIdentity>=2);
    }
    if(!wrote)assert.equal(m.bytes,0);
    if(scenario==='blank-final-swap')assert.equal(m.finalIdentity,2);
    assert.equal(binaryRequests,1);assert.equal(manifests,1);
    assert.equal(m.writes,Number(wrote));
    assert.ok(!await box.isChecked() && await box.isDisabled() && !await box.isVisible());
    if(scenario==='touch')assert.equal(m.reads,2);
    if(squareFlow && !reselect)assert.equal(m.reads,board==='same'?2:board==='other-slot'?6:4);
    if(erased){
      assert.deepEqual(m.events.slice(0,5),['occupied','check-app','occupied','occupied','erase']);
      if(!squareFlow)assert.equal(m.reads,4);
      assert.equal(m.acks,12+m.reads);
      assert.equal(m.accepted,1);
      if(wrote)assert.deepEqual(m.events.slice(5),scenario==='broken-after-erase'?['empty','write']:['empty','write','verify']);
    }
    if(wrote){
      assert.equal(m.offset,0);
      assert.equal(m.events[m.events.indexOf('write')-1],'empty');
      if(!['broken','broken-after-erase'].includes(scenario)){
        const raw=inflateSync(Buffer.concat(m.chunks.map(x=>Buffer.from(x,'base64'))));
        assert.deepEqual(raw,firmware);
        assert.equal(m.events.at(-1),'verify');
      } else assert.equal(m.chunks.length,1);
    }
    if(m.opens&&scenario!=='busy')assert.equal(m.closed,m.opens);
    const expected={
      ...Object.fromEntries(extraBlank.map(name=>[name,'已取消'])),
      'blank-pre-swap':'发生变化','blank-pre-lost':'已取消','blank-late-swap':'发生变化','blank-final-swap':'发生变化',
      'blank-vid':'发生变化','blank-capacity':'发生变化','blank-check-fail':'校验信息','blank-check-error':'连接失败',
      'stale-result':'已取消','copied-result':'已取消',
      ok:'校验通过','no-ram':'校验通过',nonempty:'校验通过','data-only':'校验通过',noport:'取消',
      wrongusb:'原生 USB',wrongvendor:'原生 USB',busy:'连接失败',c3:'不是 ESP32-S3',large:'4 MB Flash',
      secure:'安全',encrypted:'安全',badram:'板型不匹配',badmac:'识别板子',
      swap:'发生变化',dirty:'发生变化',cancel:'已取消',disconnect:'已取消',readback:'未通过',broken:'未确认',
      touch:'已停止',
      'bad-layout':'原分区','bad-response':'校验信息','bad-app-md5':'校验信息','bad-trailer':'识别失败',
      'different-reads':'识别失败','read-failed':'识别失败','change-during-read':'发生变化',
      'overwrite-cancel':'已取消',uncheck:'已取消',expiry:'已取消',retry:'已取消','remove-loaded':'已取消',
      'swap-loaded':'发生变化','change-loaded':'发生变化','capacity-changed':'发生变化',
      'erase-fails':'清空结果未确认','still-dirty':'清空结果未确认','lost-after-erase':'清空结果未确认',
      'switch-after-erase':'清空结果未确认','broken-after-erase':'未确认','post-verify':'未通过'
    };
    const match=square ? square.block||square.message||(wrote?'校验通过':'已取消') : expected[scenario];
    assert.ok(msg.includes(match),msg);
    assert.deepEqual(errors,[]);
    console.log('PASS',scenario,m.commands.length,'commands,',m.erase,'erases,',m.writes,'writes');
  }catch(e){
    console.error(scenario,errors,await p.innerText('#status'),await p.evaluate(()=>({cmd:mock.commands.slice(-10),writes:mock.writes})));
    throw e;
  }finally{await p.close();}
}
(async()=>{
  await new Promise(r=>server.listen(0,'127.0.0.1',r));
  const origin='http://127.0.0.1:'+server.address().port;
  const browser=await chromium.launch({executablePath:process.env.CHROME||undefined,args:['--disable-background-networking','--disable-sync','--disable-features=Serial','--no-first-run']});
  try{
    const suite=['ok',...extraBlank,...beforePrompt,...occupiedCases,'no-ram','truncated','ble','nomani','file404','wrongvendor','offset','dirty','badmac','unsupported','noport','wrongusb','busy','c3','large','secure','encrypted','badram','swap','corrupt','manifest','cancel','disconnect','readback','broken'];
    suite.push(...Object.keys(squareCases).filter(name=>!suite.includes(name)));
    const cases=process.env.TEST_CASES?process.env.TEST_CASES.split(','):suite;
    for(const test of cases){assert.ok(suite.includes(test),test);await run(browser,origin,test);}
    console.log('Passed all '+cases.length+' simulations.');
  }finally{await browser.close();}
})().catch(e=>{console.error(e.message);process.exitCode=1}).finally(()=>server.close());
