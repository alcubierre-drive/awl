#include "pprofile.h"
#include "../awl_host.h"
#include <stdatomic.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <linux/netlink.h>

#ifndef PPROFILE_FILE
#define PPROFILE_FILE "/sys/firmware/acpi/platform_profile"
#endif

/* the kernel's names (platform_profile_choices) and an icon for each */
static const char* const names[] = { "low-power", "cool", "quiet", "balanced",
    "balanced-performance", "performance", "max-power", "custom" };
static const char* const icons[] = { "power-profile-power-saver-symbolic",
    "power-profile-power-saver-symbolic", "power-profile-power-saver-symbolic",
    "power-profile-balanced-symbolic", "power-profile-performance-symbolic",
    "power-profile-performance-symbolic", "power-profile-performance-symbolic",
    "power-profile-balanced-symbolic" };

struct awl_pprofile_t {
    pa_mainloop_api* api;
    pa_io_event* io;
    /** index into names, -1: not known */
    atomic_int profile;
    /** kernel uevents (netlink) */
    int fd;
};

/* the profile into buf, or why it can't be read into the log */
static void pprofile_parse(const char* file, char* buf, const size_t bufsz) {
    if (!buf || !bufsz) return;
    FILE* f = fopen(file, "r");
    if (!f) {
        awl_wrn_printf("pprofile: %s: %s\n", file, strerror(errno));
        return;
    }
    memset(buf, 0, bufsz);
    if (fgets(buf, bufsz, f))
        if ((buf = memchr(buf, '\n', bufsz)))
            *buf = 0;
    fclose(f);
}

/* re-reads the profile; returns whether it changed */
static bool pprofile_update(awl_pprofile_t* p) {
    char str[64] = {0};
    pprofile_parse(PPROFILE_FILE, str, sizeof str);
    int i = sizeof names / sizeof *names;
    while (--i >= 0 && strcmp(str, names[i]));
    return atomic_exchange(&p->profile, i) != i;
}

static void uevent_callback( pa_mainloop_api* a, pa_io_event* e, int fd,
        pa_io_event_flags_t f, void* userdata ) {
    (void)a; (void)e; (void)f;
    awl_pprofile_t* p = userdata;
    bool changed = false;
    char buf[8192] = {0};
    ssize_t n = 0;
    // "action@devpath\0KEY=VALUE\0KEY=VALUE\0..."
    while ((n = recv(fd, buf, sizeof(buf)-1, 0)) > 0) {
        buf[n] = '\0';
        for (char* kv = buf; kv < buf+n; kv += strlen(kv)+1)
            changed |= !strcmp( kv, "SUBSYSTEM=platform-profile" );
    }
    // ENOBUFS: we lost events, so re-read to be safe
    if ((changed || (n < 0 && errno == ENOBUFS)) && pprofile_update(p))
        awl_host->redraw_request(awl_host->srv);
}

awl_pprofile_t* pprofile_init( pa_mainloop_api* api ) {
    awl_pprofile_t* p = calloc(1, sizeof(awl_pprofile_t));
    if (!p) return NULL;
    p->api = api;
    atomic_init(&p->profile, -1);
    pprofile_update(p);
    p->fd = socket(AF_NETLINK, SOCK_DGRAM|SOCK_CLOEXEC|SOCK_NONBLOCK, NETLINK_KOBJECT_UEVENT);
    struct sockaddr_nl sa = {.nl_family=AF_NETLINK, .nl_groups=1/*kernel*/};
    if (p->fd >= 0 && !bind(p->fd, (struct sockaddr*)&sa, sizeof sa) &&
        (p->io = api->io_new(api, p->fd, PA_IO_EVENT_INPUT, uevent_callback, p)))
        return p;
    if (p->fd >= 0) close(p->fd);
    free(p);
    return NULL;
}

int pprofile_get( const awl_pprofile_t* p, const char** name, const char** icon ) {
    const int i = p ? atomic_load(&p->profile) : -1;
    *name = i >= 0 ? names[i] : NULL;
    *icon = i >= 0 ? icons[i] : NULL;
    return i;
}

void pprofile_free( awl_pprofile_t* p ) {
    if (!p) return;
    p->api->io_free(p->io);
    close(p->fd);
    free(p);
}
