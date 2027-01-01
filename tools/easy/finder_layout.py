"""Optional regeneration of the clean DMG window template with ds-store 1.3.4."""
import unicodedata
from pathlib import Path
from ds_store import DSStore
dest=Path(__file__).with_name('Finder.layout')
with DSStore.open(str(dest),'w+') as s:
    s['.']['bwsp']=dict(ShowStatusBar=False,ShowPathbar=False,ShowToolbar=False,ShowTabView=False,
        ShowSidebar=False,SidebarWidth=0,WindowBounds='{{180, 155}, {560, 360}}')
    s['.']['vstl']=('type',b'icnv')
    s['.']['icvp']=dict(viewOptionsVersion=1,backgroundType=0,arrangeBy='none',gridOffsetX=0.,
        gridOffsetY=0.,gridSpacing=100.,iconSize=100.,textSize=13.,showIconPreview=True,
        showItemInfo=False,labelOnBottom=True,scrollPositionX=0.,scrollPositionY=0.)
    for name,pos in [('Square Light.app',(140,89)),('Applications',(420,89)),('首次打开说明.txt',(280,245))]:
        s[unicodedata.normalize('NFD',name)]['Iloc']=pos
with DSStore.open(str(dest),'r') as s:
    assert len(list(s))==6 and s['Applications']['Iloc']==(420,89)
