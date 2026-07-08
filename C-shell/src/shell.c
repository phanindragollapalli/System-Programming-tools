
#include "../include/shell.h"

char g_homedir[PATH_MAX];
char g_prev_dir[PATH_MAX];
static char g_username[128];
static char g_hostname[128];

// Simple foreground job tracking for signal handling (E3)
static volatile sig_atomic_t g_has_fg = 0;
static volatile pid_t g_fg_pgid = 0;
static char g_fg_cmd[256];

// Track shell's own process group and whether we're on a TTY
static pid_t g_shell_pgid = 0;
static int g_is_tty = 0;

static void give_tty_to(pid_t pgid)
{
    if (g_is_tty && pgid > 0)
    {
        tcsetpgrp(STDIN_FILENO, pgid);
    }
}

static void take_tty_back(void)
{
    if (g_is_tty && g_shell_pgid > 0)
    {
        tcsetpgrp(STDIN_FILENO, g_shell_pgid);
    }
}

static void print_prompt_now(void)
{
    char cwd[PATH_MAX];
    if (getcwd(cwd, sizeof(cwd)) == NULL)
    {
        strcpy(cwd, "unknown");
    }

    char display_path[PATH_MAX];
    if (strncmp(cwd, g_homedir, strlen(g_homedir)) == 0)
    {
        snprintf(display_path, sizeof(display_path), "~%s", cwd + strlen(g_homedir));
        if (strcmp(display_path, "~") == 0)
        {
            strcpy(display_path, "~");
        }
    }
    else
    {
        strcpy(display_path, cwd);
    }
    printf("<%s@%s:%s> ", g_username, g_hostname, display_path);
    fflush(stdout);
}

static void on_sigint(int signo)
{
    (void)signo;
    if (g_has_fg && g_fg_pgid > 0)
    {
        // Send SIGINT to the entire foreground process group
        killpg(g_fg_pgid, SIGINT);
    }
}

static void on_sigtstp(int signo)
{
    (void)signo;
    if (g_has_fg && g_fg_pgid > 0)
    {
        // Send SIGTSTP to the entire foreground process group
        killpg(g_fg_pgid, SIGTSTP);
    }
}

static int recompute_argc(char **argv)
{
    int count = 0;
    while (argv && argv[count])
    {
        count++;
    }
    return count;
}

void execute_external_command(char **argv)
{
    // Redirections will be applied in the child using dup2

    int argc = recompute_argc(argv);
    if (argc == 0 || argv[0] == NULL || strlen(argv[0]) == 0)
    {
        return;
    }

    pid_t pid = fork();
    if (pid < 0)
    {
        perror("fork failed");
        return;
    }
    else if (pid == 0)
    {
        // Child: put itself in a new process group so we can deliver signals to the whole job
        setpgid(0, 0);
        // Restore default handlers for job to react to signals
        signal(SIGINT, SIG_DFL);
        signal(SIGTSTP, SIG_DFL);

        if (apply_input_redirection(argv) == -2)
        {
            exit(1);
        }
        if (apply_output_redirection(argv) == -2)
        {
            exit(1);
        }
        execvp(argv[0], argv);
        fprintf(stderr, "Command not found!\n");
        exit(1);
    }
    else
    {
        // Parent

        // Ensure child has its own pgrp (safeguard) and give it the terminal
        setpgid(pid, pid);

        // Track foreground job for signal delivery (E3)
        g_fg_pgid = pid;
        g_has_fg = 1;
        if (argv[0])
        {
            strncpy(g_fg_cmd, argv[0], sizeof(g_fg_cmd) - 1);
            g_fg_cmd[sizeof(g_fg_cmd) - 1] = '\0';
        }

        give_tty_to(pid);

        int status;
        for (;;)
        {
            pid_t w = waitpid(pid, &status, WUNTRACED);
            if (w == -1)
            {
                if (errno == EINTR)
                    continue;
                break;
            }
            if (WIFSTOPPED(status))
            {
                // Take TTY back before printing
                take_tty_back();
                // Move to background list as Stopped and notify
                int jobno = bg_register_with_state(pid, argv[0], BG_STATE_STOPPED);
                printf("[%d] Stopped %s\n", jobno, argv[0]);
                fflush(stdout);
                // Immediately show a prompt (for tests expecting prompt on suspend)
                print_prompt_now();
                break;
            }
            if (WIFEXITED(status) || WIFSIGNALED(status))
            {
                break;
            }
        }
        take_tty_back();
        g_has_fg = 0;
        g_fg_pgid = 0;
        g_fg_cmd[0] = '\0';
    }
}

