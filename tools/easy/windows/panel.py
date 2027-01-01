"""A loopback-only front end to the existing V24 client. Never probes before a click."""
import contextlib
import json
import os
from pathlib import Path
import secrets
import sys
import threading

from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import remote

ROOT=Path(__file__).resolve().parent

class UserIssue(Exception):
    pass

def check(ok, why):
    if not ok:
        raise UserIssue(why)

def snapshot(reply):
    cfg=reply['cfg']
    check(cfg['v']==24 and reply['ok']==1 and cfg['usb'] is True and
          type(cfg['ch']) is int and 1<=cfg['ch']<=32 and type(cfg['id']) is int and 0<=cfg['id']<=99,
          '请确认已刷入 V24 USB 固件。')
    check(0<cfg['active']<16 and len(reply['output'])==5 and
          all(type(v) is int and 0<=v<=100 for v in reply['output']) and reply['output'][0]<=15,
          '读取的组别或功率不完整。')
    return (cfg,reply['output'],reply['locked'],reply['solo'])

class Panel:
    def __init__(self,opener=remote.direct):
        self.opener=opener
        self.lock=threading.Lock()
        self.connection=None
        self.session=contextlib.ExitStack()
        self.last=None
        self.ticket=None

    def close(self):
        self.ticket=self.last=self.connection=None
        self.session.close()

    def read(self):
        result=self.connection.call('state')
        check(result['frames']==0,'读取状态异常，已停止。')
        return snapshot(result)

    def view(self,state):
        self.last=state
        cfg,out,locked,solo=state
        self.ticket=secrets.token_hex(16)
        return dict(ticket=self.ticket,ch=cfg['ch'],id=cfg['id'],
            groups=remote.describe(dict(cfg,live=out)),step=cfg['step_ev'],
            locked=bool(locked),solo=bool(solo),hss=bool(cfg['hss_enabled']))

    def handle(self,data):
        check(self.lock.acquire(False),'上一步尚未完成，请查看灯屏。')
        try:
            action=data.get('action')
            if action in ('release','exit'):
                self.close()
                return {'done':True}
            if action=='read':
                if self.connection is None:
                    self.connection=self.session.enter_context(self.opener())
                return self.view(self.read())
            check(action=='send' and data.get('confirmed') is True,'未确认发送。')
            ticket,self.ticket=self.ticket,None
            check(ticket and data.get('ticket')==ticket and self.connection,'面板状态已更新，请重新读取。')
            check(self.last==self.read(),'板子状态已变化。请重新读取后再操作。')
            cfg,out,locked,solo=self.last
            check(not locked and not solo,'设备已锁定或处于 SOLO，请先退出。')
            check((data.get('ch'),data.get('id'))==(cfg['ch'],cfg['id']),'地址不一致，已取消。')
            group=data.get('group')
            op=data.get('op')
            check(group in ('A','B','C','D') and cfg['active']&(1<<'ABCD'.index(group)),'未知灯组。')
            on=bool(out[0]&(1<<'ABCD'.index(group)))
            check((on and op in ('+','-','OFF')) or (not on and op=='M'),'请先核对当前组别和开关。')
            command=f'set {group} - {op}' if op in ('+','-') else f'mode {group} {op}'
            # Exactly one attempt. A lost ACK must not cause another broadcast.
            result=self.connection.call(command)
            check(result['frames']>0 and (result['cfg']['ch'],result['cfg']['id'])==(cfg['ch'],cfg['id']),
                  '未确认发送结果，请查看灯屏。')
            return self.view(snapshot(result))
        except Exception as exc:
            self.close()
            if isinstance(exc,UserIssue):
                raise
            if isinstance(exc,RuntimeError) and exc.args and isinstance(exc.args[0],dict):
                if exc.args[0].get('err') in ('LIMIT','HSS_LIMIT'):
                    raise UserIssue('已到功率边界。请重新读取，向另一方向调节。') from None
            if data.get('action')=='send':
                raise UserIssue('未确认发送结果。先看灯屏，再重新读取。不会自动重发。') from None
            raise UserIssue('没有读到 V24 状态。请关闭刷机页，只接一块 USB 板，并检查数据线和端口占用。') from None
        finally:
            self.lock.release()

class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args): pass
    def setup(self):
        super().setup()
        self.connection.settimeout(8)
    def answer(self,content,kind):
        self.send_response(200)
        self.send_header('Content-Type',kind+'; charset=utf-8')
        self.send_header('Cache-Control','no-store')
        self.send_header('Referrer-Policy','no-referrer')
        self.send_header('Content-Security-Policy',"default-src 'none'; script-src 'self'; style-src 'self'; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'")
        self.send_header('Content-Length',str(len(content)))
        self.end_headers()
        self.wfile.write(content)
    def do_GET(self):
        files={'/':('panel.html','text/html'),'/panel.js':('panel.js','text/javascript'),'/panel.css':('panel.css','text/css')}
        if self.path not in files or self.headers.get('Host')!=self.server.host:
            return self.send_error(404)
        name,kind=files[self.path]
        self.answer((ROOT/name).read_bytes(),kind)
    def do_POST(self):
        s=self.server
        if self.path!='/control' or self.headers.get('Host')!=s.host or self.headers.get('Origin')!='http://'+s.host or self.headers.get('X-Square-Session')!=s.token:
            return self.send_error(403)
        try:
            n=int(self.headers['Content-Length'])
            if not 0<n<1024: raise ValueError()
            data=json.loads(self.rfile.read(n),object_pairs_hook=remote.unique)
            if not isinstance(data,dict): raise ValueError()
            reply=s.panel.handle(data)
            if data['action']=='exit':
                threading.Thread(target=s.shutdown,daemon=True).start()
        except UserIssue as e: reply=dict(error=str(e))
        except Exception: reply=dict(error='请求未完成。检查连接并重新读取状态。')
        self.answer(json.dumps(reply).encode(),'application/json')

def server(panel):
    s=ThreadingHTTPServer(('127.0.0.1',0),Handler)
    s.daemon_threads=False
    s.host='127.0.0.1:'+str(s.server_port)
    s.token=secrets.token_hex(32)
    s.panel=panel
    return s

if __name__=='__main__':
    if sys.platform!='win32':sys.exit('请在 Windows x64 运行。')
    panel=Panel()
    try:
        with server(panel) as s:
            url='http://'+s.host+'/#'+s.token
            print('Square Light  |  Keep this window open. Press Ctrl+C to exit.\nOpen locally only. Do not share this link.\n'+url,flush=True)
            try:os.startfile(url)
            except OSError:pass
            s.serve_forever()
    except KeyboardInterrupt: pass
    finally:panel.close()
