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
    gchar *value;
    gint length, anchor, caret, current, maximum;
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
    if (i) return NULL;
    switch (atk_object_get_role(ATK_OBJECT(o))) {
    case ATK_ROLE_COMBO_BOX:return "open";
    case ATK_ROLE_ENTRY:case ATK_ROLE_PASSWORD_TEXT:case ATK_ROLE_SLIDER:return "focus";
    case ATK_ROLE_PUSH_BUTTON:case ATK_ROLE_MENU_ITEM:return "press";
    case ATK_ROLE_PAGE_TAB:case ATK_ROLE_TREE_ITEM:case ATK_ROLE_LIST_ITEM:return "select";
    default:return "toggle";
    }
}
static gboolean enqueue(GooAccessible *item,int op,int begin,int end) {
    GooLiveChannel *ch=item->channel;
    if (!ch || !g_atomic_int_get(&ch->active) ||
        (item->flags&(GOO_ENABLED|GOO_SHOWING))!=(GOO_ENABLED|GOO_SHOWING) ||
        g_async_queue_length(ch->actions)>=32) return FALSE;
    GooControlAction *a=g_new(GooControlAction,1);
    *a=(GooControlAction){.version=item->version,.index=item->index,.op=op,.begin=begin,.end=end};
    g_async_queue_push(ch->actions,a);
    if (ch->wake(ch->user)) return TRUE;
    if (g_async_queue_remove(ch->actions,a)) g_free(a);
    return FALSE;
}
static gboolean do_action(AtkAction *o,gint i) {
    return !i && enqueue((GooAccessible*)o,GOO_PRESS,0,0);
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
    {GOO_CHECKED,ATK_STATE_CHECKED},{GOO_MIXED,ATK_STATE_INDETERMINATE},
    {GOO_EDITABLE,ATK_STATE_EDITABLE},{GOO_SELECTED,ATK_STATE_SELECTED},
    {GOO_PICKER,ATK_STATE_HAS_POPUP},{GOO_PICKER,ATK_STATE_EXPANDABLE},{GOO_EXPANDED,ATK_STATE_EXPANDED}
};
static AtkStateSet *control_states(AtkObject *o) {
    GooAccessible *item=(GooAccessible*)o;
    AtkStateSet *set=atk_state_set_new();
    if (!item->channel) { atk_state_set_add_state(set,ATK_STATE_DEFUNCT); return set; }
    atk_state_set_add_state(set,ATK_STATE_VISIBLE);
    switch (atk_object_get_role(o)) {
    case ATK_ROLE_CHECK_BOX:case ATK_ROLE_RADIO_BUTTON:case ATK_ROLE_TOGGLE_BUTTON:
#if ATK_CHECK_VERSION(2,56,0)
    case ATK_ROLE_SWITCH:
#endif
        atk_state_set_add_state(set,ATK_STATE_CHECKABLE);break;
    case ATK_ROLE_PAGE_TAB:case ATK_ROLE_TREE_ITEM:case ATK_ROLE_LIST_ITEM:
        atk_state_set_add_state(set,ATK_STATE_SELECTABLE);break;
    case ATK_ROLE_ENTRY:
        atk_state_set_add_state(set,ATK_STATE_SELECTABLE_TEXT);
        atk_state_set_add_state(set,item->flags&GOO_MULTILINE ? ATK_STATE_MULTI_LINE : ATK_STATE_SINGLE_LINE);
        if (!(item->flags&GOO_EDITABLE)) atk_state_set_add_state(set,ATK_STATE_READ_ONLY);
        break;
    default:break;
    }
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
    g_free(((GooAccessible*)o)->value);
    G_OBJECT_CLASS(goo_accessible_parent_class)->finalize(o);
}
static void goo_accessible_class_init(GooAccessibleClass *cls) {
    cls->ref_state_set=control_states;
    cls->get_index_in_parent=control_index;
    G_OBJECT_CLASS(cls)->finalize=accessible_finalize;
}
static void goo_accessible_init(GooAccessible *o) { (void)o; }

