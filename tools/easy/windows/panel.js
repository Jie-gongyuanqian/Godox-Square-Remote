const $=id=>document.getElementById(id);
const token=location.hash.slice(1)||sessionStorage.squareSession;
sessionStorage.squareSession=token||'';
history.replaceState(null,'','/');
let state,busy=false;
function render(){
  $('groups').replaceChildren();
  $('address').textContent=state?'CH'+String(state.ch).padStart(2,'0')+'  /  ID '+(state.id?String(state.id).padStart(2,'0'):'关闭')+'  ·  '+state.step+' EV'+(state.hss?'  ·  HSS':''):'等待连接';
  $('read').textContent=state?'重新读取':'连接并读取';
  $('release').hidden=!state;
  $('guard').hidden=!state||state.solo||state.locked;
  if(!state)return;
  for(const [group,detail] of Object.entries(state.groups)){
    const cell=document.createElement('article');
    const top=document.createElement('div'),bottom=document.createElement('div');
    top.className=bottom.className='row';
    const title=document.createElement('b');title.textContent=group+' 组 · '+detail.profile;
    const power=document.createElement('span');power.textContent=detail.on?detail.power:'OFF';
    const btn=(op,text,adjust)=>{
      const x=document.createElement('button');x.textContent=text;
      if(adjust)x.className='adjust';
      x.disabled=busy||state.solo||state.locked||!$('allow').checked||(adjust&&!detail.on);
      x.setAttribute('aria-label',group+' 组 '+text);
      x.onclick=()=>request('send',{group,op,ticket:state.ticket,ch:state.ch,id:state.id,confirmed:$('allow').checked});
      return x;
    };
    top.append(title,btn(detail.on?'OFF':'M',detail.on?'关闭此组':'开启 M 档',false));
    bottom.append(btn('-','−',true),btn('+','＋',true));
    cell.append(top,power,bottom);$('groups').append(cell);
  }
}
async function request(action,payload={}){
  if(busy)return;
  busy=true;
  if(action!=='send')$('allow').checked=false;
  document.querySelectorAll('button,input').forEach(x=>x.disabled=true);
  $('status').textContent=action==='send'?'正在核对状态并发送一次…':'处理中…';
  let ended=false;
  try{
    const r=await fetch('/control',{method:'POST',headers:{'Content-Type':'application/json','X-Square-Session':token},body:JSON.stringify({action,...payload})});
    if(!r.ok)throw Error();
    const result=await r.json();
    if(result.error){state=null;$('allow').checked=false;$('status').textContent=result.error;}
    else if(result.done){state=null;ended=action==='exit';$('status').textContent=ended?'已退出，可以关闭网页。':'已释放 USB。';}
    else {
      state=result;
      $('status').textContent=state.locked?'设备已锁定。':state.solo?'请先退出 SOLO。':action==='send'?'控光板已回执，请核对灯屏。':'已读取控光板状态。核对后勾选下方授权，按钮会立即发射设置。';
    }
  }catch{
    state=null;$('allow').checked=false;$('status').textContent='连接中断，操作结果未知。请先核对灯屏，再从 Start.cmd 启动。';
  } finally {
    busy=false;document.querySelectorAll('button,input').forEach(x=>x.disabled=ended);render();
  }
}
for(const a of ['read','release','exit'])$(a).onclick=()=>request(a);
$('allow').onchange=render;