int handle_builtin(int argc, char **argv, char *cwd, char *homedir, char *prev_dir)
{
    if (argc == 0)
        return 1;

    // First determine if this is a builtin
    if (strcmp(argv[0], "hop") == 0 || strcmp(argv[0], "reveal") == 0 || strcmp(argv[0], "log") == 0 || strcmp(argv[0], "activities") == 0 || strcmp(argv[0], "ping") == 0 || strcmp(argv[0], "bg") == 0 || strcmp(argv[0], "fg") == 0)
    {
        int saved_stdout = -1, saved_stdin = -1;
        // Save originals first so we can restore after running builtin
        saved_stdin = dup(STDIN_FILENO);
        saved_stdout = dup(STDOUT_FILENO);
        if (saved_stdin == -1 || saved_stdout == -1)
        {
            if (saved_stdin != -1)
            {
                close(saved_stdin);
            }
            if (saved_stdout != -1)
            {
                close(saved_stdout);
            }
            return 1;
        }
        // Apply redirections in the current process
        int r = apply_input_redirection(argv);
        if (r == -2)
        {
            // restore and bail
            dup2(saved_stdin, STDIN_FILENO);
            dup2(saved_stdout, STDOUT_FILENO);
            close(saved_stdin);
            close(saved_stdout);
            return 1;
        }
        r = apply_output_redirection(argv);
        if (r == -2)
        {
            dup2(saved_stdin, STDIN_FILENO);
            dup2(saved_stdout, STDOUT_FILENO);
            close(saved_stdin);
            close(saved_stdout);
            return 1;
        }

        argc = recompute_argc(argv);

        if (strcmp(argv[0], "hop") == 0)
        {
            hop(argc, argv, homedir);
        }
        else if (strcmp(argv[0], "reveal") == 0)
        {
            reveal_command(argc, argv, cwd, homedir);
        }
        else if (strcmp(argv[0], "log") == 0)
        {
            if (argc == 1)
            {
                history_print();
            }
            else if (argc == 2 && strcmp(argv[1], "purge") == 0)
            {
                history_purge();
            }
            else if (argc == 3 && strcmp(argv[1], "execute") == 0)
            {
                history_execute_index(atoi(argv[2]));
            }
            else
            {
                printf("log: Invalid Syntax!\n");
            }
        }
        else if (strcmp(argv[0], "activities") == 0)
        {
            activities_command();
        }
        else if (strcmp(argv[0], "ping") == 0)
        {
            ping_command(argc, argv);
        }
        else if (strcmp(argv[0], "bg") == 0)
        {
            // bg [job_number]
            int job_id = -1;
            if (argc >= 2)
            {
                job_id = atoi(argv[1]);
            }
            else
            {
                job_id = bg_get_most_recent_job();
            }
            BgProcInfo info;
            if (job_id < 1 || !bg_get_job_info(job_id, &info))
            {
                printf("No such job\n");
            }
            else
            {
                if (info.state == BG_STATE_RUNNING)
                {
                    printf("Job already running\n");
                }
                else
                {
                    // Resume stopped job
                    kill(info.pid, SIGCONT);
                    bg_set_job_state(job_id, BG_STATE_RUNNING);
                    printf("[%d] %s &\n", job_id, info.cmd_name);
                }
            }
        }
        else if (strcmp(argv[0], "fg") == 0)
        {
            // fg [job_number]
            int job_id = -1;
            if (argc >= 2)
            {
                job_id = atoi(argv[1]);
            }
            else
            {
                job_id = bg_get_most_recent_job();
            }
            BgProcInfo info;
            if (job_id < 1 || !bg_get_job_info(job_id, &info))
            {
                printf("No such job\n");
            }
            else
            {
                // Print the command being foregrounded
                printf("%s\n", info.cmd_name);
                fflush(stdout);
                // If stopped, resume
                if (info.state == BG_STATE_STOPPED)
                {
                    kill(info.pid, SIGCONT);
                    bg_set_job_state(job_id, BG_STATE_RUNNING);
                }
                // Track as foreground for signal handling
                g_fg_pgid = info.pid;
                g_has_fg = 1;
                strncpy(g_fg_cmd, info.cmd_name, sizeof(g_fg_cmd) - 1);
                g_fg_cmd[sizeof(g_fg_cmd) - 1] = '\0';

                give_tty_to(info.pid);

                // Wait for it like a normal foreground job
                int status;
                for (;;)
                {
                    pid_t w = waitpid(info.pid, &status, WUNTRACED);
                    if (w == -1)
                    {
                        if (errno == EINTR)
                        {
                            continue;
                        }
                        break;
                    }
                    if (WIFSTOPPED(status))
                    {
                        // Take TTY back before printing
                        take_tty_back();
                        bg_set_job_state(job_id, BG_STATE_STOPPED);
                        printf("[%d] Stopped %s\n", job_id, info.cmd_name);
                        fflush(stdout);
                        // Immediately show a prompt (for tests expecting prompt on suspend)
                        print_prompt_now();
                        break;
                    }
                    if (WIFEXITED(status) || WIFSIGNALED(status))
                    {
                        // Remove from background list
                        bg_mark_inactive(job_id);
                        break;
                    }
                }
                take_tty_back();
                g_has_fg = 0;
                g_fg_pgid = 0;
                g_fg_cmd[0] = '\0';
            }
        }

        if (saved_stdout != -1)
        {
            dup2(saved_stdout, STDOUT_FILENO);
            close(saved_stdout);
        }
        if (saved_stdin != -1)
        {
            dup2(saved_stdin, STDIN_FILENO);
            close(saved_stdin);
        }
        return 1;
    }
    else
    {
        return 0;
    }
}

