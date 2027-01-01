"""Start with Python 3.10+ on the Mac build host. Optional argument: unpacked Windows runtime folder."""
import contextlib,ctypes,io,json,os,subprocess,sys,tempfile,threading
from pathlib import Path
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
sys.path.insert(0,str(ROOT/'tools'))
sys.path.insert(0,str(Path(sys.argv[1]).resolve()) if len(sys.argv)>1 else str(HERE.parent/'windows'))
import remote,panel
class Peer:
    def __init__(self,lib):
        self.lib=lib
        self.commands=[]
        image=(ROOT/'docs'/json.loads((ROOT/'docs/manifest.json').read_bytes())['builds'][0]['parts'][0]['path']).read_bytes()
        self.profile=image[0x9080:0x9080+50]
        assert lib.boot_profile(self.profile)==1
    def write(self,data):
        command=data.decode().split(' *')[0].split(' ',2)[2]
        assert command=='state' or command in ('set A - +','set A - -','mode B OFF','mode B M')
        self.commands.append(command)
        assert self.lib.send_uart(-1,data)==0
        assert self.lib.triggered()==0
    def readline(self):
        result=b''
        while True:
            buf=ctypes.create_string_buffer(128)
            n=self.lib.read_uart(-1,buf,128,10)
            if not n: return result
            result+=buf.raw[:n]
    @contextlib.contextmanager
    def session(self):
        yield remote.Client(self,io.StringIO())

def main():
    with tempfile.TemporaryDirectory() as td:
        dll=Path(td)/'peer.dylib'
        subprocess.run(['cc','-shared','-fPIC','-std=c11','-DHEADLESS_USB_ONLY=1','-I'+str(ROOT/'source/main'),str(HERE/'peer.c'),'-lz','-o',str(dll)],check=True)
        peer=Peer(ctypes.CDLL(str(dll)))
        p=panel.Panel(peer.session)
        data=p.handle(dict(action='read'))
        assert data['ch']==1 and data['id']==0 and data['groups']['A']['power']=='1/64'
        def reject(args):
            before=len([x for x in peer.commands if x!='state'])
            try: p.handle(args)
            except panel.UserIssue: pass
            else: raise AssertionError('unexpected success')
            assert before==len([x for x in peer.commands if x!='state'])
        def packet():
            return dict(action='send',group='A',op='+',ticket=p.handle(dict(action='read'))['ticket'],ch=1,id=0,confirmed=True)
        for mask in (dict(confirmed=False),dict(ch=10),dict(id=7),dict(group='C'),dict(op='test'),dict(ticket=None),dict(op='sync')):
            reject({**packet(),**mask})
        stale=packet()
        p.handle(dict(action='read'))
        reject(stale)
        sent=packet()
        assert p.handle(sent)['groups']['A']['power']=='1/64+0.3'
        reject(sent)
        stale=packet()
        assert peer.lib.boot_profile(peer.profile)==1
        reject(stale)
        test=packet()
        previous=p.connection.call
        def timeout(cmd):
            if cmd=='state':return previous(cmd)
            peer.commands.append('timeout')
            raise TimeoutError()
        p.connection.call=timeout
        try:p.handle(test)
        except panel.UserIssue:pass
        assert peer.commands.count('timeout')==1 and not p.connection
        print('PASS CH01, ID off from merged image · USB protocol · address guards · stale/replayed command · no retry')
        if not os.getenv('WEB_UI'):return
        peer.commands.clear()
        with panel.server(p) as srv:
            thread=threading.Thread(target=srv.serve_forever,daemon=True)
            thread.start()
            try:
                env={**os.environ,'PANEL_URL':'http://'+srv.host+'/#'+srv.token}
                subprocess.run(['node',str(HERE/'windows.cjs')],env=env,check=True,timeout=45)
                thread.join(3)
                assert not thread.is_alive()
                assert [cmd for cmd in peer.commands if cmd!='state']==['set A - +','set A - -','mode B OFF','mode B M']
                assert peer.commands.count('state')==5 and p.connection is None
                print('PASS web panel + packaged Python + virtual C dispatcher')
            finally:
                srv.shutdown()
                p.close()
if __name__=='__main__':main()
