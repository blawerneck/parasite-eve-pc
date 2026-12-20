#ifndef PE_STATE_CHECKPOINT_OWNERS_H
#define PE_STATE_CHECKPOINT_OWNERS_H
#include "pe_state.h"
enum PeCheckpointBlocker {PE_CHECKPOINT_SUPPORTED_IDLE=0,PE_CHECKPOINT_NOT_AT_CPU_POINT=1,PE_CHECKPOINT_PM_ACTIVE=2,PE_CHECKPOINT_MOVIE_ACTIVE=3,PE_CHECKPOINT_NO_PLAYER=4};
int PeStateCheckpoint_Boundary(void);
#ifdef PE_WINDOWS_SAVE_STATES
#include "pe1/pm_types.h"
PmPrimarySlot *PeStateCheckpoint_Primary(void);
PmSecondarySlot *PeStateCheckpoint_Secondary(void);
#else
#define PeStateCheckpoint_Primary() (g_PmSlotTable)
#define PeStateCheckpoint_Secondary() (g_PmSlotTable2)
#endif
int PeState_RegisterGeometry(PeStateRegistry *);
int PeState_RegisterGameGlobals(PeStateRegistry *);
struct PeWorldState;
int PeState_RegisterCheckpointOwnersForGraph(PeStateRegistry*,struct PeWorldState*);
int PeState_RegisterCheckpointOwners(PeStateRegistry *);
#endif
