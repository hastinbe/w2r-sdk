//! Example native plugin: reading its own section from a map (docs/abi.md, "Map sections").
//!
//! The manifest declares one section: tag `TRIG`, asked for by `VER` 20, at most 12 bytes + 1 MiB.
//! That alone makes the game load a `VER` 20 map. When one loads, the host finds the section and
//! sends it here as `W2R_EVT_MAP_SECTION`; the handler checks the section's 12-byte header
//! (docs/map-triggers.md) and refuses the map with `map_load_fail` when it cannot run it.
//!
//! It runs nothing: a real engine would parse the document here and keep the result for the match.

use core::sync::atomic::{AtomicPtr, Ordering};

use w2r_abi::*;

static HOST: AtomicPtr<W2rHost> = AtomicPtr::new(core::ptr::null_mut());

/// The newest section format this plugin knows.
const FORMAT: u16 = 1;

fn s(text: &str) -> W2rStr {
    W2rStr { ptr: text.as_ptr().cast(), len: text.len() as u32 }
}

fn log(host: &W2rHost, level: u32, text: &str) {
    unsafe { (host.log)(host.token, level, s(text)) };
}

/// What is wrong with a `TRIG` section, as `map_load_fail`'s code and detail; `None` when it is
/// one this plugin can run. Pure, so it is tested without a game.
pub fn problem(body: &[u8]) -> Option<(&'static str, String)> {
    if body.len() < 12 || &body[..4] != b"W2TR" {
        return Some(("bad_section", "the section does not start with W2TR".to_owned()));
    }
    let format = u16::from_le_bytes([body[4], body[5]]);
    let flags = u16::from_le_bytes([body[6], body[7]]);
    let length = u32::from_le_bytes([body[8], body[9], body[10], body[11]]) as usize;
    if format == 0 || format > FORMAT {
        return Some(("bad_version", format!("section format {format}; this plugin reads up to {FORMAT}")));
    }
    if flags != 0 {
        return Some(("bad_section", format!("unknown flags {flags:#06x}")));
    }
    if length != body.len() - 12 {
        return Some(("bad_section", format!("the header says {length} bytes, the section holds {}", body.len() - 12)));
    }
    None
}

unsafe extern "C" fn on_event(event: *const W2rEvent) {
    let (Some(event), Some(host)) = (unsafe { event.as_ref() }, unsafe { HOST.load(Ordering::Acquire).as_ref() }) else {
        return;
    };
    if event.id != W2R_EVT_MAP_SECTION {
        return;
    }
    let Some(section) = (unsafe { event.payload.cast::<W2rEvtMapSection>().as_ref() }) else {
        return;
    };
    // `data` is valid only during this call: copy what you keep.
    let body = unsafe { core::slice::from_raw_parts(section.data, section.len as usize) };
    match problem(body) {
        Some((code, detail)) => {
            log(host, W2R_LOG_WARN, &format!("map refused: {code}: {detail}"));
            unsafe { (host.map_load_fail)(host.token, s(code), s(&detail)) };
        }
        None => log(host, W2R_LOG_INFO, &format!("trigger document of {} bytes accepted (VER {})", body.len() - 12, section.ver)),
    }
}

unsafe extern "C" fn on_load(host: *const W2rHost) -> W2rStatus {
    let Some(h) = (unsafe { host.as_ref() }) else {
        return W2R_E_INVALID;
    };
    // `map_load_fail` and the event were appended in ABI 1.11.0: an older host has neither.
    if h.struct_size < W2R_HOST_MAP_SECTIONS_SIZE {
        return W2R_E_UNSUPPORTED;
    }
    HOST.store(host.cast_mut(), Ordering::Release);
    unsafe { (h.subscribe)(h.token, W2R_EVT_MAP_SECTION) }
}

static TABLE: W2rPlugin = W2rPlugin {
    struct_size: W2R_PLUGIN_V1_SIZE,
    on_load: Some(on_load),
    on_event: Some(on_event),
    on_ui: None,
    on_unload: None,
};

#[unsafe(no_mangle)]
pub unsafe extern "C" fn w2r_plugin_main(_host: *const W2rHost) -> *const W2rPlugin {
    &TABLE
}

#[cfg(test)]
mod tests {
    use super::problem;

    fn section(format: u16, flags: u16, length: u32, document: &[u8]) -> Vec<u8> {
        let mut out = b"W2TR".to_vec();
        out.extend_from_slice(&format.to_le_bytes());
        out.extend_from_slice(&flags.to_le_bytes());
        out.extend_from_slice(&length.to_le_bytes());
        out.extend_from_slice(document);
        out
    }

    #[test]
    fn the_header_decides() {
        assert_eq!(problem(&section(1, 0, 2, b"{}")), None);
        assert_eq!(problem(&section(1, 0, 0, b"")), None);
        assert_eq!(problem(&section(2, 0, 2, b"{}")).unwrap().0, "bad_version");
        assert_eq!(problem(&section(0, 0, 2, b"{}")).unwrap().0, "bad_version");
        assert_eq!(problem(&section(1, 1, 2, b"{}")).unwrap().0, "bad_section");
        assert_eq!(problem(&section(1, 0, 3, b"{}")).unwrap().0, "bad_section");
        assert_eq!(problem(b"W2TR").unwrap().0, "bad_section");
        assert_eq!(problem(b"XXXX\x01\0\0\0\0\0\0\0").unwrap().0, "bad_section");
    }
}
