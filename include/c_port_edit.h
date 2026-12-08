#ifndef C_PORT_EDIT_H
#define C_PORT_EDIT_H
#include "c_port.h"
#ifdef __cplusplus
extern "C" {
#endif
bool cp_utf8_valid(const char *,size_t bytes);
/* Unicode first-strong paragraph direction at a UTF-8 byte position. */
bool cp_text_paragraph_rtl(const char *,size_t bytes,size_t at);
size_t cp_grapheme_next(const char *,size_t length,size_t at);
size_t cp_grapheme_previous(const char *,size_t length,size_t at);
size_t cp_word_next(const char *,size_t length,size_t at);
size_t cp_word_previous(const char *,size_t length,size_t at);
/* Editor navigation skips punctuation and whitespace, unlike raw UAX boundaries.
 * Inputs are valid UTF-8 and at is a UTF-8 character boundary. */
bool cp_word_has_letters(const char *,size_t bytes);
size_t cp_edit_word_next(const char *,size_t length,size_t at);
size_t cp_edit_word_previous(const char *,size_t length,size_t at);
size_t cp_line_break_next(const char *,size_t length,size_t at);
bool cp_utf8_contains_folded(const char *,const char *needle);
typedef struct cp_editor cp_editor;
cp_editor *cp_editor_create(const char *utf8,size_t capacity);
void cp_editor_destroy(cp_editor *);
const char *cp_editor_text(const cp_editor *);
size_t cp_editor_length(const cp_editor *);
size_t cp_editor_caret(const cp_editor *);
size_t cp_editor_anchor(const cp_editor *);
cp_text_position cp_editor_position(const cp_editor *);
void cp_editor_select_side(cp_editor *,size_t anchor,cp_text_position);
uint64_t cp_editor_revision(const cp_editor *);
void cp_editor_select(cp_editor *,size_t anchor,size_t caret);
void cp_editor_select_all(cp_editor *);
void cp_editor_move(cp_editor *,int direction,bool by_word,bool extend);
void cp_editor_home(cp_editor *,bool end,bool document,bool extend);
bool cp_editor_insert(cp_editor *,const char *utf8);
/* Limits Unicode scalar values, matching CPUI max_length. Existing longer text
 * is kept; selected text frees room for replacement. */
bool cp_editor_insert_limited(cp_editor *,const char *utf8,size_t maximum);
void cp_editor_select_word(cp_editor *,size_t at,bool password);
bool cp_editor_delete(cp_editor *,int direction,bool by_word);
bool cp_editor_undo(cp_editor *);
bool cp_editor_redo(cp_editor *);
bool cp_editor_reset(cp_editor *,const char *utf8);
/* Returns required bytes including NUL, copies only when capacity fits. */
size_t cp_editor_selection(const cp_editor *,char *,size_t capacity);
typedef struct {bool multiline,password,readonly,wrap;const char *placeholder;bool clearable,revealable;bool has_max_length,autofocus;size_t max_length;const char *icon,*icon_end;bool bare,select_all,mono;unsigned max_rows;} cp_edit_options;
float cp_text_input_height(cp_ui *,cp_rect rect,const char *utf8,cp_edit_options);
bool cp_text_input_ex(cp_ui *,uint64_t id,cp_rect,char *,size_t capacity,cp_edit_options);
bool cp_textarea(cp_ui *,uint64_t id,cp_rect,char *,size_t capacity);
bool cp_password_input(cp_ui *,uint64_t id,cp_rect,char *,size_t capacity);
#ifdef __cplusplus
}
#endif
#endif
