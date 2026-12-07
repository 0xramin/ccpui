/* Built-in framework text adapted from CPUI locale.rs, Apache-2.0. */
#ifndef C_PORT_LOCALE_H
#define C_PORT_LOCALE_H
#include <stdbool.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    const char *ok;
    const char *cancel;
    const char *cut;
    const char *copy;
    const char *paste;
    const char *select_all;
    const char *decrease;
    const char *increase;
    const char *clear;
    const char *close;
    const char *show_password;
    const char *hide_password;
    const char *search;
    const char *no_results;
    const char *months[12];
    const char *weekdays[7];
    const char *month_heading;
    bool week_starts_on_sunday;
    const char *previous_month;
    const char *next_month;
    const char *pick_date;
    const char *pick_date_range;
    const char *saturation_brightness;
    const char *hue;
    const char *opacity;
} cp_locale;
cp_locale cp_locale_en(void);
cp_locale cp_locale_zh_cn(void);
cp_locale cp_locale_zh_tw(void);
cp_locale cp_locale_ja(void);
cp_locale cp_locale_ko(void);
/* Unknown language returns false and leaves output unchanged. */
bool cp_locale_for_language(const char *tag,cp_locale *output);
cp_locale cp_locale_system(void);
/* Owned packed UTF-8 tags: iterate count strings using strlen(tag)+1. */
typedef struct {char *tags;size_t count;} cp_language_list;
cp_language_list cp_preferred_languages(void);
void cp_languages_dispose(cp_language_list *);
/* Required byte count excluding NUL; too-small output is set to empty. */
size_t cp_locale_month_heading(const cp_locale *,int year,int month,char *output,size_t capacity);
#ifdef __cplusplus
}
#endif
#endif
