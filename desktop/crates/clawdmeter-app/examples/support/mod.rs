// Simulated v3 release assets shared by the demo window and its hardware-free tests.
use clawdmeter_flash::delivery::{CATALOG, PRESETS};
use clawdmeter_flash::release::sha256_hex;
use serde_json::json;
use std::path::{Path, PathBuf};

pub fn catalog(dir: &Path, envs: &[&str]) -> PathBuf {
    std::fs::create_dir_all(dir).unwrap();
    let mut boards = Vec::new();
    for &env in envs {
        let preset = PRESETS.iter().find(|p| p.env == env).unwrap();
        let (chip, family) = (preset.chip, preset.family);
        let mb = preset.flash_mb;
        let id: u16 = match chip {
            "esp32" => 0,
            "esp32s3" => 9,
            "esp32c6" => 13,
            _ => unreachable!(),
        };
        let slot: u32 = match mb {
            4 => 0x300000,
            8 => 0x330000,
            16 => 0x640000,
            32 => 0xc80000,
            _ => unreachable!(),
        };
        let offset = 0x10000 + if mb == 4 { slot } else { slot * 2 };
        let mut app = vec![0u8; 4096];
        app[0] = 0xe9;
        app[12..14].copy_from_slice(&id.to_le_bytes());
        app[32..36].copy_from_slice(&[0x32, 0x54, 0xcd, 0xab]);
        let tag = format!("CM-SHARED-1:{family}\0");
        app[100..100 + tag.len()].copy_from_slice(tag.as_bytes());
        let mut pos = 256;
        for p in PRESETS.iter().filter(|p| p.family == family) {
            app[pos..pos + p.env.len()].copy_from_slice(p.env.as_bytes());
            pos += p.env.len() + 1;
        }
        app[23] = 1;
        let sha = sha256_hex(&app[..4064]);
        for (i, b) in app[4064..].iter_mut().enumerate() {
            *b = u8::from_str_radix(&sha[i * 2..i * 2 + 2], 16).unwrap();
        }
        let mut boot = vec![0xff; 65536];
        let start = if chip == "esp32" { 0x1000 } else { 0 };
        boot[start..start + 24].copy_from_slice(&app[..24]);
        boot[start + 3] = (mb.ilog2() as u8) << 4;
        let mut at = 0x8000;
        let mut partition = |kind, sub, address: u32, size: u32, name: &str| {
            let e = &mut boot[at..at + 32];
            e.fill(0);
            e[..4].copy_from_slice(&[0xaa, 0x50, kind, sub]);
            e[4..8].copy_from_slice(&address.to_le_bytes());
            e[8..12].copy_from_slice(&size.to_le_bytes());
            e[12..12 + name.len()].copy_from_slice(name.as_bytes());
            at += 32;
        };
        partition(1, 2, 0x9000, 0x5000, "nvs");
        partition(1, 0, 0xe000, 0x2000, "otadata");
        partition(0, 0x10, 0x10000, slot, "app0");
        if mb > 4 {
            partition(0, 0x11, 0x10000 + slot, slot, "app1");
        }
        partition(0x40, 0, offset, 4096, "cm_profile");

        let asset = |stem: String, offset: u32, data: &[u8]| {
            let file = format!("{stem}-v3.0.0.bin");
            std::fs::write(dir.join(&file), data).unwrap();
            json!({"file":file,"size":data.len(),"offset":offset,"sha256":sha256_hex(data)})
        };
        let mut row = asset(format!("shared_{family}"), 0x10000, &app);
        row["env"] = json!(env);
        row["chip"] = json!(chip);
        row["flash_size"] = json!(format!("{mb}MB"));
        row["display_name"] = json!(env);
        row["usb"] = json!([
            asset(format!("boot_{family}_{mb}MB"), 0, &boot),
            asset(format!("preset_{env}"), offset, &preset.profile())
        ]);
        boards.push(row);
    }
    let manifest = dir.join(CATALOG);
    std::fs::write(&manifest, json!({"version":"v3.0.0","schema":2,"boards":boards}).to_string()).unwrap();
    manifest
}
