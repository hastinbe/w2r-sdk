/*
 * w2rpm plugin ABI, version 1. ADD-ONLY: fields are only ever appended to the end of a struct,
 * enum values are never renumbered, nothing is removed. See docs/abi.md for limits and rules.
 *
 * Threading: every host function and every plugin callback runs on the game's main thread.
 * Capabilities are a consent prompt and a guardrail, not a sandbox: a native plugin runs in the
 * game process and can do anything that process can.
 */
#ifndef W2R_ABI_H
#define W2R_ABI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define W2R_ABI_VERSION 1u

#if defined(_WIN32)
#define W2R_CALL __cdecl
#define W2R_EXPORT __declspec(dllexport)
#else
#define W2R_CALL
#define W2R_EXPORT __attribute__((visibility("default")))
#endif

/* ---- status codes ---------------------------------------------------------------------- */
typedef int32_t W2rStatus;
enum {
    W2R_OK = 0,
    W2R_E_DENIED = -1,      /* capability not approved */
    W2R_E_INVALID = -2,     /* bad argument, or access to game memory failed */
    W2R_E_LIMIT = -3,       /* a size or count limit was exceeded */
    W2R_E_STATE = -4,       /* not allowed right now (wrong thread, not in a lobby, ...) */
    W2R_E_UNSUPPORTED = -5, /* host does not provide this (older host) */
    W2R_E_NOT_FOUND = -6,
    W2R_E_RATE = -7,        /* rate limit hit; the call had no effect */
    W2R_E_CONFLICT = -8,    /* hook overlaps an existing patch */
    W2R_E_BUSY = -9         /* not ready yet, ask again on a later frame */
};

/* ---- value types ----------------------------------------------------------------------- */
/* UTF-8, NOT NUL-terminated. */
typedef struct W2rStr {
    const char *ptr;
    uint32_t len;
} W2rStr;

typedef struct W2rBuf {
    const uint8_t *ptr;
    uint32_t len;
} W2rBuf;

typedef uint32_t W2rHandle; /* host-issued, 0 is never valid */

enum { W2R_LOG_DEBUG = 0, W2R_LOG_INFO = 1, W2R_LOG_WARN = 2, W2R_LOG_ERROR = 3 };
enum { W2R_FILE_READ = 1, W2R_FILE_WRITE = 2 /* create or truncate */ };
#define W2R_SLOT_ALL 0xFFFFFFFFu /* peer_send: every peer that announced the handshake */

/* ---- limits (also in docs/abi.md) ------------------------------------------------------ */
#define W2R_MAX_LOG_BYTES 512u
#define W2R_MAX_SETTING_KEY 64u
#define W2R_MAX_SETTING_STR 1024u
#define W2R_MAX_FILE_NAME 64u
#define W2R_MAX_IO_BYTES 65536u
#define W2R_MAX_SYMBOL_NAME 64u
#define W2R_MAX_READ_BYTES 4096u
#define W2R_MAX_CHAT_BYTES 200u
#define W2R_PEER_HEADER_BYTES 9u   /* 0xE7 'W' '2' 'R' 'P' tag[4] */
#define W2R_MAX_PEER_PAYLOAD 960u
#define W2R_MAX_SETTING_LABEL 64u
#define W2R_MAX_SETTING_DESCRIPTION 256u
#define W2R_MAX_SETTING_CATEGORY 32u
#define W2R_MAX_SETTING_CHOICE 64u      /* chars in one dropdown choice */
#define W2R_MAX_SETTING_CHOICE_COUNT 16u     /* number of choices in one dropdown */

/* ---- events ---------------------------------------------------------------------------- */
typedef uint32_t W2rEventId;
enum {
    W2R_EVT_LOBBY_ENTER = 1,
    W2R_EVT_LOBBY_LEAVE = 2,
    W2R_EVT_LOBBY_PLAYER_JOIN = 3,  /* payload W2rEvtPlayer; name empty without chat.read */
    W2R_EVT_LOBBY_PLAYER_LEAVE = 4, /* payload W2rEvtPlayer */
    W2R_EVT_CHAT_RECEIVED = 5,      /* payload W2rEvtChat; needs chat.read */
    W2R_EVT_PEER_MESSAGE = 6,       /* payload W2rEvtPeerMessage; needs net.send */
    W2R_EVT_MATCH_START = 7,
    W2R_EVT_MATCH_END = 8,          /* payload W2rEvtMatchEnd (added later; NULL from an older host) */
    W2R_EVT_SETTINGS_CHANGED = 9,
    W2R_EVT_SHUTDOWN = 10,
    W2R_EVT_GAME_MODE = 11,         /* payload W2rEvtGameMode; the lobby's game mode for the next match */
    W2R_EVT_HOTKEY = 12,            /* payload W2rEvtHotkey; sent to the plugin that registered the key */
    W2R_EVT_COMMAND = 13,           /* payload W2rEvtCommand; sent to the plugin that registered the command */
    W2R_EVT_HTTP_RESPONSE = 14,      /* payload W2rEvtHttp; sent to the plugin that made the request */
    W2R_EVT_HOTKEY_ACTION = 15, /* payload W2rEvtHotkeyAction; only while a hotkey manager is active */
    W2R_EVT_KEY_CAPTURED = 16,  /* payload W2rEvtKey; the key the manager asked for (key_capture) */
    W2R_EVT_EXTENSIONS = 17,    /* payload W2rEvtExtensions; the map extensions in force for the next match changed */
    W2R_EVT_MUSIC = 18,         /* payload W2rEvtMusic; the music context or the song playing changed */
    W2R_EVT_MUSIC_ASK = 19,     /* payload W2rEvtMusic; the game is about to pick a song: last chance to set rules */
    W2R_EVT_MAP_SECTION = 20,   /* payload W2rEvtMapSection; needs game.sim; a map with a section this plugin declared is loading */
    W2R_EVT_SIM_STEP = 21,      /* payload W2rEvtSimStep; needs game.sim; the game ran one step of the simulation */
    W2R_EVT_TAB = 22            /* payload W2rEvtTab; needs ui.tabs; one of this plugin's tabs was shown or left */
};

typedef struct W2rEvent {
    uint32_t struct_size;
    W2rEventId id;
    const void *payload; /* NULL for events without one; valid only during the callback */
} W2rEvent;

typedef struct W2rEvtPlayer {
    uint32_t struct_size;
    uint32_t net_slot;
    W2rStr name; /* sanitised: printable ASCII only */
} W2rEvtPlayer;

typedef struct W2rEvtChat {
    uint32_t struct_size;
    uint32_t net_slot;
    W2rStr name;
    W2rStr text; /* sanitised: printable ASCII only */
} W2rEvtChat;

typedef struct W2rEvtPeerMessage {
    uint32_t struct_size;
    uint32_t net_slot; /* the slot the transport reported, never one named inside the message */
    W2rBuf data;       /* the payload after the 9-byte header */
} W2rEvtPeerMessage;

typedef struct W2rEvtHotkey {
    uint32_t struct_size;
    uint32_t id; /* the id given to hotkey_register */
} W2rEvtHotkey;

typedef struct W2rEvtCommand {
    uint32_t struct_size;
    uint32_t id;    /* the id given to command_register */
    W2rStr args;    /* the text after "/name ", trimmed; printable ASCII, at most 200 bytes */
} W2rEvtCommand;

enum {
    W2R_GAME_MODE_CLASSIC_BALANCE = 1u << 0,
    W2R_GAME_MODE_REPLAY = 1u << 1, /* the mode is for a recording being played (not a networked game) */
    W2R_GAME_MODE_ASTAR_PATHING = 1u << 2, /* A* pathing: every player runs the same build of the plugin that provides it, with it on */
    W2R_GAME_MODE_WAR2MOD_BLIZZARD = 1u << 3 /* a match with classic clients in War2Mod's "Blizzard" mode: the Remastered balance, except where War2Mod's copy differs */
};
typedef struct W2rEvtGameMode {
    uint32_t struct_size;
    uint32_t flags; /* W2R_GAME_MODE_*: the modes in force for the next match, on every machine */
} W2rEvtGameMode;
/* Music contexts (docs/abi.md, "Game music"). */
#define W2R_MUSIC_CTX_NONE 0
#define W2R_MUSIC_CTX_MENU 1       /* the main menu and the other front-end screens */
#define W2R_MUSIC_CTX_BRIEFING 2   /* the mission briefing screen (campaign and custom scenarios) */
#define W2R_MUSIC_CTX_DEBRIEFING 3 /* the win song of a campaign mission */
#define W2R_MUSIC_CTX_VICTORY 4    /* the win song of any other game */
#define W2R_MUSIC_CTX_DEFEAT 5     /* the loss song */
#define W2R_MUSIC_CTX_MATCH 6      /* only reported by W2R_EVT_MUSIC and music_now: a match is playing */
/* Whose match playlist music_set_playlist sets. */
#define W2R_MUSIC_SIDE_OWN 0       /* whichever race the local player is */
#define W2R_MUSIC_SIDE_HUMAN 1     /* only when the local player is human */
#define W2R_MUSIC_SIDE_ORC 2
#define W2R_MUSIC_SONG_MAX 24      /* longest song id, in bytes */
#define W2R_MUSIC_PLAYLIST_MAX 64  /* most songs in a match playlist or a context's list (12 before ABI 1.10.0) */

