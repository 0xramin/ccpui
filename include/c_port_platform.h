#ifndef C_PORT_PLATFORM_H
#define C_PORT_PLATFORM_H
#include "c_port.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {uint8_t *rgba;int width,height,stride;} cp_bitmap;
void cp_bitmap_free(cp_bitmap *);
#ifdef _WIN32
/* Results own their storage. Free with the corresponding function. UTF-8 paths.
 * These Windows adapters are synchronous and must run on the UI/STA thread. */
bool cp_bitmap_load(const char *path,cp_bitmap *out);
char *cp_clipboard_get(void);
bool cp_clipboard_set(const char *utf8);
void cp_string_free(char *);
typedef enum {CP_OPEN_FILE,CP_OPEN_FILES,CP_OPEN_FOLDER,CP_SAVE_FILE} cp_dialog_kind;
typedef struct {const char *name,*pattern;} cp_file_filter; /* e.g. "Images", "*.png;*.jpg" */
typedef struct {
    cp_dialog_kind kind;
    const char *title,*directory,*filename;
    const cp_file_filter *filters;
    size_t filter_count;
} cp_dialog_desc;
typedef struct {char **paths;size_t count;} cp_paths;
typedef enum {CP_DIALOG_ERROR=-1,CP_DIALOG_CANCEL=0,CP_DIALOG_OK=1} cp_dialog_result;
cp_dialog_result cp_file_dialog(const cp_dialog_desc *,cp_paths *out);
void cp_paths_free(cp_paths *);
bool cp_system_dark(void);
float cp_system_text_scale(void);
#endif
#ifdef __cplusplus
}
#endif
#endif
