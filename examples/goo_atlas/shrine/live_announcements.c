#include "live_controls.h"
#include <atk/atk.h>
#include <atk-bridge.h>
#include <gio/gio.h>

typedef struct { AtkObject parent; GPtrArray *children; } GooContainer;

typedef struct {
    GMainContext *context;
    GooContainer *window;
    GAsyncQueue *actions;
    GDBusProxy *status;
    int (*wake)(void *);
    void *user;
    gint active;
    GCond stopped;
    gboolean detached;
    GMutex pending_lock;
    GArray *pending;
    uint64_t pending_version;
    gboolean posted;
} GooLiveChannel;

typedef AtkObjectClass GooContainerClass;
G_DEFINE_TYPE(GooContainer, goo_container, ATK_TYPE_OBJECT)
static gint count_children(AtkObject *o) { return ((GooContainer *)o)->children->len; }
static AtkObject *child_at(AtkObject *o,gint index) {
    GPtrArray *children=((GooContainer *)o)->children;
    return index>=0 && (guint)index<children->len ? g_object_ref(g_ptr_array_index(children,index)) : NULL;
}
static void container_finalize(GObject *o) {
    g_ptr_array_unref(((GooContainer *)o)->children);
    G_OBJECT_CLASS(goo_container_parent_class)->finalize(o);
}
static void goo_container_class_init(GooContainerClass *cls) {
    cls->get_n_children=count_children;
    cls->ref_child=child_at;
    G_OBJECT_CLASS(cls)->finalize=container_finalize;
}
static void goo_container_init(GooContainer *o) { o->children=g_ptr_array_new_with_free_func(g_object_unref); }

typedef struct {
    AtkObject parent;
    GooLiveChannel *channel;
    gchar *id;
    guint index;
    uint64_t version;
    int flags;
} GooAccessible;
typedef AtkObjectClass GooAccessibleClass;
static void action_init(AtkActionIface *iface);
G_DEFINE_TYPE_WITH_CODE(GooAccessible,goo_accessible,ATK_TYPE_OBJECT,
                        G_IMPLEMENT_INTERFACE(ATK_TYPE_ACTION,action_init))

static gint action_count(AtkAction *o) {
    GooAccessible *item=(GooAccessible*)o;
    return item->channel && (item->flags&GOO_ENABLED) ? 1 : 0;
}
static const gchar *action_name(AtkAction *o,gint i) {
    return i!=0 ? NULL : atk_object_get_role(ATK_OBJECT(o))==ATK_ROLE_PUSH_BUTTON ? "press" : "toggle";
}
static gboolean do_action(AtkAction *o,gint i) {
    GooAccessible *item=(GooAccessible*)o;
    GooLiveChannel *ch=item->channel;
    if (i || !ch || !g_atomic_int_get(&ch->active) ||
        (item->flags&(GOO_ENABLED|GOO_SHOWING))!=(GOO_ENABLED|GOO_SHOWING) ||
        g_async_queue_length(ch->actions)>=32) return FALSE;
    GooControlAction *a=g_new(GooControlAction,1);
    a->version=item->version;
    a->index=item->index;
    g_async_queue_push(ch->actions,a);
    if (ch->wake(ch->user)) return TRUE;
    if (g_async_queue_remove(ch->actions,a)) g_free(a);
    return FALSE;
}
static void action_init(AtkActionIface *iface) {
    iface->get_n_actions=action_count;
    iface->get_name=action_name;
    iface->get_localized_name=action_name;
    iface->do_action=do_action;
}
static const struct { int bit; AtkStateType state; } state_map[]={
    {GOO_ENABLED,ATK_STATE_ENABLED},{GOO_ENABLED,ATK_STATE_SENSITIVE},{GOO_ENABLED,ATK_STATE_FOCUSABLE},
    {GOO_SHOWING,ATK_STATE_SHOWING},{GOO_FOCUSED,ATK_STATE_FOCUSED},
    {GOO_CHECKED,ATK_STATE_CHECKED},{GOO_MIXED,ATK_STATE_INDETERMINATE}
};
static AtkStateSet *control_states(AtkObject *o) {
    GooAccessible *item=(GooAccessible*)o;
    AtkStateSet *set=atk_state_set_new();
    if (!item->channel) { atk_state_set_add_state(set,ATK_STATE_DEFUNCT); return set; }
    atk_state_set_add_state(set,ATK_STATE_VISIBLE);
    if (atk_object_get_role(o)!=ATK_ROLE_PUSH_BUTTON) atk_state_set_add_state(set,ATK_STATE_CHECKABLE);
    for (guint i=0;i<G_N_ELEMENTS(state_map);i++)
        if (item->flags&state_map[i].bit) atk_state_set_add_state(set,state_map[i].state);
    return set;
}
static gint control_index(AtkObject *o) {
    GooAccessible *item=(GooAccessible*)o;
    return item->channel ? (gint)item->index : -1;
}
static void accessible_finalize(GObject *o) {
    g_free(((GooAccessible*)o)->id);
    G_OBJECT_CLASS(goo_accessible_parent_class)->finalize(o);
}
static void goo_accessible_class_init(GooAccessibleClass *cls) {
    cls->ref_state_set=control_states;
    cls->get_index_in_parent=control_index;
    G_OBJECT_CLASS(cls)->finalize=accessible_finalize;
}
static void goo_accessible_init(GooAccessible *o) { (void)o; }