// ATK offsets count characters. Keep all conversion on the bridge thread.
static gchar *read_text(AtkText *text,gint begin,gint end) {
    GooAccessible *o=(GooAccessible*)text;
    if (end<0) end=o->length;
    if (!o->channel || begin<0 || begin>end || end>o->length) return NULL;
    return g_utf8_substring(o->value,begin,end);
}
static gunichar character_at(AtkText *text,gint index) {
    GooAccessible *o=(GooAccessible*)text;
    return index>=0 && index<o->length ? g_utf8_get_char(g_utf8_offset_to_pointer(o->value,index)) : 0;
}
static gint text_length(AtkText *text) { return ((GooAccessible*)text)->length; }
static gint caret_position(AtkText *text) { return ((GooAccessible*)text)->caret; }
static gint selection_count(AtkText *text) {
    GooAccessible *o=(GooAccessible*)text;
    return o->anchor!=o->caret;
}
static gchar *read_selection(AtkText *text,gint index,gint *begin,gint *end) {
    GooAccessible *o=(GooAccessible*)text;
    if (index || o->anchor==o->caret) return NULL;
    *begin=MIN(o->anchor,o->caret);
    *end=MAX(o->anchor,o->caret);
    return read_text(text,*begin,*end);
}
static gboolean select_range(AtkText *text,gint begin,gint end) {
    GooAccessible *o=(GooAccessible*)text;
    if (end==-1) end=o->length;
    if (!o->channel || begin<0 || end<0 || begin>o->length || end>o->length) return FALSE;
    return enqueue(o,GOO_SET_SELECTION,g_utf8_offset_to_pointer(o->value,begin)-o->value,g_utf8_offset_to_pointer(o->value,end)-o->value);
}
static gboolean set_selection(AtkText *text,gint index,gint begin,gint end) {
    return !index && select_range(text,begin,end);
}
static gboolean move_caret(AtkText *text,gint offset) { return select_range(text,offset,offset); }
static gboolean clear_selection(AtkText *text,gint index) {
    return !index && selection_count(text) && move_caret(text,caret_position(text));
}
static void text_init(AtkTextIface *iface) {
    iface->get_text=read_text;
    iface->get_character_at_offset=character_at;
    iface->get_character_count=text_length;
    iface->get_caret_offset=caret_position;
    iface->get_n_selections=selection_count;
    iface->get_selection=read_selection;
    iface->set_caret_offset=move_caret;
    iface->set_selection=set_selection;
    iface->add_selection=select_range;
    iface->remove_selection=clear_selection;
}
typedef GooAccessible GooEntry;
typedef GooAccessibleClass GooEntryClass;
G_DEFINE_TYPE_WITH_CODE(GooEntry,goo_entry,goo_accessible_get_type(),G_IMPLEMENT_INTERFACE(ATK_TYPE_TEXT,text_init))
static void goo_entry_init(GooEntry *o) { (void)o; }
static void goo_entry_class_init(GooEntryClass *cls) { (void)cls; }

