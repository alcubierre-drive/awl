#include "awl_ipc.h"
#include "awl_bus.h"
#include "awl_dict.h"
#include "awl_log.h"
#include "awl_plugin_abi.h"
#include "awl_plugin_host.h"
#include "awl_server.h"
#include "awl_util.h"
#include <stdlib.h>
#include <string.h>
#include <systemd/sd-bus.h>

#define NAME  "org.awl"
#define IFACE "org.awl"
#define PATH  "/org/awl"
#define LOG   "ipc"
#define DESCRIPTION "awl-ipc"

/** an action's function, as :c:type:`awl_actions_t` has it */
typedef void (*action_t)( awl_server_t* srv, const Arg* arg );

struct awl_ipc {
    awl_server_t* srv;
    awl_bus_t* conn;
    /** the object at /org/awl */
    sd_bus_slot* vtable;
    /** an action's name -> its member of awl_actions (an action_t*), for
     * those that read an int from their Arg; the library's
     * (:c:member:`awl_plugin_api_t.ipc_action`) come first */
    awl_dict_t* actions;
};

/** whether the library's config allows what anyone on the bus shouldn't
 * do (:c:macro:`AWL_UNSAFE_IPC_KEY`) */
static int unsafe_ipc( awl_server_t* srv ) {
    awl_dict_val_t v = {0};
    return awl_dict_get( srv->cfg_dict, AWL_UNSAFE_IPC_KEY, &v ) == AWL_DICT_OK
        && v.kind == AWL_DICT_KIND_NUM && v.num;
}

static int unsafe_name( const char* name ) {
    return !strcmp(name, "plugin_restart") || !strcmp(name, "quit");
}

/** Action(s name, s arg): the library's action, else awl's with
 * :c:member:`Arg.i` atoi(arg); the names in :c:func:`unsafe_name` only with
 * :c:macro:`AWL_UNSAFE_IPC_KEY` */
static int method_action( sd_bus_message* m, void* userdata, sd_bus_error* ret_error ) {
    awl_ipc_t* I = userdata;
    const char *name = NULL, *arg = NULL;
    int r = sd_bus_message_read( m, "ss", &name, &arg );
    if (r < 0) return r;
    if (unsafe_name(name) && !unsafe_ipc( I->srv ))
        return sd_bus_error_setf( ret_error, SD_BUS_ERROR_ACCESS_DENIED, "%s needs unsafe_ipc", name );
    if (!awl_plugins_ipc_action( I->srv, name, arg )) {
        awl_dict_val_t v = {0};
        if (awl_dict_get( I->actions, name, &v ) != AWL_DICT_OK)
            return sd_bus_error_setf( ret_error, SD_BUS_ERROR_INVALID_ARGS, "no action %s", name );
        if (v.ptr != NULL) (*(const action_t*)v.ptr)( I->srv, &(Arg){ .i = atoi( arg ) } );
    }
    return sd_bus_reply_method_return(m, "");
}

/** the reply List builds, and its first error */
typedef struct { sd_bus_message* reply; int r; } list_t;

/** awl_plugin_api_t.ipc_actions' add: name into the reply */
static void list_add( const char* name, void* ctx ) {
    list_t* l = ctx;
    if (l->r >= 0) l->r = sd_bus_message_append( l->reply, "s", name );
}

/** List() -> as: what Action runs now, the library's first */
static int method_list( sd_bus_message* m, void* userdata, sd_bus_error* ret_error ) {
    (void)ret_error;
    awl_ipc_t* I = userdata;
    list_t l = {0};
    if ((l.r = sd_bus_message_new_method_return( m, &l.reply )) < 0) return l.r;
    l.r = sd_bus_message_open_container( l.reply, 'a', "s" );
    awl_plugins_ipc_actions( I->srv, list_add, &l );
    uint64_t c = 0; const char* k; awl_dict_val_t v;
    while (awl_dict_next( I->actions, &c, &k, &v ) == AWL_DICT_OK)
        if (!unsafe_name(k) || unsafe_ipc( I->srv )) list_add( k, &l );
    if (l.r >= 0) l.r = sd_bus_message_close_container( l.reply );
    if (l.r >= 0) l.r = sd_bus_send( NULL, l.reply, NULL );
    sd_bus_message_unref( l.reply );
    return l.r;
}

static const sd_bus_vtable vtable[] = {
    SD_BUS_VTABLE_START( 0 ),
    SD_BUS_METHOD( "Action", "ss", "", method_action, SD_BUS_VTABLE_UNPRIVILEGED ),
    SD_BUS_METHOD( "List", "", "as", method_list, SD_BUS_VTABLE_UNPRIVILEGED ),
    SD_BUS_VTABLE_END
};

/** awl_bus_ops_t.setup */
static int setup( sd_bus* bus, void* data ) {
    awl_ipc_t* I = data;
    int r = sd_bus_add_object_vtable( bus, &I->vtable, PATH, IFACE, vtable, I );
    return r < 0 ? r : sd_bus_request_name_async( bus, NULL, NAME, SD_BUS_NAME_QUEUE, NULL, NULL );
}

/** awl_bus_ops_t.dropped */
static void dropped( void* data ) {
    awl_ipc_t* I = data;
    I->vtable = sd_bus_slot_unref( I->vtable );
}

static const awl_bus_ops_t ops = {
    .name = LOG,
    .description = DESCRIPTION,
    .setup = setup,
    .dropped = dropped,
};

awl_ipc_t* awl_ipc_start( awl_server_t* srv ) {
    awl_ipc_t* I = calloc_or_die( 1, sizeof(*I) );
    I->srv = srv;
    if (!(I->actions = awl_dict_new())) {
        awl_err_printf( LOG ": can't start\n" );
        free( I );
        return NULL;
    }
#define AWL_ACTION_REGISTER( name ) \
    awl_dict_set( I->actions, #name, &AWL_DICT_PTR( (void*)&awl_actions.name ) );
    AWL_ACTIONS
#undef AWL_ACTION_REGISTER
    /* they read arg->v or arg->f: only the library runs them */
    awl_dict_del( I->actions, "output_profile" );
    awl_dict_del( I->actions, "set_master_factor" );
    awl_dict_del( I->actions, "spawn" );
    if (!(I->conn = awl_bus_start( srv->event_loop, &ops, I ))) {
        awl_dict_destroy( I->actions );
        free( I );
        return NULL;
    }
    return I;
}

void awl_ipc_stop( awl_ipc_t* I ) {
    if (!I) return;
    awl_bus_stop( I->conn );
    awl_dict_destroy( I->actions );
    free( I );
}