static AtkObject *live_root;
// SDL owns channel lifetimes. ATK owns a single application root and dispatch context.
static GMainLoop *bridge_loop;
static GThread *bridge_thread;
static guint channels;
static gboolean owns_bridge;
static AtkObject *get_live_root(void) { return live_root; }
static const char *toolkit_name(void) { return "Petafab"; }
static const char *toolkit_version(void) { return "1"; }

static void post(GMainContext *context,GSourceFunc callback,gpointer data,GDestroyNotify destroy) {
    GSource *source=g_idle_source_new();
    g_source_set_callback(source,callback,data,destroy);
    g_source_attach(source,context);
    g_source_unref(source);
}
static AtkRole role_for(int role) {
    switch(role) {
    case GOO_CHECKBOX:return ATK_ROLE_CHECK_BOX;
    case GOO_RADIO:return ATK_ROLE_RADIO_BUTTON;
#if ATK_CHECK_VERSION(2,56,0)
    case GOO_SWITCH:return ATK_ROLE_SWITCH;
#else
    case GOO_SWITCH:return ATK_ROLE_TOGGLE_BUTTON;
#endif
    default:return ATK_ROLE_PUSH_BUTTON;
    }
}
static void detach(GooAccessible *item) {
    item->channel=NULL;
    atk_object_set_parent(ATK_OBJECT(item),NULL);
    atk_object_notify_state_change(ATK_OBJECT(item),ATK_STATE_DEFUNCT,TRUE);
}
static void rebuild(GooLiveChannel *ch,GArray *rows,uint64_t version) {
    GooContainer *live_window=ch->window;
    if (!live_window) return;
    GPtrArray *old=live_window->children;
    GHashTable *by_id=g_hash_table_new(g_str_hash,g_str_equal);
    for (guint i=0;i<old->len;i++) {
        GooAccessible *o=g_ptr_array_index(old,i);
        g_hash_table_insert(by_id,o->id,o);
    }
    GPtrArray *current=g_ptr_array_new_with_free_func(g_object_unref);
    GArray *added=g_array_new(FALSE,FALSE,sizeof(guint));
    for (guint i=0;rows && i<rows->len;i++) {
        const GooControl *r=&g_array_index(rows,GooControl,i);
        GooAccessible *o=g_hash_table_lookup(by_id,r->id);
        AtkRole role=role_for(r->role);
        gboolean retain=o && atk_object_get_role(ATK_OBJECT(o))==role;
        if (retain) {
            g_object_ref(o);
            g_hash_table_remove(by_id,r->id);
        } else {
            o=g_object_new(goo_accessible_get_type(),NULL);
            o->id=g_strdup(r->id);
            atk_object_set_accessible_id(ATK_OBJECT(o),r->id);
            atk_object_set_role(ATK_OBJECT(o),role);
            atk_object_set_parent(ATK_OBJECT(o),ATK_OBJECT(live_window));
            g_array_append_val(added,i);
        }
        o->channel=ch;
        o->index=i;
        o->version=version;
        if (g_strcmp0(atk_object_get_name(ATK_OBJECT(o)),r->name))
            atk_object_set_name(ATK_OBJECT(o),r->name);
        int changed=o->flags^r->flags;
        o->flags=r->flags;
        if (retain && changed) for (guint j=0;j<G_N_ELEMENTS(state_map);j++)
            if (changed&state_map[j].bit)
                atk_object_notify_state_change(ATK_OBJECT(o),state_map[j].state,!!(o->flags&state_map[j].bit));
        g_ptr_array_add(current,o);
    }
    live_window->children=current;
    for (guint i=old->len;i>0;i--) {
        GooAccessible *o=g_ptr_array_index(old,i-1);
        if (g_hash_table_lookup(by_id,o->id)==o) {
            g_signal_emit_by_name(live_window,"children-changed::remove",i-1,o,NULL);
            detach(o);
        }
    }
    for (guint i=0;i<added->len;i++) {
        guint index=g_array_index(added,guint,i);
        g_signal_emit_by_name(live_window,"children-changed::add",index,g_ptr_array_index(current,index),NULL);
    }
    g_hash_table_unref(by_id);
    g_array_unref(added);
    g_ptr_array_unref(old);
}
static gboolean flush(gpointer data) {
    GooLiveChannel *ch=data;
    g_mutex_lock(&ch->pending_lock);
    GArray *rows=g_steal_pointer(&ch->pending);
    uint64_t version=ch->pending_version;
    ch->posted=FALSE;
    g_mutex_unlock(&ch->pending_lock);
    if (g_atomic_int_get(&ch->active)) rebuild(ch,rows,version);
    if (rows) g_array_unref(rows);
    return G_SOURCE_REMOVE;
}
static void free_row(gpointer ptr) {
    GooControl *r=ptr;
    g_free((void*)r->id);
    g_free((void*)r->name);
}
void goo_live_update(void *opaque,const GooControl *items,size_t count,uint64_t version) {
    GooLiveChannel *ch=opaque;
    if (!goo_live_enabled(ch)) return;
    GArray *rows=g_array_sized_new(FALSE,FALSE,sizeof(GooControl),count);
    g_array_set_clear_func(rows,free_row);
    for (size_t i=0;i<count;i++) {
        GooControl copy={g_strdup(items[i].id),g_strdup(items[i].name),items[i].role,items[i].flags};
        g_array_append_val(rows,copy);
    }
    g_mutex_lock(&ch->pending_lock);
    if (ch->pending) g_array_unref(ch->pending);
    ch->pending=rows;
    ch->pending_version=version;
    if (!ch->posted) { ch->posted=TRUE; post(ch->context,flush,ch,NULL); }
    g_mutex_unlock(&ch->pending_lock);
}
int goo_live_take(void *opaque,GooControlAction *out) {
    GooLiveChannel *ch=opaque;
    GooControlAction *a=g_async_queue_try_pop(ch->actions);
    if (!a) return 0;
    *out=*a;
    g_free(a);
    return 1;
}
int goo_live_enabled(void *opaque) {
    return opaque && g_atomic_int_get(&((GooLiveChannel*)opaque)->active);
}
static void set_active(GooLiveChannel *ch,gboolean enabled) {
    if (enabled==goo_live_enabled(ch)) return;
    if (enabled && !live_root) {
        AtkUtilClass *util=g_type_class_ref(ATK_TYPE_UTIL);
        AtkObject *existing=atk_get_root();
        if (existing) live_root=g_object_ref(existing);
        else {
            GooContainer *root=g_object_new(goo_container_get_type(),NULL);
            live_root=ATK_OBJECT(root);
            atk_object_set_role(live_root,ATK_ROLE_APPLICATION);
            atk_object_set_name(live_root,"Goobase");
            util->get_root=get_live_root;
            util->get_toolkit_name=toolkit_name;
            util->get_toolkit_version=toolkit_version;
            if (atk_bridge_adaptor_init(NULL,NULL)==0) {
                owns_bridge=TRUE;
                /* ATK dispatches DoAction via g_idle_add on the default context. */
            }
        }
        g_type_class_unref(util);
    }
    if (enabled && !ch->window && G_TYPE_CHECK_INSTANCE_TYPE(live_root,goo_container_get_type())) {
        GooContainer *root=(GooContainer*)live_root;
        ch->window=g_object_new(goo_container_get_type(),NULL);
        atk_object_set_role(ATK_OBJECT(ch->window),ATK_ROLE_FRAME);
        atk_object_set_name(ATK_OBJECT(ch->window),"Goobase");
        atk_object_set_parent(ATK_OBJECT(ch->window),live_root);
        g_ptr_array_add(root->children,ch->window);
        g_signal_emit_by_name(live_root,"children-changed::add",root->children->len-1,ch->window,NULL);
    }
    g_atomic_int_set(&ch->active,enabled);
    if (!enabled) rebuild(ch,NULL,0);
    ch->wake(ch->user);
}
static gboolean boolean_property(GDBusProxy *proxy,const gchar *key) {
    GVariant *v=g_dbus_proxy_get_cached_property(proxy,key);
    gboolean active=v && g_variant_is_of_type(v,G_VARIANT_TYPE_BOOLEAN) && g_variant_get_boolean(v);
    if (v) g_variant_unref(v);
    return active;
}
static void status_changed(GDBusProxy *proxy,GVariant *changed,const gchar *const *invalid,gpointer data) {
    (void)changed;(void)invalid;
    set_active(data,boolean_property(proxy,"IsEnabled") || boolean_property(proxy,"ScreenReaderEnabled"));
}
static gboolean connect_channel(gpointer data) {
    GooLiveChannel *ch=data;
    if (g_getenv("AT_SPI_BUS_ADDRESS") || g_strcmp0(g_getenv("GTK_A11Y"),"atspi")==0)
        set_active(ch,TRUE);
    else {
        ch->status=g_dbus_proxy_new_for_bus_sync(G_BUS_TYPE_SESSION,G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START,NULL,
            "org.a11y.Bus","/org/a11y/bus","org.a11y.Status",NULL,NULL);
        if (ch->status) {
            g_signal_connect(ch->status,"g-properties-changed",G_CALLBACK(status_changed),ch);
            status_changed(ch->status,NULL,NULL,ch);
        }
    }
    return G_SOURCE_REMOVE;
}
static gpointer live_loop(gpointer data) {
    GMainLoop *loop=data;
    GMainContext *context=g_main_loop_get_context(loop);
    g_main_context_push_thread_default(context);
    g_main_loop_run(loop);
    if (owns_bridge) atk_bridge_adaptor_cleanup();
    owns_bridge=FALSE;
    if (live_root && G_TYPE_CHECK_INSTANCE_TYPE(live_root,goo_container_get_type())) {
        AtkUtilClass *util=g_type_class_ref(ATK_TYPE_UTIL);
        util->get_root=NULL;util->get_toolkit_name=NULL;util->get_toolkit_version=NULL;
        g_type_class_unref(util);
    }
    g_clear_object(&live_root);
    g_main_context_pop_thread_default(context);
    return NULL;
}
void *goo_live_start(int (*wake)(void*),void *user) {
    if (g_strcmp0(g_getenv("NO_AT_BRIDGE"),"1")==0 ||
        (!g_getenv("DBUS_SESSION_BUS_ADDRESS") && !g_getenv("AT_SPI_BUS_ADDRESS"))) return NULL;
    GooLiveChannel *ch=g_new0(GooLiveChannel,1);
    if (!channels++) {
        bridge_loop=g_main_loop_new(NULL,FALSE);
        bridge_thread=g_thread_new("goobase-atspi",live_loop,bridge_loop);
    }
    ch->context=g_main_loop_get_context(bridge_loop);
    ch->actions=g_async_queue_new_full(g_free);
    ch->wake=wake;ch->user=user;
    post(ch->context,connect_channel,ch,NULL);
    return ch;
}

