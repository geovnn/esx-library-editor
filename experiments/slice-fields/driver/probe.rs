// SPDX-License-Identifier: GPL-2.0-only
// Included only into a generated build/ copy of the upstream adapter. No core
// or firmware patch: this exposes controlled calls and raw audio to research.
pub fn research_probe(request:&serde_json::Value)->Result<serde_json::Value,String> {
    let path=std::path::PathBuf::from(request["fixture"].as_str().ok_or("fixture")?);
    let input=std::fs::read(&path).map_err(|e|e.to_string())?;
    let (mut m,_)=load_sd_machine(false,Some(&path))?;
    core::emu_set_threaded(m.h,0);
    if request["mode"]=="render" {return research_render(&mut m,request);}
    // BFS has installed its stock HAL. Load the unchanged stock BSS payload
    // where its bootloader loads it; no application/main-loop startup required.
    let bss=std::fs::read(repo_root().join("firmware/factory/sd/ESX0103N.BSS")).map_err(|e|e.to_string())?;
    write_sdram_slice(m.h,0x0C08_0000,&bss[0x20..]);
    if request["mode"]=="generate" {
        let mut results=Vec::new();
        for item in request["items"].as_array().ok_or("items")? {
            let sample=item["sample"].as_u64().unwrap() as usize;
            let start=item["start"].as_u64().unwrap() as usize;
            let count=item["count"].as_u64().unwrap() as usize;
            let h=0x1b0100+sample*40;
            let address=u32::from_be_bytes(input[h+8..h+12].try_into().unwrap()) as usize;
            let offset=0x250000+address+16+start*2;
            write_sdram_slice(m.h,0x0D90_0000,&input[offset..offset+count*2]);
            write_sdram_slice(m.h,0x0D80_0000,&[0xA5;16]);
            core::emu_set(m.h,18,0x700000F0);core::emu_set(m.h,15,0x0DFF_0000);core::emu_set(m.h,17,0x0DFF_F000);
            core::emu_set(m.h,4,0x0D90_0000);core::emu_set(m.h,5,count as u64);core::emu_set(m.h,6,0x0D80_0000);core::emu_set(m.h,16,0x0C09_3198);core::emu_set(m.h,25,0);
            core::emu_set_stop_pc(m.h,0x0DFF_F000);let n=core::emu_run(m.h,10_000_000);
            let pc=core::emu_get(m.h,16);if pc!=0x0DFF_F000 {return Err(format!("Routine did not return: pc={pc:08x}, n={n}"));}
            let fields:Vec<_>=(1..4).map(|i|core::emu_read32(m.h,0x0D80_0000+i*4)).collect();
            results.push(serde_json::json!({"sample":sample,"slice":item["slice"],"start":start,"count":count,"fields":fields,"instructions":n}));
        }
        return Ok(serde_json::json!({"entry":"0x0C093198","results":results}));
    }
    Err("Unknown mode".into())
}

fn research_drain(m:&Machine)->Vec<i16> {
    let mut result=Vec::new();let mut buffer=[0i16;8192];
    loop {let n=core::emu_dsp_audio(m.h,0,buffer.as_mut_ptr(),buffer.len());result.extend_from_slice(&buffer[..n]);if n<buffer.len(){break;}}
    result
}
fn research_lcd()->String {
    HW.with(|c| {let c=c.borrow();let hw=c.as_ref().unwrap();format!("{} | {}",String::from_utf8_lossy(&hw.lcd.ddram[..8]),String::from_utf8_lossy(&hw.lcd.ddram[40..45]))})
}
fn research_render(m:&mut Machine,request:&serde_json::Value)->Result<serde_json::Value,String> {
    let deadline=Instant::now();let mut ready=false;
    while deadline.elapsed()<Duration::from_secs(60) {
        m.run(25000);let _=research_drain(m);
        if core::emu_dsp_word(m.h,2)==3 && research_lcd().ends_with("A.01 ") {ready=true;break;}
    }
    if !ready {return Err(format!("Boot timeout: {}",research_lcd()));}
    let settle=core::emu_dsp_word(m.h,32);
    while core::emu_dsp_word(m.h,32)-settle<4410 {m.run(25000);let _=research_drain(m);}
    core::emu_watch(m.h,0x0C104F98,0x0C1050A0);
    let mut pressed=HashSet::new();pressed.insert((9,4));m.set_keys(&pressed);
    let start=core::emu_dsp_word(m.h,32);let wanted=(request["seconds"].as_f64().unwrap_or(2.)*88200.) as usize;
    let mut pcm=Vec::with_capacity(wanted);let mut released=false;let mut snap=serde_json::Value::Null;
    while pcm.len()<wanted {
        m.run(25000);let samples=research_drain(m);let n=(wanted-pcm.len()).min(samples.len());pcm.extend_from_slice(&samples[..n]);
        if !released && core::emu_dsp_word(m.h,32)-start>=4410 {
            m.set_keys(&HashSet::new());released=true;
            let base=0x0C104F98;let mut data=serde_json::Map::new();
            for i in [44,48,52,84,88,92,112,116,120,124,128] {data.insert(format!("+{i}"),core::emu_read32(m.h,base+i).into());}snap=serde_json::Value::Object(data);
        }
        if deadline.elapsed()>Duration::from_secs(90) {return Err("Render timeout".into());}
    }
    let mut bytes=Vec::with_capacity(pcm.len()*2);for v in &pcm {bytes.extend_from_slice(&v.to_le_bytes());}
    std::fs::write(request["pcm"].as_str().ok_or("pcm")?,bytes).map_err(|e|e.to_string())?;
    let mut writes=Vec::new();for i in 0..256 {
        let (mut pc,mut a,mut sz,mut v)=(0,0,0,0);
        if core::emu_watch_get(m.h,i,&mut pc,&mut a,&mut sz,&mut v)==0 {break;}
        writes.push(serde_json::json!({"pc":format!("0x{pc:08X}"),"address":format!("0x{a:08X}"),"size":sz,"value":v}));
    }
    Ok(serde_json::json!({"lcd":research_lcd(),"frames":pcm.len()/2,"rate":44100,"dsp_aot":core::emu_dsp_word(m.h,59)!=0,"threaded":false,"voice_at_100ms":snap,"voice_writes":writes,"wall_s":deadline.elapsed().as_secs_f64()}))
}
