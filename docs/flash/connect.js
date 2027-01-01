import { flash } from "./vendor/flash.js";
import { Stop, requireSafe, validateManifest, prepareImage, remember, forget } from "./guard.js";
import { isSerialSupported } from "./support.js";
const $ = id => document.getElementById(id);
function showHardware() {
  if (location.hash === "#hardware") $("hardware").open=true;
}
window.addEventListener("hashchange",showHardware);
document.querySelector('a[href="#hardware"]').addEventListener("click",()=>{ $("hardware").open=true; });
showHardware();
let busy = false, ready = null;
function status(message,percent,kind="") {
  $("status").textContent=message;
  $("status").dataset.kind=kind;
  $("progress").hidden=!Number.isFinite(percent);
  if (!$("progress").hidden) $("progress").value=percent;
}
function setButton() {
  $("choose").disabled = busy || !ready || !$("model").checked || !window.isSecureContext || !isSerialSupported();
}
function confirmInstall(task,request) {
  if (task.lost || task.cancelled || !["blank","replace","square"].includes(request?.mode)) return Promise.resolve(null);
  return new Promise(resolve=>{
    const blank=request.mode==="blank", square=request.mode==="square";
    const review=$(square?"squareReview":blank?"blankReview":"warning");
    const boxes=square ? [$("squareBoard"),$("squareErase")] : [$(blank?"blankCheck":"overwrite")];
    const write=$("write"), cancel=$("cancel");
    const checked=new Set(), deadline=Date.now()+90000;
    const allChecked=()=>boxes.every(box=>checked.has(box) && box.checked);
    let closed=false, accepted=false;
    $("device").dataset.mode=request.mode;
    if (square) $("squareKind").textContent="已识别 · "+request.detail;
    review.hidden=false;
    write.disabled=true;
    write.textContent=blank ? "确认刷入" : "清空并刷入";
    $("confirm").hidden=false;
    $("installer").hidden=true;
    status(square ? "90 秒内未完成确认和复核将自动取消。" :
      blank ? "核对实物后再勾选。90 秒内未确认将自动取消。" :
      "不确定原程序是什么？请点「取消」，先备份。");

    const close=()=>{
      if(closed) return;
      closed=true;
      clearTimeout(timer);
      $("confirm").hidden=review.hidden=true;
      if (square) $("squareKind").textContent="";
      delete $("device").dataset.mode;
      $("installer").hidden=false;
      for (const box of boxes) {
        box.checked=false;
        box.disabled=true;
        box.onchange=null;
      }
      checked.clear();
      write.disabled=true;
      write.textContent="确认刷入";
      write.onclick=cancel.onclick=null;
      task.cancel=task.closePrompt=task.squareConfirmed=null;
    };
    const abort=()=>{
      if(closed || task.started) return;
      task.cancelled=true;
      close();
      status("已取消，正在释放串口…");
      resolve(null);
    };
    const timer=setTimeout(abort,90000);
    task.cancel=abort;
    task.closePrompt=close;
    for (const box of boxes) {
      box.checked=false;
      box.disabled=false;
      box.onchange=event=>{
        if (closed) return;
        if (accepted) return abort();
        if (event.isTrusted && box.checked) checked.add(box);
        else checked.delete(box);
        write.disabled=!allChecked();
      };
    }
    write.onclick=event=>{
      if(!event.isTrusted || closed || accepted || task.lost || task.cancelled ||
        write.disabled || !allChecked() || boxes.some(box=>box.disabled)) return;
      if(Date.now()>=deadline) return abort();
      accepted=true;
      if (square) {
        // Keep both checks and the deadline bound to this request until erase begins.
        task.squareConfirmed=token=>token===request && !closed && Date.now()<deadline && allChecked();
      } else clearTimeout(timer);
      for (const box of boxes) box.disabled=true;
      write.disabled=true;
      write.textContent="复核中…";
      status("正在复核板子和全部 4 MB Flash，仍可取消。");
      cancel.focus({preventScroll:true});
      // The live cancel handler remains installed up to the actual flash command.
      resolve(request);
    };
    cancel.onclick=abort;
    cancel.focus({preventScroll:true});
  });
}
export async function connect(button) {
  if (busy || $("choose").disabled || !$("model").checked) return;
  busy=true;
  setButton();
  $("model").disabled=true;
  const task={status,confirm:request=>confirmInstall(task,request)};
  let port;
  const lost=()=>{task.lost=true;task.cancel?.();};
  const blockClose=e=>{
    if (!task.started) lost();
    else if (!task.verified) {e.preventDefault();e.returnValue="";}
  };
  window.addEventListener("pagehide",lost);
  window.addEventListener("beforeunload",blockClose);
  try {
    status("请选择刚插入的 USB 串口，再点浏览器的「连接」。");
    port=await navigator.serial.requestPort({filters:[{usbVendorId:0x303a,usbProductId:0x1001}]});
    remember(port,task);
    port.addEventListener("disconnect",lost);
    status("正在检查芯片，板子会复位…");
    const url=new URL(button.getAttribute("manifest"),document.baseURI);
    requireSafe(ready && url.href===ready.href,"清单已变化，请刷新页面。");
    const m=ready.manifest;
    validateManifest(m);
    await flash(event=>{
      if(event.state==="writing" && task.started && !task.verified) {
        const n=Math.max(0,Math.min(100,Math.floor(event.details.percentage)));
        status("正在写入 "+n+"%，请勿拔线或关闭本页。",n);
      }
      if(event.state==="error" && event.details?.error==="failed_firmware_download")
        task.failure="固件下载失败，请检查网络。没有写入。";
    },port,url.href,m,false);
    if(!task.verified) throw Error();
    status("刷入和校验通过。关闭此页，重新插线并打开控光面板。",null,"ok");
  } catch (e) {
    const reason=task.failure || (e instanceof Stop ? e.message : "");
    if(task.verified) status("固件校验已通过。请拔插重启，无需再刷。",null,"ok");
    else if(!task.started && (task.cancelled || task.lost))
      status(task.lost ? "连接已断开。已取消，没有写入。" : "已取消。未清空或写入，请拔插后重新使用。");
    else if(!port && e.name==="NotFoundError") status("已取消选择，没有连接或写入。");
    else status(reason || (task.started ? "写入结果未确认。请保留现场，不要重复刷写。" :
      "连接失败。请退出串口软件，换数据线，或按下方方法进入下载模式。"),null,"error");
  } finally {
    task.closePrompt?.();
    forget(port,task);
    window.removeEventListener("pagehide",lost);
    port?.removeEventListener("disconnect",lost);
    window.removeEventListener("beforeunload",blockClose);
    if(port?.readable||port?.writable) {
      try {await task.transport?.disconnect();} catch {}
    }
    busy=false;
    $("model").disabled=false;
    $("model").checked=false;
    setButton();
  }
}
$("model").addEventListener("change",setButton);
if(!window.isSecureContext || !isSerialSupported()) {
  $("checkline").hidden=true;
  status("请在 Windows 或 Mac 上使用新版 Chrome / Edge 打开 HTTPS 网页。");
} else {
  status("正在下载并校验 USB 固件，暂不连接板子…");
  const url=new URL($("installer").getAttribute("manifest"),document.baseURI);
  prepareImage(url).then(result=>{
    ready=result;
    $("model").checked=false;
    $("model").disabled=false;
    status("固件文件已校验。勾选板型后选择串口。",null,"ready");
    setButton();
  }).catch(error=>{
    status(error instanceof Stop ? error.message : "网页未就绪。请检查网络，再用新版浏览器刷新。",null,"error");
  });
}