typedef struct { char *text; AtkLive priority; } GooAnnouncement;
static gboolean announce(gpointer data) {
    GooAnnouncement *m=data;
    if (live_root) g_signal_emit_by_name(live_root,"notification",m->text,m->priority);
    return G_SOURCE_REMOVE;
}
static void free_message(gpointer data) { GooAnnouncement *m=data;g_free(m->text);g_free(m); }
void goo_live_say(void *opaque,const char *text,int assertive) {
    GooLiveChannel *ch=opaque;
    if (!goo_live_enabled(ch) || !text[0]) return;
    GooAnnouncement *m=g_new(GooAnnouncement,1);
    m->text=g_strdup(text);m->priority=assertive?ATK_LIVE_ASSERTIVE:ATK_LIVE_POLITE;
    post(ch->context,announce,m,free_message);
}
static gboolean disconnect_channel(gpointer data) {
    GooLiveChannel *ch=data;
    g_atomic_int_set(&ch->active,FALSE);
    if (ch->status) g_signal_handlers_disconnect_by_data(ch->status,ch);
    g_clear_object(&ch->status);
    if (ch->window) {
        rebuild(ch,NULL,0);
        GooContainer *root=(GooContainer*)live_root;
        guint i;
        if (g_ptr_array_find(root->children,ch->window,&i)) {
            g_signal_emit_by_name(live_root,"children-changed::remove",i,ch->window,NULL);
            atk_object_set_parent(ATK_OBJECT(ch->window),NULL);
            g_ptr_array_remove_index(root->children,i);
        }
    }
    g_mutex_lock(&ch->pending_lock);
    ch->detached=TRUE;
    g_cond_signal(&ch->stopped);
    g_mutex_unlock(&ch->pending_lock);
    return G_SOURCE_REMOVE;
}
static gboolean stop_loop(gpointer loop) { g_main_loop_quit(loop);return G_SOURCE_REMOVE; }
void goo_live_stop(void *opaque) {
    GooLiveChannel *ch=opaque;
    if (!ch) return;
    // Drain earlier updates and detach action targets before releasing the SDL view.
    post(ch->context,disconnect_channel,ch,NULL);
    g_mutex_lock(&ch->pending_lock);
    while (!ch->detached) g_cond_wait(&ch->stopped,&ch->pending_lock);
    g_mutex_unlock(&ch->pending_lock);
    if (!--channels) {
        post(ch->context,stop_loop,bridge_loop,NULL);
        g_thread_join(bridge_thread);
        g_main_loop_unref(bridge_loop);
    }
    g_cond_clear(&ch->stopped);
    if (ch->pending) g_array_unref(ch->pending);
    g_mutex_clear(&ch->pending_lock);
    g_async_queue_unref(ch->actions);
    g_free(ch);
}
