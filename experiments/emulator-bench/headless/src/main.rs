// GPL-2.0-only: test driver using NewTribe-SX's GPL machine adapter.
#[path = "../../../../build/external/NewTribe-SX/emu-sx/app/src/metrics.rs"]
mod metrics;
#[path = "../../../../build/external/NewTribe-SX/emu-sx/app/src/machine.rs"]
mod machine;
use machine::{BootMode,Shared};
use std::sync::{Arc,Mutex};
use std::time::{Duration,Instant};
use std::io::Write;
#[repr(C)] struct Timespec {sec:i64,nsec:i64}
unsafe extern "C" {fn clock_gettime(id:i32,out:*mut Timespec)->i32;}
fn cpu()->f64 {let mut t=Timespec{sec:0,nsec:0};#[cfg(target_os="macos")] let id=12;#[cfg(not(target_os="macos"))] let id=2;unsafe {assert_eq!(clock_gettime(id,&mut t),0);}t.sec as f64+t.nsec as f64*1e-9}
fn lcd(s:&machine::Snapshot)->String {format!("{} | {}",String::from_utf8_lossy(&s.lcd[0][..8]),String::from_utf8_lossy(&s.lcd[1][..8]))}
fn key(km:&serde_json::Value,name:&str)->(u8,u8) {let (r,m)=km[name].as_str().expect(name).split_once(',').unwrap();(r.parse().unwrap(),m.parse().unwrap())}
fn press(sh:&Shared,key:(u8,u8)) {sh.set_key(key.0,key.1,true);std::thread::sleep(Duration::from_millis(100));sh.set_key(key.0,key.1,false);std::thread::sleep(Duration::from_millis(100));}
fn wav(path:&str,pcm:&[i16]) {let mut f=std::fs::File::create(path).unwrap();let len=(pcm.len()*2) as u32;f.write_all(b"RIFF").unwrap();f.write_all(&(len+36).to_le_bytes()).unwrap();f.write_all(b"WAVEfmt ").unwrap();for v in [16u32,0x00020001,44100,176400,0x00100004]{f.write_all(&v.to_le_bytes()).unwrap();}f.write_all(b"data").unwrap();f.write_all(&len.to_le_bytes()).unwrap();for v in pcm{f.write_all(&v.to_le_bytes()).unwrap();}}
struct Capture {armed:bool,pcm:Vec<i16>,wanted:usize,started:Option<Instant>,cpu_start:f64,ended:Option<Instant>,cpu_end:f64,callbacks:u64,max_gap:f64,last:Option<Instant>}
fn main(){
 let args:Vec<_>=std::env::args().collect();assert!(args.len()>=6,"ESX MODE WAV JSON SECONDS");
 let esx=std::path::PathBuf::from(&args[1]);let mode=&args[2];let seconds:f64=args[5].parse().unwrap();
 let dir=machine::esx_dir();let km:serde_json::Value=serde_json::from_slice(&std::fs::read(dir.join("keymap.json")).unwrap()).unwrap();
 let sh=Shared::new();sh.reset_sd_nvram().unwrap();sh.set_esx_path(Some(esx));sh.set_realtime(false);
 let cap=Arc::new(Mutex::new(Capture{armed:false,pcm:Vec::with_capacity((seconds*88200.) as usize),wanted:(seconds*88200.) as usize,started:None,cpu_start:0.,ended:None,cpu_end:0.,callbacks:0,max_gap:0.,last:None}));
 let state=cap.clone();sh.set_audio_sink(Some(Arc::new(move |samples,_speed|{let mut c=state.lock().unwrap();if !c.armed || c.ended.is_some(){return;}let now=Instant::now();if c.started.is_none(){c.started=Some(now);c.cpu_start=cpu();}if let Some(last)=c.last {c.max_gap=c.max_gap.max((now-last).as_secs_f64());}c.last=Some(now);c.callbacks+=1;let n=(c.wanted-c.pcm.len()).min(samples.len());c.pcm.extend_from_slice(&samples[..n]);if c.pcm.len()==c.wanted {c.ended=Some(Instant::now());c.cpu_end=cpu();}})));
 let boot=Instant::now();let boot_cpu=cpu();sh.boot(BootMode::SdStock);let mut ready=false;
 while boot.elapsed()<Duration::from_secs(90){let s=sh.snapshot();if let Some(e)=s.error{panic!("boot: {e}");}if s.dsp_boot==3 && String::from_utf8_lossy(&s.lcd[1][..8]).contains("A.01"){ready=true;break;}std::thread::sleep(Duration::from_millis(20));}
 let boot_wall=boot.elapsed().as_secs_f64();let boot_cpu=cpu()-boot_cpu;eprintln!("boot {:.3}s ready={} {}",boot_wall,ready,lcd(&sh.snapshot()));assert!(ready,"Boot timeout");
 if mode=="song" {press(&sh,key(&km,"song"));eprintln!("song mode {}",lcd(&sh.snapshot()));}
 std::thread::sleep(Duration::from_millis(200));
 // The first drain after arming anchors CPU and wall time; includes key-scan latency.
 cap.lock().unwrap().armed=true;let play=key(&km,"play");sh.set_key(play.0,play.1,true);
 let wait=Instant::now();let mut released=false;
 loop{if !released && wait.elapsed()>Duration::from_millis(100){sh.set_key(play.0,play.1,false);released=true;}if cap.lock().unwrap().ended.is_some(){break;}if wait.elapsed()>Duration::from_secs(180){panic!("capture timeout: {}",lcd(&sh.snapshot()));}std::thread::sleep(Duration::from_millis(2));}
 sh.set_paused(true);std::thread::sleep(Duration::from_millis(30));let snap=sh.snapshot();let c=cap.lock().unwrap();
 let wall=(c.ended.unwrap()-c.started.unwrap()).as_secs_f64();let cpu_secs=c.cpu_end-c.cpu_start;
 wav(&args[3],&c.pcm);
 let report=serde_json::json!({"engine":"NewTribe-SX stock SD","boot_wall_s":boot_wall,"boot_cpu_s":boot_cpu,"capture_wall_s":wall,"capture_cpu_s":cpu_secs,"audio_s":seconds,"cpu_percent_one_core":cpu_secs/seconds*100.,"speed_audio_per_wall":seconds/wall,"samples":c.pcm.len(),"dsp_aot":snap.dsp_aot,"reported_speed":snap.speed,"lcd":lcd(&snap),"callbacks":c.callbacks,"max_callback_gap_ms":c.max_gap*1000.,"mode":mode,"rate":44100});
 std::fs::write(&args[4],serde_json::to_string_pretty(&report).unwrap()).unwrap();println!("{}",report);drop(c);sh.shutdown();
}