#define W2R_MUSIC_MISSION_NONE 0xFFFFFFFFu /* W2rEvtMusic.mission outside the campaign */
#define W2R_MUSIC_PLAYLIST_SHUFFLE 1       /* music_set_playlist flag: shuffle the order at each match start */
#define W2R_MUSIC_PLAYLIST_FIRST 2         /* music_set_playlist flag: start with the first song, not a random one */
#define W2R_MUSIC_SILENCE "silence"        /* the song id that plays nothing (contexts only) */

/* Payload of W2R_EVT_MAP_SECTION. data is the section's body without its 8-byte tag and length; map
   is the whole map file as the game read it. Both are valid only during the callback. */
typedef struct W2rEvtMapSection {
    uint32_t struct_size;
    uint32_t flags;         /* reserved, 0 */
    char tag[4];
    uint32_t ver;           /* the file's VER value */
    const uint8_t *data;
    uint32_t len;
    const uint8_t *map;
    uint32_t map_len;
} W2rEvtMapSection;

/* Payload of W2R_EVT_SIM_STEP. */
typedef struct W2rEvtSimStep {
    uint32_t struct_size;
    uint32_t step;          /* steps of this match so far, this one included: 1 for the first */
    uint32_t cycle;         /* the game's own cycle counter after this step */
    uint32_t flags;         /* reserved, 0 */
    uint8_t local_player;   /* 0 to 7; for display only */
    uint8_t reserved[3];
} W2rEvtSimStep;

/* Payload of W2R_EVT_TAB (draft, ABI 1.14.0): the player opened one of this plugin's tabs on the Community
   screen (shown 1) or left it (shown 0: another tab, Back, a match starting). id is valid only during the
   callback. */
typedef struct W2rEvtTab {
    uint32_t struct_size;
    W2rStr id;
    uint32_t shown;
} W2rEvtTab;

typedef struct W2rEvtMusic {
    uint32_t struct_size;
    uint32_t context;       /* W2R_MUSIC_CTX_*, 0 when nothing the host knows is playing */
    uint32_t side;          /* W2R_MUSIC_SIDE_HUMAN or _ORC: the race the local player has */
    uint32_t mission;       /* the campaign mission index (0-27 base, 28-51 Beyond the Dark Portal), or W2R_MUSIC_MISSION_NONE */
    W2rStr song;            /* W2R_EVT_MUSIC: the song id playing; W2R_EVT_MUSIC_ASK: the game's own song for this
                               context (what plays if no rule applies). Valid only during the callback. */
} W2rEvtMusic;

typedef struct W2rEvtExtensions {
    uint32_t struct_size;
    uint32_t count;       /* 0 when no extension is in force */
    const W2rStr *ids;    /* count manifest ids; valid only during the callback */
} W2rEvtExtensions;

/* W2R_EVT_MATCH_END: how the match ended for the local player, and the final tallies of everyone
   who played. A host that predates the payload sends NULL, so check it. Player names are empty
   without chat.read, like the lobby events. */
enum {
    W2R_PLAYER_HUMAN = 1u << 0,
    W2R_PLAYER_COMPUTER = 1u << 1,
    W2R_PLAYER_LOCAL = 1u << 2
};
enum {
    W2R_RESULT_NONE = 0,    /* no result was written: surrendered, left, or never decided */
    W2R_RESULT_DEFEAT = 2,
    W2R_RESULT_VICTORY = 3,
    W2R_RESULT_DRAW = 5     /* any other code is passed through unchanged */
};
enum { W2R_MATCH_DESYNC = 1u << 0 /* the game flagged at least one turn as out of sync */ };
typedef struct W2rMatchPlayer {
    uint32_t player;          /* the player's index in the match, 0 to 7 */
    uint32_t flags;           /* W2R_PLAYER_* */
    uint32_t result;          /* W2R_RESULT_* */
    uint32_t units_killed;
    uint32_t buildings_razed;
    uint32_t units_lost;
    uint32_t buildings_lost;
    uint32_t gold_mined;
    uint32_t lumber_mined;
    uint32_t oil_mined;
    W2rStr name;              /* sanitised: printable ASCII only; empty without chat.read */
} W2rMatchPlayer;
typedef struct W2rEvtMatchEnd {
    uint32_t struct_size;
    uint32_t local_player;    /* index of the local player */
    uint32_t flags;           /* W2R_MATCH_* */
    uint32_t turns;           /* game turns that ran */
    W2rStr map;               /* the lobby's map name; sanitised */
    uint32_t player_count;
    uint32_t player_size;     /* sizeof(W2rMatchPlayer) in the host: step by this, not sizeof */
    const W2rMatchPlayer *players;
} W2rEvtMatchEnd;

/* ---- overlay (overlay_set; docs/abi.md, "Overlay") ------------------------------------------ */
enum {
    W2R_OVERLAY_LINE = 0,    /* a dotted line from (x0, y0) to (x1, y1) */
    W2R_OVERLAY_MARKER = 1,  /* a filled circle with outline at (x0, y0), radius x1 (0: small dot) */
    W2R_OVERLAY_ARROWS = 2,  /* a solid line (x0, y0) to (x1, y1) with small arrows along it */
    W2R_OVERLAY_RECT = 4,    /* a rectangle, top-left (x0, y0), size x1 by y1; translucent fill, opaque outline */
    W2R_MAX_OVERLAY_ITEMS = 1024
};
/* Coordinates are world pixels (tile * 32; add 16 for a tile's centre); rgba is 0xRRGGBBAA. */
typedef struct W2rOverlayItem {
    uint32_t kind;
    int32_t x0, y0, x1, y1;
    uint32_t rgba;
} W2rOverlayItem;

/* ---- hotkeys (docs/abi.md, "Hotkey service") --------------------------------------------------- */
/* A key: the SDL scancode in the low 16 bits and the modifiers that must be held, exactly. */
typedef uint32_t W2rKey;
#define W2R_KEY_SHIFT (1u << 16)
#define W2R_KEY_CTRL (1u << 17)
#define W2R_KEY_ALT (1u << 18)
#define W2R_KEY_CODE_MASK 0xFFFFu
#define W2R_KEY_A 4u
#define W2R_KEY_P 19u
#define W2R_KEY_GRAVE 53u
#define W2R_KEY_F1 58u

#define W2R_HOTKEY_PASS 1u      /* the game sees the key too */
#define W2R_HOTKEY_SAFE_CAST 2u /* not while a command waits for its target, nor just after one */
#define W2R_HOTKEY_POLL 4u      /* the plugin polls the key itself; the service only keeps the binding */
#define W2R_HOTKEY_FIXED 8u     /* listed, not rebindable: set elsewhere (a setting) or fixed by the game; hotkey_bind refuses it */

typedef struct W2rHotkeyDef {
    uint32_t struct_size; /* W2R_HOTKEY_DEF_V1_SIZE */
    uint32_t flags;
    W2rKey default_key;   /* 0 for none */
    W2rKey default_alt;
    W2rStr id;            /* unique within the plugin, [a-z0-9_.], 1-64 bytes */
    W2rStr label;         /* 1-64 bytes, Title Case */
    W2rStr category;      /* empty: the plugin's name */
} W2rHotkeyDef;
#define W2R_HOTKEY_DEF_V1_SIZE ((uint32_t)sizeof(W2rHotkeyDef))

typedef struct W2rEvtHotkeyAction {
    uint32_t struct_size;
    W2rHandle action; /* from hotkey_offer */
    uint32_t down;    /* 1 down, 0 up; key repeat is not delivered */
} W2rEvtHotkeyAction;

typedef struct W2rEvtKey {
    uint32_t struct_size;
    W2rKey key;
} W2rEvtKey;

/* Strings point into the host's copy, valid until the next hotkey_info call. */
typedef struct W2rHotkeyInfo {
    uint32_t struct_size;
    uint32_t flags;
    W2rKey key, alt, default_key, default_alt;
    W2rStr plugin, plugin_name, id, label, category;
} W2rHotkeyInfo;
#define W2R_HOTKEY_INFO_V1_SIZE ((uint32_t)sizeof(W2rHotkeyInfo))

