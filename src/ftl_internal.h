#ifndef CP_FTL_INTERNAL_H
#define CP_FTL_INTERNAL_H
#include "c_port_i18n.h"
#include <stddef.h>
typedef struct ftl_block {struct ftl_block *next;size_t used,capacity;
#ifdef _MSC_VER
    uint64_t alignment; /* 32-byte header on x64, preserving malloc alignment */
#else
    max_align_t alignment;
#endif
    } ftl_block;
typedef struct {ftl_block *blocks;bool failed;} ftl_arena;
typedef enum {FTL_PATTERN,FTL_TEXT,FTL_INDENT,FTL_STRING,FTL_NUMBER,FTL_VARIABLE,FTL_MESSAGE,FTL_TERM,FTL_FUNCTION,FTL_SELECT,FTL_PLACEABLE,FTL_ARGUMENT,FTL_VARIANT,FTL_ATTRIBUTE} ftl_kind;
typedef struct ftl_node {ftl_kind kind;const char *name,*attribute;size_t length;struct ftl_node *next,*child,*args,*variants;bool default_variant;} ftl_node;
typedef struct ftl_entry {const char *name;ftl_node *value,*attributes;struct ftl_entry *next;bool term;} ftl_entry;
typedef struct ftl_problem {size_t line;const char *code;struct ftl_problem *next;} ftl_problem;
typedef struct ftl_resource {ftl_arena arena;ftl_entry *entries;ftl_problem *problems;cp_translation_parse_stats stats;struct ftl_resource *next;} ftl_resource;
void *ftl_alloc(ftl_arena *,size_t);
char *ftl_copy(ftl_arena *,const char *,size_t);
void ftl_free(ftl_arena *);
ftl_resource *ftl_parse(const char *);
void ftl_resource_free(ftl_resource *);
typedef enum {CP_PLURAL_ZERO,CP_PLURAL_ONE,CP_PLURAL_TWO,CP_PLURAL_FEW,CP_PLURAL_MANY,CP_PLURAL_OTHER} cp_plural_category;
typedef struct {double n;uint64_t i,v,w,f,t;} cp_plural_operands;
cp_plural_category ftl_plural(const char *tag,double n,unsigned minimum_fraction_digits);
size_t ftl_number(double,char *out,size_t capacity,unsigned minimum_fraction_digits);
size_t ftl_language_choose(const char *,const char *const *available,size_t count);
#endif
