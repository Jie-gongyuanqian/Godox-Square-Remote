"""Run from the ESP-IDF environment after building headless. Never opens a port."""
import hashlib, json, os, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT/'headless/build'
DOC = ROOT/'docs'
PARTS = {'0x0':'bootloader/bootloader.bin','0x8000':'partition_table/partition-table.bin','0x10000':'square_usb.bin'}
NAME = 'SuperMini-S3-USB-v24.1-CH01-OFF.bin'
def run(*args,**kw):
    return subprocess.run(list(map(str,args)),check=True,**kw)
def sha(data):
    return hashlib.sha256(data).hexdigest()
def check(ok,msg):
    if not ok: raise ValueError(msg)
def verify_image(x):
    check(x[:4]==b'\xe9'+x[1:2]+b'\x02\x2f' and x[12:14]==b'\x09\0' and x[23]==1
          and hashlib.sha256(x[:-32]).digest()==x[-32:], 'Wrong S3 image header or digest')
def main():
    args=json.loads((BUILD/'flasher_args.json').read_bytes())
    cfg=(ROOT/'headless/sdkconfig').read_text()
    check(args['extra_esptool_args']['chip']=='esp32s3' and args['flash_files']==PARTS
          and args['flash_settings']==dict(flash_mode='dio',flash_freq='80m',flash_size='4MB')
          and '# CONFIG_SPIRAM is not set' in cfg,'Unexpected build')
    boot,table,app=[(BUILD/n).read_bytes() for n in PARTS.values()]
    for x in (boot,app): verify_image(x)
    check(app[48:80].rstrip(b'\0')==b'24.1' and app[80:112].rstrip(b'\0')==b'square_usb','Not V24.1 USB')
    check(sha(table)=='c9a826e85500d14d1854ce78e47452d4614a1be371bbd056278d2cb3398fbbfd','Unexpected partition table')
    with tempfile.TemporaryDirectory() as temp:
        d=Path(temp)
        run(os.environ.get('CC','cc'),'-std=c11','-DHEADLESS_USB_ONLY=1','-I',ROOT/'source/main',
            ROOT/'tools/easy/seed.c','-o',d/'seed')
        csv=run(d/'seed',stdout=subprocess.PIPE).stdout
        (d/'init.csv').write_bytes(csv)
        raw=bytes.fromhex(csv.split(b'hex2bin,')[1].decode().strip())
        check(len(raw)==50 and raw[:2]==b'\x01\x00','USB profile layout')
        run(sys.executable,'-m','esp_idf_nvs_partition_gen','generate','init.csv','init.bin','0x6000',cwd=d)
        nvs=(d/'init.bin').read_bytes()
        check(len(nvs)==0x6000 and nvs[128:178]==raw,'Wrong NVS contents')
        run(sys.executable,Path(os.environ['IDF_PATH'])/'components/nvs_flash/nvs_partition_tool/nvs_tool.py',
            '-i','-d','blobs','init.bin',cwd=d)
        run(sys.executable,'-m','esptool','--chip','esp32s3','merge-bin','-o',d/NAME,
            '0',BUILD/PARTS['0x0'],'0x8000',BUILD/PARTS['0x8000'],'0x9000',d/'init.bin',
            '0x10000',BUILD/PARTS['0x10000'],cwd=d)
        image=(d/NAME).read_bytes()
        check(image==boot.ljust(32768,b'\xff')+table.ljust(4096,b'\xff')+nvs+b'\xff'*4096+app
              and len(image)<=4194304,'Unexpected offsets or fill')
    meta={'name':'Square Light USB · SuperMini','version':'24.1','new_install_prompt_erase':False,
          'builds':[{'chipFamily':'ESP32-S3','parts':[{'path':'flash/firmware/'+NAME,'offset':0}]}]}
    dest=DOC/meta['builds'][0]['parts'][0]['path']
    dest.parent.mkdir(parents=True,exist_ok=True)
    dest.write_bytes(image)
    manifest=(json.dumps(meta,ensure_ascii=False,indent=2)+'\n').encode()
    (DOC/'manifest.json').write_bytes(manifest)
    pins=dict(image=sha(image),size=len(image),app=sha(app),table=sha(table),seed=sha(nvs),
              blankMD5=hashlib.md5(b'\xff'*4194304).hexdigest(),
              imageMD5=hashlib.md5(image).hexdigest(),appMD5=hashlib.md5(app).hexdigest())
    (DOC/'flash/pins.js').write_text('export const pins = Object.freeze('+json.dumps(pins,indent=2)+');\n',encoding='utf8')
    print(json.dumps(pins,indent=2))
if __name__=='__main__': main()
