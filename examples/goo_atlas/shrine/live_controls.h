#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum GooControlRole { GOO_BUTTON, GOO_CHECKBOX, GOO_RADIO, GOO_SWITCH };
enum GooControlFlags {
    GOO_ENABLED=1, GOO_SHOWING=2, GOO_FOCUSED=4, GOO_CHECKED=8, GOO_MIXED=16
};
typedef struct {
    const char *id, *name;
    int role, flags;
} GooControl;
typedef struct {
    uint64_t version;
    unsigned index;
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