#define W2R_REMAP_SAFE_CAST 1u /* kept from the game while a command waits for its target */
#define W2R_MAX_REMAPS 512u
#define W2R_SCREEN_CLOSE 2     /* screen_open: close the Options screen */
#define W2R_SCREEN_QUERY 3     /* screen_open: W2R_OK while Options is up */
#define W2R_SCREEN_GRAPHICS 4  /* screen_open: switch Classic / HD (as F5) */
#define W2R_SCREEN_ART_CACHE_ON 5  /* screen_open: keep the page art on disk for faster launches */
#define W2R_SCREEN_ART_CACHE_OFF 6 /* screen_open: stop, and remove the cached art */
#define W2R_SCREEN_OPTIONS 0x100 /* screen_open: Options on its first category */
#define W2R_SCREEN_SOUND 0x101
#define W2R_SCREEN_SPEED 0x102
#define W2R_SCREEN_PREFERENCES 0x103
#define W2R_SCREEN_GAMEPLAY 0x104
#define W2R_SCREEN_MULTIPLAYER 0x105
#define W2R_MAX_HOTKEYS 64u

typedef struct W2rRemap {
    W2rKey from;
    W2rKey to; /* 0 keeps `from` from the game */
    uint32_t flags;
    uint32_t card; /* only while this command card (button set) is up; W2R_ANY_CARD always */
} W2rRemap;
#define W2R_ANY_CARD 0xFFFFFFFFu

/* ---- plugin screen (screen_set; only valid inside its callback) ------------------------- */
typedef struct W2rRect {
    float x, y, w, h;
} W2rRect;

#define W2R_FRAME_WINDOW 0u
#define W2R_FRAME_PANEL 1u
#define W2R_FRAME_BANNER 2u /* the game's title scroll at the top (rect ignored) */
#define W2R_FRAME_CHECK 3u    /* the game's checkbox, off (with W2R_FRAME_ORC for the Orc art) */
#define W2R_FRAME_CHECK_ON 4u /* the same, ticked */
#define W2R_FRAME_SCROLL 5u       /* the game's scroll bar track (with W2R_FRAME_ORC for the Orc art) */
#define W2R_FRAME_SCROLL_THUMB 6u /* its thumb; W2R_FRAME_ACTIVE while dragged */
#define W2R_FRAME_TITLE 7u        /* a title band: dark strip, gold rule along the bottom (none in Classic) */
#define W2R_FRAME_ACTIVE 0x200u
#define W2R_SCREEN_CLASSIC 2u /* W2rScreen.icons bit: Classic graphics */
#define W2R_FRAME_ORC 0x100u
#define W2R_BUTTON_GREYED 1u
#define W2R_BUTTON_ORC 2u /* button flag: the Orc Game Menu button */
#define W2R_ICON_SELECTED 1u
#define W2R_ICON_ORC 2u /* icon flag: the icon is on the Orc side (the menus use one team colour for both) */
#define W2R_ALIGN_LEFT 0x11u
#define W2R_ALIGN_CENTRE 0x12u
#define W2R_ALIGN_RIGHT 0x14u
#define W2R_TEXT_TITLE 0x100u /* label flag: the menus' own font, for headings */
#define W2R_TEXT_SMALL 0x200u /* W2rOverlay label and measure flag: 70 % of the HUD font's size */
#define W2R_MOUSE_LEFT_DOWN 1u
#define W2R_MOUSE_LEFT_CLICK 2u
#define W2R_MOUSE_WHEEL_UP 4u   /* the wheel turned this frame, up */
#define W2R_MOUSE_WHEEL_DOWN 8u /* the wheel turned this frame, down */

typedef struct W2rScreen {
    uint32_t struct_size;
    void *ctx;
    float width, height;
    float mouse_x, mouse_y;
    uint32_t mouse;
    void (W2R_CALL *fill)(void *ctx, const W2rRect *r, uint32_t colour, float round);
    void (W2R_CALL *frame)(void *ctx, const W2rRect *r, uint32_t style);
    void (W2R_CALL *label)(void *ctx, const W2rRect *r, W2rStr text, uint32_t align, uint32_t colour);
    void (W2R_CALL *wrapped)(void *ctx, const W2rRect *r, W2rStr text, uint32_t colour);
    int32_t (W2R_CALL *button)(void *ctx, const W2rRect *r, W2rStr text, uint32_t flags);
    int32_t (W2R_CALL *icon)(void *ctx, const W2rRect *r, uint32_t icon, uint32_t flags);
    int32_t (W2R_CALL *hit)(void *ctx, const W2rRect *r);
    int32_t (W2R_CALL *hover)(void *ctx, const W2rRect *r);
    int32_t (W2R_CALL *list_begin)(void *ctx, const W2rRect *r, W2rStr name, float content_height);
    void (W2R_CALL *list_end)(void *ctx);
    uint32_t icons; /* 1 when command icon art is loaded (in a match) */
    /* V2: the width text takes on the screen, drawn as label with flags (W2R_TEXT_TITLE: headings). */
    float (W2R_CALL *measure)(void *ctx, W2rStr text, uint32_t flags);
    /* V3: sets the page's look (W2R_LOOK_*) for the frame calls that follow in this draw; it starts at
       W2R_LOOK_AUTO every draw. Absent on an older core (struct_size < W2R_SCREEN_V3_SIZE). */
    void (W2R_CALL *set_look)(void *ctx, uint32_t look);
    /* V4 (draft, ABI 1.14.0): a text box over the caller's own NUL-terminated buffer of cap bytes (2 to
       W2R_MAX_EDIT_BYTES). flags are W2R_EDIT_PASSWORD, W2R_EDIT_FOCUS, W2R_EDIT_SMALL; the result is
       W2R_EDIT_FOCUSED, W2R_EDIT_CHANGED and W2R_EDIT_ENTER bits. 0 and nothing drawn for a bad argument.
       Absent on an older core (struct_size < W2R_SCREEN_V4_SIZE). */
    uint32_t (W2R_CALL *text_edit)(void *ctx, const W2rRect *r, char *buf, uint32_t cap, uint32_t flags);
} W2rScreen;
#define W2R_SCREEN_V1_SIZE ((uint32_t)offsetof(W2rScreen, measure))
#define W2R_SCREEN_V2_SIZE ((uint32_t)offsetof(W2rScreen, set_look))
#define W2R_SCREEN_V3_SIZE ((uint32_t)offsetof(W2rScreen, text_edit))
#define W2R_SCREEN_V4_SIZE ((uint32_t)sizeof(W2rScreen))
#define W2R_MAX_EDIT_BYTES 256u
#define W2R_EDIT_PASSWORD 1u /* text_edit flag: what is typed shows as stars */
#define W2R_EDIT_FOCUS 2u    /* text_edit flag: the box takes the keyboard this frame */
#define W2R_EDIT_SMALL 4u    /* text_edit flag: the smaller font of chat lines */
#define W2R_EDIT_FOCUSED 1u  /* text_edit result: the box has the keyboard */
#define W2R_EDIT_CHANGED 2u  /* text_edit result: the text changed this frame */
#define W2R_EDIT_ENTER 4u    /* text_edit result: Enter was pressed in the box this frame */

/* ---- tabs on the Community screen (draft, ABI 1.14.0; needs ui.tabs) ---------------------- */
#define W2R_TAB_SECTION_PLUGINS 0u /* under the Plugins button of the top bar */
#define W2R_TAB_SECTION_CHAT 1u    /* on the Chat button's second bar, after the built-in ones */
#define W2R_TAB_MARK_NONE 0u
#define W2R_TAB_MARK_NEW 1u     /* the dot beside the title: something new */
#define W2R_TAB_MARK_MENTION 2u /* the dot in the colour of a whisper or mention */
#define W2R_TAB_FIRST_FRAME 1u  /* W2rTab.flags: the first draw since the tab was shown */
#define W2R_TAB_BLOCKED 2u      /* W2rTab.flags: a window of the host's is over the tab; the mouse reports nothing */
#define W2R_MAX_TAB_ID 32u
#define W2R_MAX_TAB_TITLE 24u
#define W2R_MAX_TABS 4u /* per plugin */

/* What a tab's draw callback gets, valid only during the call. screen draws in the tab's own space:
   (0, 0) is the top left of the content area, screen->width by screen->height. */
typedef struct W2rTab {
    uint32_t struct_size;
    void *user;   /* W2rTabDef.user */
    W2rStr id;    /* W2rTabDef.id */
    const W2rScreen *screen;
    uint32_t flags; /* W2R_TAB_FIRST_FRAME, W2R_TAB_BLOCKED */
    float row_height; /* the height of the screen's own text boxes, buttons and text rows: size yours from it */
    float gap;        /* the space the screen leaves between two parts */
} W2rTab;
#define W2R_TAB_V1_SIZE ((uint32_t)sizeof(W2rTab))

