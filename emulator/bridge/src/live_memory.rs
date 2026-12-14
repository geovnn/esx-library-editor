// SPDX-License-Identifier: GPL-2.0-only
// Stock SD 01.03 adapter extension. Included only in the generated GPL machine
// module. Writes execute on the emulation thread between CPU chunks.
use super::*;
use std::sync::mpsc;

const PATTERN_BYTES:usize=4280;
const AUDIO_FILE:usize=0x250000;
const PATTERN_RAM:u32=0x0c2d0200;
const SONG_RAM:u32=0x0c400000;
const BPS_RAM:u32=0x0c480000;
const PCM_RAM:u32=0x0c520000;
const MAX_PCM:usize=24*1024*1024;
#[derive(Debug)]
pub struct Report {pub bytes:usize,pub frames:u64,pub active_pattern:u8,pub active_pointer:u32}
pub(super) struct Update {pub before:Arc<Vec<u8>>,pub after:Arc<Vec<u8>>,pub reply:mpsc::Sender<Result<Report,String>>}
impl Shared {
    pub fn sync_esx(&self,before:Arc<Vec<u8>>,after:Arc<Vec<u8>>)->mpsc::Receiver<Result<Report,String>> {
        let(tx,rx)=mpsc::channel();
        *self.inner.live_update.lock().unwrap()=Some(Update{before,after,reply:tx});rx
    }
}
fn word(b:&[u8],p:usize)->Result<u32,String> {
    b.get(p..p+4).and_then(|b|b.try_into().ok()).map(u32::from_be_bytes).ok_or_else(||"Truncated ESX field".into())
}
// Check the complete sample layout before any write, including both channels
// and slice spans. Invalid snapshots cannot leave a half-updated machine.
fn validate(b:&[u8])->Result<(),String> {
    if b.len()<AUDIO_FILE+16 || b.len()>AUDIO_FILE+MAX_PCM+16 || &b[..4]!=b"KORG" || &b[8..12]!=b"ESX\0" {return Err("Invalid ESX synchronization snapshot".into());}
    for (base,count,size,channels) in [(0x1b0100,256,40,1),(0x1b2900,128,44,2)] {
        for n in 0..count {
            let h=base+n*size;let start=word(b,h+8)?;if start==u32::MAX {continue;}
            let end=word(b,h+12)?;if end.checked_sub(start).filter(|n|*n>=18).is_none() || end as usize> b.len()-AUDIO_FILE-16 || (end-start-16)%2!=0 {return Err("Invalid PCM span".into());}
            let frames=(end-start-16)/2;
            for ch in 0..channels {
                let a=word(b,h+8+ch*8)?;let z=word(b,h+12+ch*8)?;
                if z.checked_sub(a)!=Some(end-start) || z as usize>b.len()-AUDIO_FILE-16 || word(b,AUDIO_FILE+a as usize)?!=0x80007fff {return Err("Invalid PCM block".into());}
            }
            if channels==1 {
                let slices=b[h+37] as usize;if slices>128 {return Err("Invalid slice count".into());}
                for i in 0..slices {let at=0x1b4200+n*2048+i*16;let s=word(b,at)?;let len=word(b,at+8)?;
                    if len==0 || u64::from(s)+u64::from(len)>u64::from(frames) {return Err("Invalid slice span".into());}
                }
            }
        }
    }
    Ok(())
}
fn changed_runs(old:&[u8],new:&[u8],mut write:impl FnMut(usize,&[u8]))->usize {
    if old==new {return 0;}
    let mut total=0;let mut at=0;
    while at<new.len() {
        if old.get(at)==Some(&new[at]) {at+=1;continue;}
        let first=at;at+=1;while at<new.len() && old.get(at)!=Some(&new[at]) {at+=1;}
        write(first,&new[first..at]);total+=at-first;
    }
    total
}
fn step_byte(offset:usize)->bool {
    for row in 0..14 {
        let (base,length)=if row<9 {(24+row*34,34)}else if row<11 {(330+(row-9)*274,274)}else{(878+(row-11)*32,32)};
        let start=base+if row<9 {18}else if row<11 {18}else{16};
        if (start..base+length).contains(&offset) {return true;}
    }
    (986..1130).contains(&offset) || (1132..1148).contains(&offset)
}
// Only sequence bytes qualify for continuous editing. Parameters, names,
// structural edits, motion, PCM and globals use a warm transport reload.
pub fn can_continue(old:&[u8],new:&[u8])->bool {
    if old.len()!=new.len() {return false;}
    old.iter().zip(new).enumerate().all(|(i,(a,b))|a==b || ((0x200..0x200+256*PATTERN_BYTES).contains(&i) && step_byte((i-0x200)%PATTERN_BYTES)))
}
fn apply(m:&mut Machine,u:&Update)->Result<Report,String> {
    validate(&u.before)?;validate(&u.after)?;
    if !m.is_sd || core::emu_dsp_word(m.h,2)!=3 {return Err("Stock SD machine is not ready for synchronization".into());}
    // Stock SD 01.03 literals identify each fixed mapping. Refuse an alternate
    // firmware before writing any RAM, even if its display and boot state match.
    for (address,value) in [(0x0c09605c,PCM_RAM),(0x0c095844,PATTERN_RAM),
        (0x0c0b9224,SONG_RAM),(0x0c0c3b9c,BPS_RAM+0x100),
        (0x0c0bc1bc,0x0c0f62bc),(0x0c0bc1c0,0x0c1519ec)] {
        if core::emu_read32(m.h,address)!=value {return Err("Unsupported firmware synchronization mapping".into());}
    }
    // Check fixed mappings against firmware-loaded bytes, before changing them.
    let header=read_sdram_slice(m.h,BPS_RAM,12);
    if header!=u.before[0x1b0000..0x1b000c] {return Err("Unexpected firmware sample RAM mapping".into());}
    let pointer=core::emu_read32(m.h,0x0c1519ec);
    let selected=read_sdram_slice(m.h,0x0c0e1c1c,1)[0];
    let active=read_sdram_slice(m.h,0x0c1519f2,1)[0];
    let bank_end=PATTERN_RAM+256*PATTERN_BYTES as u32;
    let caches=[0x0c0f62bc,0x0c0f7374,0x0c0f842c,0x0c0f94e4,0x0c0fa59c];
    let in_bank=(PATTERN_RAM..bank_end).contains(&pointer) && (pointer-PATTERN_RAM)%PATTERN_BYTES as u32==0;
    if !in_bank && !caches.contains(&pointer) {return Err("Unexpected firmware active pattern pointer".into());}
    let mut total=0;
    let regions=[(0x20,0x1e0,0x0c2d0020),(0x200,256*PATTERN_BYTES,PATTERN_RAM),
                 (0x130000,0x8400+0x27100,SONG_RAM),(0x1b0000,0xa0000,BPS_RAM)];
    for (offset,len,address) in regions {
        total+=changed_runs(&u.before[offset..offset+len],&u.after[offset..offset+len],|at,b|write_sdram_slice(m.h,address+at as u32,b));
    }
    for address in [0x0c0f62bc,0x0c0f94e4] {
        let at=0x200+selected as usize*PATTERN_BYTES;
        total+=changed_runs(&u.before[at..at+PATTERN_BYTES],&u.after[at..at+PATTERN_BYTES],|i,b|write_sdram_slice(m.h,address+i as u32,b));
    }
    if pointer!=0x0c0f62bc && !in_bank {
        let at=0x200+active as usize*PATTERN_BYTES;
        total+=changed_runs(&u.before[at..at+PATTERN_BYTES],&u.after[at..at+PATTERN_BYTES],|i,b|write_sdram_slice(m.h,pointer+i as u32,b));
    }
    let old_pcm=&u.before[AUDIO_FILE..];let new_pcm=&u.after[AUDIO_FILE..];
    total+=changed_runs(old_pcm,new_pcm,|i,b|write_sdram_slice(m.h,PCM_RAM+i as u32,b));
    if old_pcm.len()>new_pcm.len() {write_sdram_slice(m.h,PCM_RAM+new_pcm.len() as u32,&vec![0;old_pcm.len()-new_pcm.len()]);}
    // Mirror only changed data into NAND. No full 32-MiB NAND clone/scan on a
    // one-bit edit, and no patch to firmware instructions or CPU registers.
    let nand_regions=[(0x20,0x1e0,SD_NAND_ADDR+SD_NVRAM_OFF as u32+0x20),
        (0x130000,0x8400,SD_NAND_ADDR+0x500000),(0x138400,0x27100,SD_NAND_ADDR+0x510000),
        (0x1b0000,0xa0000,SD_NAND_ADDR+0x600000)];
    for (offset,len,address) in nand_regions {
        changed_runs(&u.before[offset..offset+len],&u.after[offset..offset+len],|at,b|write_sdram_slice(m.h,address+at as u32,b));
    }
    for i in 0..256 {
        let at=0x200+i*PATTERN_BYTES;
        changed_runs(&u.before[at..at+PATTERN_BYTES],&u.after[at..at+PATTERN_BYTES],|n,b|write_sdram_slice(m.h,SD_NAND_ADDR+0x300000+i as u32*0x2000+n as u32,b));
    }
    changed_runs(old_pcm,new_pcm,|i,b|write_sdram_slice(m.h,SD_NAND_ADDR+0x700000+i as u32,b));
    if old_pcm.len()>new_pcm.len() {write_sdram_slice(m.h,SD_NAND_ADDR+0x700000+new_pcm.len() as u32,&vec![0;old_pcm.len()-new_pcm.len()]);}
    Ok(Report{bytes:total,frames:core::emu_dsp_word(m.h,32),active_pattern:active,active_pointer:pointer})
}
pub(super) fn poll(m:&mut Machine,inner:&Inner) {
    let update=inner.live_update.lock().unwrap().take();
    if let Some(update)=update {
        // Flush and join the asynchronous DSP worker before touching shared RAM.
        core::emu_set_threaded(m.h,0);
        let result=apply(m,&update);core::emu_set_threaded(m.h,1);
        let _=update.reply.send(result);
    }
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test] fn runs_do_not_touch_equal_bytes() {let mut out=vec![8,2,8,4,8];let n=changed_runs(&[1,2,3,4,5],&[7,2,6,4,9],|i,b|out[i..i+b.len()].copy_from_slice(b));assert_eq!(out,[7,2,6,4,9]);assert_eq!(n,3);}
    #[test] fn continuous_edits_exclude_parameters() {
        let old=vec![0;AUDIO_FILE+16];
        for (offset,expected) in [(0,false),(8,false),(23,false),(24,false),(41,false),(42,true),(57,true),(58,false),(348,true),(475,true),(476,true),(603,true),(604,false),(894,true),(909,true),(974,false),(986,true),(1002,true),(1129,true),(1130,false),(1132,true),(1147,true),(1148,false),(1159,false)] {
            let mut next=old.clone();next[0x200+255*PATTERN_BYTES+offset]=1;
            assert_eq!(can_continue(&old,&next),expected,"pattern offset {offset}");
        }
        let mut next=old.clone();next[AUDIO_FILE]=1;assert!(!can_continue(&old,&next));
        assert!(!can_continue(&old,&old[..old.len()-1]));
    }
    #[test] fn invalid_snapshots_are_rejected() {assert!(validate(&[]).is_err());assert!(validate(&vec![0;AUDIO_FILE+16]).is_err());}
}
