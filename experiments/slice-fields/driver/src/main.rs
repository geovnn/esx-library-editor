// SPDX-License-Identifier: GPL-2.0-only
#[path = "../../../../build/external/NewTribe-SX/emu-sx/app/src/metrics.rs"]
mod metrics;
#[path = "../../../../build/slice-machine.rs"]
mod machine;
fn main() {
    let args:Vec<_>=std::env::args().collect();
    assert!(args.len()==4,"esx-slice-probe ROOT INPUT.json OUTPUT.json");
    let root=std::path::PathBuf::from(&args[1]).canonicalize().unwrap();
    std::env::set_var("ESX_DIR",root.join("emu-sx"));
    let nvram=root.join("emu-sx/sd_nvram.bin");if nvram.exists(){std::fs::remove_file(nvram).unwrap();}
    let request:serde_json::Value=serde_json::from_slice(&std::fs::read(&args[2]).unwrap()).unwrap();
    match machine::research_probe(&request) {
        Ok(result)=>std::fs::write(&args[3],serde_json::to_string_pretty(&result).unwrap()).unwrap(),
        Err(e)=>{eprintln!("{e}");std::process::exit(1);}
    }
}
