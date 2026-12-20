/* Same-session component snapshots. This file belongs to the SDL host in main.c. */
#include "../../../mods/host/pe_mod_menu.h"
#include "pe_state_boundary.h"
#include "pe_state_mod_contract.h"
#include "pe_state_session.h"

enum { STATE_SLOTS = 10 };

static struct {
    unsigned char *data;
    size_t bytes;
    uint64_t scene;
} s_windows_slots[STATE_SLOTS];

static PeCpuStateSession s_windows_state;
static unsigned char *s_windows_buffer;
static int s_windows_enabled, s_windows_slot, s_windows_pending_slot;
static int s_windows_operation, s_windows_terminal, s_windows_request;
static uint64_t s_windows_pending_scene;
static char s_windows_status[160] = "No save state requested";

unsigned CPE_StateHostReasonBits(void);
const char *CPE_StateHostReasonText(unsigned bits);
extern void pe_mod_panel_close(void);
extern void pe_toast(const char *text);
extern int pe_mod_state_idle(void);

static void WindowsStateStatus(const char *message) {
    SDL_strlcpy(s_windows_status, message, sizeof s_windows_status);
    SDL_Log("[save states] %s", message);
    pe_toast(s_windows_status);
}

static void WindowsStateStatusRow(char *out, unsigned capacity) {
    SDL_strlcpy(out, s_windows_status, capacity);
}

static void WindowsStateSlotRow(char *out, unsigned capacity) {
    const char *status = !s_windows_slots[s_windows_slot].data ? "Empty" :
        s_windows_slots[s_windows_slot].scene == PeStateBoundary_SceneEpoch() ?
        "Saved in this room visit" : "Saved in an earlier room visit";
    SDL_strlcpy(out, status, capacity);
}

static void WindowsStateRequest(int operation) {
    if (!s_windows_enabled) {
        WindowsStateStatus("Turn on Save states first");
        return;
    }
    if (s_windows_terminal) {
        WindowsStateStatus("Restart the game before using another save state");
        return;
    }
    if (s_windows_operation) {
        WindowsStateStatus("A save state operation is already pending");
        return;
    }
    unsigned blockers = CPE_StateHostReasonBits();
    if (blockers) {
        WindowsStateStatus(CPE_StateHostReasonText(blockers));
        return;
    }
    int slot = s_windows_slot;
    uint64_t scene = PeStateBoundary_SceneEpoch();
    if (!scene || !g_PlayerEntity) {
        WindowsStateStatus("Enter a playable room before using save states");
        return;
    }
    if (operation == 2 && (!s_windows_slots[slot].data || s_windows_slots[slot].scene != scene)) {
        WindowsStateStatus(s_windows_slots[slot].data ?
                           "Capture a state in this room visit first" : "This slot is empty");
        return;
    }
    unsigned char *buffer = malloc(PE_STATE_MAX_BYTES);
    if (!buffer) {
        WindowsStateStatus("There is not enough memory for this save state");
        return;
    }
    int result = operation == 1 ?
        PeCpuStateSession_RequestCapture(&s_windows_state, buffer, PE_STATE_MAX_BYTES) :
        PeCpuStateSession_RequestRestoreComponents(&s_windows_state, s_windows_slots[slot].data,
            s_windows_slots[slot].bytes, buffer, PE_STATE_MAX_BYTES);
    if (result) {
        free(buffer);
        WindowsStateStatus("Save state request refused; resume gameplay and try again");
        return;
    }
    s_windows_operation = operation;
    s_windows_buffer = buffer;
    s_windows_pending_slot = slot;
    s_windows_pending_scene = scene;
    WindowsStateStatus("Waiting for the end of a safe gameplay frame");
}

static void WindowsStateSaveFromMenu(void) {
    s_windows_request = 1;
    pe_mod_panel_close();
}

static void WindowsStateLoadFromMenu(void) {
    s_windows_request = 2;
    pe_mod_panel_close();
}

void CPE_StateUi_AfterModalClosed(void) {
    int operation = s_windows_request;
    s_windows_request = 0;
    if (operation) WindowsStateRequest(operation);
}

void CPE_StateUi_Poll(void) {
    if (!s_windows_operation || s_windows_state.pending) return;
    int operation = s_windows_operation;
    int slot = s_windows_pending_slot;
    s_windows_operation = 0;
    if (!s_windows_state.result) {
        char message[64];
        if (operation == 1) {
            free(s_windows_slots[slot].data);
            s_windows_slots[slot].data = s_windows_buffer;
            s_windows_slots[slot].bytes = s_windows_state.used;
            s_windows_slots[slot].scene = s_windows_pending_scene;
            s_windows_buffer = NULL;
        }
        snprintf(message, sizeof message, operation == 1 ? "State saved to slot %d" :
                 "Exact state loaded from slot %d", slot);
        WindowsStateStatus(message);
    } else if (s_windows_state.result == PE_STATE_ROLLBACK_FAILED) {
        s_windows_terminal = 1;
        WindowsStateStatus("State recovery failed. Restart before continuing");
    } else {
        PeStateFailure failure = PeState_LastFailure();
        if (s_windows_state.boundaryReason == PE_STATE_ROOM_OWNERS && failure.module) {
            char message[128];
            snprintf(message, sizeof message, "%s refused by %s", operation == 1 ? "Save" : "Load",
                     PeState_FailureOwnerText(failure.module));
            WindowsStateStatus(message);
        } else {
            WindowsStateStatus(PeCpuStateSession_RoomBoundaryText(s_windows_state.boundaryReason));
        }
    }
    free(s_windows_buffer);
    s_windows_buffer = NULL;
}

static void WindowsStateCleanup(void) {
    free(s_windows_buffer);
    for (int slot = 0; slot < STATE_SLOTS; ++slot) free(s_windows_slots[slot].data);
}

static void Host_StateUiRegister(void) {
    if (!host_options.enabled) return;
    /* The slot never leaves this process. Disc and room owners independently
     * validate live resources before applying a restore. */
    const PeStateIdentity identity = {.build = "windows-state-v1", .disc = "live-session"};
    PeCpuStateSession_Init(&s_windows_state, &identity);
    atexit(WindowsStateCleanup);
    pe_menu_top_page("Save states", "Experimental exact room states. F5 saves and F9 loads.", 41);
    pe_menu_begin("Save states");
    pe_menu_register_toggle(0, "Enabled", "Allows captures and restores during gameplay.", &s_windows_enabled, NULL);
    pe_menu_register_int(0, "Slot", "Slot used by F5, F9 and the rows below.", &s_windows_slot, 0, STATE_SLOTS - 1, 1);
    pe_menu_register_info(0, "This slot", "States live in memory for this game session.", WindowsStateSlotRow);
    pe_menu_register_action(0, "Save state", "Capture at the end of a safe gameplay frame.", WindowsStateSaveFromMenu);
    pe_menu_register_action(0, "Load state", "Restore within the same room visit and resource layout.", WindowsStateLoadFromMenu);
    pe_menu_register_info(0, "Last operation", "Shows the result of the last request.", WindowsStateStatusRow);
    pe_menu_begin(0);
}

static bool Host_StateChord(const SDL_Event *event) {
    if (s_overlayState.open || event->type != SDL_EVENT_KEY_DOWN) return false;
    SDL_Scancode key = event->key.scancode;
    if (!s_windows_enabled || (key != SDL_SCANCODE_F5 && key != SDL_SCANCODE_F9)) return false;
    if (!event->key.repeat) WindowsStateRequest(key == SDL_SCANCODE_F5 ? 1 : 2);
    return true;
}
