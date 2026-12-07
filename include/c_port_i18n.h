#ifndef C_PORT_I18N_H
#define C_PORT_I18N_H
#include "c_port.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct cp_translations cp_translations;
typedef enum {CP_ARG_STRING,CP_ARG_NUMBER} cp_arg_kind;
typedef struct {const char *name;cp_arg_kind kind;const char *text;double number;bool has_length;size_t length;} cp_translation_arg;
typedef void (*cp_translation_report)(const char *language,const char *id,size_t line,const char *problem,void *user);
/* Windows catalogs support concurrent formatting, language changes and adding
 * resources. Bind/detach each UI on its own thread; destroy the catalog after
 * bound UIs detach and worker callers have joined. Text is copied.
 * The first language is the source fallback. Subsequent files override IDs. */
cp_translations *cp_translations_create(void);
void cp_translations_destroy(cp_translations *);
/* Keeps valid entries even when another entry is malformed. Returns the number
 * of syntax problems; SIZE_MAX means invalid input or allocation failure. */
size_t cp_translations_add(cp_translations *,const char *tag,const char *ftl);
bool cp_translations_locale(cp_translations *,const char *tag,const cp_locale *);
/* Report callbacks must not re-enter this catalog. Custom locale strings stay
 * borrowed and must outlive the catalog and its bound UIs. */
size_t cp_translations_check(const cp_translations *,cp_translation_report,void *);
size_t cp_translations_count(const cp_translations *);
const char *cp_translations_tag(const cp_translations *,size_t index);
const char *cp_translations_language(const cp_translations *);
bool cp_translations_set_language(cp_translations *,const char *tag);
/* Required size includes NUL. Writes only when the entire result fits. Missing
 * messages show the ID; missing arguments/references leave Fluent placeholders. */
size_t cp_translate(cp_translations *,const char *id,const cp_translation_arg *,size_t count,char *out,size_t capacity);
/* Borrowed catalog must outlive bound UIs. Language changes redraw bound native
 * windows and select the corresponding framework locale. NULL detaches. */
void cp_ui_translations(cp_ui *,cp_translations *);
bool cp_ui_set_language(cp_ui *,const char *tag);
void cp_translations_update(cp_ui *); /* internal frame hook */
typedef struct {size_t messages,terms,junk;} cp_translation_parse_stats;
cp_translation_parse_stats cp_translations_parse_stats(const cp_translations *);
#ifdef __cplusplus
}
#endif
#endif
