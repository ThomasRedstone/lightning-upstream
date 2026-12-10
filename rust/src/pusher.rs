//! HTTP pusher registration, used by the Ubuntu Touch push path.

use matrix_sdk::ruma::{
    api::client::push::{PusherIds, PusherInit, PusherKind},
    push::{HttpPusherData, PushFormat},
};
use serde_json::json;

use crate::rooms::{classify_room_error, require_client};
use crate::{enqueue, RustClient};

// set_pusher's documented limits.
const MAX_PUSHKEY_BYTES: usize = 512;
const MAX_APP_ID_BYTES: usize = 64;

pub(crate) struct HttpPusherRequest {
    pub app_id: String,
    pub pushkey: String,
    pub url: String,
    pub app_display_name: String,
    pub device_display_name: String,
    pub lang: String,
    pub event_id_only: bool,
}

pub(crate) fn validate_ids(app_id: &str, pushkey: &str) -> Result<(), String> {
    if app_id.is_empty() || app_id.len() > MAX_APP_ID_BYTES {
        return Err("invalid pusher app id".to_owned());
    }
    if pushkey.is_empty() || pushkey.len() > MAX_PUSHKEY_BYTES {
        return Err("invalid pushkey".to_owned());
    }
    Ok(())
}

pub(crate) fn validate_url(url: &str) -> Result<(), String> {
    // The gateway sees every notification this account produces: never plain HTTP.
    if !url.starts_with("https://") || !url.contains("/_matrix/push/v1/notify") {
        return Err("invalid push gateway url".to_owned());
    }
    Ok(())
}

pub(crate) fn build_pusher(req: &HttpPusherRequest) -> matrix_sdk::ruma::api::client::push::Pusher {
    let mut data = HttpPusherData::new(req.url.clone());
    if req.event_id_only {
        data.format = Some(PushFormat::EventIdOnly);
    }
    PusherInit {
        ids: PusherIds::new(req.pushkey.clone(), req.app_id.clone()),
        kind: PusherKind::Http(data),
        app_display_name: req.app_display_name.clone(),
        device_display_name: req.device_display_name.clone(),
        profile_tag: None,
        lang: req.lang.clone(),
    }
    .into()
}

pub(crate) fn set_http_pusher(bridge: &RustClient, req: HttpPusherRequest) -> Result<(), String> {
    validate_ids(&req.app_id, &req.pushkey)?;
    validate_url(&req.url)?;
    let client = require_client(bridge)?;
    let events = std::sync::Arc::clone(&bridge.events);
    let pusher = build_pusher(&req);
    bridge.spawn_room_action(async move {
        // append: other accounts on this homeserver may share the device's pushkey.
        match client.pusher().set(pusher, true).await {
            Ok(()) => enqueue(&events, json!({ "type": "pusher_set" })),
            Err(err) => enqueue(&events, json!({
                "type": "pusher_set_failed",
                "category": classify_room_error(&err.to_string()),
            })),
        }
    });
    Ok(())
}

pub(crate) fn remove_pusher(bridge: &RustClient, app_id: String, pushkey: String) -> Result<(), String> {
    validate_ids(&app_id, &pushkey)?;
    let client = require_client(bridge)?;
    let events = std::sync::Arc::clone(&bridge.events);
    bridge.spawn_room_action(async move {
        match client.pusher().delete(PusherIds::new(pushkey, app_id)).await {
            Ok(()) => enqueue(&events, json!({ "type": "pusher_removed" })),
            Err(err) => enqueue(&events, json!({
                "type": "pusher_remove_failed",
                "category": classify_room_error(&err.to_string()),
            })),
        }
    });
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn request(event_id_only: bool) -> HttpPusherRequest {
        HttpPusherRequest {
            app_id: "lightning.thomasredstone_lightning".to_owned(),
            pushkey: "token".to_owned(),
            url: "https://push.ubports.com:5003/_matrix/push/v1/notify".to_owned(),
            app_display_name: "Lightning".to_owned(),
            device_display_name: "Ubuntu Touch".to_owned(),
            lang: "en".to_owned(),
            event_id_only,
        }
    }

    #[test]
    fn event_id_only_reaches_the_wire() {
        let body = serde_json::to_value(build_pusher(&request(true))).unwrap();
        assert_eq!(body["kind"], "http");
        assert_eq!(body["data"]["format"], "event_id_only");
        assert_eq!(body["data"]["url"], "https://push.ubports.com:5003/_matrix/push/v1/notify");
        assert_eq!(body["app_id"], "lightning.thomasredstone_lightning");
        assert_eq!(body["pushkey"], "token");
    }

    #[test]
    fn full_format_omits_the_format_field() {
        let body = serde_json::to_value(build_pusher(&request(false))).unwrap();
        assert!(body["data"].get("format").is_none());
    }

    #[test]
    fn rejects_plain_http_and_foreign_paths() {
        assert!(validate_url("http://push.ubports.com:5003/_matrix/push/v1/notify").is_err());
        assert!(validate_url("https://example.org/notify").is_err());
        assert!(validate_url("https://push.ubports.com:5003/_matrix/push/v1/notify").is_ok());
    }

    #[test]
    fn rejects_empty_and_oversized_ids() {
        assert!(validate_ids("", "k").is_err());
        assert!(validate_ids("a", "").is_err());
        assert!(validate_ids(&"a".repeat(65), "k").is_err());
        assert!(validate_ids("a", &"k".repeat(513)).is_err());
        assert!(validate_ids("lightning.thomasredstone_lightning", "k").is_ok());
    }
}
