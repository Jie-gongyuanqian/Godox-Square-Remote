import Foundation

@main struct Integration {
 static func main() throws {
    let hub=Hub()
    let m=Controls(hub)
    hub.update={m.receive($0,$1)}
    hub.start()
    func settle(){
        let t=Date().addingTimeInterval(2)
        while (m.waiting || m.state==nil) && Date()<t {
            RunLoop.main.run(until:Date().addingTimeInterval(0.004))
        }
        precondition(m.usable)
    }
    func command(_ cmd:String) {
        m.send(cmd)
        settle()
    }
    settle()
    let old=m.state!.cfg
    m.send("state",change:[32,99]);settle()
    precondition(m.state!.cfg.ch==32 && m.state!.cfg.id==99 && old.presets==m.state!.cfg.presets)
    m.send("state",change:[1,0]);settle()
    precondition(m.state!.cfg.ch==1 && m.state!.cfg.id==0)
    command("group C add S");command("group D add L")
    command("mode C M");command("mode D M");command("step 1.0")
    command("mode B OFF");m.linked=true;m.adjust(0,true);settle()
    precondition(m.state!.output==[13,50,60,50,50])
    command("mode B M");command("config save 4");command("set preset 1");command("set preset 4")
    precondition(m.state!.output==[15,50,60,50,50])
    command("solo C");precondition(!m.linked && m.state!.solo==4)
    command("solo off");command("set B - 1/256");command("set A - 1/1024")
    command("hss on");precondition(m.state!.output[1]==40)
    command("hss off");command("sync")
    precondition(m.state!.output==[15,100,80,50,50])
    command("step 0.1")
    m.adjust(0,true);settle(); m.adjust(1,true);settle()
    precondition(m.state!.output==[15,97,79,50,50])
    command("group D remove");precondition(m.state!.cfg.active==7)
    print("Offline V24.1 dispatcher + Swift panel passed. No hardware used.")
 }
}
