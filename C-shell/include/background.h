#ifndef BACKGROUND_H
#define BACKGROUND_H

#include <sys/types.h>
#include "shell.h"

// Background job state
typedef enum {
    BG_STATE_RUNNING = 1,
    BG_STATE_STOPPED = 2
} BgState;

// Snapshot of a background process
typedef struct {
    pid_t pid;
    char cmd_name[256];
    BgState state; // Running or Stopped
} BgProcInfo;

// Initialize background job system
void bg_init(void);

// Register a background job. Returns the assigned job number.
int bg_register(pid_t pid, const char *cmd_name);

// Register a background job with explicit initial state. Returns job number.
int bg_register_with_state(pid_t pid, const char *cmd_name, BgState state);

// Lookup job id for a given pid. Returns -1 if not found.
int bg_get_job_id_for_pid(pid_t pid);

// Get most recently created active job id, or -1 if none.
int bg_get_most_recent_job(void);

// Fetch active job info by job id. Returns 1 on success, 0 if not found.
int bg_get_job_info(int job_id, BgProcInfo *out);

// Update job state by job id. Returns 1 on success, 0 if not found.
int bg_set_job_state(int job_id, BgState state);

// Mark a job inactive (remove) by job id.
void bg_mark_inactive(int job_id);

// Kill all active background jobs with SIGKILL and clear them.
void bg_kill_all(void);

// Reap completed background jobs, update states, and print completion messages.
void bg_check_reap(void);

// Update states quietly (no prints) and remove finished ones.
void bg_refresh_states(void);

// Collect current active background processes into out array. Returns count.
int bg_collect(BgProcInfo *out, int max);

#endif