typedef struct W2rTabDef {
    uint32_t struct_size; /* at least W2R_TAB_DEF_V1_SIZE */
    W2rStr id;            /* 1 to 32 bytes of a-z 0-9 _ -; unique within the plugin */
    W2rStr title;         /* 1 to 24 printable bytes; not the name of a built-in tab or bar button */
    uint32_t section;     /* W2R_TAB_SECTION_*; one the host does not know goes under Plugins */
    uint32_t flags;       /* 0 */
    void (W2R_CALL *draw)(const W2rTab *tab); /* every frame the tab is showing */
    void *user;
} W2rTabDef;
#define W2R_TAB_DEF_V1_SIZE ((uint32_t)sizeof(W2rTabDef))
#define W2R_LOOK_AUTO 0u  /* the core's choice: race art in the menus and Classic, the dark window in an HD match */
#define W2R_LOOK_SHELL 1u /* the dark War Table window with its title band, everywhere */

/* ---- overlay drawing (overlay_draw_register; only valid inside its callback) ------------- */
/* Drawing calls for the map view, in world pixels (tile * 32) like W2rOverlayItem: the host follows
   the scrolling and cuts off what leaves the view. Colours are r | g << 8 | b << 16 | a << 24, as on
   W2rScreen; 0 as a label colour is the HUD's text colour. Strings are at most 128 bytes. */
typedef struct W2rOverlay {
    uint32_t struct_size; /* at least W2R_OVERLAY_V1_SIZE */
    void *ctx;
    W2rRect view; /* the part of the map on screen */
    void (W2R_CALL *fill)(void *ctx, const W2rRect *r, uint32_t colour, float round);
    void (W2R_CALL *outline)(void *ctx, const W2rRect *r, uint32_t colour, float thickness);
    void (W2R_CALL *line)(void *ctx, float x0, float y0, float x1, float y1, uint32_t colour, float thickness);
    /* A ring `thickness` pixels wide centred on (x, y); filled when thickness is 0. */
    void (W2R_CALL *circle)(void *ctx, float x, float y, float radius, uint32_t colour, float thickness);
    /* One line of text in the HUD's font, placed in r by align (W2R_ALIGN_*). */
    void (W2R_CALL *label)(void *ctx, const W2rRect *r, W2rStr text, uint32_t align, uint32_t colour);
    /* The width text takes when label draws it; flags is 0, or W2R_TEXT_SMALL as the label has it. */
    float (W2R_CALL *measure)(void *ctx, W2rStr text, uint32_t flags);
} W2rOverlay;
#define W2R_OVERLAY_V1_SIZE ((uint32_t)sizeof(W2rOverlay))
typedef void (W2R_CALL *W2rOverlayDrawFn)(const W2rOverlay *overlay);

/* ---- command card badges (card_badges_set; docs/abi.md, "Command card badges") ---------- */
enum { W2R_MAX_CARD_BADGES = 512, W2R_CARD_BADGE_TEXT_MAX = 16 };
typedef struct W2rCardBadge {
    uint32_t card;  /* the game's button set index (CommandSetCurrent) */
    uint32_t icon;  /* the button's icon number: shown only while that button is on the card */
    uint32_t slot;  /* 0 to 8: column slot % 3, row slot / 3 */
    uint32_t rgba;  /* 0xAABBGGRR; the host dims it with the button */
    W2rStr text;    /* UTF-8, at most W2R_CARD_BADGE_TEXT_MAX bytes */
} W2rCardBadge;

/* ---- declared settings (settings_declare; docs/abi.md, "Declared settings") ------------- */
enum {
    W2R_SETTING_BOOL = 0,   /* a checkbox; settings_set_i64 with 0 or 1 */
    W2R_SETTING_INT = 1,    /* settings_set_i64; a slider when min < max, read-only otherwise */
    W2R_SETTING_CHOICE = 2, /* a dropdown over choices; settings_set_i64 with the index */
    W2R_SETTING_STRING = 3, /* a text box; settings_set_str */
    W2R_SETTING_COLOR = 4   /* a color picker; settings_set_str with six hex digits, "rrggbb" */
};
#define W2R_SETTING_HOTKEY 4u /* flags: not shown while a hotkey manager is active */
#define W2R_SETTING_HIDDEN 1u /* flags: stored and readable as usual, never shown */
#define W2R_SETTING_LIVE 2u   /* flags: the screen applies as soon as this setting changes */

/* Every string is copied during the call. Fields a kind does not use are ignored. The order keeps
   every field at the same offset under any 32-bit compiler (each 64-bit field 8-aligned, the size a
   multiple of 8). */
typedef struct W2rSettingDef {
    uint32_t struct_size;  /* W2R_SETTING_DEF_V1_SIZE */
    uint32_t kind;         /* W2R_SETTING_* */
    int64_t default_int;   /* bool 0/1, int value, choice index */
    int64_t min, max;      /* W2R_SETTING_INT only, inclusive; min == max draws no slider */
    uint32_t flags;        /* W2R_SETTING_HIDDEN, W2R_SETTING_LIVE or 0 */
    uint32_t choice_count;
    const W2rStr *choices; /* W2R_SETTING_CHOICE only: 2..W2R_MAX_SETTING_CHOICE_COUNT labels */
    uint32_t reserved;     /* must be 0 */
    W2rStr key;            /* the settings key, same rule as settings_set_* */
    W2rStr label;          /* the row's text, Title Case */
    W2rStr description;    /* hover text; may be empty */
    W2rStr category;       /* left-hand list entry, shared across plugins; empty = plugin name */
    W2rStr subcategory;    /* heading inside the category; empty = "General" */
    W2rStr default_str;    /* W2R_SETTING_STRING, or W2R_SETTING_COLOR as "rrggbb" */
    W2rStr active_when;    /* greyed while this BOOL is off: an earlier key of this plugin, or
                              "host:<key>" for one of the host's; empty = always active */
} W2rSettingDef;

#define W2R_SETTING_DEF_V1_SIZE ((uint32_t)sizeof(W2rSettingDef))

/* ---- UI (only valid inside on_ui) ------------------------------------------------------ */
typedef struct W2rUi {
    uint32_t struct_size;
    void *ctx;
    void (W2R_CALL *label)(void *ctx, W2rStr text);
    int32_t (W2R_CALL *button)(void *ctx, W2rStr text);           /* 1 when pressed */
    int32_t (W2R_CALL *checkbox)(void *ctx, W2rStr text, int32_t *value); /* 1 when changed */
    int32_t (W2R_CALL *slider_int)(void *ctx, W2rStr text, int32_t *value, int32_t min, int32_t max);
    /* Appended after the first release: check ui->struct_size covers these before using them. */
    int32_t (W2R_CALL *text_edit)(void *ctx, W2rStr text, char *buf, uint32_t cap); /* 1 when changed */
    void (W2R_CALL *set_active)(void *ctx, int32_t active); /* 0 greys out the rows after it */
    /* Appended after set_active: check ui->struct_size >= W2R_UI_COLOR_EDIT_SIZE. A color row:
       caption, swatch and a #RRGGBB button that opens the host's color editor. hex is the
       plugin's own 7-byte buffer, "rrggbb" and a NUL; 1 when the player pressed OK on a
       different color, with hex rewritten. */
    int32_t (W2R_CALL *color_edit)(void *ctx, W2rStr text, char *hex);
    /* Appended after color_edit: check ui->struct_size >= W2R_UI_COMBO_SIZE. A dropdown row:
       caption and `count` choices (2..W2R_MAX_SETTING_CHOICE_COUNT, each at most
       W2R_MAX_SETTING_CHOICE bytes) showing *selected; 1 when the player picked a different
       entry, with *selected set to it. */
    int32_t (W2R_CALL *combo)(void *ctx, W2rStr text, const W2rStr *choices, uint32_t count,
                              int32_t *selected);
    /* Appended after combo: check ui->struct_size >= W2R_UI_BUTTON_ROW_SIZE. `count` (2 to
       W2R_MAX_BUTTON_ROW) buttons side by side in one row, labelled by `labels`; three or more
       are equally wide, two are two thirds and one third; returns the index pressed this
       frame, or -1. */
    int32_t (W2R_CALL *button_row)(void *ctx, const W2rStr *labels, uint32_t count);
} W2rUi;

#define W2R_UI_TEXT_EDIT_SIZE ((uint32_t)(offsetof(W2rUi, set_active) + sizeof(void *)))
#define W2R_UI_COLOR_EDIT_SIZE ((uint32_t)(offsetof(W2rUi, color_edit) + sizeof(void *)))
#define W2R_UI_COMBO_SIZE ((uint32_t)(offsetof(W2rUi, combo) + sizeof(void *)))
#define W2R_UI_BUTTON_ROW_SIZE ((uint32_t)sizeof(W2rUi))
#define W2R_MAX_BUTTON_ROW 4u
#define W2R_MAX_MAP_PATH 512u
#define W2R_COLOR_HEX_BYTES 7u

