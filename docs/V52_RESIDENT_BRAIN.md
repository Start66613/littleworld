# Resident memory and dialogue (Little World V5.2)

This device-local module stores fictional residents' completed actions, not anyone's chat records. Role A's quieter/window-oriented voice and role B's books/pets preferences are independent defaults. Role numbers match the room's two actors.

- Call `lw_resident_brain_init` once. On the UI thread call `lw_resident_brain_tick` with the trustworthy local YYYYMMDD, scene 0 (room) or 1 (courtyard), and visibility. Invalid date, settings, transitions and overlays cannot produce new dialogue; long frame hitches cannot skip a line. No background tasks are needed for the offline path.
- Call `lw_resident_brain_observe` only after an action has actually completed. Arrival at the shelf is not reading, so only map a rendered read-and-return completion to `LW_BRAIN_BOOK_RETURNED`. The author implicitly witnesses their own activity. Set the other bit only if the other resident actually witnessed it. Weather, dots on a route, and proposed actions are not events.
- `lw_resident_brain_memory`, `lw_resident_brain_shared`, and `lw_resident_brain_context` return distinct lanes. The first is role-private experiences, the second events both witnessed, and the third completed spoken exchanges each actually participated in. A role can explicitly tell the other that it read and returned a book without giving out its whole memory; a response must not assert that an unwitnessed action was seen.
- `lw_resident_brain_diary_count` and `lw_resident_brain_diary` serve dated first-person records of actions seen or done. They do not record chatted-about events the actor did not witness as personal observations. Day after a completed exchange, the original resident can recall it once even after a reset. Both original topics and recalls deduplicate by event ID; an interrupted exchange is not stored as completed.
- An optional provider can check `lw_resident_brain_offer_reply` while the initiator is speaking or during the gap. Supply only the visible utterance and explicitly revealed event context, not either resident's diary or private memories. `lw_resident_brain_model_line` accepts one reply for the same event, current day, and intended responder before the reply begins. The 64-byte bounded display string is transient and never alters observed events, stored diaries or another role's memory. A missing/stale/invalid model response simply leaves the local authored grounded reply.
- Model integration does not expand what the board can execute. Only actual room animation/event acknowledgements feed this module. The two-line offline path is authored text, not an LLM.

Persistence uses two alternated 504-byte platform blobs (`lwbrain_a`, `lwbrain_b`) with a generation number and CRC. ESP's existing platform storage sends these to NVS; it does not write to TF or touch the older daily diary's keys. Up to eight recent records per lane are persisted. A torn newer save recovers the other slot; an unrecognized higher version in the fixed layout is never overwritten. Size-changing schema revisions must use different keys because the platform reader cannot inspect partial NVS values. Up to one distinct observation is accepted per actor, action, and scene each day within the bounded retained history. Transient model replies, unfinished exchanges and invented past experiences are not stored.

Host test command (with a C11 compiler):

    cc -std=c11 -Wall -Wextra -Werror \
        -Ifirmware/components/lw_ui/src -Ifirmware/components/lw_core/include \
        tests/host/test_lw_v52_resident_brain.c \
        firmware/components/lw_core/src/lw_time.c firmware/components/lw_core/src/lw_state.c \
        firmware/components/lw_core/src/lw_platform.c firmware/components/lw_core/src/lw_pet.c -o resident-brain-test
    ./resident-brain-test