static char **tokenize_input(const char *input, int *argc_out, char **out_buf)
{
    if (!input)
    {
        if (argc_out)
        {
            *argc_out = 0;
        }
        if (out_buf)
        {
            *out_buf = NULL;
        }
        return NULL;
    }

    size_t inlen = strlen(input);
    size_t cap = inlen * 3 + 16;
    char *processed = malloc(cap);
    if (!processed)
    {
        return NULL;
    }
    size_t j = 0;

    for (size_t i = 0; i < inlen && j + 8 < cap; i++)
    {
        if (input[i] == '>' && i + 1 < inlen && input[i + 1] == '>')
        {
            processed[j++] = ' ';
            processed[j++] = '>';
            processed[j++] = '>';
            processed[j++] = ' ';
            i++;
        }
        else if (input[i] == '>' || input[i] == '<')
        {
            processed[j++] = ' ';
            processed[j++] = input[i];
            processed[j++] = ' ';
        }
        else
        {
            processed[j++] = input[i];
        }
    }
    processed[j] = '\0';

    char *buf = strdup(processed);
    free(processed);
    if (!buf)
    {
        return NULL;
    }

    size_t capacity = 16;
    char **argv = malloc(capacity * sizeof(char *));
    if (!argv)
    {
        free(buf);
        return NULL;
    }

    int argc = 0;
    char *saveptr = NULL;
    char *tok = strtok_r(buf, " \t", &saveptr);
    while (tok)
    {
        if ((size_t)argc >= capacity - 1)
        {
            capacity *= 2;
            char **tmp = realloc(argv, capacity * sizeof(char *));
            if (!tmp)
            {
                free(argv);
                free(buf);
                return NULL;
            }
            argv = tmp;
        }
        argv[argc++] = tok;
        tok = strtok_r(NULL, " \t", &saveptr);
    }
    argv[argc] = NULL;

    if (argc_out)
    {
        *argc_out = argc;
    }
    if (out_buf)
    {
        *out_buf = buf;
    }
    return argv;
}

static void launch_background(const char *cmd_line);

