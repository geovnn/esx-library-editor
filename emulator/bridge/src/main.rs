// SPDX-License-Identifier: GPL-2.0-only
// Separate GPL process: firmware and upstream emulation never link into the editor.
#[path = "../../../build/external/NewTribe-SX/emu-sx/app/src/metrics.rs"]
mod metrics;
#[path = "../../../build/external/NewTribe-SX/emu-sx/app/src/machine.rs"]
mod machine;
#[path = "../../../build/external/NewTribe-SX/emu-sx/app/src/audio.rs"]
mod audio;
use machine::{BootMode, Shared};
use std::{cell::RefCell, io::{self, BufRead, Write}, path::{Path, PathBuf, Component}, sync::{Arc, mpsc, atomic::{AtomicU64, Ordering}}, time::{Duration, Instant}};

type Result<T> = std::result::Result<T, String>;
const INTERRUPTED: &str = "superseded";
fn send(id: u64, state: &str, message: &str, extra: &str) {
    let clean: String = message.chars().map(|c| if c.is_control() {' '} else {c}).collect();
    println!("ESXEMU\t2\t{id}\t{state}\t{clean}\t{extra}");let _ = io::stdout().flush();
}
#[derive(Clone, Debug)]
struct Request {id:u64, esx:PathBuf, song:bool, index:usize, repeat:bool, duration:f64, tube:f32}
impl Request {
    fn parse(id:&str,mode:&str,index:&str,repeat:&str,duration:&str,tube:&str,esx:PathBuf)->Result<Self> {
        let id=id.parse().map_err(|_|"Invalid request")?;
        let song=match mode {"pattern"=>false,"song"=>true,_=>return Err("Invalid mode".into())};
        let index=index.parse().map_err(|_|"Invalid index")?;
        let repeat=match repeat {"0"=>false,"1"=>true,_=>return Err("Invalid loop".into())};
        let duration:f64=duration.parse().map_err(|_|"Invalid duration")?;
        let tube:f32=tube.parse().map_err(|_|"Invalid tube")?;
        if id==0 || index>=if song {64}else{256} || !duration.is_finite() || duration<0. || (!song && !repeat && duration<=0.) || !tube.is_finite() || !(0. ..=1.).contains(&tube) {return Err("Argument out of range".into());}
        Ok(Self{id,esx,song,index,repeat,duration,tube})
    }
}
struct Options {root:PathBuf, session:PathBuf, first:Request, volume:f32}
impl Options {
    fn parse()->Result<Self> {
        let args:Vec<_>=std::env::args().skip(1).collect();if args.len()%2!=0 {return Err("Expected option/value pairs".into());}
        let mut values=std::collections::HashMap::new();
        for p in args.chunks_exact(2) {if values.insert(p[0].as_str(),p[1].as_str()).is_some() {return Err("Duplicate argument".into());}}
        for key in values.keys() {if !["--root","--session","--esx","--mode","--index","--loop","--duration","--tube","--volume","--request"].contains(key) {return Err(format!("Unknown argument {key}"));}}
        let get=|key|values.get(key).copied().ok_or_else(||format!("Missing {key}"));
        let volume:f32=get("--volume")?.parse().map_err(|_|"Invalid volume")?;
        if !volume.is_finite() || !(0. ..=1.).contains(&volume) {return Err("Invalid volume".into());}
        let first=Request::parse(get("--request")?,get("--mode")?,get("--index")?,get("--loop")?,get("--duration")?,get("--tube")?,PathBuf::from(get("--esx")?))?;
        Ok(Self{root:PathBuf::from(get("--root")?).canonicalize().map_err(|e|e.to_string())?,session:PathBuf::from(get("--session")?).canonicalize().map_err(|e|e.to_string())?,first,volume})
    }
}
#[derive(Debug)]
enum Command {Play(Request),Stop(u64),Quit}
fn parse_command(line:&str,session:&Path)->Result<Command> {
    let p:Vec<_>=line.split('\t').collect();
    match p.as_slice() {
        ["QUIT"]=>Ok(Command::Quit),
        ["STOP",id]=>{let id=id.parse().map_err(|_|"Invalid request")?;if id==0 {return Err("Invalid request".into());}Ok(Command::Stop(id))},
        ["PLAY",id,mode,index,repeat,duration,tube,name]=>{
            let mut components=Path::new(name).components();
            if !matches!(components.next(),Some(Component::Normal(_))) || components.next().is_some() || !name.starts_with("preview-") || !name.ends_with(".esx") || name.contains(['\\','/']) {return Err("Invalid snapshot name".into());}
            Request::parse(id,mode,index,repeat,duration,tube,session.join(name)).map(Command::Play)
        },
        _=>Err("Unknown control command".into())
    }
}
// Latest audition wins during boot, selection or playback. EOF always wins.
struct Control {rx:mpsc::Receiver<String>, pending:RefCell<Option<String>>}
impl Control {
    fn latest(&self,first:Option<String>)->Option<String> {
        let mut next=first;while let Ok(line)=self.rx.try_recv() {if next.as_deref()!=Some("QUIT") {next=Some(line);}}next
    }
    fn check(&self)->Result<()> {
        let next=self.latest(self.pending.borrow_mut().take());
        if next.is_some() {*self.pending.borrow_mut()=next;return Err(INTERRUPTED.into());}Ok(())
    }
    fn next(&self)->String {
        let first=self.pending.borrow_mut().take().or_else(||self.rx.recv().ok()).unwrap_or_else(||"QUIT".into());
        self.latest(Some(first)).unwrap()
    }
    fn wait(&self,ms:u64)->Result<()> {let start=Instant::now();while start.elapsed()<Duration::from_millis(ms) {self.check()?;std::thread::sleep(Duration::from_millis(5));}Ok(())}
}
fn runtime(o:&Options)->Result<()> {
    let dest=o.session.join("runtime");std::fs::create_dir(&dest).map_err(|e|e.to_string())?;
    std::fs::create_dir(dest.join("emu-sx")).map_err(|e|e.to_string())?;
    for name in ["raw/esx1sd_bfs_512k.bin","raw/esx1sd_bds_1m_raw.bin","ESX0103N.BSS","ESX0102D.BDS"] {
        let rel=PathBuf::from("firmware/factory/sd").join(name);let to=dest.join(&rel);
        std::fs::create_dir_all(to.parent().unwrap()).map_err(|e|e.to_string())?;std::fs::copy(o.root.join(rel),to).map_err(|e|format!("Firmware stock: {e}"))?;
    }
    std::env::set_var("ESX_DIR",dest.join("emu-sx"));Ok(())
}
fn lcd(s:&machine::Snapshot)->String {format!("{} | {}",String::from_utf8_lossy(&s.lcd[0][..8]).trim(),String::from_utf8_lossy(&s.lcd[1][..5]).trim())}
fn slot(s:&machine::Snapshot,song:bool)->Option<usize> {
    let b=&s.lcd[1];
    if song {if &b[..2]!=b"S." {return None;}return std::str::from_utf8(&b[2..4]).ok()?.parse::<usize>().ok()?.checked_sub(1).filter(|n|*n<64);}
    if !(b'A'..=b'D').contains(&b[0]) || b[1]!=b'.' {return None;}
    let n=std::str::from_utf8(&b[2..4]).ok()?.parse::<usize>().ok()?.checked_sub(1)?;(n<64).then_some((b[0]-b'A') as usize*64+n)
}
fn key(keys:&serde_json::Value,id:&str)->Result<(u8,u8)> {
    let (a,b)=keys[id].as_str().and_then(|s|s.split_once(',')).ok_or_else(||format!("Key {id} missing"))?;
    Ok((a.parse().map_err(|_|"Invalid key")?,b.parse().map_err(|_|"Invalid key")?))
}
fn press(sh:&Shared,key:(u8,u8),control:&Control)->Result<()> {
    sh.set_key(key.0,key.1,true);let result=control.wait(70);sh.set_key(key.0,key.1,false);result?;control.wait(70)
}
fn select(sh:&Shared,r:&Request,control:&Control,keys:&serde_json::Value)->Result<String> {
    press(sh,key(keys,if r.song {"song"}else{"pattern"})?,control)?;
    let deadline=Instant::now();let mut queued=false;let mut previous=None;let mut progress=Instant::now();
    loop {
        control.check()?;let s=sh.snapshot();
        if let Some(current)=slot(&s,r.song) {
            if previous!=Some(current) {previous=Some(current);progress=Instant::now();}
            if current==r.index {control.wait(120)?;let settled=sh.snapshot();if slot(&settled,r.song)==Some(r.index) {return Ok(lcd(&settled));}continue;}
            // A firmware mode change can consume the first encoder transition.
            // Retry only after the displayed selection has stopped progressing.
            if !queued || progress.elapsed()>Duration::from_secs(1) {sh.set_encoder(r.index as i32-current as i32);queued=true;progress=Instant::now();}
        }
        if deadline.elapsed()>Duration::from_secs(15) {return Err(format!("Selection timeout: {}",lcd(&s)));}control.wait(20)?;
    }
}
struct Session {sh:Shared, output:Arc<audio::AudioOut>, frames:Arc<AtomicU64>, bytes:Option<Vec<u8>>, booted:bool, boots:u64}
impl Session {
    fn new(volume:f32)->Result<Self> {
        let sh=Shared::new();let output=Arc::new(audio::AudioOut::new()?);output.set_master_vol(volume);output.set_enabled(false);
        let frames=Arc::new(AtomicU64::new(0));let n=frames.clone();let out=output.clone();
        sh.set_audio_sink(Some(Arc::new(move |samples,speed|{n.fetch_add((samples.len()/2) as u64,Ordering::Relaxed);out.push(samples,speed);})));
        Ok(Self{sh,output,frames,bytes:None,booted:false,boots:0})
    }
    fn idle(&self) {self.output.set_enabled(false);self.sh.set_paused(true);self.output.clear();}
    fn play(&mut self,r:&Request,control:&Control,keys:&serde_json::Value)->Result<()> {
        control.check()?;
        let size=std::fs::metadata(&r.esx).map_err(|e|e.to_string())?.len();if !(0x250000..=64*1024*1024).contains(&size) {return Err("Invalid snapshot size".into());}
        let bytes=std::fs::read(&r.esx).map_err(|e|e.to_string())?;
        if &bytes[..4]!=b"KORG" || &bytes[8..12]!=b"ESX\0" {return Err("Invalid ESX snapshot".into());}
        self.sh.set_realtime(false);
        if self.bytes.as_ref()!=Some(&bytes) {
            self.sh.shutdown();self.sh.reset_sd_nvram()?;self.sh.set_esx_path(Some(r.esx.clone()));
            self.bytes=Some(bytes);self.booted=false;self.boots+=1;
            send(r.id,"LOADING","Caricamento delle modifiche",&self.boots.to_string());self.sh.boot(BootMode::SdStock);
        } else {send(r.id,"LOADING","Selezione nella sessione pronta",&self.boots.to_string());self.sh.set_paused(false);}
        if !self.booted {
            let start=Instant::now();loop {
                control.check()?;let s=self.sh.snapshot();if let Some(e)=s.error {return Err(e);}
                if s.dsp_boot==3 && slot(&s,false)==Some(0) {self.booted=true;break;}
                if start.elapsed()>Duration::from_secs(45) {return Err("Firmware boot timeout".into());}control.wait(20)?;
            }
        }
        press(&self.sh,key(keys,"stop")?,control)?;
        let selected=select(&self.sh,r,control,keys)?;send(r.id,"READY",&selected,&self.boots.to_string());
        self.output.set_tube_gain(r.tube);self.sh.set_realtime(true);control.wait(100)?;self.output.clear();self.output.set_enabled(true);
        let mut start_frame=self.frames.load(Ordering::Relaxed);press(&self.sh,key(keys,"play")?,control)?;
        let mut last=Instant::now()-Duration::from_secs(1);let mut saw_play=false;let mut not_playing=0;let mut start=Instant::now();
        loop {
            control.check()?;let s=self.sh.snapshot();if let Some(e)=s.error {return Err(e);}
            let play=s.leds[5]&(1<<3)!=0;if play {saw_play=true;not_playing=0;}else if saw_play {not_playing+=1;}
            if !saw_play && start.elapsed()>Duration::from_secs(3) {return Err("Il firmware non ha avviato il playback".into());}
            let count=self.frames.load(Ordering::Relaxed).saturating_sub(start_frame);
            let end_pattern=!r.song && !r.repeat && count as f64>=r.duration*44100.;
            if end_pattern || (r.song && not_playing>=5) {
                if r.song && r.repeat {
                    self.output.set_enabled(false);press(&self.sh,key(keys,"stop")?,control)?;select(&self.sh,r,control,keys)?;self.output.clear();self.output.set_enabled(true);press(&self.sh,key(keys,"play")?,control)?;
                    start_frame=self.frames.load(Ordering::Relaxed);saw_play=false;not_playing=0;start=Instant::now();
                } else {send(r.id,"FINISHED",&lcd(&s),"");return Ok(());}
            }
            if last.elapsed()>=Duration::from_millis(100) {
                let a=metrics::audio_stats();send(r.id,if saw_play {"PLAYING"}else{"READY"},&lcd(&s),&format!("{}\t{:.6}\t{}\t{}\t{}",count,self.output.level(),a.underruns.load(Ordering::Relaxed),a.active.load(Ordering::Relaxed),self.boots));last=Instant::now();
            }
            control.wait(20)?;
        }
    }
}
fn run(o:&Options,control:&Control)->Result<()> {
    runtime(o)?;
    let keys:serde_json::Value=serde_json::from_slice(&std::fs::read(o.root.join("emu-sx/keymap.json")).map_err(|e|e.to_string())?).map_err(|e|e.to_string())?;
    let mut session=Session::new(o.volume)?;let mut next=Some(Command::Play(o.first.clone()));
    loop {
        let cmd=if let Some(cmd)=next.take() {cmd}else {
            let line=control.next();match parse_command(&line,&o.session) {Ok(cmd)=>cmd,Err(e)=>{send(0,"ERROR",&e,"");continue;}}
        };
        match cmd {
            Command::Quit=>{session.idle();session.sh.shutdown();return Ok(());},
            Command::Stop(id)=>{session.idle();send(id,"STOPPED","Ascolto fermato; sessione pronta","");},
            Command::Play(r)=>{
                let result=session.play(&r,control,&keys);session.idle();
                if let Err(e)=result {if e!=INTERRUPTED {send(r.id,"ERROR",&e,"");}}
            }
        }
    }
}
fn main() {
    let (tx,rx)=mpsc::channel();std::thread::spawn(move || {for line in io::stdin().lock().lines() {match line {Ok(s)=>{if s.len()>4096 {let _=tx.send("QUIT".into());return;}if tx.send(s.trim_end_matches('\r').to_owned()).is_err(){return;}},Err(_)=>break}}let _=tx.send("QUIT".into());});
    let mut id=0;let result=Options::parse().and_then(|o|{id=o.first.id;run(&o,&Control{rx,pending:RefCell::new(None)})});
    if let Err(e)=result {send(id,"ERROR",&e,"");eprintln!("{e}");std::process::exit(1);}
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test] fn commands() {
        let root=Path::new("session");
        for bad in ["","STOP","STOP\t0","QUIT\textra","PLAY\t1\tpattern\t256\t1\t0\t0\tpreview-1.esx","PLAY\t1\tsong\t64\t1\t0\t0\tpreview-1.esx","PLAY\t1\tpattern\t0\t1\tNaN\t0\tpreview-1.esx","PLAY\t1\tpattern\t0\t1\t0\tinf\tpreview-1.esx","PLAY\t1\tpattern\t0\t0\t0\t0\tpreview-1.esx","PLAY\t1\tpattern\t0\t1\t0\t0\t../preview-1.esx","PLAY\t1\tpattern\t0\t1\t0\t0\t/preview-1.esx","PLAY\t1\tpattern\t0\t1\t0\t0\t..\\preview-1.esx"] {assert!(parse_command(bad,root).is_err(),"{bad}");}
        assert!(matches!(parse_command("STOP\t5",root),Ok(Command::Stop(5))));
        let Command::Play(r)=parse_command("PLAY\t8\tsong\t63\t1\t0\t0.5\tpreview-8.esx",root).unwrap() else {panic!()};assert_eq!(r.id,8);assert_eq!(r.esx,root.join("preview-8.esx"));assert_eq!(r.index,63);
    }
    #[test] fn latest_and_eof() {
        let(tx,rx)=mpsc::channel();let c=Control{rx,pending:RefCell::new(None)};
        tx.send("old".into()).unwrap();tx.send("new".into()).unwrap();assert!(c.check().is_err());assert_eq!(c.next(),"new");
        tx.send("QUIT".into()).unwrap();tx.send("later".into()).unwrap();assert_eq!(c.next(),"QUIT");
    }
}
