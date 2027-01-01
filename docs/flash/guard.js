// All board access goes through the serial port chosen for this single operation.
import { ESPLoader as Loader, Transport } from "./vendor/esptool.js";
import { pins } from "./pins.js";
export { Transport };
const USB_SIZE = 0x400000;
const USB_PRODUCT = 0x1001;
const expectedPath = "flash/firmware/SuperMini-S3-USB-v24.1-CH01-OFF.bin";
const sessions = new WeakMap();
export class Stop extends Error {}
export function requireSafe(ok, message) {
  if (!ok) throw new Stop(message);
}
export function remember(port, task) {
  const info = port.getInfo();
  requireSafe(info.usbVendorId === 0x303a && info.usbProductId === USB_PRODUCT,
    "请选择 SuperMini 的原生 USB 口。没有写入。");
  sessions.set(port,task);
}
export function forget(port,task) {
  if (port && sessions.get(port)===task) sessions.delete(port);
}
export function validateManifest(manifest) {
  const b = manifest?.builds?.[0], p = b?.parts?.[0];
  requireSafe(manifest?.version === "24.1" && manifest.new_install_prompt_erase === false &&
    Array.isArray(manifest.builds) && manifest.builds.length === 1 &&
    b?.chipFamily === "ESP32-S3" && Array.isArray(b.parts) && b.parts.length === 1 &&
    p?.path === expectedPath && p.offset === 0, "固件清单不匹配。请刷新页面，仍异常时请停止。");
}
async function sha(data) {
  const bytes = new Uint8Array(await crypto.subtle.digest("SHA-256",data));
  return Array.from(bytes,x=>x.toString(16).padStart(2,"0")).join("");
}
export async function validateFile(files) {
  const file = files?.[0], data = file?.data;
  requireSafe(files?.length === 1 && file?.address === 0 && data instanceof Uint8Array &&
    data.length === pins.size && data.length < USB_SIZE && data[0] === 0xe9 && data[12] === 9 &&
    data[0x10000] === 0xe9 && data[0x1000c] === 9 && await sha(data) === pins.image,
    "固件校验失败。未写入，请刷新后重新检查。");
}
// Only retain the locally verified public image for this page load.
// No port is requested and no board is reset for this check.
let prepared;
export async function prepareImage(manifestURL) {
  requireSafe(manifestURL.href===new URL("./manifest.json",document.baseURI).href &&
    manifestURL.origin===location.origin, "清单地址不正确。请检查网页目录。");
  let manifest, data;
  const options={cache:"no-store",redirect:"error",credentials:"omit"};
  try {
    const response=await fetch(manifestURL,{...options,signal:AbortSignal.timeout(20000)});
    if (!response.ok) throw Error();
    manifest=await response.json();
  } catch { throw new Stop("无法读取 manifest.json。请刷新重试，仍失败时请检查网页目录。"); }
  validateManifest(manifest);
  const url=new URL(expectedPath,manifestURL);
  try {
    const response=await fetch(url,{...options,signal:AbortSignal.timeout(30000)});
    if (!response.ok) throw Error();
    data=new Uint8Array(await response.arrayBuffer());
  } catch { throw new Stop("固件下载失败。请刷新重试，仍失败时请检查 .bin 文件是否已上传。"); }
  await validateFile([{address:0,data}]);
  prepared={url:url.href,data};
  return {manifest,href:manifestURL.href};
}
export function verifiedDownload(url) {
  requireSafe(prepared && prepared.url===url,"固件路径不匹配。没有写入。");
  return new Response(prepared.data, {headers:{"Content-Type":"application/octet-stream"}});
}
const changed="板子状态发生变化。未写入，请重新核对实物和连接。";
function field(bytes,start,length) {
  let text="";
  for (const b of bytes.subarray(start,start+length)) {
    if (b===0 || b===255) break;
    text+=String.fromCharCode(b);
  }
  return text;
}
export class ESPLoader extends Loader {
  constructor(options) {
    super({...options,serialOptions:{bufferSize:65536}, terminal:{clean(){},write(){},writeLine(){}}});
    this.task = sessions.get(this.transport.device);
    requireSafe(this.task, "需要重新选择串口。");
    this.task.transport = this.transport;
    this.WRITE_BLOCK_ATTEMPTS = 1;
    this.FLASH_READ_TIMEOUT = 6000;
  }
  async detectChip() {
    try {
      await super.detectChip("usb_reset", 1);
      requireSafe(this.chip?.CHIP_NAME === "ESP32-S3", "芯片不是 ESP32-S3。C3 等其他芯片无法使用。");
      const security = await this.getSecurityInfo();
      requireSafe(security?.chipId === 9 && security.flashCryptCnt === 0 &&
        security.parsedFlags?.SECURE_BOOT_EN === false && security.parsedFlags?.SECURE_DOWNLOAD_ENABLE === false,
        "板子有安全启动、加密或安全状态不明。请勿更改保护设置。");
      const ram = await this.chip.getPsramCap(this);
      requireSafe([0,2].includes(ram), "板型不匹配。请确认是 4 MB 无屏 SuperMini，方屏不能刷。");
      this.boardIdentity = await this.chip.readMac(this);
      requireSafe(/^(?:[0-9a-f]{2}:){5}[0-9a-f]{2}$/i.test(this.boardIdentity) && !/^(?:00:){5}00$|^(?:ff:){5}ff$/i.test(this.boardIdentity),
        "未能识别板子，请拔插后检查。");
      this.task.status("已识别 ESP32-S3，正在检查容量和原有数据…");
    } catch (e) {
      if (e instanceof Stop) this.task.failure = e.message;
      throw e;
    }
  }
  // Never let the vendor's generic erase path bypass the local confirmation.
  async eraseFlash() { throw new Stop("禁止直接清空。请从网页重新选择设备。"); }

