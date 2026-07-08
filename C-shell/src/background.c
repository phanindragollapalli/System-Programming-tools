#include "../include/background.h"
#include "../include/shell.h"

#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#ifndef WCONTINUED
#define WCONTINUED 0
#endif

#define MAX_BG_JOBS 1024

typedef struct
{
    int job_id;
    pid_t pid;
    char cmd_name[256];
    int active;    // 1 if active, 0 if completed/unused
    BgState state; // Running or Stopped
} BgJob;

static BgJob bg_jobs[MAX_BG_JOBS];
static int bg_next_job_id = 1;
static int bg_inited = 0;

static int find_index_by_job_id(int job_id)
{
    if (!bg_inited)
        return -1;
    for (int i = 0; i < MAX_BG_JOBS; i++)
    {
        if (bg_jobs[i].active && bg_jobs[i].job_id == job_id)
        {
            return i;
        }
    }
    return -1;
}

void bg_init(void)
{
    if (bg_inited)
    {
        return;
    }
    memset(bg_jobs, 0, sizeof(bg_jobs));
    bg_next_job_id = 1;
    bg_inited = 1;
}

static int find_free_slot(void)
{
    for (int i = 0; i < MAX_BG_JOBS; i++)
    {
        if (!bg_jobs[i].active)
        {
            return i;
        }
    }
    return -1;
}

static int do_register(pid_t pid, const char *cmd_name, BgState state)
{
    if (!bg_inited)
    {
        bg_init();
    }

    int idx = find_free_slot();
    if (idx < 0)
    {
        idx = MAX_BG_JOBS - 1;
    } // overwrite the last if full

    bg_jobs[idx].job_id = bg_next_job_id++;
    bg_jobs[idx].pid = pid;
    bg_jobs[idx].active = 1;
    bg_jobs[idx].state = state;
    if (cmd_name && *cmd_name)
    {
        snprintf(bg_jobs[idx].cmd_name, sizeof(bg_jobs[idx].cmd_name), "%s", cmd_name);
    }
    else
    {
        snprintf(bg_jobs[idx].cmd_name, sizeof(bg_jobs[idx].cmd_name), "%s", "(unknown)");
    }
    return bg_jobs[idx].job_id;
}

int bg_register(pid_t pid, const char *cmd_name)
{
    return do_register(pid, cmd_name, BG_STATE_RUNNING);
}

int bg_register_with_state(pid_t pid, const char *cmd_name, BgState state)
{
    return do_register(pid, cmd_name, state);
}

int bg_get_job_id_for_pid(pid_t pid)
{
    if (!bg_inited)
    {
        return -1;
    }
    for (int i = 0; i < MAX_BG_JOBS; i++)
    {
        if (bg_jobs[i].active && bg_jobs[i].pid == pid)
        {
            return bg_jobs[i].job_id;
        }
    }
    return -1;
}

int bg_get_most_recent_job(void)
{
    if (!bg_inited)
    {
        return -1;
    }
    int best_job = -1;
    int best_id = -1;
    for (int i = 0; i < MAX_BG_JOBS; i++)
    {
        if (!bg_jobs[i].active)
        {
            continue;
        }
        if (bg_jobs[i].job_id > best_id)
        {
            best_id = bg_jobs[i].job_id;
            best_job = bg_jobs[i].job_id;
        }
    }
    return best_job;
}

int bg_get_job_info(int job_id, BgProcInfo *out)
{
    int idx = find_index_by_job_id(job_id);
    if (idx < 0)
    {
        return 0;
    }
    if (out)
    {
        out->pid = bg_jobs[idx].pid;
        snprintf(out->cmd_name, sizeof(out->cmd_name), "%s", bg_jobs[idx].cmd_name);
        out->state = bg_jobs[idx].state;
    }
    return 1;
}

