const {chromium}=require('playwright'),assert=require('node:assert/strict');
(async()=>{
 const browser=await chromium.launch({executablePath:process.env.CHROME||undefined,args:['--disable-background-networking','--disable-sync','--disable-features=Serial','--no-first-run']});
 try{
 const p=await browser.newPage({viewport:{width:920,height:770}});
 p.setDefaultTimeout(4000);
 const url=process.env.PANEL_URL;
 await p.route('**/*',r=>r.request().url().startsWith(new URL(url).origin+'/')?r.continue():r.abort());
 await p.goto(url);
 assert.equal(await p.evaluate(async()=> (await fetch('/control',{method:'POST',body:'{}'})).status),403);
 assert.equal(await p.locator('article').count(),0);
 await p.click('#read');await p.waitForSelector('article');
 assert.match(await p.innerText('#address'),/CH01.*关闭/);
 const plus=p.getByRole('button',{name:'A 组 ＋',exact:true});
 assert.equal(await plus.isDisabled(),true);
 await p.check('#allow');
 if(process.env.SHOTS)await p.screenshot({path:process.env.SHOTS+'/panel.png'});
 await plus.click();await p.getByText('1/64+0.3',{exact:true}).waitFor();
 await p.getByRole('button',{name:'A 组 −',exact:true}).click();
 await p.waitForFunction(()=>!document.body.innerText.includes('1/64+0.3'));
 await p.getByRole('button',{name:'B 组 关闭此组'}).click();await p.getByText('OFF',{exact:true}).waitFor();
 await p.getByRole('button',{name:'B 组 开启 M 档'}).click();
 await p.getByRole('button',{name:'B 组 关闭此组'}).waitFor();
 await p.click('#release');await p.getByText('已释放 USB。').waitFor();
 await p.click('#exit');await p.getByText('已退出，可以关闭网页。').waitFor();
 }finally{await browser.close()}
})().catch(e=>{console.error(e.message);process.exitCode=1});
