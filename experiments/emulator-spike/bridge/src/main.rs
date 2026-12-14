// SPDX-License-Identifier: GPL-2.0-only
// Standalone experimental process. The editor communicates through pipes;
// it does not link sh3core, machine.rs or the upstream audio frontend.
#[path = "../../../../build/external/NewTribe-SX/emu-sx/app/src/metrics.rs"]
mod metrics;
#[path = "../../../../build/external/NewTribe-SX/emu-sx/app/src/machine.rs"]
mod machine;
#[path = "../../../../build/external/NewTribe-SX/emu-sx/app/src/audio.rs"]
mod audio;
use machine::{BootMode, Shared};
use std::{io::{self, BufRead, Write}, path::PathBuf, sync::{Arc, mpsc, atomic::{AtomicU64, Ordering}}, time::{Duration, Instant}};

type Result<T> = std::result::Result<T, String>;
fn send(state: &str, message: &str, extra: &str) {
    let clean: String = message.chars().map(|c| if c.is_control() {' '} else {c}).collect();
    println!("ESXEMU\t1\t{state}\t{clean}\t{extra}");
    let _ = io::stdout().flush();
}
struct Options {root: PathBuf, session: PathBuf, esx: PathBuf, song: bool, index: usize, repeat: bool, duration: f64, tube: f32, volume: f32}
impl Options {
    fn parse() -> Result<Self> {
        let args: Vec<_> = std::env::args().skip(1).collect();
        if args.len()%2!=0 {return Err("Expected option/value pairs".into());}
        let mut values=std::collections::HashMap::new();
        for p in args.chunks_exact(2) {if values.insert(p[0].as_str(),p[1].as_str()).is_some() {return Err("Duplicate argument".into());}}
        for key in values.keys() {if !["--root","--session","--esx","--mode","--index","--loop","--duration","--tube","--volume"].contains(key) {return Err(format!("Unknown argument {key}"));}}
        let get=|key| values.get(key).copied().ok_or_else(|| format!("Missing {key}"));
        let song=match get("--mode")? {"pattern"=>false,"song"=>true,_=>return Err("Invalid mode".into())};
        let index=get("--index")?.parse().map_err(|_|"Invalid index")?;
        let repeat=match get("--loop")? {"0"=>false,"1"=>true,_=>return Err("Invalid loop".into())};
        let duration:f64=get("--duration")?.parse().map_err(|_|"Invalid duration")?;
        let tube:f32=get("--tube")?.parse().map_err(|_|"Invalid tube")?;
        let volume:f32=get("--volume")?.parse().map_err(|_|"Invalid volume")?;
        if index>=if song {64}else{256} || !duration.is_finite() || duration<0. || (!song && !repeat && duration<=0.) || !tube.is_finite() || !(0. ..=1.).contains(&tube) || !volume.is_finite() || !(0. ..=1.).contains(&volume) {return Err("Argument out of range".into());}
        Ok(Self{root:PathBuf::from(get("--root")?).canonicalize().map_err(|e|e.to_string())?,session:PathBuf::from(get("--session")?),esx:PathBuf::from(get("--esx")?).canonicalize().map_err(|e|e.to_string())?,song,index,repeat,duration,tube,volume})
    }
}
// All writable state belongs to this editor session. No shared upstream NVRAM.
fn runtime(o: &Options) -> Result<()> {
    let dest=o.session.join("runtime");std::fs::create_dir(&dest).map_err(|e|e.to_string())?;
    std::fs::create_dir(dest.join("emu-sx")).map_err(|e|e.to_string())?;
    for name in ["raw/esx1sd_bfs_512k.bin","raw/esx1sd_bds_1m_raw.bin","ESX0103N.BSS","ESX0102D.BDS"] {
        let rel=PathBuf::from("firmware/factory/sd").join(name);let to=dest.join(&rel);
        std::fs::create_dir_all(to.parent().unwrap()).map_err(|e|e.to_string())?;
        std::fs::copy(o.root.join(rel),to).map_err(|e|format!("Firmware stock: {e}"))?;
    }
    std::env::set_var("ESX_DIR",dest.join("emu-sx"));Ok(())
}
fn lcd(s: &machine::Snapshot) -> String {format!("{} | {}",String::from_utf8_lossy(&s.lcd[0][..8]).trim(),String::from_utf8_lossy(&s.lcd[1][..5]).trim())}
fn slot(s: &machine::Snapshot, song: bool) -> Option<usize> {
    let b=&s.lcd[1];
    if song {if &b[..2]!=b"S." {return None;}return std::str::from_utf8(&b[2..4]).ok()?.parse::<usize>().ok()?.checked_sub(1);}
    if !(b'A'..=b'D').contains(&b[0]) || b[1]!=b'.' {return None;}
    let n=std::str::from_utf8(&b[2..4]).ok()?.parse::<usize>().ok()?.checked_sub(1)?;
    (n<64).then_some((b[0]-b'A') as usize*64+n)
}
struct Control {rx:mpsc::Receiver<String>}
impl Control {
    fn check(&self) -> Result<()> {
        while let Ok(command)=self.rx.try_recv() {if command=="QUIT" || command=="STOP" {return Err("cancelled".into());} else {return Err("Unknown control command".into());}}
        Ok(())
    }
    fn wait(&self, ms:u64) -> Result<()> {let start=Instant::now();while start.elapsed()<Duration::from_millis(ms) {self.check()?;std::thread::sleep(Duration::from_millis(5));}Ok(())}
}
fn press(sh:&Shared,key:(u8,u8),control:&Control)->Result<()> {
    sh.set_key(key.0,key.1,true);let result=control.wait(70);sh.set_key(key.0,key.1,false);result?;control.wait(70)
}
fn select(sh:&Shared,o:&Options,control:&Control,keys:&serde_json::Value)->Result<String> {
    if o.song {press(sh,key(keys,"song")?,control)?;}
    let deadline=Instant::now();let mut queued=false;
    loop {
        control.check()?;let s=sh.snapshot();
        if let Some(current)=slot(&s,o.song) {
            if current==o.index {
                control.wait(120)?;let settled=sh.snapshot();
                if slot(&settled,o.song)==Some(o.index) {return Ok(lcd(&settled));}
                continue;
            }
            if !queued {sh.set_encoder(o.index as i32-current as i32);queued=true;}
        }
        if deadline.elapsed()>Duration::from_secs(15) {return Err(format!("Selection timeout: {}",lcd(&s)));}
        control.wait(20)?;
    }
}
fn key(keys:&serde_json::Value,id:&str)->Result<(u8,u8)> {
    let (a,b)=keys[id].as_str().and_then(|s|s.split_once(',')).ok_or_else(||format!("Key {id} missing"))?;
    Ok((a.parse().map_err(|_|"Invalid key")?,b.parse().map_err(|_|"Invalid key")?))
}
fn run(o:&Options,control:&Control)->Result<()> {
    send("LOADING","Avvio firmware stock SD","");runtime(o)?;
    let keys:serde_json::Value=serde_json::from_slice(&std::fs::read(o.root.join("emu-sx/keymap.json")).map_err(|e|e.to_string())?).map_err(|e|e.to_string())?;
    let sh=Shared::new();let output=Arc::new(audio::AudioOut::new()?);
    output.set_master_vol(o.volume);output.set_tube_gain(o.tube);output.set_enabled(false);
    let frames=Arc::new(AtomicU64::new(0));let n=frames.clone();let out=output.clone();
    sh.set_audio_sink(Some(Arc::new(move |samples,speed|{n.fetch_add((samples.len()/2) as u64,Ordering::Relaxed);out.push(samples,speed);})));sh.set_esx_path(Some(o.esx.clone()));sh.set_realtime(false);sh.boot(BootMode::SdStock);
    // Always shut down the machine before releasing audio/runtime, including errors/cancel.
    let result=(|| {
        let boot=Instant::now();loop {
            control.check()?;let s=sh.snapshot();if let Some(e)=s.error {return Err(e);}
            if s.dsp_boot==3 && slot(&s,false)==Some(0) {break;}
            if boot.elapsed()>Duration::from_secs(45) {return Err("Firmware boot timeout".into());}control.wait(20)?;
        }
        let selected=select(&sh,o,control,&keys)?;send("READY",&selected,"");
        sh.set_realtime(true);control.wait(150)?;output.clear();output.set_enabled(true);
        let mut start_frame=frames.load(Ordering::Relaxed);
        press(&sh,key(&keys,"play")?,control)?;
        let mut last=Instant::now()-Duration::from_secs(1);let mut saw_play=false;let mut not_playing=0;let mut start=Instant::now();
        loop {
            control.check()?;let s=sh.snapshot();if let Some(e)=s.error {return Err(e);}
            let play=s.leds[5]&(1<<3)!=0;
            if play {saw_play=true;not_playing=0;} else if saw_play {not_playing+=1;}
            if !saw_play && start.elapsed()>Duration::from_secs(3) {return Err("Il firmware non ha avviato il playback".into());}
            let count=frames.load(Ordering::Relaxed).saturating_sub(start_frame);
            let end_pattern=!o.song && !o.repeat && count as f64>=o.duration*44100.;
            if end_pattern || (o.song && not_playing>=5) {
                if o.song && o.repeat {output.set_enabled(false);press(&sh,key(&keys,"stop")?,control)?;select(&sh,o,control,&keys)?;output.clear();output.set_enabled(true);press(&sh,key(&keys,"play")?,control)?;start_frame=frames.load(Ordering::Relaxed);saw_play=false;not_playing=0;start=Instant::now();}
                else {send("FINISHED",&lcd(&s),"");break;}
            }
            if last.elapsed()>=Duration::from_millis(100) {
                let a=metrics::audio_stats();send(if saw_play {"PLAYING"}else{"READY"},&lcd(&s),&format!("{}\t{:.6}\t{}\t{}",count,output.level(),a.underruns.load(Ordering::Relaxed),a.active.load(Ordering::Relaxed)));last=Instant::now();
            }
            control.wait(20)?;
        }Ok(())
    })();
    output.set_enabled(false);sh.set_paused(true);sh.shutdown();result
}
fn main() {
    let (tx,rx)=mpsc::channel();std::thread::spawn(move || {for line in io::stdin().lock().lines() {match line {Ok(s)=>{if tx.send(s.trim().to_owned()).is_err(){return;}},Err(_)=>break}}let _=tx.send("QUIT".into());});
    let result=Options::parse().and_then(|o|run(&o,&Control{rx}));
    match result {Ok(())=>send("STOPPED","Riproduzione terminata",""),Err(e) if e=="cancelled"=>send("STOPPED","Riproduzione fermata",""),Err(e)=>{send("ERROR",&e,"");eprintln!("{e}");std::process::exit(1);}}
}
