#include "pe_state.h"
#include <stdio.h>

typedef struct { unsigned char value; int fail_restore; } TestOwner;

static int begin(void *context, uint64_t *epoch) {
    int *locked = context;
    if (*locked) return 0;
    *locked = 1;
    *epoch = 1;
    return 1;
}

static int unchanged(void *context, uint64_t epoch) {
    return *(int *)context && epoch == 1;
}

static void end(void *context) {
    *(int *)context = 0;
}

static int capture(void *context, unsigned char *out, size_t capacity, size_t *used) {
    if (capacity < 1) return 0;
    *out = ((TestOwner *)context)->value;
    *used = 1;
    return 1;
}

static int validate(void *context, const unsigned char *in, size_t bytes) {
    (void)context;
    return in && bytes == 1;
}

static int restore(void *context, const unsigned char *in, size_t bytes) {
    TestOwner *owner = context;
    if (!validate(context, in, bytes)) return 0;
    owner->value = *in;
    if (owner->fail_restore) {
        owner->fail_restore = 0;
        return 0; /* Simulate a failure after changing live state. */
    }
    return 1;
}

int main(void) {
    TestOwner player = {7, 0}, room = {9, 0};
    PeStateRegistry registry = {0};
    PeStateIdentity identity = {.build = "windows-state-v1", .disc = "live-session"};
    int locked = 0;
    PeStateBarrier barrier = {&locked, begin, unchanged, end};
    unsigned char slot[256], rollback[16];
    size_t bytes = 0;
    if (PeState_Register(&registry, (PeStateModule){PE_STATE_ACTORS, 1, 1, capture, &player, validate, restore, 0}) ||
        PeState_Register(&registry, (PeStateModule){PE_STATE_SCENE, 1, 1, capture, &room, validate, restore, 0}) ||
        PeState_CapturePartial(&registry, &barrier, &identity, slot, sizeof slot, &bytes) || !bytes || locked) {
        fputs("Capture failed\n", stderr);
        return 1;
    }

    player.value = 21;
    room.value = 57;
    slot[bytes - 1] ^= 1;
    int result = PeState_RestoreComponents(&registry, &barrier, &identity, slot, bytes, rollback, sizeof rollback);
    if (result != PE_STATE_CHECKSUM || player.value != 21 || room.value != 57 || locked) {
        fputs("Corrupt state did not leave the live state intact\n", stderr);
        return 1;
    }
    slot[bytes - 1] ^= 1;

    room.fail_restore = 1;
    result = PeState_RestoreComponents(&registry, &barrier, &identity, slot, bytes, rollback, sizeof rollback);
    if (!result || result == PE_STATE_ROLLBACK_FAILED || player.value != 21 || room.value != 57 || locked) {
        fputs("Failed restore did not roll back both live components\n", stderr);
        return 1;
    }

    result = PeState_RestoreComponents(&registry, &barrier, &identity, slot, bytes, rollback, sizeof rollback);
    if (result || player.value != 7 || room.value != 9 || locked) {
        fputs("Exact restore did not restore both saved values\n", stderr);
        return 1;
    }
    puts("Capture, exact restore, corruption rejection and rollback passed");
    return 0;
}