static void run_simple_command(const char *cmd)
{
    if (!cmd || *cmd == '\0')
        return;

    // If it contains a pipe, delegate to pipeline executor (it handles redirections inside each).
    if (strchr(cmd, '|'))
    {
        // execute_pipeline expects a mutable string
        char tmp[1024];
        strncpy(tmp, cmd, sizeof(tmp));
        tmp[sizeof(tmp) - 1] = '\0';
        execute_pipeline(tmp);
        return;
    }

    // Otherwise, tokenize and run builtin/external with redirections
    char *buf = NULL;
    int argc = 0;
    char **argv = tokenize_input(cmd, &argc, &buf);
    if (!argv || argc == 0)
    {
        if (argv)
        {
            free(argv);
        }
        if (buf)
        {
            free(buf);
        }
        return;
    }

    char cwd[PATH_MAX];
    if (!getcwd(cwd, sizeof(cwd)))
    {
        strcpy(cwd, "unknown");
    }

    if (handle_builtin(argc, argv, cwd, g_homedir, g_prev_dir))
    {
        free(argv);
        free(buf);
        return;
    }
    execute_external_command(argv);
    free(argv);
    free(buf);
}

static void execute_with_ops(const char *line)
{
    if (!line)
    {
        return;
    }

    // Split by '&' and ';' at top level (no fancy quoting handling)
    const char *p = line;
    char segment[1024];
    size_t seglen = 0;

    // We'll process as: command + op_after (either '&' or ';' or none)
    // For simplicity, process on the fly.
    while (*p)
    {
        if (*p == '&' || *p == ';')
        {
            // finalize current segment
            segment[seglen] = '\0';
            // trim whitespace
            size_t start = 0;
            while (segment[start] == ' ' || segment[start] == '\t')
            {
                start++;
            }
            size_t end = strlen(segment);
            while (end > start && (segment[end - 1] == ' ' || segment[end - 1] == '\t'))
            {
                end--;
            }
            segment[end] = '\0';

            if (end > start)
            {
                const char *cmd = segment + start;
                if (*p == '&')
                {
                    launch_background(cmd);
                }
                else
                {
                    run_simple_command(cmd);
                }
            }
            // reset segment
            seglen = 0;
            p++; // skip operator
            continue;
        }
        // append char
        if (seglen + 1 < sizeof(segment))
            segment[seglen++] = *p;
        p++;
    }
    // process trailing segment (no operator after)
    segment[seglen] = '\0';
    // trim
    size_t start = 0;
    while (segment[start] == ' ' || segment[start] == '\t')
        start++;
    size_t end = strlen(segment);
    while (end > start && (segment[end - 1] == ' ' || segment[end - 1] == '\t'))
        end--;
    segment[end] = '\0';
    if (end > start)
    {
        const char *cmd = segment + start;
        run_simple_command(cmd);
    }
}

void execute_shell_command(const char *cmd)
{
    if (!cmd)
        return;

    char small_copy[1024];
    strncpy(small_copy, cmd, sizeof(small_copy));
    small_copy[sizeof(small_copy) - 1] = '\0';

    // Validate syntax for entire shell_cmd (supports &, ;, |)
    ParseResult parse_result = parse_input(small_copy);
    if (!parse_result.is_valid)
    {
        printf("Invalid Syntax!\n");
        free_parse_result(&parse_result);
        return;
    }
    free_parse_result(&parse_result);

    execute_with_ops(small_copy);
}

static void launch_background(const char *cmd_line)
{
    char temp[1024];
    strncpy(temp, cmd_line, sizeof(temp));
    temp[sizeof(temp) - 1] = '\0';
    char *tokbuf = NULL;
    int targc = 0;
    char **targv = tokenize_input(temp, &targc, &tokbuf);
    const char *cmd_name = (targv && targc > 0) ? targv[0] : "(unknown)";

    pid_t pid = fork();
    if (pid < 0)
    {
        perror("fork");
        if (targv)
            free(targv);
        if (tokbuf)
            free(tokbuf);
        return;
    }
    if (pid == 0)
    {
        // Detach from terminal/session and ignore SIGHUP so the job survives parent exit
        setsid();
        signal(SIGHUP, SIG_IGN);

        // Determine command name for completion message
        char first_tok[256];
        size_t k = 0;
        for (size_t i = 0; cmd_line[i] && k + 1 < sizeof(first_tok); i++)
        {
            if (cmd_line[i] == ' ' || cmd_line[i] == '\t' || cmd_line[i] == '\n')
                break;
            first_tok[k++] = cmd_line[i];
        }
        first_tok[k] = '\0';
        if (first_tok[0] == '\0')
            snprintf(first_tok, sizeof(first_tok), "%s", "(unknown)");

        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0)
        {
            dup2(devnull, STDIN_FILENO);
            close(devnull);
        }
        execute_shell_command(cmd_line);
        _exit(0);
    }
    int jobno = bg_register(pid, cmd_name);
    printf("[%d] %d\n", jobno, pid);
    if (targv)
        free(targv);
    if (tokbuf)
        free(tokbuf);
}

