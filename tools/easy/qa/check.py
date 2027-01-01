"""Offline release check. No web, serial port, local settings or ESP-IDF required."""
import hashlib, json, re, struct, sys, zlib
from pathlib import Path
from html.parser import HTMLParser

ROOT = Path(__file__).resolve().parents[3]
DOC = Path(sys.argv[1]).resolve() if len(sys.argv)>1 else ROOT/'docs'
FILE = 'flash/firmware/SuperMini-S3-USB-v24.1-CH01-OFF.bin'
SIZES = (4194304, 65536)
ARTIFACTS = {'Square-Light-Mac-arm64.dmg','Square-Light-Windows-x64.zip','Square-Light-SuperMini-R11-STL.zip'}
TAG = 'v24.1-easy.1'
URL = 'https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/download/'+TAG+'/'
def require(ok, what):
    if not ok:
        raise ValueError(what)
def md5(b):return hashlib.md5(b).hexdigest()
def sha(b):return hashlib.sha256(b).hexdigest()
def u32(b,offset):return struct.unpack_from('<I',b,offset)[0]
def crc(b):return zlib.crc32(b,0xffffffff)
def erased(n):return b'\xff'*n

def verify_esp_image(image):
    require(image[0]==0xe9 and 1<=image[1]<=16 and image[2:4]==b'\x02\x2f'
            and image[12:14]==b'\x09\0' and image[23]==1,'S3 DIO 80 MHz 4 MB image')
    at=24
    check=0xef
    for _ in range(image[1]):
        size=u32(image,at+4)
        at+=8
        require(at+size<=len(image),'segment overflow')
        for b in image[at:at+size]:check^=b
        at+=size
    end=(at//16+1)*16
    require(image[end-1]==check and image[end:end+32]==hashlib.sha256(image[:end]).digest(),'ESP checksum/digest')
    return end+32

def verify_firmware():
    spec=json.loads((DOC/'manifest.json').read_bytes())
    require(spec==dict(name='Square Light USB · SuperMini',version='24.1',new_install_prompt_erase=False,
            builds=[dict(chipFamily='ESP32-S3',parts=[dict(path=FILE,offset=0)])]),'Manifest, target, offset or file')
    b=(DOC/FILE).read_bytes()
    require(SIZES[1]<len(b)<=SIZES[0] and len(b)%4==0,'image size')
    boot=b[:0x8000]
    table=b[0x8000:0x8c00]
    seed=b[0x9000:0xf000]
    app=b[0x10000:]
    n=verify_esp_image(boot)
    require(boot[n:]==erased(len(boot)-n) and verify_esp_image(app)==len(app),'unexpected data')
    require(app[48:80].rstrip(b'\0')==b'24.1' and app[80:112].rstrip(b'\0')==b'square_usb','USB V24.1')
    require(sha(table)=='c9a826e85500d14d1854ce78e47452d4614a1be371bbd056278d2cb3398fbbfd'
            and b[0x8c00:0x9000]==erased(1024) and b[0xf000:0x10000]==erased(4096),'partitions or PHY')
    for i,part in enumerate([(1,2,0x9000,0x6000),(1,1,0xf000,0x1000),(0,0,0x10000,0x3f0000)]):
        require(struct.unpack_from('<BBII',table,i*32+2)==part,'partition geometry')
    require(u32(seed,28)==crc(seed[4:28]) and seed[32:34]==b'\xaa\xfe','NVS header')
    for i,key in [(64,b'pad24'),(96,b'cfg'),(192,b'cfg')]:
        entry=seed[i:i+32]
        require(u32(entry,4)==crc(entry[:4]+entry[8:]) and entry[8:24].rstrip(b'\0')==key,'NVS entry')
    blob=seed[128:178]
    require(seed[88]==1 and seed[96:100]==b'\x01\x42\x03\x00' and u32(seed,192+24)==50
            and u32(seed,124)==crc(blob) and blob[:2]==b'\x01\x00','CH01 / ID OFF blob')
    require(sha(seed)=='7583224c88eb641b3ca304219ef880cca06b61c4faf3f67c340bd49404f94462','public initial profile')
    pins=(DOC/'flash/pins.js').read_text(encoding='utf8')
    obj=json.loads(pins[pins.index('{'):pins.rindex('}')+1])
    require(obj==dict(image=sha(b),size=len(b),app=sha(app),table=sha(table),seed=sha(seed),
         blankMD5=md5(erased(SIZES[0])),imageMD5=md5(b),appMD5=md5(app)),'firmware hashes')
    print('PASS S3 USB V24.1 · CH01 / ID OFF ·',len(b),'bytes ·',sha(b))

class Links(HTMLParser):
    def __init__(self):
        super().__init__()
        self.links=set()
        self.ids=set()
    def handle_starttag(self,tag,attrs):
        for k,v in attrs:
            if k in ('src','href','manifest'):self.links.add(v)
            if k=='id':
                require(v not in self.ids,'duplicate ID')
                self.ids.add(v)
def local(file):
    require(file.is_file() and not file.is_symlink() and DOC in file.resolve().parents and
            file.name in [p.name for p in file.parent.iterdir()],'missing or invalid file '+str(file))
def verify_web():
    html=(DOC/'index.html').read_text(encoding='utf8')
    links=Links()
    links.feed(html)
    require('./manifest.json' in links.links and './flash/vendor/install-button.js' in links.links
            and 'CH01' in html and '关闭' in html and 'ESP32-C3' in html,'page')
    for link in links.links:
        if link.startswith('#'):require(link[1:] in links.ids,'missing anchor')
        elif link=='./' or link.startswith('https://'):continue
        else:local(DOC/link)
    require({link[len(URL):] for link in links.links if link.startswith(URL)}==ARTIFACTS|{'SHA256SUMS.txt'},'release asset URLs')
    for file in (DOC/'flash').rglob('*.js'):
        for spec in re.findall(r'(?m)^import .*? from ["\x27]([^"\x27]+)["\x27]',file.read_text(encoding='utf8')):
            require(spec.startswith('.'),'nonlocal import')
            local(file.parent/spec)
    require((DOC/'.nojekyll').is_file(),'missing .nojekyll')
    require({p.relative_to(DOC).as_posix() for p in (DOC/'flash').rglob('*.bin')}=={FILE},'unlisted binary')
    print('PASS HTML, anchors, imports, manifest, single firmware and download names')
def verify_releases(folder):
    expected={name:sha((folder/name).read_bytes()) for name in ARTIFACTS}
    rows=(folder/'SHA256SUMS.txt').read_text().splitlines()
    require(len(rows)==len(expected) and {line[66:]:line[:64] for line in rows if line[64:66]=='  '}==expected,'release checksums')
    print('PASS all three Release attachments and checksums')
if __name__=='__main__':
    verify_web()
    verify_firmware()
    if len(sys.argv)>2:verify_releases(Path(sys.argv[2]))
