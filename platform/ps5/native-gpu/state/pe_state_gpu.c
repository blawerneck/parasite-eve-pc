#include "pe_state.h"
#include "pe1/dialogue_alpha.h"
#include "pe_state_boundary.h"
#include "psyz/state_gpu.h"
#include <string.h>
#define CONTROL_OFFSET (16u + PSYZ_STATE_NATIVE_VRAM_BYTES)
#define DUCK_OFFSET (CONTROL_OFFSET + PSYZ_STATE_GPU_CONTROL_BYTES)
#define DIALOGUE_OFFSET (DUCK_OFFSET + PSYZ_STATE_DUCK_BYTES)
#ifdef PE_PS5_GPU_NATIVE
#define GPU_BYTES (DIALOGUE_OFFSET + PE_DIALOGUE_STATE_BYTES)
#define GPU_SCHEMA 5
static const unsigned char gpu_header[16] = {'P','E','V','R','A','M','0','5',0,4,0,2,5,0,0,0};
#else
#define GPU_BYTES DIALOGUE_OFFSET
#define GPU_SCHEMA 6
static const unsigned char gpu_header[16] = {'P','E','V','R','A','M','0','6',0,4,0,2,6,0,0,0};
#endif

static int validate(void *ctx, const unsigned char *in, size_t bytes) {
    (void)ctx;
    if (!in || bytes != GPU_BYTES || memcmp(in, gpu_header, sizeof gpu_header) ||
        !Psyz_StateGpuControlValidate(in + CONTROL_OFFSET, PSYZ_STATE_GPU_CONTROL_BYTES) ||
        !Psyz_StateDuckValidate(in + DUCK_OFFSET, PSYZ_STATE_DUCK_BYTES)) return 0;
#ifdef PE_PS5_GPU_NATIVE
    return PeDialogue_StateValidate(in + DIALOGUE_OFFSET, PE_DIALOGUE_STATE_BYTES);
#else
    return 1;
#endif
}

static int capture(void *ctx, unsigned char *out, size_t cap, size_t *used) {
    (void)ctx;
    if (used) *used = 0;
    if (!used || !out || cap < GPU_BYTES || !PeStateBoundary_AtCpuPoint() ||
        !Psyz_StateGpuBegin()) return 0;
    memcpy(out, gpu_header, sizeof gpu_header);
    int ok = Psyz_StateGpuControlCapture(out + CONTROL_OFFSET, PSYZ_STATE_GPU_CONTROL_BYTES) &&
             Psyz_StateGpuCapture(out + 16, PSYZ_STATE_NATIVE_VRAM_BYTES) &&
             Psyz_StateDuckCapture(out + DUCK_OFFSET, PSYZ_STATE_DUCK_BYTES,
                                  out + 16, PSYZ_STATE_NATIVE_VRAM_BYTES);
#ifdef PE_PS5_GPU_NATIVE
    ok = ok && PeDialogue_StateCapture(out + DIALOGUE_OFFSET, PE_DIALOGUE_STATE_BYTES);
#endif
    Psyz_StateGpuEnd();
    if (ok) *used = GPU_BYTES;
    return ok;
}

static int restore(void *ctx, const unsigned char *in, size_t bytes) {
    if (!validate(ctx, in, bytes) || !PeStateBoundary_AtCpuPoint() ||
        !Psyz_StateGpuBegin()) return 0;
    int ok = Psyz_StateGpuRestore(in + 16, PSYZ_STATE_NATIVE_VRAM_BYTES) &&
             Psyz_StateGpuControlRestore(in + CONTROL_OFFSET, PSYZ_STATE_GPU_CONTROL_BYTES) &&
             Psyz_StateDuckRestore(in + DUCK_OFFSET, PSYZ_STATE_DUCK_BYTES,
                                  in + 16, PSYZ_STATE_NATIVE_VRAM_BYTES);
#ifdef PE_PS5_GPU_NATIVE
    ok = ok && PeDialogue_StateRestore(in + DIALOGUE_OFFSET, PE_DIALOGUE_STATE_BYTES);
#endif
    Psyz_StateGpuEnd();
    return ok;
}

int PeState_RegisterNativeVram(PeStateRegistry *registry) {
    PeStateModule module = {PE_STATE_GPU, GPU_SCHEMA, GPU_BYTES, capture, 0, validate, restore, 0};
    return PeState_Register(registry, module);
}