int main()
{
    // Install signal handlers for Ctrl-C and Ctrl-Z (simple version)
    signal(SIGINT, on_sigint);
    signal(SIGTSTP, on_sigtstp);

    // Set TTY and shell pgid info
    g_is_tty = isatty(STDIN_FILENO);
    // Make shell its own process group leader for job control
    setpgid(0, 0);
    g_shell_pgid = getpgrp();
    if (g_is_tty)
    {
        // Ensure shell owns the terminal initially
        tcsetpgrp(STDIN_FILENO, g_shell_pgid);
        // Avoid being stopped by terminal job control signals during tcsetpgrp
        signal(SIGTTOU, SIG_IGN);
        signal(SIGTTIN, SIG_IGN);
    }
    // username
    char *username = getlogin();
    if (username == NULL)
    {
        struct passwd *pw = getpwuid(getuid());
        if (pw)
            username = pw->pw_name;
        else
            username = "unknown";
    }
    // Store globals for prompt printing from anywhere
    snprintf(g_username, sizeof(g_username), "%s", username);

    // hostname
    char hostname[101];
    struct utsname sysinfo;
    if (uname(&sysinfo) == -1)
    {
        if (gethostname(hostname, sizeof(hostname)) == -1)
            strcpy(hostname, "unknown");
    }
    else
    {
        strncpy(hostname, sysinfo.nodename, sizeof(hostname));
        hostname[sizeof(hostname) - 1] = '\0';
    }
    snprintf(g_hostname, sizeof(g_hostname), "%s", hostname);

    // home directory (as per your existing behavior)
    if (getcwd(g_homedir, sizeof(g_homedir)) == NULL)
        strcpy(g_homedir, "unknown");

    // prev dir
    g_prev_dir[0] = '\0';

    // init history and background manager
    history_init(g_homedir);
    bg_init();

    while (1)
    {
        // Proactively print job completion notifications before showing prompt
        bg_check_reap();

        char cwd[PATH_MAX];
        if (getcwd(cwd, sizeof(cwd)) == NULL)
            strcpy(cwd, "unknown");

        char display_path[PATH_MAX];
        if (strncmp(cwd, g_homedir, strlen(g_homedir)) == 0)
        {
            snprintf(display_path, sizeof(display_path), "~%s", cwd + strlen(g_homedir));
            if (strcmp(display_path, "~") == 0)
                strcpy(display_path, "~");
        }
        else
        {
            strcpy(display_path, cwd);
        }
        printf("<%s@%s:%s> ", username, hostname, display_path);
        fflush(stdout);

        char input[1024];
        if (fgets(input, sizeof(input), stdin) == NULL)
        {
            // Ctrl-D (EOF) handling per E3: kill all child processes, print logout, and exit 0
            // Kill foreground process group if one exists
            if (g_has_fg && g_fg_pgid > 0)
            {
                killpg(g_fg_pgid, SIGKILL);
            }
            bg_kill_all();
            printf("logout\n");
            fflush(stdout);
            break;
        }
        input[strcspn(input, "\n")] = '\0';

        if (input[0] == '\0')
            continue;

        // Check for completed background jobs before parsing this input
        bg_check_reap();

        // Validate syntax for the full line
        ParseResult parse_result = parse_input(input);
        if (!parse_result.is_valid)
        {
            printf("Invalid Syntax!\n");
            free_parse_result(&parse_result);
            continue;
        }
        free_parse_result(&parse_result);

        // Execute supporting &, ;, | and redirections/builtins
        execute_shell_command(input);

        // Add to history AFTER successful execution so that intra-line 'log execute' sees prior commands
        history_add(input);
        continue;
    }

    return 0;
}
