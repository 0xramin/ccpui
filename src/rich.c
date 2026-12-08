#include "c_port_rich.h"
#include "c_port_widgets.h"
#include "c_port_edit.h"
#include "c_port_intl.h"
#include "c_port_access.h"
#include "c_port_platform.h"
#include "edit_touch.h"
#include "c_port_style.h"
#include "control_visual.h"
#include "grapheme.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct {size_t start,end;cp_rich_kind kind;unsigned flags;uint32_t color;uint64_t key;int font_weight;bool mono;uint32_t background;bool has_background,has_color,pressed;float hover,ring;} span;
typedef struct {size_t from,to,run,line;int level;float width,x,y,pad_left,pad_right;} piece;
typedef struct {size_t from,to,first,count;float width;bool rtl;} line;
typedef struct {
    char *text,*scratch;size_t text_cap,scratch_cap,length;
    span *spans;size_t span_cap,span_count;
    piece *pieces;size_t piece_cap,piece_count;
    line *lines;size_t line_cap,line_count;
    uint_least32_t *code,*bidi;size_t code_cap,bidi_cap;
    size_t *offsets;size_t offset_cap,code_count;
    int_least8_t *levels;size_t level_cap;
    unsigned char *directions;size_t direction_cap;
    cp_editor *selection;size_t editor_cap;
    bool dragging,moved;float press_x,press_y;size_t press_byte;
    cp_font_desc base;float size;uint32_t color;bool ellipsis;float ellipsis_width,ellipsis_x,ellipsis_y;
    bool text_cached,layout_cached;
    float cached_x,cached_y,cached_w,cached_height,cached_size,cached_scale;
    cp_font_desc cached_base;
    bool cached_wrap,cached_truncate,cached_word_break;
    size_t cached_line_clamp;
    cp_text_align cached_align;
    uint64_t cached_text_rev,cached_trans_rev;
    cp_text_backend cached_text_backend;
    void *cached_text_user;
} rich;
static uint64_t sub(uint64_t a,uint64_t b){uint64_t id=cp_id_u64(a,b);return id?id:1;}
static bool reserve(void **p,size_t *capacity,size_t need,size_t item){
    if(need<=*capacity)return true;if(need>SIZE_MAX/item)return false;size_t cap=need<32?32:need;
    if(cap<=SIZE_MAX/2/item)cap*=2;void *next=realloc(*p,cap*item);if(!next)return false;*p=next;*capacity=cap;return true;
}
static void drop(void *data,void *user){
    (void)user;rich *w=data;free(w->text);free(w->scratch);free(w->spans);free(w->pieces);free(w->lines);
    free(w->code);free(w->bidi);free(w->offsets);free(w->levels);free(w->directions);cp_editor_destroy(w->selection);
}
static rich *state(cp_ui *u,uint64_t id){return cp_local(u,sub(id,UINT64_C(0x7269636874657874)),sizeof(rich),NULL,drop,NULL);}
static char *segment(rich *w,size_t from,size_t to){
    if(to<from||to>w->length||!reserve((void **)&w->scratch,&w->scratch_cap,to-from+1,1))return NULL;
    memcpy(w->scratch,w->text+from,to-from);w->scratch[to-from]=0;return w->scratch;
}
static bool equal_style(const span *a,const span *b){
    return a->kind==b->kind&&a->flags==b->flags&&a->color==b->color&&a->font_weight==b->font_weight&&a->mono==b->mono&&a->background==b->background&&a->has_background==b->has_background&&a->has_color==b->has_color&&a->kind!=CP_RICH_CODE&&a->kind!=CP_RICH_LINK&&a->kind!=CP_RICH_TAG;
}
static void font(cp_ui *u,rich *w,const span *s){
    cp_set_font(u,(s->mono||s->kind==CP_RICH_CODE)?"Consolas":w->base.family,s->font_weight?s->font_weight:s->flags&CP_RICH_BOLD?700:w->base.weight,w->base.italic||(s->flags&CP_RICH_ITALIC));
}
static float padding(const span *s){return s->kind==CP_RICH_TAG?6.0f:s->kind==CP_RICH_CODE?4.0f:0.0f;}
static float width(cp_ui *u,rich *w,size_t from,size_t to){
    float result=0;
    for(size_t i=0;i<w->span_count&&from<to;i++){
        span *s=w->spans+i;if(s->end<=from||s->start>=to)continue;size_t end=s->end<to?s->end:to,j=i;
        while(j+1<w->span_count&&end<to&&equal_style(s,w->spans+j+1)){j++;end=w->spans[j].end<to?w->spans[j].end:to;}
        char *text=segment(w,from,end);if(!text){u->failed=true;return 0;}font(u,w,s);
        float advance=u->text_backend?u->text_backend(u->text_user,u->canvas,(cp_rect){0},text,w->size,0,false):(float)(end-from)*8;
        if(!isfinite(advance)||advance<0)advance=0;result+=advance+padding(s)*((from==s->start)+(end==s->end));from=end;i=j;
    }return result;
}
static size_t code_at(const rich *w,size_t byte){
    size_t a=0,b=w->code_count;while(a<b){size_t m=a+(b-a)/2;if(w->offsets[m]<byte)a=m+1;else b=m;}return a;
}
static bool runs_validate_and_match(rich *w,const cp_rich_run *runs,size_t count,bool *valid_out){
    for(size_t i=0;i<count;i++){
        if(!runs[i].text||runs[i].kind<CP_RICH_TEXT||runs[i].kind>CP_RICH_TAG||(runs[i].font_weight&&(runs[i].font_weight<1||runs[i].font_weight>1000))){
            *valid_out=false;return false;
        }
    }
    *valid_out=true;
    if(!w->text_cached||w->span_count!=count)return false;
    for(size_t i=0;i<count;i++){
        const span *s=w->spans+i;const cp_rich_run *r=runs+i;
        if(s->kind!=r->kind||s->flags!=r->flags||s->color!=r->color||s->font_weight!=r->font_weight||
           s->mono!=r->mono||s->background!=r->background||s->has_background!=r->has_background||s->has_color!=r->has_color)return false;
        size_t n=strlen(r->text);
        if(n!=s->end-s->start||memcmp(w->text+s->start,r->text,n))return false;
    }
    for(size_t i=0;i<count;i++)w->spans[i].key=runs[i].key;
    return true;
}
static bool build_text(cp_ui *u,rich *w,const cp_rich_run *runs,size_t count){
    size_t length=0;
    for(size_t i=0;i<count;i++){
        if(!runs[i].text||runs[i].kind<CP_RICH_TEXT||runs[i].kind>CP_RICH_TAG||(runs[i].font_weight&&(runs[i].font_weight<1||runs[i].font_weight>1000)))return false;
        size_t n=strlen(runs[i].text);if(n>SIZE_MAX-length-1||!cp_utf8_valid(runs[i].text,n))return false;length+=n;
    }
    if(!reserve((void **)&w->text,&w->text_cap,length+1,1)||!reserve((void **)&w->spans,&w->span_cap,count,sizeof(span)))return false;
    size_t at=0;for(size_t i=0;i<count;i++){size_t n=strlen(runs[i].text);memcpy(w->text+at,runs[i].text,n);w->spans[i]=(span){at,at+n,runs[i].kind,runs[i].flags,runs[i].color,runs[i].key,runs[i].font_weight,runs[i].mono,runs[i].background,runs[i].has_background,runs[i].has_color};at+=n;}
    w->text[length]=0;w->length=length;w->span_count=count;
    if(!w->selection||w->editor_cap<length+1){cp_editor *editor=cp_editor_create(w->text,w->text_cap);if(!editor)return false;cp_editor_destroy(w->selection);w->selection=editor;w->editor_cap=w->text_cap;}
    else if(strcmp(cp_editor_text(w->selection),w->text)&&!cp_editor_reset(w->selection,w->text))return false;
    if(!reserve((void **)&w->code,&w->code_cap,length+1,sizeof *w->code)||!reserve((void **)&w->bidi,&w->bidi_cap,length+1,sizeof *w->bidi)||
       !reserve((void **)&w->offsets,&w->offset_cap,length+1,sizeof *w->offsets)||!reserve((void **)&w->levels,&w->level_cap,length+1,sizeof *w->levels)||
       !reserve((void **)&w->directions,&w->direction_cap,length+1,1))return false;
    w->code_count=0;for(at=0;at<length;){w->offsets[w->code_count]=at;uint_least32_t cp;size_t n=grapheme_decode_utf8(w->text+at,length-at,&cp);if(!n)return false;w->code[w->code_count++]=cp;at+=n;}
    w->offsets[w->code_count]=length;
    for(at=0;at<w->code_count;){enum grapheme_bidirectional_direction dir;size_t n=grapheme_bidirectional_preprocess_paragraph(w->code+at,w->code_count-at,GRAPHEME_BIDIRECTIONAL_DIRECTION_NEUTRAL,w->bidi+at,w->code_count-at,&dir);
        if(!n||n>w->code_count-at)return false;memset(w->directions+at,dir==GRAPHEME_BIDIRECTIONAL_DIRECTION_RTL,n);at+=n;}
    (void)u;return true;
}
static size_t atomic_end(const rich *w,size_t at){
    for(size_t i=0;i<w->span_count;i++){span s=w->spans[i];if(s.kind==CP_RICH_TAG&&at>s.start&&at<s.end)return s.end;}return at;
}
static bool add_line(cp_ui *u,rich *w,size_t from,size_t to){
    while(to>from&&w->text[to-1]==' ')to--;size_t original=from;
    if(!reserve((void **)&w->lines,&w->line_cap,w->line_count+1,sizeof(line)))return false;
    size_t first=w->piece_count,ca=code_at(w,from),cb=code_at(w,to);
    if(cb>ca)grapheme_bidirectional_get_line_embedding_levels(w->bidi+ca,cb-ca,w->levels+ca,cb-ca);
    bool rtl=ca<w->code_count&&w->directions[ca]!=0;
    for(size_t i=0;i<w->span_count&&from<to;i++){
        span *s=w->spans+i;if(s->end<=from||s->start>=to)continue;
        size_t end=s->end<to?s->end:to,j=i;
        while(j+1<w->span_count&&end<to&&equal_style(s,w->spans+j+1)){j++;end=w->spans[j].end<to?w->spans[j].end:to;}
        while(from<end){size_t a=code_at(w,from),b=a+1;int level=w->levels[a];if(level<0)level=rtl?1:0;
            while(b<cb&&w->offsets[b]<end&&(w->levels[b]<0||w->levels[b]==level))b++;
            size_t stop=b<cb&&w->offsets[b]<end?w->offsets[b]:end;
            if(!reserve((void **)&w->pieces,&w->piece_cap,w->piece_count+1,sizeof(piece)))return false;
            float pad=padding(s),front=from==s->start?pad:0,back=stop==s->end?pad:0;
            w->pieces[w->piece_count++]=(piece){from,stop,i,w->line_count,level,width(u,w,from,stop),0,0,(level&1)?back:front,(level&1)?front:back};from=stop;
        }i=j;
    }
    int max=0,odd=126;float total=0;for(size_t i=first;i<w->piece_count;i++){int level=w->pieces[i].level;if(level>max)max=level;if((level&1)&&level<odd)odd=level;total+=w->pieces[i].width;}
    for(int level=max;level>=odd;level--)for(size_t i=first;i<w->piece_count;){if(w->pieces[i].level<level){i++;continue;}size_t end=i+1;while(end<w->piece_count&&w->pieces[end].level>=level)end++;for(size_t a=i,b=end-1;a<b;a++,b--){piece p=w->pieces[a];w->pieces[a]=w->pieces[b];w->pieces[b]=p;}i=end;}
    w->lines[w->line_count++]=(line){original,to,first,w->piece_count-first,total,rtl};return !u->failed;
}
static bool layout(cp_ui *,rich *,cp_rect,cp_rich_options,float);
static size_t hit(cp_ui *u,rich *w,float x,float y,float height,size_t visible){
    size_t result=0;float best=INFINITY;
    for(size_t i=0;i<w->piece_count;i++){
        piece *p=w->pieces+i;if(p->line>=visible)continue;span *s=w->spans+p->run;float pad=p->pad_left;
        float dx=fmaxf(p->x-x,fmaxf(0,x-(p->x+p->width))),dy=fmaxf(p->y-y,fmaxf(0,y-(p->y+height))),distance=dx+dy*100;
        if(distance>=best)continue;char *text=segment(w,p->from,p->to);if(!text)continue;font(u,w,s);
        size_t at=0;if(u->text_hit)at=u->text_hit(u->text_user,u->canvas,text,x-p->x-pad,w->size);
        else{float nearest=INFINITY,target=x-p->x-pad;if(p->level&1)target=p->width-p->pad_left-p->pad_right-target;for(size_t b=0;;){char saved=text[b];text[b]=0;float px=u->text_backend?u->text_backend(u->text_user,u->canvas,(cp_rect){0},text,w->size,0,false):(float)b*8;text[b]=saved;
                float d=fabsf(px-target);if(d<nearest){nearest=d;at=b;}if(b==p->to-p->from)break;b=cp_grapheme_next(text,p->to-p->from,b);}}
        if(at>p->to-p->from)at=p->to-p->from;result=p->from+at;best=distance;
    }return result;
}
static bool inside(cp_rect r,float x,float y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
static cp_rect seen(cp_ui *u,cp_rect r,cp_rect within){float scale=u->canvas->scale;cp_irect c=u->canvas->clip;float x=fmaxf(r.x,fmaxf(within.x,c.x0/scale)),y=fmaxf(r.y,fmaxf(within.y,c.y0/scale));return (cp_rect){x,y,fmaxf(0,fminf(r.x+r.w,fminf(within.x+within.w,c.x1/scale))-x),fmaxf(0,fminf(r.y+r.h,fminf(within.y+within.h,c.y1/scale))-y)};}
static cp_rect join(cp_rect a,cp_rect b){if(a.w<=0||a.h<=0)return b;float x=fminf(a.x,b.x),y=fminf(a.y,b.y);return (cp_rect){x,y,fmaxf(a.x+a.w,b.x+b.w)-x,fmaxf(a.y+a.h,b.y+b.h)-y};}
static float caret(cp_ui *u,rich *w,const char *s,size_t byte){
    if(u->text_caret)return u->text_caret(u->text_user,u->canvas,s,byte,w->size);
    char *text=(char *)s;char saved=text[byte];text[byte]=0;
    float width=u->text_backend?u->text_backend(u->text_user,u->canvas,(cp_rect){0},text,w->size,0,false):(float)byte*8;text[byte]=saved;return width;
}
/* Logical front/back choose opposite affinities at wrapped/bidi boundaries.
 * A clipped or clamped endpoint must not create an offscreen touch handle. */
static cp_edit_touch_end touch_end(cp_ui *u,rich *w,cp_rect r,size_t byte,bool back,float height,size_t visible,cp_text_align align){
    cp_edit_touch_end result={0};piece *chosen=NULL;
    for(size_t i=0;i<w->piece_count;i++){piece *p=w->pieces+i;if(p->line>=visible)continue;
        if(back?(byte>p->from&&byte<=p->to):(byte>=p->from&&byte<p->to)){chosen=p;break;}}
    if(!chosen)for(size_t i=0;i<w->piece_count;i++){piece *p=w->pieces+i;if(p->line<visible&&byte>=p->from&&byte<=p->to){chosen=p;break;}}
    if(chosen){piece *p=chosen;span *run=w->spans+p->run;char *text=segment(w,p->from,p->to);if(!text){u->failed=true;return result;}font(u,w,run);size_t local=byte-p->from;float advance;
        if(u->text_caret_side)advance=u->text_caret_side(u->text_user,u->canvas,text,(cp_text_position){local,back},w->size);
        else{advance=caret(u,w,text,local);if(!u->text_caret&&(p->level&1))advance=p->width-p->pad_left-p->pad_right-advance;}
        result=(cp_edit_touch_end){p->x+p->pad_left+advance,p->y,p->y+height,true};
    }else for(size_t i=0;i<visible;i++){line *l=w->lines+i;if(byte<l->from||byte>l->to)continue;/* Empty hard line. */
        float x=r.x;if(align==CP_TEXT_CENTER)x+=(r.w-l->width)*.5f;else if((align==CP_TEXT_START&&l->rtl)||(align==CP_TEXT_END&&!l->rtl))x+=r.w-l->width;result=(cp_edit_touch_end){x,r.y+(float)i*height,r.y+(float)(i+1)*height,true};break;}
    float scale=u->canvas->scale;if(!(scale>0))return (cp_edit_touch_end){0};cp_irect c=u->canvas->clip;float left=fmaxf(r.x,c.x0/scale),right=fminf(r.x+r.w,c.x1/scale),top=fmaxf(r.y,c.y0/scale),bottom=fminf(r.y+r.h,c.y1/scale);
    result.top=fmaxf(result.top,top);result.bottom=fminf(result.bottom,bottom);result.visible=result.visible&&isfinite(result.x)&&result.x>=left&&result.x<=right&&result.bottom>result.top;return result;
}
typedef struct {rich *widget;cp_rect rect,visible;float height;size_t lines,from,to;bool selectable;} rich_paint;
/* Paint only. Layout, interaction and selection updates happen exactly once
 * outside the opacity layer, even though its black/white recovery replays paint. */
static void rich_painter(cp_ui *u,cp_canvas *canvas,cp_rect local,void *user){
    rich_paint *call=user;rich *w=call->widget;float dx=local.x-call->visible.x,dy=local.y-call->visible.y,height=call->height;size_t visible=call->lines,a=call->from,b=call->to;
    cp_canvas *saved=u->canvas;u->canvas=canvas;cp_irect clip=cp_clip_push(canvas,(cp_rect){call->visible.x+dx,call->visible.y+dy,call->visible.w,call->visible.h});
    /* As upstream, finish all backgrounds/selection bands before glyphs. */
    for(size_t i=0;i<w->piece_count;i++){
        piece *p=w->pieces+i;if(p->line>=visible||p->y>=call->rect.y+call->rect.h)continue;span *run=w->spans+p->run;cp_rect part={p->x+dx,p->y+dy,p->width,height},ink={part.x+p->pad_left,part.y,fmaxf(0,p->width-p->pad_left-p->pad_right),height};
        if(run->has_background||run->background||run->kind==CP_RICH_TAG||run->kind==CP_RICH_CODE){uint32_t bg=(run->has_background||run->background)?run->background:run->kind==CP_RICH_TAG?cp_control_mix(u->theme.hover,u->theme.text,run->pressed?.1f:.06f*run->hover):u->theme.hover;float radius=run->kind==CP_RICH_TAG?height*.5f:u->theme.radius_sm;float radii[4]={p->pad_left?radius:0,p->pad_right?radius:0,p->pad_right?radius:0,p->pad_left?radius:0};cp_round_rect(canvas,(cp_rect){part.x,part.y+2,part.w,fmaxf(height-4,0)},radii,bg);}
        if(call->selectable&&a<p->to&&b>p->from){char *text=segment(w,p->from,p->to);if(!text){u->failed=true;continue;}font(u,w,run);size_t from=(a>p->from?a:p->from)-p->from,to=(b<p->to?b:p->to)-p->from;
            if(u->text_selection)u->text_selection(u->text_user,canvas,ink,text,from,to,w->size,u->theme.selection);
            else{float ax=caret(u,w,text,from),bx=caret(u,w,text,to);if(!u->text_caret&&(p->level&1)){ax=ink.w-ax;bx=ink.w-bx;}cp_fill_rect(canvas,(cp_rect){ink.x+fminf(ax,bx),ink.y,fabsf(bx-ax),height},u->theme.selection);}}
    }
    for(size_t i=0;i<w->piece_count;i++){
        piece *p=w->pieces+i;if(p->line>=visible||p->y>=call->rect.y+call->rect.h)continue;span *run=w->spans+p->run;char *text=segment(w,p->from,p->to);if(!text){u->failed=true;continue;}font(u,w,run);cp_rect ink={p->x+dx+p->pad_left,p->y+dy,fmaxf(0,p->width-p->pad_left-p->pad_right),height};
        uint32_t color=(run->has_color||run->color)?run->color:run->flags&CP_RICH_MUTED?u->theme.muted:run->kind==CP_RICH_LINK?cp_control_mix(u->theme.accent,u->theme.accent_hover,run->hover):run->kind==CP_RICH_TAG?u->theme.text:w->color;
        if(u->text_backend)u->text_backend(u->text_user,canvas,ink,text,w->size,color,true);
        float underline=run->flags&CP_RICH_UNDERLINE?1.f:run->kind==CP_RICH_LINK?run->hover:0.f,thickness=fmaxf(w->size/14,1);
        if(underline>0)cp_fill_rect(canvas,cp_snap_rule((cp_rect){ink.x,ink.y+height-3,ink.w,thickness},canvas->scale),cp_control_alpha(color,underline));
        if(run->flags&CP_RICH_STRIKE)cp_fill_rect(canvas,cp_snap_rule((cp_rect){ink.x,ink.y+height*.5f,ink.w,thickness},canvas->scale),color);
    }
    /* Rings are on top of every glyph and background, one per visible piece. */
    for(size_t i=0;i<w->piece_count;i++){
        piece *p=w->pieces+i;if(p->line>=visible||p->y>=call->rect.y+call->rect.h)continue;span *run=w->spans+p->run;if(!(run->ring>0))continue;float gap=padding(run)>0?0.f:2.f,radius=run->kind==CP_RICH_TAG?height*.5f:u->theme.radius_sm;radius=fminf(radius,fmaxf(height-4,0)*.5f);
        cp_control_stroke(canvas,(cp_rect){p->x+dx-gap-1,p->y+dy+1,p->width+2*gap+2,fmaxf(height-2,0)},radius+1,2,cp_control_alpha(u->theme.ring,run->ring));
    }
    if(w->ellipsis&&u->text_backend){cp_set_font(u,w->base.family,w->base.weight,w->base.italic);u->text_backend(u->text_user,canvas,(cp_rect){w->ellipsis_x+dx,w->ellipsis_y+dy,w->ellipsis_width,height},"\xe2\x80\xa6",w->size,w->color,true);}
    cp_clip_pop(canvas,clip);u->canvas=saved;
}
cp_rich_result cp_rich_text(cp_ui *u,uint64_t id,cp_rect r,const cp_rich_run *runs,size_t count,cp_rich_options options){
    cp_rich_result result={0};
    if(!u||!u->canvas||(!runs&&count)||!isfinite(r.x)||!isfinite(r.y)||!isfinite(r.w)||!isfinite(r.h)||r.w<=0||r.h<=0)return result;
    rich *w=state(u,id);if(!w)return result;w->base=u->font;w->color=(options.has_color||options.color)?options.color:u->theme.text;w->size=options.size>0?options.size:u->theme.font_size;
    float height=options.line_height>0?options.line_height:w->size*1.5f;
    if(!isfinite(w->size)||!isfinite(height)||height<=0||w->size<=0)return result;
    bool runs_valid=false;bool text_same=runs_validate_and_match(w,runs,count,&runs_valid);
    if(!runs_valid){u->failed=true;cp_set_font(u,w->base.family,w->base.weight,w->base.italic);return result;}
    if(!text_same){
        w->text_cached=w->layout_cached=false;
        if(!build_text(u,w,runs,count)){u->failed=true;cp_set_font(u,w->base.family,w->base.weight,w->base.italic);return result;}
        w->text_cached=true;
    }
    bool layout_same=text_same&&w->layout_cached&&
        w->cached_w==r.w&&w->cached_height==height&&w->cached_size==w->size&&
        w->cached_scale==u->canvas->scale&&
        w->cached_text_rev==u->text_revision&&w->cached_trans_rev==u->translation_revision&&
        w->cached_word_break==u->word_break&&
        w->cached_text_backend==u->text_backend&&w->cached_text_user==u->text_user&&
        w->cached_wrap==options.wrap&&w->cached_truncate==options.truncate&&
        w->cached_line_clamp==options.line_clamp&&w->cached_align==options.align&&
        w->cached_base.weight==w->base.weight&&w->cached_base.italic==w->base.italic&&
        !strcmp(w->cached_base.family,w->base.family);
    if(layout_same){
        if(r.x!=w->cached_x||r.y!=w->cached_y){
            float dx=r.x-w->cached_x,dy=r.y-w->cached_y;
            for(size_t i=0;i<w->piece_count;i++){w->pieces[i].x+=dx;w->pieces[i].y+=dy;}
            if(w->ellipsis){w->ellipsis_x+=dx;w->ellipsis_y+=dy;}
            w->cached_x=r.x;w->cached_y=r.y;
        }
    }else{
        w->layout_cached=false;
        if(!layout(u,w,r,options,height)){u->failed=true;cp_set_font(u,w->base.family,w->base.weight,w->base.italic);return result;}
        w->cached_x=r.x;w->cached_y=r.y;w->cached_w=r.w;w->cached_height=height;w->cached_size=w->size;
        w->cached_scale=u->canvas->scale;
        w->cached_text_rev=u->text_revision;w->cached_trans_rev=u->translation_revision;
        w->cached_word_break=u->word_break;
        w->cached_text_backend=u->text_backend;w->cached_text_user=u->text_user;
        w->cached_wrap=options.wrap;w->cached_truncate=options.truncate;
        w->cached_line_clamp=options.line_clamp;w->cached_align=options.align;
        w->cached_base=w->base;
        w->layout_cached=true;
    }
    size_t visible=w->line_count;if(options.line_clamp&&visible>options.line_clamp)visible=options.line_clamp;
    result.lines=visible;result.height=(float)visible*height;
    for(size_t i=0;i<visible;i++)result.width=fmaxf(result.width,w->lines[i].width);
    uint64_t resolved=cp_ui_id(u,id);bool any_focus=false,link_pressed=false,link_hover=false;
    bool eligible=!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id);
    bool long_press=options.selectable&&eligible&&!u->input_used&&u->input.touch_long_pressed&&cp_hit(u,r);
    size_t before_a=cp_editor_anchor(w->selection),before_c=cp_editor_caret(w->selection);
    for(size_t run=0;run<count;run++){
        span *s=w->spans+run;if(s->kind!=CP_RICH_LINK&&s->kind!=CP_RICH_TAG)continue;
        cp_rect bounds={0};bool over=false;
        for(size_t i=0;i<w->piece_count;i++){piece *p=w->pieces+i;if(p->run!=run||p->line>=visible)continue;cp_rect part=seen(u,(cp_rect){p->x,p->y,p->width,height},r);if(part.w>0&&part.h>0){bounds=join(bounds,part);over|=inside(part,u->input.mouse_x,u->input.mouse_y);}}
        if(bounds.w<=0)continue;uint64_t key=sub(id,run+1);cp_cursor saved_cursor=u->cursor;bool saved_press=u->input.pressed;if(!over)u->input.pressed=false;cp_response response=cp_respond(u,key,bounds);u->input.pressed=saved_press;if(!over)u->cursor=saved_cursor;any_focus|=response.focused;link_hover|=response.hovered&&over;s->hover=cp_animate_value(u,sub(key,UINT64_C(0x686f766572)),response.hovered&&over?1.f:0.f,cp_motion_make(u->theme.motion));s->ring=cp_control_fade(u,sub(key,UINT64_C(0x72696e67)),response.focused&&u->focus_visible);s->pressed=response.pressed;if(u->disabled){s->hover=s->ring=0;s->pressed=false;}
        cp_access_put_resolved(u,(cp_access_node){response.id,resolved,CP_ACCESS_LINK,bounds,runs[run].text,"",0,0,0,options.selectable?CP_ACCESS_SELECTABLE:0});
        if(!long_press&&response.clicked&&(over||u->input.access_invoke==response.id||(response.focused&&u->input.activate))&&!w->moved)result.clicked_key=s->key;
        if(over&&u->input.pressed&&u->active==response.id)link_pressed=true;
    }
    cp_response paragraph={0};if(options.selectable)paragraph=cp_respond(u,id,r);if(link_hover)u->cursor=CP_CURSOR_POINTER;else if(paragraph.hovered)u->cursor=CP_CURSOR_TEXT;
    cp_access_put_resolved(u,(cp_access_node){resolved,u->popup_scope,CP_ACCESS_TEXT,r,"Rich text",w->text,0,0,0,CP_ACCESS_READONLY|(options.selectable?CP_ACCESS_SELECTABLE:0)});
    if(!options.selectable||!eligible)cp_edit_touch_close(u,resolved);
    if(options.selectable&&eligible){
        unsigned command=cp_edit_touch_command(u,resolved);if(command==4)cp_editor_select_all(w->selection);
        if((u->active==resolved||link_pressed)&&u->input.pressed){w->press_byte=hit(u,w,u->input.mouse_x,u->input.mouse_y,height,visible);w->press_x=u->input.mouse_x;w->press_y=u->input.mouse_y;w->dragging=true;w->moved=false;
            if(!link_pressed){if(u->input.clicks>=3)cp_editor_select_all(w->selection);else if(u->input.clicks==2)cp_editor_select_word(w->selection,w->press_byte,false);else cp_editor_select(w->selection,u->input.shift?before_a:w->press_byte,w->press_byte);w->press_byte=cp_editor_anchor(w->selection);}}
        if(w->dragging&&(u->input.down||u->input.released)){
            if(fabsf(u->input.mouse_x-w->press_x)+fabsf(u->input.mouse_y-w->press_y)>4)w->moved=true;
            if(w->moved){size_t at=hit(u,w,u->input.mouse_x,u->input.mouse_y,height,visible);cp_editor_select(w->selection,w->press_byte,at);u->focus=resolved;u->focus_seen=true;result.clicked_key=0;}
        }
        if(u->input.released||u->input.cancel){w->dragging=false;w->moved=false;}
        if(long_press){u->input.secondary_pressed=u->input.secondary_released=false;u->input_used=true;size_t at=hit(u,w,u->input.mouse_x,u->input.mouse_y,height,visible);cp_editor_select_word(w->selection,at,false);cp_edit_touch_open(u,resolved);u->focus=resolved;u->focus_seen=true;u->active=0;w->dragging=false;w->moved=true;result.clicked_key=0;u->repaint=true;}
        {unsigned end;float x,y;if(cp_edit_touch_drag(u,resolved,&end,&x,&y)){size_t at=hit(u,w,x,y,height,visible),a=cp_editor_anchor(w->selection),b=cp_editor_caret(w->selection);size_t lo=a<b?a:b,hi=a>b?a:b;if((end==0&&at<hi)||(end==1&&at>lo)){cp_editor_select(w->selection,end==0?hi:lo,at);u->focus=resolved;u->focus_seen=true;result.clicked_key=0;w->dragging=false;u->repaint=true;}}}
        if(paragraph.focused||any_focus||u->focus==resolved){
            if(u->input.select_all)cp_editor_select_all(w->selection);
            if(u->input.escape){cp_editor_select(w->selection,cp_editor_caret(w->selection),cp_editor_caret(w->selection));cp_edit_touch_close(u,resolved);}
            if(u->input.left||u->input.right)cp_editor_move(w->selection,u->input.left?-1:1,u->input.ctrl,u->input.shift);
            if(u->input.home||u->input.end)cp_editor_home(w->selection,u->input.end,true,u->input.shift);
#ifdef _WIN32
            if(u->input.copy||command==2){size_t bytes=cp_editor_selection(w->selection,NULL,0);if(bytes>1&&reserve((void **)&w->scratch,&w->scratch_cap,bytes,1)){cp_editor_selection(w->selection,w->scratch,w->scratch_cap);cp_clipboard_set(w->scratch);}}
#endif
        }
    }
    result.selection_changed=before_a!=cp_editor_anchor(w->selection)||before_c!=cp_editor_caret(w->selection);if(result.selection_changed)u->repaint=true;
    size_t a=cp_editor_anchor(w->selection),b=cp_editor_caret(w->selection);if(a>b){size_t swap=a;a=b;b=swap;}
    cp_rect visual=seen(u,r,r);rich_paint paint={w,r,visual,height,visible,a,b,options.selectable};
    cp_control_visual(u,id,visual,u->disabled?u->theme.disabled_opacity:1.f,rich_painter,&paint);
    if(options.selectable&&eligible&&u->focus==resolved&&a!=b){cp_edit_touch_end first=touch_end(u,w,r,a,false,height,visible,options.align),last=touch_end(u,w,r,b,true,height,visible,options.align);cp_set_font(u,w->base.family,w->base.weight,w->base.italic);cp_edit_touch_write(u,resolved,first,last,true,false,false);}else if(a==b)cp_edit_touch_close(u,resolved);
    cp_set_font(u,w->base.family,w->base.weight,w->base.italic);return result;
}
size_t cp_rich_selection(cp_ui *u,uint64_t id,char *out,size_t capacity){rich *w=state(u,id);return w&&w->selection?cp_editor_selection(w->selection,out,capacity):0;}
static bool white(uint_least32_t cp){return (cp>=9&&cp<=13)||cp==32||cp==0x85||cp==0xa0||cp==0x1680||(cp>=0x2000&&cp<=0x200a)||cp==0x2028||cp==0x2029||cp==0x202f||cp==0x205f||cp==0x3000;}
static bool visible_tail(rich *w,size_t from){while(from<w->length){uint_least32_t cp;size_t n=grapheme_decode_utf8(w->text+from,w->length-from,&cp);if(!n||!white(cp))return true;from+=n;}return false;}
static size_t fit_end(cp_ui *u,rich *w,size_t from,size_t to,float room){size_t best=from;for(size_t at=from;at<to;){size_t next=cp_grapheme_next(w->text,w->length,at);if(next>to)next=to;if(width(u,w,from,next)>room)break;best=at=next;}while(best>from&&w->text[best-1]==' ')best--;return best;}
static bool layout(cp_ui *u,rich *w,cp_rect r,cp_rich_options options,float height){
    w->line_count=w->piece_count=0;w->ellipsis=false;size_t start=0;
    if(options.truncate||options.line_clamp){cp_set_font(u,w->base.family,w->base.weight,w->base.italic);w->ellipsis_width=u->text_backend?u->text_backend(u->text_user,u->canvas,(cp_rect){0},"\xe2\x80\xa6",w->size,0,false):8;if(!isfinite(w->ellipsis_width)||w->ellipsis_width<0)w->ellipsis_width=0;}
    if(options.truncate){size_t end=w->length;if(width(u,w,0,end)>r.w+.5f){end=fit_end(u,w,0,end,r.w+.5f-w->ellipsis_width);w->ellipsis=true;}if(!add_line(u,w,0,end))return false;}
    else{if(options.line_clamp)options.wrap=true;
    do{
        size_t hard=start;while(hard<w->length&&w->text[hard]!='\r'&&w->text[hard]!='\n')hard++;
        size_t after=hard;if(after<w->length){if(w->text[after]=='\r'&&after+1<w->length&&w->text[after+1]=='\n')after+=2;else after++;}
        if(start==hard){if(!add_line(u,w,start,hard))return false;if(options.line_clamp&&w->line_count>=options.line_clamp)goto clamped;}
        while(start<hard){size_t end=hard;
            if(options.wrap){size_t next=start,best=start;
                while(next<hard){size_t candidate=cp_line_break_next_for(u,w->text,hard,next);candidate=atomic_end(w,candidate);if(candidate>hard)candidate=hard;if(candidate<=next)candidate=cp_grapheme_next(w->text,hard,next);
                    if(width(u,w,start,candidate)>r.w){if(best==start){size_t at=atomic_end(w,start+1);if(at<=start+1)at=start;
                            while(at<hard){size_t to=atomic_end(w,cp_grapheme_next(w->text,hard,at));if(to<=at)break;if(at>start&&width(u,w,start,to)>r.w)break;at=to;}best=at>start?at:cp_grapheme_next(w->text,hard,start);}break;}
                    best=candidate;next=candidate;
                }end=best>start?best:cp_grapheme_next(w->text,hard,start);
            }
            if(!add_line(u,w,start,end))return false;start=end;if(options.line_clamp&&w->line_count>=options.line_clamp)goto clamped;
        }
        if(after==w->length){if(hard<w->length&&!add_line(u,w,w->length,w->length))return false;break;}start=after;
    }while(start<=w->length);
clamped:
    if(options.line_clamp&&w->line_count>=options.line_clamp){line last=w->lines[options.line_clamp-1];bool cut=visible_tail(w,last.to);size_t to=last.to;if(cut){size_t hard=last.from;while(hard<w->length&&w->text[hard]!='\n'&&w->text[hard]!='\r')hard++;to=fit_end(u,w,last.from,hard,r.w+.5f-w->ellipsis_width);}w->piece_count=last.first;w->line_count=options.line_clamp-1;if(!add_line(u,w,last.from,to))return false;w->ellipsis=cut;}
    }
    if(w->ellipsis)w->lines[w->line_count-1].width+=w->ellipsis_width;
    for(size_t i=0;i<w->line_count;i++){
        line *l=w->lines+i;float x=r.x,slack=fmaxf(r.w-l->width,0);if(options.align==CP_TEXT_CENTER)x+=slack*0.5f;
        else if((options.align==CP_TEXT_START&&l->rtl)||(options.align==CP_TEXT_END&&!l->rtl))x+=slack;
        if(w->ellipsis&&i+1==w->line_count){w->ellipsis_x=l->rtl?x:x+l->width-w->ellipsis_width;w->ellipsis_y=r.y+(float)i*height;if(l->rtl)x+=w->ellipsis_width;}
        for(size_t j=l->first;j<l->first+l->count;j++){w->pieces[j].x=x;w->pieces[j].y=r.y+(float)i*height;x+=w->pieces[j].width;}
    }return true;
}
