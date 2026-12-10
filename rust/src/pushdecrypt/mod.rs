//! Offline decryption of one pushed event for the Ubuntu Touch push helper.
//!
//! The helper has no network and five seconds, so this only reads keys the
//! app already stored. It never creates an Olm account: a store without one
//! is refused, because `OlmMachineBuilder::build` would otherwise write one.

use std::path::Path;

use matrix_sdk::{SqliteCryptoStore, SqliteStoreConfig};
use matrix_sdk::ruma::{serde::Raw, OwnedRoomId};
use matrix_sdk_base::crypto::{
    store::CryptoStore, types::events::room::encrypted::EncryptedEvent, DecryptionSettings,
    OlmMachineBuilder, RoomEventDecryptionResult, TrustRequirement,
};
use serde_json::{json, Value};

pub const CRYPTO_DB: &str = "matrix-sdk-crypto.sqlite3";

/// Builds the event the crypto layer expects from a push notification
/// (`sender`, `event_id`, `content`, `room_id`; pushes carry no timestamp).
pub fn encrypted_event_from_push(notification: &Value) -> Option<(OwnedRoomId, Raw<EncryptedEvent>)> {
    if notification.get("type").and_then(Value::as_str) != Some("m.room.encrypted") {
        return None;
    }
    let room_id: OwnedRoomId = notification.get("room_id")?.as_str()?.try_into().ok()?;
    let event = json!({
        "type": "m.room.encrypted",
        "sender": notification.get("sender")?,
        "event_id": notification.get("event_id")?,
        "content": notification.get("content")?,
        "room_id": room_id.as_str(),
        "origin_server_ts": 0,
    });
    let raw = Raw::from_json(serde_json::value::to_raw_value(&event).ok()?);
    Some((room_id, raw))
}

/// Reduces a decrypted event to what a notification may show.
pub fn summarize(decrypted: &Value) -> Value {
    let content = decrypted.get("content").cloned().unwrap_or(Value::Null);
    json!({
        "ok": true,
        "type": decrypted.get("type").cloned().unwrap_or(Value::Null),
        "msgtype": content.get("msgtype").cloned().unwrap_or(Value::Null),
        "body": content.get("body").cloned().unwrap_or(Value::Null),
    })
}

fn failure(reason: &str) -> Value {
    json!({ "ok": false, "reason": reason })
}

pub async fn decrypt(store_dir: &Path, notification: &Value) -> Value {
    let Some((room_id, raw)) = encrypted_event_from_push(notification) else {
        return failure("not_encrypted_push");
    };
    if !store_dir.join(CRYPTO_DB).is_file() {
        return failure("no_store");
    }
    let config = SqliteStoreConfig::new(store_dir).optimize(false).pool_max_size(1);
    let store = match SqliteCryptoStore::open_with_config(&config).await {
        Ok(store) => store,
        Err(_) => return failure("store_open"),
    };
    let account = match store.load_account().await {
        Ok(Some(account)) => account,
        Ok(None) => return failure("no_account"),
        Err(_) => return failure("store_read"),
    };
    let (user_id, device_id) = (account.user_id().to_owned(), account.device_id().to_owned());
    drop(account);
    let machine = match OlmMachineBuilder::new(&user_id, &device_id)
        .with_crypto_store(store)
        .build()
        .await
    {
        Ok(machine) => machine,
        Err(_) => return failure("machine"),
    };
    let settings =
        DecryptionSettings { sender_device_trust_requirement: TrustRequirement::Untrusted };
    match machine.try_decrypt_room_event(&raw, &room_id, &settings).await {
        Ok(RoomEventDecryptionResult::Decrypted(d)) => match d.event.deserialize_as::<Value>() {
            Ok(v) => summarize(&v),
            Err(_) => failure("decode"),
        },
        Ok(RoomEventDecryptionResult::UnableToDecrypt(_)) => failure("missing_key"),
        Err(_) => failure("store_read"),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn only_encrypted_pushes_are_accepted() {
        let plain = json!({"type":"m.room.message","room_id":"!r:x","sender":"@a:x",
                           "event_id":"$e","content":{"body":"hi"}});
        assert!(encrypted_event_from_push(&plain).is_none());
        let ids_only = json!({"room_id":"!r:x","event_id":"$e"});
        assert!(encrypted_event_from_push(&ids_only).is_none());
        let enc = json!({"type":"m.room.encrypted","room_id":"!r:x","sender":"@a:x",
                         "event_id":"$e","content":{"algorithm":"m.megolm.v1.aes-sha2"}});
        let (room, raw) = encrypted_event_from_push(&enc).unwrap();
        assert_eq!(room.as_str(), "!r:x");
        assert!(raw.json().get().contains("\"origin_server_ts\":0"));
    }

    #[test]
    fn summary_keeps_only_the_display_fields() {
        let s = summarize(&json!({"type":"m.room.message","sender":"@a:x",
            "content":{"msgtype":"m.text","body":"hi","formatted_body":"<b>hi</b>"}}));
        assert_eq!(s, json!({"ok":true,"type":"m.room.message","msgtype":"m.text","body":"hi"}));
    }

    #[tokio::test]
    async fn a_pushed_event_decrypts_from_the_stored_session_and_a_foreign_one_does_not() {
        use matrix_sdk::ruma::{device_id, room_id, user_id};
        use matrix_sdk_base::crypto::EncryptionSettings;

        let dir = std::env::temp_dir()
            .join(format!("lightning-pushdecrypt-rt-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        let room = room_id!("!room:example.org");
        let user = user_id!("@me:example.org");
        let content = {
            let store = SqliteCryptoStore::open(&dir, None).await.unwrap();
            let machine = OlmMachineBuilder::new(user, device_id!("PHONE"))
                .with_crypto_store(store)
                .build()
                .await
                .unwrap();
            machine
                .share_room_key(room, std::iter::empty(), EncryptionSettings::default())
                .await
                .unwrap();
            let plain = Raw::new(&json!({"msgtype":"m.text","body":"hello phone"}))
                .unwrap()
                .cast_unchecked();
            let enc = machine.encrypt_room_event_raw(room, "m.room.message", &plain).await.unwrap();
            serde_json::to_value(enc.content).unwrap()
        };
        let push = json!({"type":"m.room.encrypted","room_id":room.as_str(),
                          "sender":user.as_str(),"event_id":"$e1","content":content});
        let out = decrypt(&dir, &push).await;
        assert_eq!(out, json!({"ok":true,"type":"m.room.message","msgtype":"m.text",
                               "body":"hello phone"}));

        let mut foreign = push.clone();
        foreign["room_id"] = json!("!other:example.org");
        assert_eq!(decrypt(&dir, &foreign).await["ok"], json!(false));
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[tokio::test]
    async fn a_missing_store_is_refused_without_creating_one() {
        let dir = std::env::temp_dir().join(format!("lightning-pushdecrypt-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let enc = json!({"type":"m.room.encrypted","room_id":"!r:x","sender":"@a:x",
                         "event_id":"$e","content":{"algorithm":"m.megolm.v1.aes-sha2"}});
        assert_eq!(decrypt(&dir, &enc).await["reason"], "no_store");
        assert!(!dir.join(CRYPTO_DB).exists());
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
