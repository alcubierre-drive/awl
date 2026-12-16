#pragma once

#include <pulse/mainloop-api.h>

/** The firmware's platform profile (``/sys/firmware/acpi/platform_profile``),
 * re-read on the kernel's platform-profile uevents; on the poller thread.
 * Opaque. */
typedef struct awl_pprofile_t awl_pprofile_t;

/** reads the profile and listens on api's loop; a change requests a redraw.
 * NULL if the uevent socket can't open. */
awl_pprofile_t* pprofile_init( pa_mainloop_api* api );
/** The profile's kernel name and icon into ``*name`` and ``*icon`` (NULL if
 * not known); returns an index that differs for each, -1 if not known or p
 * is NULL. Any thread. */
int pprofile_get( const awl_pprofile_t* p, const char** name, const char** icon );
/** no-op for NULL */
void pprofile_free( awl_pprofile_t* p );