static void slider_read(AtkValue *value,gdouble *number,gchar **display) {
    GooAccessible *o=(GooAccessible*)value;
    if (number) *number=o->current;
    if (display) *display=g_strdup(o->value);
}
static AtkRange *slider_range(AtkValue *value) {
    return atk_range_new(0,((GooAccessible*)value)->maximum,NULL);
}
static gdouble slider_increment(AtkValue *value) { (void)value;return 1; }
static void slider_set(AtkValue *value,gdouble number) {
    GooAccessible *o=(GooAccessible*)value;
    if (number>=0 && number<=o->maximum) enqueue(o,GOO_SET_RANGE,(gint)(number+0.5),0);
}
static void value_init(AtkValueIface *iface) {
    iface->get_value_and_text=slider_read;
    iface->get_range=slider_range;
    iface->get_increment=slider_increment;
    iface->set_value=slider_set;
}
typedef GooAccessible GooSlider;
typedef GooAccessibleClass GooSliderClass;
G_DEFINE_TYPE_WITH_CODE(GooSlider,goo_slider,goo_accessible_get_type(),G_IMPLEMENT_INTERFACE(ATK_TYPE_VALUE,value_init))
static void goo_slider_init(GooSlider *o) { (void)o; }
static void goo_slider_class_init(GooSliderClass *cls) { (void)cls; }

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
    case GOO_COMBOBOX:return ATK_ROLE_COMBO_BOX;
    case GOO_TEXTBOX:return ATK_ROLE_ENTRY;
    case GOO_PASSWORD:return ATK_ROLE_PASSWORD_TEXT;
    case GOO_TAB:return ATK_ROLE_PAGE_TAB;
    case GOO_TREE_ITEM:return ATK_ROLE_TREE_ITEM;
    case GOO_SLIDER:return ATK_ROLE_SLIDER;
    case GOO_OPTION:return ATK_ROLE_LIST_ITEM;
    case GOO_MENU_ITEM:return ATK_ROLE_MENU_ITEM;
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
    g_clear_pointer(&item->value,g_free);
    item->length=item->caret=item->anchor=0;
    atk_object_set_parent(ATK_OBJECT(item),NULL);
    atk_object_notify_state_change(ATK_OBJECT(item),ATK_STATE_DEFUNCT,TRUE);
}
static void text_delta(GooAccessible *item,const gchar *old) {
    const gchar *now=item->value;
    const gchar *left=old+strlen(old),*right=now+strlen(now);
    gint offset=0;
    while (*old && g_utf8_get_char(old)==g_utf8_get_char(now)) {
        old=g_utf8_next_char(old);
        now=g_utf8_next_char(now);
        ++offset;
    }
    while (left>old && right>now) {
        const gchar *a=g_utf8_prev_char(left),*b=g_utf8_prev_char(right);
        if (g_utf8_get_char(a)!=g_utf8_get_char(b)) break;
        left=a;
        right=b;
    }
    if (left>old) {
        gchar *removed=g_strndup(old,left-old);
        g_signal_emit_by_name(item,"text-remove",offset,(gint)g_utf8_strlen(removed,-1),removed);
        g_free(removed);
    }
    if (right>now) {
        gchar *inserted=g_strndup(now,right-now);
        g_signal_emit_by_name(item,"text-insert",offset,(gint)g_utf8_strlen(inserted,-1),inserted);
        g_free(inserted);
    }
}
static void update_value(GooAccessible *item,const GooControl *r,gboolean retain) {
    if (r->role!=GOO_TEXTBOX && r->role!=GOO_SLIDER) return;
    const gchar *value=r->value ? r->value : "";
    gboolean changed=g_strcmp0(item->value,value)!=0;
    gchar *old=item->value;
    if (changed) {
        item->value=g_utf8_make_valid(value,-1);
        item->length=g_utf8_strlen(item->value,-1);
    }
    if (r->role==GOO_SLIDER) {
        gboolean moved=item->current!=r->current;
        item->current=r->current;
        item->maximum=r->maximum;
        if (changed) g_free(old);
        if (retain && (moved || changed)) g_signal_emit_by_name(item,"value-changed",(gdouble)item->current,item->value);
        return;
    }
    gint bytes=strlen(item->value);
    gint old_caret=item->caret,old_anchor=item->anchor;
    item->caret=g_utf8_strlen(item->value,CLAMP(r->caret,0,bytes));
    item->anchor=g_utf8_strlen(item->value,CLAMP(r->anchor,0,bytes));
    if (changed) {
        if (retain) text_delta(item,old);
        g_free(old);
    }
    if (!retain) return;
    if (item->caret!=old_caret) g_signal_emit_by_name(item,"text-caret-moved",item->caret);
    if ((item->anchor!=item->caret || old_anchor!=old_caret) && (old_anchor!=item->anchor || item->caret!=old_caret))
        g_signal_emit_by_name(item,"text-selection-changed");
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
            GType type=r->role==GOO_TEXTBOX ? goo_entry_get_type() : r->role==GOO_SLIDER ? goo_slider_get_type() : goo_accessible_get_type();
            o=g_object_new(type,NULL);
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
        update_value(o,r,retain);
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
    g_free((void*)r->value);
}
void goo_live_update(void *opaque,const GooControl *items,size_t count,uint64_t version) {
    GooLiveChannel *ch=opaque;
    if (!goo_live_enabled(ch)) return;
    GArray *rows=g_array_sized_new(FALSE,FALSE,sizeof(GooControl),count);
    g_array_set_clear_func(rows,free_row);
    for (size_t i=0;i<count;i++) {
        GooControl copy=items[i];
        copy.id=g_strdup(copy.id);
        copy.name=g_strdup(copy.name);
        copy.value=copy.role==GOO_TEXTBOX || copy.role==GOO_SLIDER ? g_strdup(copy.value) : NULL;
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
