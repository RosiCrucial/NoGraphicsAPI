#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum GooControlRole {
    GOO_BUTTON, GOO_CHECKBOX, GOO_RADIO, GOO_SWITCH, GOO_TAB, GOO_TREE_ITEM, GOO_OPTION, GOO_MENU_ITEM,
    GOO_SLIDER, GOO_COMBOBOX, GOO_TEXTBOX, GOO_PASSWORD
};
enum GooControlFlags {
    GOO_ENABLED=1, GOO_SHOWING=2, GOO_FOCUSED=4, GOO_CHECKED=8, GOO_MIXED=16,
    GOO_SELECTED=32, GOO_EXPANDED=64, GOO_EDITABLE=128, GOO_MULTILINE=256, GOO_PICKER=512
};
typedef struct {
    const char *id, *name;
    int role, flags;
    const char *value;
    int anchor, caret; /* UTF-8 byte positions at the native boundary */
    int current, maximum;
} GooControl;
enum GooControlOp { GOO_PRESS, GOO_SET_RANGE, GOO_SET_SELECTION };
typedef struct {
    uint64_t version;
    unsigned index;
    int op, begin, end;
} GooControlAction;
void *goo_live_start(int (*wake)(void *), void *user);
int goo_live_enabled(void *channel);
void goo_live_update(void *channel,const GooControl *items,size_t count,uint64_t version);
int goo_live_take(void *channel,GooControlAction *out);
void goo_live_say(void *channel,const char *text,int assertive);
void goo_live_stop(void *channel);
#ifdef __cplusplus
}
#endif