/* ---- host table: provided by the host, one instance per plugin ------------------------- */
/* ---- game snapshot (game_snapshot; docs/abi.md, "Game snapshot") ----------------------------- */
enum {
    W2R_SNAPSHOT_IN_MATCH = 1u << 0,
    W2R_SNAPSHOT_PAUSED = 1u << 1,
    W2R_SNAPSHOT_REPLAY = 1u << 2,   /* a recording is being played back */
    W2R_SNAPSHOT_OBSERVER = 1u << 3  /* the local player is watching, not playing */
};
enum { W2R_PLAYER_ALLY = 1u << 3 /* on the local player's team (W2rPlayerInfo only) */ };
#define W2R_NONE 0xFFFFFFFFu /* "no value" in the unsigned fields of the snapshot */
#define W2R_MAX_PLAYERS 8u
typedef struct W2rPlayerInfo {
    uint32_t player;   /* index in the match, 0 to 7 */
    uint32_t flags;    /* W2R_PLAYER_HUMAN | COMPUTER | LOCAL | ALLY */
    uint32_t race;     /* the game's race byte: 0 human, 1 orc; W2R_NONE if unknown */
    uint32_t team;     /* the lobby team as the game stores it; W2R_NONE if unknown */
    uint32_t colour;   /* colour index 0 to 7; W2R_NONE before the game assigns one */
    uint32_t result;   /* W2R_RESULT_*: non-zero once the player's match is decided */
    int32_t gold;      /* -1 where the local player may not know: not yourself or an ally */
    int32_t lumber;
    int32_t oil;
    int32_t food_used; /* -1 likewise */
    int32_t food_cap;
    W2rStr name;       /* sanitised: printable ASCII only; empty without chat.read. Valid until the
                          next game_snapshot call. */
} W2rPlayerInfo;
typedef struct W2rGameSnapshot {
    uint32_t struct_size;    /* IN: sizeof(W2rGameSnapshot) as the plugin was built */
    uint32_t flags;          /* W2R_SNAPSHOT_* */
    uint32_t game_ms;        /* the match clock, pause-aware */
    uint32_t turn;           /* network turns run so far */
    uint32_t local_player;   /* the player whose view the screen shows; W2R_NONE if unknown */
    uint32_t player_count;   /* entries used in players[] */
    W2rPlayerInfo players[W2R_MAX_PLAYERS];
} W2rGameSnapshot;

/* ---- HUD text (hud_text_set; docs/abi.md, "HUD text") ----------------------------------------- */
enum {
    W2R_HUD_BOTTOM_RIGHT = 0, /* above the APM counter and the clock (the original place) */
    W2R_HUD_TOP_LEFT = 1,     /* below the resource bar */
    W2R_HUD_TOP_RIGHT = 2,
    W2R_HUD_TOP_CENTER = 3
};
#define W2R_MAX_HUD_LINES 4u   /* per plugin, in all places together */
#define W2R_MAX_HUD_KEY 32u
#define W2R_MAX_HUD_TEXT 64u

/* ---- units and orders (units_query, order_issue; docs/abi.md, "Units and orders") ----------- */
enum {
    W2R_UNIT_BUILDING = 1u << 0,
    W2R_UNIT_WORKER = 1u << 1,
    W2R_UNIT_SELECTED = 1u << 2,  /* in the local player's current selection */
    W2R_UNIT_FINISHED = 1u << 3,  /* a building that is completed (not under construction) */
    W2R_UNIT_IDLE = 1u << 4       /* its order is stop or stand and it is not carrying one out */
};
typedef struct W2rUnit {
    uint32_t id;       /* index in the game's unit array; slots are reused, so keep the serial too */
    uint32_t serial;   /* creation serial: (id, serial) names one unit for ever */
    uint32_t type;     /* the game's unit type id */
    uint32_t owner;    /* player index 0 to 7; 15 is neutral (mines, critters) */
    uint32_t order;    /* current order id (W2R_ORDER_*, others as the game numbers them) */
    uint32_t flags;    /* W2R_UNIT_* */
    int32_t tile_x;
    int32_t tile_y;
    uint32_t hp;       /* hit points */
    uint32_t mana;     /* the game's mana byte; for a building under construction its progress, 0 to 255 */
} W2rUnit;
typedef struct W2rUnitQuery {
    uint32_t struct_size;  /* sizeof(W2rUnitQuery) */
    uint32_t owners;       /* bit n selects player n, bit 15 neutral; 0 means any owner */
    uint32_t type;         /* a unit type id, or W2R_NONE for any */
    uint32_t flags_all;    /* the unit must have all of these W2R_UNIT_* flags */
    uint32_t flags_none;   /* and none of these */
} W2rUnitQuery;
enum {
    W2R_ORDER_STOP = 2,
    W2R_ORDER_MOVE = 3,
    W2R_ORDER_PATROL = 5,
    W2R_ORDER_FOLLOW = 6,
    W2R_ORDER_ATTACK = 8,       /* with a target unit: attack it; else attack-move to the tile */
    W2R_ORDER_STAND = 13,       /* stand ground */
    W2R_ORDER_HARVEST = 23,
    W2R_ORDER_RETURN = 24,
    W2R_ORDER_REPAIR = 27
};
#define W2R_MAX_ORDER_UNITS 12u  /* the game's selection limit */
typedef struct W2rUnitRef {
    uint32_t id;
    uint32_t serial;
} W2rUnitRef;
typedef struct W2rOrderRequest {
    uint32_t struct_size;    /* sizeof(W2rOrderRequest) */
    uint32_t order;          /* W2R_ORDER_* */
    int32_t tile_x;          /* where, when there is no target unit */
    int32_t tile_y;
    W2rUnitRef target;       /* id == W2R_NONE: no target unit */
    uint32_t unit_count;     /* 1 to W2R_MAX_ORDER_UNITS */
    W2rUnitRef units[W2R_MAX_ORDER_UNITS];
} W2rOrderRequest;

/* ---- HTTP (http_request; docs/abi.md, "HTTP") ------------------------------------------------ */
enum { W2R_HTTP_GET = 0, W2R_HTTP_POST = 1 };
enum {
    W2R_HTTP_OK = 0,           /* W2rEvtHttp.error: an answer came back; see `status` */
    W2R_HTTP_FAILED = 1,       /* no answer: could not connect, timed out, redirected or aborted */
    W2R_HTTP_TOO_LARGE = 2     /* the answer was longer than W2R_MAX_HTTP_RESPONSE */
};
#define W2R_MAX_HTTP_URL 512u
#define W2R_MAX_HTTP_BODY 16384u
#define W2R_MAX_HTTP_RESPONSE 262144u
#define W2R_MAX_HTTP_IN_FLIGHT 4u
typedef struct W2rHttpRequest {
    uint32_t struct_size;   /* sizeof(W2rHttpRequest) */
    uint32_t id;            /* chosen by the plugin; comes back in the answer */
    uint32_t method;        /* W2R_HTTP_GET or W2R_HTTP_POST */
    W2rStr url;             /* https://host/path?query, host from the manifest's net_hosts */
    W2rStr content_type;    /* POST only; printable ASCII, at most 64 bytes; empty means application/json */
    W2rBuf body;            /* POST only; at most W2R_MAX_HTTP_BODY bytes */
} W2rHttpRequest;
typedef struct W2rEvtHttp {
    uint32_t struct_size;
    uint32_t id;       /* the id of the request */
    uint32_t status;   /* the HTTP status, or 0 when error is not W2R_HTTP_OK */
    uint32_t error;    /* W2R_HTTP_* */
    W2rBuf body;       /* the answer's body; valid only during the callback */
} W2rEvtHttp;

