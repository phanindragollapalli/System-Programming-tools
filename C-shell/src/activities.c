
#include "../include/activities.h"
#include "../include/background.h"
#include "../include/shell.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int cmp_by_name(const void *a, const void *b)
{
    const BgProcInfo *pa = (const BgProcInfo *)a;
    const BgProcInfo *pb = (const BgProcInfo *)b;
    return strcmp(pa->cmd_name, pb->cmd_name);
}

void activities_command(void)
{
    // Quietly refresh states and remove finished ones
    bg_refresh_states();

    // Collect
    BgProcInfo list[1024];
    int n = bg_collect(list, 1024);

    // Sort lexicographically by command_name
    qsort(list, n, sizeof(BgProcInfo), cmp_by_name);

    for (int i = 0; i < n; i++)
    {
        const char *state = (list[i].state == BG_STATE_STOPPED) ? "Stopped" : "Running";
        printf("[%d] : %s - %s\n", list[i].pid, list[i].cmd_name, state);
    }
}
