"""Create a portable x64 ZIP on macOS, Linux or Windows. No pip or system install."""
from pathlib import Path
import hashlib,io,urllib.request,sys,zipfile,struct
BASE=Path(__file__).resolve().parent
ROOT=BASE.parents[1]
OUTPUT='Square-Light-Windows-x64.zip'
def verified(url,digest,cache_name):
    b=(Path(sys.argv[2])/cache_name).read_bytes() if len(sys.argv)>2 else urllib.request.urlopen(url,timeout=60).read()
    if hashlib.sha256(b).hexdigest()!=digest: raise ValueError('Incorrect archive hash')
    return zipfile.ZipFile(io.BytesIO(b))

def main():
    dst=Path(sys.argv[1]) if len(sys.argv)>1 else ROOT/'dist/easy'
    dst.mkdir(exist_ok=True,parents=True)
    win=verified('https://www.python.org/ftp/python/3.14.11/python-3.14.11-embed-amd64.zip',
        '52b9775fe08eb7344068fb2ea161482cd78fdccbbe921603271cd60aaaec5964','python.zip')
    whl=verified('https://files.pythonhosted.org/packages/07/bc/587a445451b253b285629263eb51c2d8e9bcea4fc97826266d186f96f558/pyserial-3.5-py2.py3-none-any.whl',
        'c4451db6ba391ca6ca299fb3ec7bae67a5c55dde170964c7a14ceefec02f2cf0','serial.whl')
    files={}
    for name in win.namelist():
        if name!=Path(name).name: raise ValueError('Unexpected embed path')
        files['runtime/'+name]=win.read(name)
    exe=win.read('python.exe')
    if exe[struct.unpack_from('<I',exe,60)[0]:][:6]!=b'PE\0\0\x64\x86': raise ValueError('Need AMD64')
    for name in ('__init__.py','win32.py','serialwin32.py','serialutil.py','tools/__init__.py',
                 'tools/list_ports.py','tools/list_ports_common.py','tools/list_ports_windows.py'):
        files['runtime/serial/'+name]=whl.read('serial/'+name)
    files['runtime/LICENSE-pyserial.txt']=(BASE/'windows/LICENSE-pyserial.txt').read_bytes()
    files['LICENSE.txt']=(ROOT/'LICENSE').read_bytes()
    files['runtime/remote.py']=(ROOT/'tools/remote.py').read_bytes()
    for name in ('panel.py','panel.html','panel.css','panel.js'):
        files['runtime/'+name]=(BASE/'windows'/name).read_bytes()
    for name in ('Start.cmd','使用说明.txt'):
        files[name]=(BASE/'windows'/name).read_text(encoding='utf8').replace('\n','\r\n').encode('ascii' if name.endswith('.cmd') else 'utf-8-sig')
    target=dst/OUTPUT
    with zipfile.ZipFile(target,'x') as archive:
        for name,data in sorted(files.items()):
            entry=zipfile.ZipInfo('Square-Light/'+name,(2026,1,1,0,0,0))
            entry.create_system=0
            entry.external_attr=0x20
            archive.writestr(entry,data,compress_type=zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(target) as archive:
        if archive.testzip():raise ValueError('ZIP verification failed')
    print(len(files),'files ·',hashlib.sha256(target.read_bytes()).hexdigest())
if __name__=='__main__':main()
