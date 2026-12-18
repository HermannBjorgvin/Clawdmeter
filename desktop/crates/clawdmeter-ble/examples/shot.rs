//! Take a screenshot of the paired Clawdmeter over Bluetooth without the app:
//!
//! ```text
//! cargo run -p clawdmeter-ble --example shot -- [out.png]
//! ```
//!
//! The picture is the one the serial `screenshot` command dumps. Quit the
//! Clawdmeter app first, or use `clawdmeter screenshot <out.png>`, which asks
//! the running app instead.

use std::time::Instant;

use clawdmeter_ble::{AddressCache, Bluetooth, DeviceLink, LinkOptions};

#[tokio::main(flavor = "current_thread")]
async fn main() {
    let out = std::env::args().nth(1).unwrap_or_else(|| "screenshot.png".into());
    let bt = Bluetooth::default();
    let cache = AddressCache::new(std::env::temp_dir().join("clawdmeter-shot-example-address"));
    let (link, _events) = DeviceLink::open(&bt, &cache, &LinkOptions::default()).await.unwrap_or_else(|e| {
        eprintln!("couldn't connect: {e}");
        std::process::exit(1);
    });
    let Some(shooter) = link.shooter() else {
        eprintln!("this board's firmware can't send screenshots over Bluetooth");
        std::process::exit(1);
    };
    let start = Instant::now();
    let shot = shooter.take().await.unwrap_or_else(|e| {
        eprintln!("{e}");
        std::process::exit(1);
    });
    let png = shot.to_png().expect("encode the PNG");
    std::fs::write(&out, png).unwrap_or_else(|e| {
        eprintln!("{out}: {e}");
        std::process::exit(1);
    });
    println!("saved {out} ({}x{}) in {:.1} s", shot.width, shot.height, start.elapsed().as_secs_f32());
}