int bg_set_job_state(int job_id, BgState state)
{
    int idx = find_index_by_job_id(job_id);
    if (idx < 0)
    {
        return 0;
    }
    bg_jobs[idx].state = state;
    return 1;
}

void bg_mark_inactive(int job_id)
{
    int idx = find_index_by_job_id(job_id);
    if (idx < 0)
    {
        return;
    }
    bg_jobs[idx].active = 0;
}

void bg_kill_all(void)
{
    if (!bg_inited)
    {
        return;
    }
    for (int i = 0; i < MAX_BG_JOBS; i++)
    {
        if (!bg_jobs[i].active)
        {
            continue;
        }
        // Best-effort kill; ignore errors
        kill(bg_jobs[i].pid, SIGKILL);
        bg_jobs[i].active = 0;
    }
}

void bg_check_reap(void)
{
    if (!bg_inited)
    {
        return;
    }

    int status;
    for (int i = 0; i < MAX_BG_JOBS; i++)
    {
        if (!bg_jobs[i].active)
        {
            continue;
        }
        pid_t ret = waitpid(bg_jobs[i].pid, &status, WNOHANG | WUNTRACED | WCONTINUED);
        if (ret == 0)
        {
            // no change in state
            continue;
        }
        if (ret == -1)
        {
            // Check if process exists
            if (kill(bg_jobs[i].pid, 0) == -1 && errno == ESRCH)
            {
                // Process does not exist anymore; consider it finished abnormally
                printf("%s with pid %d exited abnormally\n", bg_jobs[i].cmd_name, bg_jobs[i].pid);
                bg_jobs[i].active = 0;
            }
            continue;
        }
        // state change
        if (WIFSTOPPED(status))
        {
            bg_jobs[i].state = BG_STATE_STOPPED;
            continue;
        }
        if (WIFCONTINUED(status))
        {
            bg_jobs[i].state = BG_STATE_RUNNING;
            continue;
        }
        if (WIFEXITED(status))
        {
            printf("%s with pid %d exited normally\n", bg_jobs[i].cmd_name, bg_jobs[i].pid);
            bg_jobs[i].active = 0;
            continue;
        }
        if (WIFSIGNALED(status))
        {
            printf("%s with pid %d exited abnormally\n", bg_jobs[i].cmd_name, bg_jobs[i].pid);
            bg_jobs[i].active = 0;
            continue;
        }
    }
}

void bg_refresh_states(void)
{
    if (!bg_inited)
    {
        return;
    }

    int status;
    for (int i = 0; i < MAX_BG_JOBS; i++)
    {
        if (!bg_jobs[i].active)
        {
            continue;
        }
        pid_t ret = waitpid(bg_jobs[i].pid, &status, WNOHANG | WUNTRACED | WCONTINUED);
        if (ret <= 0)
        {
            // also prune vanished processes
            if (kill(bg_jobs[i].pid, 0) == -1 && errno == ESRCH)
            {
                bg_jobs[i].active = 0;
            }
            continue;
        }
        if (WIFSTOPPED(status))
        {
            bg_jobs[i].state = BG_STATE_STOPPED;
        }
        else if (WIFCONTINUED(status))
        {
            bg_jobs[i].state = BG_STATE_RUNNING;
        }
        else if (WIFEXITED(status) || WIFSIGNALED(status))
        {
            bg_jobs[i].active = 0;
        }
    }
}

int bg_collect(BgProcInfo *out, int max)
{
    if (!bg_inited || !out || max <= 0)
    {
        return 0;
    }
    int count = 0;
    for (int i = 0; i < MAX_BG_JOBS && count < max; i++)
    {
        if (!bg_jobs[i].active)
        {
            continue;
        }
        out[count].pid = bg_jobs[i].pid;
        snprintf(out[count].cmd_name, sizeof(out[count].cmd_name), "%s", bg_jobs[i].cmd_name);
        out[count].state = bg_jobs[i].state;
        count++;
    }
    return count;
}
