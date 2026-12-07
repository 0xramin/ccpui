#ifndef C_PORT_ACTION_H
#define C_PORT_ACTION_H
#include "c_port.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {uint32_t key,mods;} cp_shortcut;
bool cp_shortcut_parse(const char *,cp_shortcut *);
size_t cp_shortcut_format(cp_shortcut,char *out,size_t capacity);
bool cp_shortcut_pressed(cp_ui *,cp_shortcut);
typedef struct cp_keymap cp_keymap;
cp_keymap *cp_keymap_create(void);
void cp_keymap_destroy(cp_keymap *);
/* Returns previous action occupying this key, or zero. false means invalid/OOM. */
bool cp_keymap_bind(cp_keymap *,cp_shortcut,uint64_t action,uint64_t *previous);
void cp_keymap_unbind(cp_keymap *,uint64_t action);
/* Enumerates available Windows shortcuts; CMD bindings remain stored for serialization. */
size_t cp_keymap_keys(const cp_keymap *,uint64_t action,cp_shortcut *out,size_t capacity);
typedef struct {uint64_t id;const char *name;} cp_action_def;
typedef enum {CP_KEYMAP_SYNTAX,CP_KEYMAP_UNKNOWN_ACTION,CP_KEYMAP_UNKNOWN_KEY,CP_KEYMAP_TAKEN} cp_keymap_problem;
typedef void (*cp_keymap_report)(size_t line,cp_keymap_problem,const char *text,uint64_t previous,void *user);
/* Modifies in place; callback strings live only during the callback. SIZE_MAX
 * signals allocation failure. Unknown-key-only lines retain existing bindings. */
size_t cp_keymap_overrides(cp_keymap *,const char *,const cp_action_def *,size_t,cp_keymap_report,void *user);
size_t cp_keymap_text(const cp_keymap *,const cp_action_def *,size_t,char *,size_t);
/* Borrowed map must remain alive while installed. Actions are application IDs,
 * independent of widget scopes. Explicit trigger before query is immediate;
 * trigger after an earlier query is deferred to the next requested frame. */
void cp_ui_keymap(cp_ui *,const cp_keymap *);
void cp_action_enable(cp_ui *,uint64_t action,bool enabled);
bool cp_action_enabled(cp_ui *,uint64_t action);
void cp_action_trigger(cp_ui *,uint64_t action);
bool cp_action_pressed(cp_ui *,uint64_t action);
bool cp_action_take(cp_ui *,uint64_t action);
bool cp_action_button(cp_ui *,uint64_t widget,cp_rect,const char *,uint64_t action);
void cp_actions_dispose(cp_ui *); /* called by cp_ui_dispose */
#ifdef __cplusplus
}
#endif
#endif