  async #digest(start,length) {
    const value=await this.flashMd5sum(start,length);
    requireSafe(typeof value==="string" && /^[a-f0-9]{32}$/.test(value) && !/^0{32}$/.test(value),
      "板端校验信息不完整，已停止。请拔插并检查连接。");
    return value;
  }

  // esptool-js 0.7.1 returns data without consuming the stub's final digest.
  // Consume it before any further command. Compare two reads and the device digest.
  async #metadata(start,length) {
    const failure="旧程序识别失败。未清空或写入，请检查连接并先备份。";
    const read=async()=>{
      requireSafe(!this.task.lost,failure);
      const bytes=await this.readFlash(start,length);
      const tail=await this.transport.read(this.FLASH_READ_TIMEOUT);
      requireSafe(bytes.length===length && tail?.length===16,failure);
      return {bytes,md5:this.toHex(tail)};
    };
    let first,second;
    try {
      first=await read();
      second=await read();
      requireSafe(first.md5===second.md5 && first.bytes.every((v,i)=>v===second.bytes[i]) &&
        first.md5===await this.#digest(start,length),failure);
      return first.bytes.slice();
    } catch {
      throw new Stop(failure);
    } finally {
      first?.bytes.fill(0);
      second?.bytes.fill(0);
    }
  }

  async #identify() {
    const initial=await this.#digest(0,USB_SIZE);
    if (initial===pins.blankMD5) return {initial,mode:"blank"};
    // Classify the application independently of NVS. A match must not short-circuit
    // the partition checks or a display-board marker in another app slot.
    const same=await this.#digest(0x10000,pins.size-0x10000)===pins.appMD5;
    const markers=new Set();
    if (same) markers.add("相同 USB 应用（V24.1）");
    this.task.status("发现旧程序或数据，正在检查 Square Light 标识…");
    const checkProject=async offset=>{
      const header=await this.#metadata(offset,256);
      try {
        // ESP-IDF esp_app_desc_t.project_name, including old/recompiled variants.
        const project=field(header,0x50,32);
        requireSafe(!/^sr_txinit_probe/i.test(project),"检测到方屏固件标识，已停止。未清空或写入。");
        const kind=/^square[_ -]?(usb|ble|light)/i.exec(project)?.[1].toLowerCase();
        if (kind) markers.add({usb:"USB 固件",ble:"BLE 固件",light:"Square Light 固件"}[kind]);
      } finally { header.fill(0); }
    };
    if (!same) await checkProject(0x10000);
    // All published USB/BLE builds use this table and NVS area. Inspect only
    // namespace names and any additional app slots. Never log or export flash data.
    const meta=await this.#metadata(0x8000,0x7000);
    try {
      for (let i=0x1000;i<meta.length;i+=32) {
        if (meta[i]===0 && meta[i+1]===1) {
          const name=field(meta,i+8,16);
          if (/^pad2[1-4]$/i.test(name)) markers.add("历史控光配置");
          if (/^sqble\d+$/i.test(name)) markers.add("BLE 配置");
        }
      }
      const table=new DataView(meta.buffer,meta.byteOffset,meta.byteLength);
      const apps=new Set();
      for (let i=0;i<0xc00 && table.getUint16(i,true)===0x50aa;i+=32) {
        if (meta[i+2]!==0) continue;
        const offset=table.getUint32(i+4,true);
        const size=table.getUint32(i+8,true);
        requireSafe(offset>=0x10000 && offset%0x10000===0 && size>=256 && offset+size<=USB_SIZE,
          "原分区与 4 MB 板型不符。请先备份并核实型号，未清空或写入。");
        if (offset!==0x10000) apps.add(offset);
      }
      for (const offset of apps) await checkProject(offset);
    } finally { meta.fill(0); }
    requireSafe(!this.task.lost && await this.#digest(0,USB_SIZE)===initial && !this.task.lost,changed);
    return markers.size ? {initial,mode:"square",detail:[...markers].join("、")} : {initial,mode:"replace"};
  }

  #readyToWrite=false;
  #live() {
    const t=this.task, port=this.transport.device;
    requireSafe(!t.lost && !t.cancelled, t.started ? "连接中断，原数据可能已清空，请先核实状态。" :
      "已取消，未清空或写入。请拔插后重新选择。");
    requireSafe(sessions.get(port)===t && t.transport===this.transport &&
      this.IS_STUB===true && this.chip?.CHIP_NAME==="ESP32-S3",changed);
    const usb=port.getInfo();
    requireSafe(usb.usbVendorId===0x303a && usb.usbProductId===USB_PRODUCT,changed);
  }
  async #sameBoard() {
    this.#live();
    requireSafe(await this.chip.readMac(this)===this.boardIdentity,changed);
    this.#live();
  }
  async #recheck(digest) {
    await this.#sameBoard();
    requireSafe(await this.detectFlashSize()==="4MB" &&
      await this.#digest(0,USB_SIZE)===digest,changed);
    await this.#sameBoard();
  }

  // Compression happens in esptool-js before the first sector-changing command.
  // Keep cancellation valid during preparation. No second begin is permitted.
  async flashDeflBegin(size,compressed,offset) {
    requireSafe(this.#readyToWrite && size===pins.size && offset===0 && compressed>0,changed);
    this.#readyToWrite=false;
    await this.#sameBoard();
    this.#live();
    this.task.started=true;
    this.task.closePrompt?.();
    this.task.status("正在写入 USB 固件，请勿拔线或关闭本页。",0);
    return super.flashDeflBegin(size,compressed,offset);
  }
  async flashDeflBlock(...args) {
    requireSafe(this.task.started && !this.task.lost && !this.task.cancelled,
      "连接中断，写入结果未确认。请先核实板子状态。");
    return super.flashDeflBlock(...args);
  }

  async writeFlash(options) {
    const t=this.task;
    try {
      this.#live();
      requireSafe(!t.started && !t.requested && !options.eraseAll && options.compress===true && this.boardIdentity,
        "连接状态变化，已停止。请重新核对板型。");
      t.requested=true;
      await validateFile(options.fileArray);
      requireSafe(await this.detectFlashSize()==="4MB","未检测到 4 MB Flash。请核对板型，勿刷方屏。");
      const {initial,mode,detail}=await this.#identify();
      await this.#sameBoard();
      const erase=mode==="replace" || (mode==="square" && !!detail);
      requireSafe((mode==="blank" && initial===pins.blankMD5) ||
        (erase && initial!==pins.blankMD5),changed);
      const request=Object.freeze({mode,detail});
      requireSafe(await t.confirm(request)===request,t.lost ? "连接已断开。已取消，没有写入。" :
        "已取消。未清空或写入，请拔插后重新使用。");
      this.#live();
      await validateFile(options.fileArray);
      await this.#recheck(initial);
      this.#live();
      requireSafe(!t.started && !options.eraseAll && options.compress===true,changed);
      if (erase) {
        if (mode==="square") requireSafe(t.squareConfirmed?.(request),
          "清空确认已失效。未清空或写入，请重新核对。");
        t.started=true;
        t.closePrompt?.();
        t.status("正在清空 4 MB Flash，请勿拔线或关闭本页。");
        try {
          await super.eraseFlash();
          t.status("正在确认整片 Flash 已清空，请保持连接…");
          await this.#recheck(pins.blankMD5);
          this.#live();
        } catch {
          throw new Stop("清空结果未确认，未继续刷入。原数据可能已丢失，请先核实板子状态。");
        }
      }
      this.#readyToWrite=true;
      await super.writeFlash(options);
      t.status("正在核对板端写入结果，请保持连接…",100);
      requireSafe(await this.#digest(0,pins.size)===pins.imageMD5 && !t.lost,
        "板端校验未通过。请保留现场，不要立即重复刷写。");
      t.verified=true;
    } catch (e) {
      if (e instanceof Stop) t.failure=e.message;
      throw e;
    } finally {
      this.#readyToWrite=false;
      t.closePrompt?.();
    }
  }
}
