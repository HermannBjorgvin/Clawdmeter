//! Test a v3 release on hardware with the normal identity checks and boot confirmation.
//!
//! ```text
//! cargo run -p clawdmeter-ble --example ota -- <dist-dir> [env] [--with-response]
//! ```
//!
//! Quit the desktop app first. Use the directory containing manifest-v3.json
//! and the shared application. The optional env must match the paired device.
//! `--with-response` uses acknowledged writes for every DATA frame.
//! Ctrl-C cancels the transfer before verification.

use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Arc;
use std::time::{Duration, Instant};

use clawdmeter_ble::{AddressCache, Bluetooth, DeviceLink, LinkOptions, UpdateError, UpdateProgress};
use clawdmeter_flash::delivery::{self, Firmware, Via};
use clawdmeter_flash::{release, Manifest};

type Result<T> = std::result::Result<T, Box<dyn std::error::Error>>;

#[tokio::main(flavor = "current_thread")]
async fn main() -> Result<()> {
    let with_response = std::env::args().any(|a| a == "--with-response");
    let mut args = std::env::args().skip(1).filter(|a| a != "--with-response");
    let dist = std::path::PathBuf::from(args.next().ok_or("usage: ota <dist-dir> [env] [--with-response]")?);
    let manifest = Manifest::parse(&std::fs::read_to_string(dist.join(delivery::CATALOG))?)?;
    release::check_firmware(release::installer_version(), &manifest.version)?;
    let manifest = delivery::for_installer(manifest)?;
    let bt = Bluetooth::default();
    let cache = AddressCache::new(std::env::temp_dir().join("clawdmeter-ota-example-address"));
    let (link, _events) = DeviceLink::open(&bt, &cache, &LinkOptions::default()).await?;
    let mut updater = link.updater().ok_or("this board cannot update over Bluetooth")?;
    if with_response {
        updater = updater.with_response();
    }
    let info = updater.info();
    let env = args.next().unwrap_or_else(|| info.env.clone());
    let board = manifest.board(&env).ok_or("unknown board")?;
    if env != info.env
        || !delivery::can_update(
            &env,
            &info.ver,
            &manifest.version,
            info.ota_slot,
            board.app.size.unwrap_or_default() as usize,
        )
    {
        return Err("the paired board, version or update slot does not match this release".into());
    }
    println!("board: {} {} (update slot {} bytes)", info.env, info.ver, info.ota_slot);
    let firmware = Firmware::local(&manifest, board, &dist, Via::Bluetooth)?;
    let image = firmware.app();

    let cancel = Arc::new(AtomicBool::new(false));
    let c = cancel.clone();
    tokio::spawn(async move {
        let _ = tokio::signal::ctrl_c().await;
        c.store(true, Ordering::Relaxed);
    });
    let start = Instant::now();
    let mut shown = u32::MAX;
    let r = updater
        .run(
            image,
            &env,
            |p| match p {
                UpdateProgress::Starting => println!("starting ({} bytes for {env})", image.len()),
                UpdateProgress::Confirming { secs } => {
                    println!("allow it on the board within {secs} s: tap its screen or press a button twice")
                }
                UpdateProgress::Sending { done, total } => {
                    let pct = (u64::from(done) * 100 / u64::from(total.max(1))) as u32;
                    if pct != shown && pct.is_multiple_of(5) {
                        shown = pct;
                        let secs = start.elapsed().as_secs_f32().max(0.1);
                        println!("{pct:3}%  {done}/{total} bytes  {:.1} KB/s", done as f32 / 1024. / secs);
                    }
                }
                UpdateProgress::Verifying => println!("checking on the board"),
            },
            &cancel,
        )
        .await;
    match r {
        Ok(()) | Err(UpdateError::LostAfterEnd) => println!("waiting for reboot and confirmation"),
        Err(e) => return Err(e.into()),
    }
    let key = link.key().to_owned();
    link.close().await;
    drop(updater);
    drop(link);
    let opts = LinkOptions { required_key: Some(key.clone()), ..Default::default() };
    tokio::time::timeout(Duration::from_secs(180), async {
        loop {
            tokio::time::sleep(Duration::from_secs(3)).await;
            let Ok((link, _events)) = DeviceLink::open(&bt, &cache, &opts).await else { continue };
            let updater = link.updater().ok_or("no update service after restart")?;
            let info = updater.info();
            if !key.eq_ignore_ascii_case(link.key())
                || info.env != env
                || info.ver.trim_start_matches(['v', 'V']) != manifest.version.trim_start_matches(['v', 'V'])
            {
                return Err("peripheral, board ID or version changed after restart".into());
            }
            match updater.accept_boot().await {
                Ok(()) => return Ok::<(), Box<dyn std::error::Error>>(()),
                Err(UpdateError::Link(_) | UpdateError::Timeout(_)) => link.close().await,
                Err(e) => return Err(e.into()),
            }
        }
    })
    .await??;
    println!("confirmed {} on {env} in {:.0}s", manifest.version, start.elapsed().as_secs_f32());
    Ok(())
}
