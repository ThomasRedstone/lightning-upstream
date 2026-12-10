//! Ubuntu Touch push helper's decryptor: `lightning-push-decrypt <store-dir>`,
//! the Matrix notification JSON on stdin, one JSON object on stdout.
//! No network, no credentials: it reads keys the app already stored.

#[path = "../pushdecrypt/mod.rs"]
mod pushdecrypt;

use std::io::Read;

fn main() {
    std::panic::set_hook(Box::new(|_| {}));
    let Some(store_dir) = std::env::args_os().nth(1) else {
        std::process::exit(2);
    };
    let mut input = String::new();
    if std::io::stdin().take(1 << 20).read_to_string(&mut input).is_err() {
        std::process::exit(1);
    }
    let notification: serde_json::Value = match serde_json::from_str(&input) {
        Ok(v) => v,
        Err(_) => std::process::exit(1),
    };
    let runtime = match tokio::runtime::Builder::new_current_thread().enable_all().build() {
        Ok(rt) => rt,
        Err(_) => std::process::exit(1),
    };
    let out = runtime.block_on(pushdecrypt::decrypt(std::path::Path::new(&store_dir), &notification));
    println!("{out}");
}
