#include "awl_spawn.h"
#include "awl_config.h"
#include "awl_lockscreen.h"
#include "awl_log.h"
#include "awl_process.h"
#include "awl_xwayland.h"
#include "awl_trayapp_env.h"
#include <fcntl.h>

/** vfork(2) and execvpe(3) are glibc/BSD extensions not declared under the
 * strict -D_POSIX_C_SOURCE=200809L this file is built with, though they're
 * present in libc regardless; declare them ourselves rather than widen the
 * feature test macros for the whole translation unit. vfork() is used
 * instead of fork() when spawning children after awl's background threads
 * (plugin monitors, GPU driver threads) are running, since fork() alone
 * risks inheriting a lock one of those threads held at the moment of the
 * fork -- see :c:func:`spawn_pid`. */
extern pid_t vfork( void );
extern int execvpe( const char *file, char *const argv[], char *const envp[] );

/** how long awl waits on exit for its children */
#define CHILD_STOP_MS 3000

static void autostart( awl_process_t *proc, const char *const *argv );
static void unblock_signals( void );


int handle_sigchld( int signo, void *data ) {
    awl_server_t *srv = data;
    siginfo_t in;
    (void)signo;
    /* wlroots reaps the Xwayland fork itself and gives up on Xwayland if
     * that fails, so look first (WNOWAIT) and leave that one alone */
    while (!waitid(P_ALL, 0, &in, WEXITED | WNOHANG | WNOWAIT) && in.si_pid) {
#ifdef XWAYLAND
        if (srv->xwayland && srv->xwayland->server && in.si_pid == srv->xwayland->server->pid)
            break;
#endif
        waitpid(in.si_pid, NULL, 0);
        locker_exited(srv, in.si_pid);
    }
    return 0;
}

pid_t spawn_pid( awl_process_t *proc, const Arg *arg ) {
    char **argv = (char **)arg->v, **envp = NULL;
    const awl_tray_app_env_t *tray = NULL;
    /* TRAY_ICONS first: the rest, with awl_tray_app_env()'s variables (the
     * child can't set them itself, it shares our memory until it execs) */
    if (argv[0] && !strcmp(argv[0], TRAY_ICONS)) {
        if (!*++argv)
            return -1;
        if ((tray = awl_tray_app_env(proc)) && !(envp = env_with(tray->env))) {
            awl_err_printf("%s: out of memory, starting it in the desktop's icon theme\n", argv[0]);
            tray = NULL;
        }
    }
    /* on execvp failure, must call _exit() not exit()/die(): vfork()'s child
     * shares stdio buffers with the parent until it exits or execs. */
    pid_t pid = vfork();
    if (pid < 0) {
        awl_err_printf("vfork failed: %s\n", strerror(errno));
    } else if (pid == 0) {
        unblock_signals();
        close(STDIN_FILENO);
        dup2(STDERR_FILENO, STDOUT_FILENO);
        setsid();
        /* its own fd table: this doesn't touch ours */
        for (int i = 0; tray && i < (int)LENGTH(tray->fds); i++)
            if (tray->fds[i] >= 0)
                fcntl(tray->fds[i], F_SETFD, 0);
        if (envp)
            execvpe(argv[0], argv, envp);
        else
            execvp(argv[0], argv);
        awl_err_printf("execvp %s failed: %s\n", argv[0], strerror(errno));
        _exit(1);
    }
    free(envp);
    return pid < 0 ? -1 : pid;
}

/** not added to awl_host's IPC, because arg is read as argv */
void spawn( awl_server_t *srv, const Arg *arg ) { spawn_pid(srv->proc, arg); }

/** spawns argv and remembers it, so it is stopped when awl exits; refuses to
 * start it at all if there is no room left to remember it */
void autostart( awl_process_t *proc, const char *const *argv ) {
    pid_t pid;
    if (proc->spawn.n_autostarted >= (int)LENGTH(proc->spawn.autostarted)) {
        awl_wrn_printf("autostart: more than %d programs, not starting %s\n",
                (int)LENGTH(proc->spawn.autostarted),
                argv[0] && !strcmp(argv[0], TRAY_ICONS) && argv[1] ? argv[1] : argv[0]);
        return;
    }
    /* a failed spawn returns -1; never let that reach kill()/waitpid() */
    if ((pid = spawn_pid(proc, &(const Arg){.v=argv})) > 0)
        proc->spawn.autostarted[proc->spawn.n_autostarted++] = pid;
}

void stop_children( awl_process_t *proc ) {
    pid_t pids[LENGTH(proc->spawn.autostarted) + 1];
    struct timespec tick = {0, 20 * 1000 * 1000};
    int n = 0;

    if (proc->spawn.startup > 0)
        pids[n++] = proc->spawn.startup;
    for (int i = 0; i < proc->spawn.n_autostarted; i++)
        if (proc->spawn.autostarted[i] > 0)
            pids[n++] = proc->spawn.autostarted[i];
    proc->spawn.startup = -1;
    proc->spawn.n_autostarted = 0;

    for (int i = 0; i < n; i++)
        kill(-pids[i], SIGTERM);
    for (int waited = 0;; waited += 20) {
        int left = 0;
        for (int i = 0; i < n; i++) {
            if (!pids[i])
                continue;
            /* ECHILD: handle_sigchld() already reaped it */
            pid_t r = waitpid(pids[i], NULL, WNOHANG);
            if (r == pids[i] || (r < 0 && errno == ECHILD))
                pids[i] = 0;
            else
                left++;
        }
        if (!left || waited >= CHILD_STOP_MS)
            break;
        nanosleep(&tick, NULL);
    }
    for (int i = 0; i < n; i++) {
        if (!pids[i])
            continue;
        awl_wrn_printf("pid %d still running %d ms after SIGTERM, sending SIGKILL\n",
                (int)pids[i], CHILD_STOP_MS);
        kill(-pids[i], SIGKILL);
        waitpid(pids[i], NULL, 0);
    }
}

/** For a (v)forked child before exec, which would keep setup()'s signal mask
 * and ignored SIGPIPE. Both are the child's own even after ``vfork()``. */
void unblock_signals( void ) {
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, NULL);
    signal(SIGPIPE, SIG_DFL);
}

void spawn_startup( awl_process_t *proc, const char *cmd ) {
    /* Uses vfork(), not fork(): by this point setup() has already started the
     * plugin/GPU driver threads, so a plain fork() risks inheriting a lock
     * (e.g. malloc's arena lock) held by one of those threads at the moment
     * of the fork -- see vfork() above. */
    if (!cmd)
        return;
    if ((proc->spawn.startup = vfork()) < 0)
        die("startup: vfork:");
    if (proc->spawn.startup == 0) {
        unblock_signals();
        close(STDIN_FILENO);
        setsid();
        execl("/bin/sh", "/bin/sh", "-c", cmd, NULL);
        awl_err_printf("startup: execl failed: %s\n", strerror(errno));
        _exit(1);
    }
}

void autostart_all( awl_server_t *srv ) {
    for (size_t i = 0; i < srv->cfg->autostart.n; ++i) {
        if (!srv->cfg->autostart.v[i][0]) continue; /* { NULL }: an empty entry */
        autostart(srv->proc, srv->cfg->autostart.v[i]);
    }
}