typedef struct W2rHost {
    uint32_t struct_size; /* check before using any field past the version you built against */
    uint32_t abi_version;
    void *token;          /* opaque; pass back as the first argument of every call */

    /* log (implicit) */
    W2rStatus (W2R_CALL *log)(void *token, uint32_t level, W2rStr msg);

    /* settings (implicit): the plugin's own settings only */
    W2rStatus (W2R_CALL *settings_get_i64)(void *token, W2rStr key, int64_t *out);
    W2rStatus (W2R_CALL *settings_set_i64)(void *token, W2rStr key, int64_t value);
    W2rStatus (W2R_CALL *settings_get_str)(void *token, W2rStr key, char *buf, uint32_t cap,
                                           uint32_t *len_out);
    W2rStatus (W2R_CALL *settings_set_str)(void *token, W2rStr key, W2rStr value);

    /* fs.data (implicit): flat files in the plugin's own data folder, by host handle */
    W2rStatus (W2R_CALL *data_open)(void *token, W2rStr name, uint32_t flags, W2rHandle *out);
    W2rStatus (W2R_CALL *data_read)(void *token, W2rHandle file, void *dst, uint32_t cap,
                                    uint32_t *read_out);
    W2rStatus (W2R_CALL *data_write)(void *token, W2rHandle file, const void *src, uint32_t len);
    W2rStatus (W2R_CALL *data_close)(void *token, W2rHandle file);

    /* events */
    W2rStatus (W2R_CALL *subscribe)(void *token, W2rEventId id);
    W2rStatus (W2R_CALL *unsubscribe)(void *token, W2rEventId id);

    /* game.read */
    W2rStatus (W2R_CALL *symbol_lookup)(void *token, W2rStr name, W2rHandle *out);
    W2rStatus (W2R_CALL *symbol_read)(void *token, W2rHandle symbol, uint32_t offset, void *dst,
                                      uint32_t len);

    /* chat.write */
    W2rStatus (W2R_CALL *chat_send)(void *token, W2rStr text);

    /* net.send */
    W2rStatus (W2R_CALL *peer_send)(void *token, uint32_t net_slot_or_all, W2rBuf payload);

    /* hooks.raw (dangerous). target: a symbol_lookup handle of a function symbol;
       original_out receives the trampoline before the hook goes live. */
    W2rStatus (W2R_CALL *hook_install)(void *token, uint32_t target, void *detour, void **original_out,
                                       W2rHandle *out);
    W2rStatus (W2R_CALL *hook_remove)(void *token, W2rHandle hook);

    /* hooks.raw (dangerous): the runtime address of any symbol (function or global), always inside
       the game module. For plugins that call game functions or write game memory themselves. */
    W2rStatus (W2R_CALL *symbol_address)(void *token, W2rHandle symbol, uintptr_t *address_out);

    /* Create-screen extension (implicit), appended after the first release: check
       host->struct_size >= W2R_HOST_CREATE_UI_SIZE before using these. */
    /* The callback is called every frame the enhanced Create Multiplayer Game screen draws, with a
       W2rUi whose rows appear under the map preview. NULL removes it. */
    W2rStatus (W2R_CALL *create_ui_register)(void *token, void (W2R_CALL *callback)(const W2rUi *ui));
    /* Only inside that callback. Counts the indexed maps with `players` maximum players (0 = any);
       W2R_E_BUSY while the host is still building its map index. */
    W2rStatus (W2R_CALL *create_map_count)(void *token, uint32_t players, uint32_t *count_out);
    /* Only inside that callback. Selects the nth (0-based) such map for the game being created. */
    W2rStatus (W2R_CALL *create_map_select)(void *token, uint32_t players, uint32_t nth);

    /* Appended after those: check host->struct_size >= W2R_HOST_MAP_FOLDER_SIZE. Only inside the
       create-screen callback. Limits create_map_count/create_map_select of this callback to the
       maps in `folder` (under the maps folder, subfolders included); empty removes the limit. The
       limit lasts until the callback returns, so call it first, every frame. */
    W2rStatus (W2R_CALL *create_map_folder)(void *token, W2rStr folder);

    /* Appended after create_map_folder: check host->struct_size >= W2R_HOST_SETTINGS_DECLARE_SIZE.
       Only inside on_load. Declares one of the plugin's own settings for the host's options
       screen, which edits it for the plugin; W2R_EVT_SETTINGS_CHANGED says when it did. A declared
       key that was never stored reads as its default. */
    W2rStatus (W2R_CALL *settings_declare)(void *token, const W2rSettingDef *def);

    /* Appended after settings_declare: check host->struct_size >= W2R_HOST_OVERLAY_SIZE.
       Replaces the plugin's overlay: `count` items (at most W2R_MAX_OVERLAY_ITEMS) the host draws
       on the map view during a match, in world pixels (tile * 32), until the next call. 0 clears. */
    W2rStatus (W2R_CALL *overlay_set)(void *token, const W2rOverlayItem *items, uint32_t count);

    /* Appended after overlay_set: check host->struct_size >= W2R_HOST_SET_CHOICES_SIZE.
       Replaces the entries of one of the plugin's declared choice settings: `count` labels (2 to
       16, 1 to 64 bytes each), copied during the call. W2R_E_NOT_FOUND for another key. */
    W2rStatus (W2R_CALL *settings_set_choices)(void *token, W2rStr key, const W2rStr *choices,
                                               uint32_t count);

    /* Appended after settings_set_choices: check host->struct_size >= W2R_HOST_SNAPSHOT_SIZE.
       Fills `*out` with the match as the local player may know it: the clock, the pause state and the
       players with their race, team, colour, result and resources. Requires `game.read`. Another
       player's resources and food are -1 unless that player is on the local player's team, the
       local player is only watching (observer), or a recording is being played, so a plugin cannot
       see what the game itself hides. W2R_E_STATE outside a match.
       */
    W2rStatus (W2R_CALL *game_snapshot)(void *token, W2rGameSnapshot *out);

    /* Appended after game_snapshot: check host->struct_size >= W2R_HOST_HOTKEY_SIZE.
       Asks for a key combination such as "Ctrl+Alt+K", "Alt+F5" or "Ctrl+Shift+Insert". When it is
       pressed (exactly those modifiers, the game window focused) the plugin gets W2R_EVT_HOTKEY with
       `id`, without subscribing. The combination must include Ctrl or Alt or be an F key.
       W2R_E_INVALID: not a combination or not allowed; W2R_E_CONFLICT: the host, the game or
       another plugin holds it; W2R_E_LIMIT: more than 8. No capability is needed.
       */
    W2rStatus (W2R_CALL *hotkey_register)(void *token, W2rStr combo, uint32_t id);

    /* Appended after hotkey_register: check host->struct_size >= W2R_HOST_COMMAND_SIZE.
       Asks for the chat command `/name` (1 to 16 of a-z, 0-9 and '-', starting with a letter). When
       the player types it in the lobby or in a match, the line is taken from the chat box (not
       sent) and the plugin gets W2R_EVT_COMMAND with `id` and the text after the name, without
       subscribing. W2R_E_INVALID: not a valid name; W2R_E_CONFLICT: the host, the game or another
       plugin uses it; W2R_E_LIMIT: more than 8. No capability is needed.
       */
    W2rStatus (W2R_CALL *command_register)(void *token, W2rStr name, uint32_t id);

    /* Appended after command_register: check host->struct_size >= W2R_HOST_HUD_TEXT_SIZE.
       Sets (or, with empty `text`, removes) the plugin's HUD line `key` (1 to 32 bytes) in the
       in-match HUD: one line of printable ASCII, at most 64 bytes, at `place` (W2R_HUD_*). A plugin
       has at most 4 lines in all places together. Nothing is drawn outside a match or while a
       recording plays. W2R_E_INVALID: bad key or text or place; W2R_E_LIMIT: a fifth line.
       No capability is needed.
       */
    W2rStatus (W2R_CALL *hud_text_set)(void *token, W2rStr key, W2rStr text, uint32_t place);

    /* Appended after hud_text_set: check host->struct_size >= W2R_HOST_UNITS_SIZE.
       Lists units into `out[0..cap]` and stores the number that matched in `*total` (which may
       be more than `cap`, at most 256 are ever returned). Requires `game.read`. Only units the local
       player may know about are listed: its own, and those the game shows it (not hidden by the fog),
       or everything when the local player only watches or a recording plays. W2R_E_STATE outside a
       match.
       */
    W2rStatus (W2R_CALL *units_query)(void *token, const W2rUnitQuery *query, W2rUnit *out,
                                       uint32_t cap, uint32_t *total);

    /* Appended after units_query: check host->struct_size >= W2R_HOST_ORDER_SIZE.
       Gives an order to up to 12 of the local player's own units, exactly as if the player had
       selected them and clicked: it goes through the game's command queue, so every machine and the
       replay see it. The player's selection is put back afterwards. Requires `game.control`.
       W2R_E_INVALID: a unit that is not named correctly, not yours or not alive, or an order not in
       W2R_ORDER_*; W2R_E_DENIED: no permission, or the lobby's host switched plugin orders off;
       W2R_E_STATE: not in a match, only watching, or a recording is playing; W2R_E_RATE: more than
       8 orders in a second from this plugin.
       */
    W2rStatus (W2R_CALL *order_issue)(void *token, const W2rOrderRequest *request);

    /* Appended after order_issue: check host->struct_size >= W2R_HOST_HTTP_SIZE.
       Sends an HTTPS request to one of the servers the plugin's manifest names in `net_hosts`
       (and the user approved when installing it). The answer comes later as W2R_EVT_HTTP_RESPONSE
       with the same `id`, without subscribing. Requires `net.http`. Only https on port 443, no
       redirects, no cookies, no other headers. W2R_E_INVALID: a bad URL, a host not in net_hosts,
       an IP address or a bad size or method; W2R_E_LIMIT: 4 requests already in flight;
       W2R_E_RATE: more than 30 requests in a minute; W2R_E_STATE: not allowed in on_load.
       */
    W2rStatus (W2R_CALL *http_request)(void *token, const W2rHttpRequest *request);

    /* Hotkeys, appended after http_request: check host->struct_size >= W2R_HOST_HOTKEY_SERVICE_SIZE.
       docs/abi.md, "Hotkey service". */
    /* Implicit, only inside on_load: offers one action to the hotkey manager. */
    W2rStatus (W2R_CALL *hotkey_offer)(void *token, const W2rHotkeyDef *def, W2rHandle *out);
    /* Implicit: 1 while a hotkey manager plugin is active, else 0. */
    int32_t (W2R_CALL *hotkeys_managed)(void *token);
    /* hooks.raw, only inside on_load: become the hotkey manager (one per session). */
    W2rStatus (W2R_CALL *hotkey_manage)(void *token);
    /* The manager only. */
    W2rStatus (W2R_CALL *hotkey_count)(void *token, uint32_t *count_out);
    W2rStatus (W2R_CALL *hotkey_info)(void *token, uint32_t index, W2rHotkeyInfo *out);
    W2rStatus (W2R_CALL *hotkey_bind)(void *token, uint32_t index, W2rKey key, W2rKey alt);
    W2rStatus (W2R_CALL *key_remap_set)(void *token, const W2rRemap *entries, uint32_t count);
    W2rStatus (W2R_CALL *key_capture)(void *token, int32_t on);
    W2rStatus (W2R_CALL *screen_set)(void *token, void (W2R_CALL *callback)(const W2rScreen *screen));
    /* 1: open Options on the manager's page (a match only); 0: leave the page. */
    W2rStatus (W2R_CALL *screen_open)(void *token, int32_t open);
    /* Appended after screen_open (struct_size >= W2R_HOST_HOTKEY_GET_SIZE): the key and alternate one of the
       caller's own actions is bound to now; for W2R_HOTKEY_POLL actions the plugin polls itself. */
    W2rStatus (W2R_CALL *hotkey_get)(void *token, W2rHandle action, W2rKey *key_out, W2rKey *alt_out);
    /* Appended after hotkey_get (struct_size >= W2R_HOST_HOTKEY_LABEL_SIZE): names a combination the caller
       registered with hotkey_register, for the manager's screen (label 1 to 64 printable bytes; category may
       be empty). W2R_E_NOT_FOUND when it is not one of the caller's. */
    W2rStatus (W2R_CALL *hotkey_label)(void *token, W2rStr combo, W2rStr label, W2rStr category);
    /* Create screen, by map path; appended after hotkey_label (struct_size >= W2R_HOST_MAP_PATH_SIZE).
       Only inside the create-screen callback. A path is the host's opaque name for a map. */
    /* Path of the nth map with `players` maximum players (0 = any), under create_map_folder's limit,
       into buf (cap bytes, no NUL), length to *len_out. W2R_E_LIMIT: cap too small (len_out set);
       W2R_E_NOT_FOUND: nth past the count; W2R_E_BUSY: the index is building. */
    W2rStatus (W2R_CALL *create_map_path)(void *token, uint32_t players, uint32_t nth, uint8_t *buf,
                                          uint32_t cap, uint32_t *len_out);
    /* Makes the indexed map at `path` the selected one; W2R_E_NOT_FOUND when none has it. */
    W2rStatus (W2R_CALL *create_map_select_path)(void *token, W2rStr path);
    /* The selected map's path; W2R_E_NOT_FOUND when it is not an indexed map. */
    W2rStatus (W2R_CALL *create_map_current)(void *token, uint8_t *buf, uint32_t cap, uint32_t *len_out);
    /* The player's favorite maps (starred in the map browser) as paths separated by '\n', into buf
       (cap bytes, no NUL), length to *len_out; W2R_E_LIMIT when cap is too small (len_out set). */
    W2rStatus (W2R_CALL *create_map_favorites)(void *token, uint8_t *buf, uint32_t cap, uint32_t *len_out);
    /* Stars (favorite 1) or unstars (0) the indexed map at `path`, in the browser's own list;
       W2R_E_NOT_FOUND when no indexed map has it, W2R_E_LIMIT when the list is full. */
    W2rStatus (W2R_CALL *create_map_favorite_set)(void *token, W2rStr path, int32_t favorite);
    /* Appended after create_map_favorite_set (struct_size >= W2R_HOST_OVERLAY_DRAW_SIZE). Registers the
       plugin's one overlay drawing callback, called every frame of a match or a replay with a
       W2rOverlay; registering again replaces it, NULL removes it. Implicit, like overlay_set. */
    W2rStatus (W2R_CALL *overlay_draw_register)(void *token, W2rOverlayDrawFn callback);
    /* Appended after overlay_draw_register (struct_size >= W2R_HOST_CARD_BADGE_SIZE). Replaces the
       plugin's command card badges: `count` W2rCardBadge entries (at most W2R_MAX_CARD_BADGES), each a
       short label the host draws in the bottom-right corner of one button. Implicit. */
    W2rStatus (W2R_CALL *card_badges_set)(void *token, const W2rCardBadge *badges, uint32_t count);
    /* Reads one of the game's own settings into *value_out (a flag as 0 or 1). W2R_E_NOT_FOUND for a
       key the host does not name, W2R_E_STATE when the game's settings are not available. Implicit. */
    W2rStatus (W2R_CALL *game_setting_get)(void *token, W2rStr key, int64_t *value_out);
    /* Writes one of the game's own settings and saves it, as its Options screen does. Only
       "show_button_hotkeys" may be written (W2R_E_DENIED for another key the game has, W2R_E_NOT_FOUND
       for one it does not). Implicit. */
    W2rStatus (W2R_CALL *game_setting_set)(void *token, W2rStr key, int64_t value);
    /* Appended after game_setting_set (struct_size >= W2R_HOST_EXTENSION_SIZE). Sets *active_out to 1
       when the map extension with this manifest id (at most 64 bytes) is in force for the match that is
       starting or running, else 0. Same answer on every machine of a networked match; for a recording,
       the set it was made with. W2R_E_INVALID for a null active_out or an id that is not UTF-8.
       Implicit. W2R_EVT_EXTENSIONS says when the answer changes. */
    W2rStatus (W2R_CALL *extension_active)(void *token, W2rStr id, int64_t *active_out);
    /* Appended after extension_active (struct_size >= W2R_HOST_MUSIC_SIZE), ABI 1.8.0. The game's own
       music, local to this machine, never sent to other players or recorded. All implicit. See
       docs/abi.md, "Game music". Fills out[0..min(cap,n)) with the song ids the host knows, in a
       fixed order, and sets *count_out to n. The ids are owned by the host. */
    W2rStatus (W2R_CALL *music_songs)(void *token, W2rStr *out, uint32_t cap, uint32_t *count_out);
    /* Sets the songs for one W2R_MUSIC_CTX_* (MENU to DEFEAT) for a W2R_MUSIC_SIDE_*: OWN is both races,
       HUMAN or ORC only when the local player is that race, and a race's own list beats OWN. count 1 or
       more picks one at random each time the context starts ("silence" plays nothing); count 0 gives it
       back to the game. W2R_E_NOT_FOUND for an unknown song id, W2R_E_INVALID for a bad context, side or
       count, W2R_E_UNSUPPORTED when the host has no music support for this game build. Replaces this
       plugin's earlier setting for that context and side. Safe to call from a W2R_EVT_MUSIC_ASK handler. */
    W2rStatus (W2R_CALL *music_set_context)(void *token, uint32_t context, uint32_t side, const W2rStr *songs, uint32_t count);
    /* Sets the songs played during a match (1 to W2R_MUSIC_PLAYLIST_MAX: human1..6 and orc1..6 and the
       plugin's own songs from music_register_song, in any mix), in order, then round again, for a W2R_MUSIC_SIDE_*; flags is W2R_MUSIC_PLAYLIST_*. count 0
       gives it back to the game. */
    W2rStatus (W2R_CALL *music_set_playlist)(void *token, uint32_t side, const W2rStr *songs, uint32_t count, uint32_t flags);
    /* The context the game is in (W2R_MUSIC_CTX_*, 0 if unknown) and the song id playing (empty if
       none). *song_out is valid until the next call into the host. */
    W2rStatus (W2R_CALL *music_now)(void *token, uint32_t *context_out, W2rStr *song_out);
    /* Appended after music_now (ABI 1.9.0): host->struct_size >= W2R_HOST_MUSIC_FILES_SIZE.
       Since ABI 1.10.0 `song` may also be an id of the plugin's own (1..W2R_MUSIC_SONG_MAX bytes of
       a-z 0-9 _ . -, not a game song id or "silence"): that registers a new song for this plugin that
       music_set_context and music_set_playlist accept by that id (register it first). At most 64 per
       plugin; an empty file removes it. Otherwise it makes one of the game's songs (not "silence") play the WAV file `file` instead, wherever the song
       is used. `file` is a flat name in the plugin's data folder of a WAV (16-bit PCM), MP3 or OGG Vorbis file,
       mono or stereo, 8000..48000 Hz; loop_start is the sample frame the song loops back to (0: the whole
       song). An empty file gives the game's own song back. */
    W2rStatus (W2R_CALL *music_register_song)(void *token, W2rStr song, W2rStr file, uint32_t loop_start);
    /* The .wav, .mp3 and .ogg file names in the plugin's data folder, sorted, separated by '\n', into buf (cap bytes,
       no NUL); *len_out is the full length. W2R_E_LIMIT when cap is too small. */
    W2rStatus (W2R_CALL *music_files)(void *token, char *buf, uint32_t cap, uint32_t *len_out);
    /* Appended after music_files (ABI 1.11.0): host->struct_size >= W2R_HOST_MAP_SECTIONS_SIZE.
       Refuses the map being loaded. Only from a W2R_EVT_MAP_SECTION handler (W2R_E_STATE elsewhere);
       needs game.sim. code is 1 to 32 bytes of a-z 0-9 _; detail is at most 256 bytes of text for the
       log and the player. */
    W2rStatus (W2R_CALL *map_load_fail)(void *token, W2rStr code, W2rStr detail);
    /* Appended after map_load_fail (ABI 1.11.0): host->struct_size >= W2R_HOST_BRIEFING_SIZE.
       Shows a briefing over the single-player match and pauses the game until Continue; title 0 to 64 and
       text 1 to 2000 printable ASCII bytes (the text also newlines); background a W2R_BRIEFING_* value.
       Needs game.sim. Does nothing, returning W2R_OK, in a networked match or over a recording. */
    W2rStatus (W2R_CALL *briefing_show)(void *token, W2rStr title, W2rStr text, uint32_t background);
    /* The map to start after the single-player match is won: a file name of at most 64 bytes, no path
       separators, ending in .pud, in the current map's folder; the last one set wins, an empty name
       takes it back. Needs game.sim. Does nothing, returning W2R_OK, in a networked match. */
    W2rStatus (W2R_CALL *next_scenario_set)(void *token, W2rStr file);
    /* ... then briefing_objectives_set (see abi.md). */
    W2rStatus (W2R_CALL *briefing_objectives_set)(void *token, W2rStr objectives);
    /* Appended after briefing_objectives_set (ABI 1.11.0): host->struct_size >= W2R_HOST_CUES_SIZE.
       Marks tile x,y (0 to 127) on the minimap and the map for the local player only; needs game.sim.
       Nothing happens, returning W2R_OK, outside a match, for an observer or with pings off. */
    W2rStatus (W2R_CALL *minimap_ping)(void *token, uint32_t x, uint32_t y);
    /* Plays a sound for the local player only: "alert", "chime", "blip", or a .wav file under the game's
       Data folder (relative path, at most 64 bytes, no .., drive or leading slash); needs game.sim.
       W2R_E_NOT_FOUND for a missing file, W2R_E_INVALID for a bad name. */
    W2rStatus (W2R_CALL *sound_play)(void *token, W2rStr name);
    /* Appended after sound_play (ABI 1.12.0): host->struct_size >= W2R_HOST_OBJECTIVES_SIZE.
       Sets the match's objectives list: 0 to 8 lines separated by \n, each 1 to 120 bytes of printable ASCII.
       The Objectives dialog and the list at the top left show them instead of "Destroy your enemies"; an
       empty string takes them back. Local copy only; needs game.sim. W2R_E_INVALID for a list that does not fit. */
    W2rStatus (W2R_CALL *objectives_set)(void *token, W2rStr objectives);
    /* Appended after objectives_set (ABI 1.13.0): host->struct_size >= W2R_HOST_INSPECTOR_SIZE.
     * Lines for the loader's developer inspector (see abi.md). */
    W2rStatus (W2R_CALL *inspector_set)(void *token, W2rStr lines);
    W2rStatus (W2R_CALL *inspector_click)(void *token, uint32_t *line, uint32_t *back);
    /* Appended after inspector_click (draft, ABI 1.14.0): host->struct_size >= W2R_HOST_TABS_SIZE.
       Tabs on the Community screen (see abi.md, "Community tabs"); all three need ui.tabs.
       tab_register adds a tab, or replaces the caller's tab of the same id. tab_mark sets the dot
       beside the title (W2R_TAB_MARK_*); the host clears it when the tab is shown. */
    W2rStatus (W2R_CALL *tab_register)(void *token, const W2rTabDef *def);
    W2rStatus (W2R_CALL *tab_unregister)(void *token, W2rStr id);
    W2rStatus (W2R_CALL *tab_mark)(void *token, W2rStr id, uint32_t mark);
} W2rHost;

