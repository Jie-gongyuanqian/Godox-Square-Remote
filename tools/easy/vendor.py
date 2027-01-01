"""Recreate the browser distribution from integrity-pinned NPM tarballs. No npm install."""
import base64,hashlib,io,sys,tarfile,urllib.request
from pathlib import Path
vendor=Path(__file__).resolve().parents[2]/'docs/flash/vendor'
vendor.mkdir(parents=True,exist_ok=True)
def npm(name,version,filename,integrity):
    url=f'https://registry.npmjs.org/{name}/-/{name}-{version}.tgz'
    data=(Path(sys.argv[1])/filename).read_bytes() if len(sys.argv)>1 else urllib.request.urlopen(url,timeout=40).read()
    if base64.b64encode(hashlib.sha512(data).digest()).decode()!=integrity: raise ValueError(name)
    return tarfile.open(fileobj=io.BytesIO(data))
def content(a,p):
    return a.extractfile('package/'+p).read().decode()
ewt=npm('esp-web-tools','10.5.2','esp-web-tools.tgz','i5qsHv1bnrb/9gmKEN7qIaDTMOMy6OctrgFVXStrU2s79erY2Z7IKydveNk0eDhQTarfwyR4eXspOUIF6kYawg==')
esp=npm('esptool-js','0.7.1','esptool-v7.tgz','vw1isT5ROHgpRmMG3y6B81dceeZ7O1WhF1x05qFbAlH8N0N/pOQqODzJLA+36lCbOXCw06iA4CWctyrQQ7VeSA==')
pako=npm('pako','2.1.0','pako.tgz','w+eufiZ1WuJYgPXbV/PO3NCMEc3xqylkKHzp8bxp1uW4qaSNQUkwmLLEc3kKsfz8lpV1F8Ht3U1Cm+9Srog2ug==')
atob=npm('atob-lite','2.0.0','atob.tgz','LEeSAWeh2Gfa2FtlQE1shxQ8zi5F9GHarrGKz08TMdODD5T4eH6BMsvtnhbWZ+XQn+Gb6om/917ucvRu7l7ukw==')
def save(name,s):
    (vendor/name).write_bytes(s.encode())
save('esptool.js',content(esp,'bundle.js'))
button=content(ewt,'dist/install-button.js').replace('from "./connect"','from "../connect.js"').replace('from "./util/serial"','from "../support.js"')
save('install-button.js','// ESPHome esp-web-tools 10.5.2, Apache-2.0. Modified imports for Square Light native Web Serial UX.\n'+button)
flash=content(ewt,'dist/flash.js').replace('from "esptool-js"','from "../guard.js"').replace('from "./util/sleep"','from "./sleep.js"')
flash=flash.replace('    // For debugging\n    window.esploader = esploader;','').replace('        console.error(err);','').replace('    console.log("DISCONNECT");','')
flash=flash[:flash.index('    if (eraseFirst) {')]+'    if (eraseFirst) throw new Error("Erase disabled");\n'+flash[flash.index('    fireStateEvent({\n        state: "writing"'):]
flash=flash.replace('await esploader.after();','await esploader.after("hard_reset", false);')
flash=flash.replace('await hardResetDevice(transport, esploader);\n        await transport.disconnect();','await transport.disconnect();')
flash=flash.replace('import { Transport, ESPLoader }', 'import { Transport, ESPLoader, verifiedDownload }')
flash=flash.replace('const resp = await fetch(url);','const resp = verifiedDownload(url);')
if 'const resp = verifiedDownload(url);' not in flash or 'ESPLoader, verifiedDownload' not in flash:
    raise ValueError('Recheck ESP Web Tools integration')
flash=flash.replace("            await hardResetDevice(transport, esploader);","            // Do not restart an unknown board on failed download.")
save('flash.js','// ESPHome esp-web-tools 10.5.2, Apache-2.0. Modified for verified loader, no debug globals, no erase-all, prevalidated local assets, reset on success only.\n'+flash)
save('sleep.js',content(ewt,'dist/util/sleep.js'))
save('LICENSES.txt','ESPHome esp-web-tools 10.5.2 · https://github.com/esphome/esp-web-tools\n'+content(ewt,'LICENSE')+'\nEspressif esptool-js 0.7.1 · https://github.com/espressif/esptool-js\n'+content(esp,'LICENSE')+'\npako 2.1.0\n'+content(pako,'LICENSE')+'\natob-lite 2.0.0\n'+content(atob,'LICENSE.md'))