#define W2R_BRIEFING_HUMAN 0
#define W2R_BRIEFING_ORC 1
#define W2R_BRIEFING_HUMAN_EXPANSION 2
#define W2R_BRIEFING_ORC_EXPANSION 3
#define W2R_MAX_BRIEFING_TITLE 64
#define W2R_MAX_BRIEFING_TEXT 2000
#define W2R_MAX_SCENARIO_FILE 64

#define W2R_HOST_CREATE_UI_SIZE (offsetof(W2rHost, create_map_select) + sizeof(void *))
#define W2R_HOST_MAP_FOLDER_SIZE (offsetof(W2rHost, create_map_folder) + sizeof(void *))
#define W2R_HOST_SETTINGS_DECLARE_SIZE (offsetof(W2rHost, settings_declare) + sizeof(void *))
#define W2R_HOST_OVERLAY_SIZE (offsetof(W2rHost, overlay_set) + sizeof(void *))
#define W2R_HOST_SET_CHOICES_SIZE (offsetof(W2rHost, settings_set_choices) + sizeof(void *))
#define W2R_HOST_SNAPSHOT_SIZE (offsetof(W2rHost, game_snapshot) + sizeof(void *))
#define W2R_HOST_HOTKEY_SIZE (offsetof(W2rHost, hotkey_register) + sizeof(void *))
#define W2R_HOST_COMMAND_SIZE (offsetof(W2rHost, command_register) + sizeof(void *))
#define W2R_HOST_HUD_TEXT_SIZE (offsetof(W2rHost, hud_text_set) + sizeof(void *))
#define W2R_HOST_UNITS_SIZE (offsetof(W2rHost, units_query) + sizeof(void *))
#define W2R_HOST_ORDER_SIZE (offsetof(W2rHost, order_issue) + sizeof(void *))
#define W2R_HOST_HTTP_SIZE (offsetof(W2rHost, http_request) + sizeof(void *))
#define W2R_HOST_HOTKEY_SERVICE_SIZE (offsetof(W2rHost, screen_open) + sizeof(void *))
#define W2R_HOST_HOTKEY_GET_SIZE (offsetof(W2rHost, hotkey_get) + sizeof(void *))
#define W2R_HOST_HOTKEY_LABEL_SIZE (offsetof(W2rHost, hotkey_label) + sizeof(void *))
#define W2R_HOST_MAP_PATH_SIZE (offsetof(W2rHost, create_map_favorite_set) + sizeof(void *))
#define W2R_HOST_OVERLAY_DRAW_SIZE (offsetof(W2rHost, overlay_draw_register) + sizeof(void *))
#define W2R_HOST_CARD_BADGE_SIZE (offsetof(W2rHost, game_setting_set) + sizeof(void *))
#define W2R_HOST_EXTENSION_SIZE (offsetof(W2rHost, extension_active) + sizeof(void *))
#define W2R_HOST_MUSIC_SIZE ((uint32_t)(offsetof(W2rHost, music_now) + sizeof(void *)))
#define W2R_HOST_MUSIC_FILES_SIZE ((uint32_t)(offsetof(W2rHost, music_files) + sizeof(void *)))
#define W2R_HOST_MAP_SECTIONS_SIZE (offsetof(W2rHost, map_load_fail) + sizeof(void *))
#define W2R_HOST_BRIEFING_SIZE ((uint32_t)(offsetof(W2rHost, briefing_objectives_set) + sizeof(void *)))
#define W2R_HOST_CUES_SIZE ((uint32_t)(offsetof(W2rHost, sound_play) + sizeof(void *)))
#define W2R_HOST_OBJECTIVES_SIZE ((uint32_t)(offsetof(W2rHost, objectives_set) + sizeof(void *)))
#define W2R_HOST_INSPECTOR_SIZE ((uint32_t)(offsetof(W2rHost, inspector_click) + sizeof(void *)))
#define W2R_HOST_TABS_SIZE ((uint32_t)sizeof(W2rHost))

/* ---- plugin table: returned by the plugin ---------------------------------------------- */
typedef struct W2rPlugin {
    uint32_t struct_size;
    W2rStatus (W2R_CALL *on_load)(const W2rHost *host);   /* non-zero fails the load (E_LOAD) */
    void (W2R_CALL *on_event)(const W2rEvent *event);     /* may be NULL */
    void (W2R_CALL *on_ui)(const W2rUi *ui);              /* may be NULL */
    void (W2R_CALL *on_unload)(void);                     /* may be NULL; best effort */
} W2rPlugin;

/* The single export every plugin DLL provides. */
typedef const W2rPlugin *(W2R_CALL *W2rPluginMain)(const W2rHost *host);
W2R_EXPORT const W2rPlugin *W2R_CALL w2r_plugin_main(const W2rHost *host);

#ifdef __cplusplus
}
#endif

#endif /* W2R_ABI_H */
