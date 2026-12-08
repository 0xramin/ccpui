#include "c_port_scene.h"
#include "c_port_effects.h"
#include "parallel_pool.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

typedef struct {cp_scene_draw draw;void *user;cp_irect bounds,clip;size_t offset,bytes;bool opaque,parallel;cp_scene_shift_equal shift;cp_scene_uniform uniform;uint64_t owner;} command;
typedef struct {command *commands;size_t count,capacity;unsigned char *data;size_t used,data_capacity;} buffer;
enum {SCROLL_SLOTS=16,SCROLL_DEPTH=16};
typedef struct {uint64_t id,stamp,generation;buffer saved;uint32_t *pixels;size_t capacity;cp_irect viewport;float x,y;uint32_t background;int width,height;float scale;bool valid;} scroll_cache;
typedef struct {uint64_t id;size_t first;cp_irect viewport;float x,y;bool nested,whole;} scroll_group;
struct cp_scene {buffer previous,current,overlay;cp_canvas *canvas;uint32_t *pixels;int width,height,stride;float scale;bool valid,failed,direct,active,parallel_only;uint64_t allocations;cp_scene_stats stats;unsigned threads,tile_size;unsigned char *dirty;size_t dirty_capacity;scroll_cache scroll[SCROLL_SLOTS];scroll_group groups[SCROLL_DEPTH];unsigned group_depth,overlay_depth;uint64_t overlay_owners[SCROLL_DEPTH];uint64_t frame,cache_generation;size_t scroll_budget;};
static int lo(int a,int b){return a<b?a:b;}static int hi(int a,int b){return a>b?a:b;}
static cp_irect cut(cp_irect a,cp_irect b){return (cp_irect){hi(a.x0,b.x0),hi(a.y0,b.y0),lo(a.x1,b.x1),lo(a.y1,b.y1)};}
static bool empty(cp_irect a){return a.x0>=a.x1||a.y0>=a.y1;}
static cp_irect unite(cp_irect a,cp_irect b){if(empty(a))return b;if(empty(b))return a;return (cp_irect){lo(a.x0,b.x0),lo(a.y0,b.y0),hi(a.x1,b.x1),hi(a.y1,b.y1)};}
static bool contains(cp_irect a,cp_irect b){return a.x0<=b.x0&&a.y0<=b.y0&&a.x1>=b.x1&&a.y1>=b.y1;}
static bool same_rect(cp_irect a,cp_irect b){return a.x0==b.x0&&a.y0==b.y0&&a.x1==b.x1&&a.y1==b.y1;}
cp_scene *cp_scene_create(void){cp_scene *s=calloc(1,sizeof *s);if(s){s->tile_size=128;s->scroll_budget=32u*1024u*1024u;}return s;}
static void free_buffer(buffer *b){free(b->commands);free(b->data);}
static void free_cache(scroll_cache *c){free_buffer(&c->saved);free(c->pixels);memset(c,0,sizeof *c);}
static void invalidate_scroll(cp_scene *s){for(unsigned i=0;i<SCROLL_SLOTS;i++)s->scroll[i].valid=false;}
static size_t cache_bytes(const cp_scene *s){size_t bytes=0;for(unsigned i=0;i<SCROLL_SLOTS;i++){const scroll_cache *c=s->scroll+i;bytes+=c->capacity*4+c->saved.capacity*sizeof(command)+c->saved.data_capacity;}return bytes;}
bool cp_scene_set_scroll_cache_budget(cp_scene *s,size_t bytes){if(!s||s->active)return false;for(unsigned i=0;i<SCROLL_SLOTS;i++)free_cache(s->scroll+i);s->scroll_budget=bytes;s->valid=false;return true;}
void cp_scene_dispose(cp_scene *s){if(!s)return;if(s->active&&s->canvas)s->canvas->recorder=NULL;free_buffer(&s->previous);free_buffer(&s->current);free_buffer(&s->overlay);for(unsigned i=0;i<SCROLL_SLOTS;i++)free_cache(s->scroll+i);free(s->dirty);free(s);}
void cp_scene_invalidate(cp_scene *s){if(s){s->valid=false;invalidate_scroll(s);}}
bool cp_scene_begin(cp_scene *s,cp_canvas *c){
    if(!s||!c||s->active||c->recorder)return false;
    if(s->pixels!=c->pixels||s->width!=c->width||s->height!=c->height||s->stride!=c->stride||s->scale!=c->scale)s->valid=false;
    s->frame++;s->group_depth=0;s->overlay_depth=0;
    s->canvas=c;s->pixels=c->pixels;s->width=c->width;s->height=c->height;s->stride=c->stride;s->scale=c->scale;
    s->current.count=s->current.used=0;s->overlay.count=s->overlay.used=0;s->failed=s->direct=false;s->active=true;s->parallel_only=true;s->stats=(cp_scene_stats){0};c->recorder=s;return true;
}
void cp_scene_overlay_begin(cp_canvas *c){cp_scene *s=c?c->recorder:NULL;if(s&&s->active&&s->overlay_depth<SCROLL_DEPTH){s->overlay_owners[s->overlay_depth]=s->overlay_depth?s->overlay_owners[s->overlay_depth-1]:0;s->overlay_depth++;}}
void cp_scene_overlay_end(cp_canvas *c){cp_scene *s=c?c->recorder:NULL;if(s&&s->active&&s->overlay_depth)s->overlay_depth--;}
void cp_scene_overlay_set_owner(cp_canvas *c,uint64_t owner){cp_scene *s=c?c->recorder:NULL;if(s&&s->active&&s->overlay_depth)s->overlay_owners[s->overlay_depth-1]=owner;}
bool cp_scene_has_recorder(const cp_canvas *c){const cp_scene *s=c?c->recorder:NULL;return s&&s->active;}
size_t cp_scene_overlay_mark(const cp_canvas *c){const cp_scene *s=c?c->recorder:NULL;return (s&&s->active)?s->overlay.count:0;}
static bool ensure_u32(uint32_t **p,size_t *cap,size_t need){
    if(need<=*cap)return true;if(need>SIZE_MAX/4)return false;uint32_t *n=realloc(*p,need*4);if(!n)return false;*p=n;*cap=need;return true;
}
static bool capture_commands_to_layer(cp_scene *s,const buffer *src,size_t from,size_t to,uint64_t owner_filter,cp_rect bounds,cp_layer *out,cp_rect *out_rect){
    if(!s||!src||!out||from>to||to>src->count||!isfinite(s->scale)||s->scale<=0)return false;
    float sc=s->scale;
    int x0=hi(0,(int)floorf(bounds.x*sc)),y0=hi(0,(int)floorf(bounds.y*sc));
    int x1=lo(s->width,(int)ceilf((bounds.x+bounds.w)*sc)),y1=lo(s->height,(int)ceilf((bounds.y+bounds.h)*sc));
    int lw=x1-x0,lh=y1-y0;if(lw<1||lh<1||(size_t)lw>SIZE_MAX/4/(size_t)lh)return false;
    size_t ncmds=0;for(size_t i=from;i<to;i++)if(!owner_filter||src->commands[i].owner==owner_filter)ncmds++;
    if(!ncmds)return false;
    size_t count=(size_t)lw*(size_t)lh;
    if(!ensure_u32(&out->pixels,&out->capacity,count)||!ensure_u32(&out->scratch,&out->scratch_capacity,count))return false;
    for(size_t i=0;i<count;i++){out->pixels[i]=0xff000000u;out->scratch[i]=0xffffffffu;}
    cp_irect box={x0,y0,x1,y1};
    cp_canvas ca={out->pixels,s->width,s->height,lw,sc,box,NULL,x0,y0};
    cp_canvas cb={out->scratch,s->width,s->height,lw,sc,box,NULL,x0,y0};
    for(size_t i=from;i<to;i++){
        const command *cmd=src->commands+i;if(owner_filter&&cmd->owner!=owner_filter)continue;
        cp_irect rc=cut(cmd->clip,box);if(empty(rc)||empty(cut(cmd->bounds,box)))continue;
        const void *payload=src->data?src->data+cmd->offset:NULL;
        ca.clip=rc;cmd->draw(&ca,cmd->user,payload,cmd->bytes);
        cb.clip=rc;cmd->draw(&cb,cmd->user,payload,cmd->bytes);
    }
    for(size_t i=0;i<count;i++){
        uint32_t bp=out->pixels[i],wp=out->scratch[i];
        if(bp==0xff000000u&&wp==0xffffffffu){out->pixels[i]=0u;continue;}
        if(bp==wp){out->pixels[i]=bp|0xff000000u;continue;}
        unsigned bg=(bp>>8)&255u,wg=(wp>>8)&255u,alpha=255u-(wg>bg?wg-bg:0u);
        unsigned c_b=bp&255u,c_g=bg,c_r=(bp>>16)&255u;
        out->pixels[i]=(alpha<<24)|((c_r<alpha?c_r:alpha)<<16)|((c_g<alpha?c_g:alpha)<<8)|(c_b<alpha?c_b:alpha);
    }
    out->width=lw;out->height=lh;out->scale=sc;
    if(out_rect)*out_rect=(cp_rect){(float)x0/sc,(float)y0/sc,(float)lw/sc,(float)lh/sc};
    return true;
}
bool cp_scene_overlay_capture_current(cp_canvas *c,size_t from_cmd,cp_rect bounds,cp_layer *out,cp_rect *out_rect){
    cp_scene *s=c?c->recorder:NULL;if(!s||!s->active||from_cmd>s->overlay.count)return false;
    bool ok=capture_commands_to_layer(s,&s->overlay,from_cmd,s->overlay.count,0,bounds,out,out_rect);
    s->overlay.count=from_cmd;
    s->overlay.used=from_cmd?s->overlay.commands[from_cmd-1].offset+s->overlay.commands[from_cmd-1].bytes:0;
    return ok;
}
bool cp_scene_overlay_capture_previous(cp_canvas *c,uint64_t owner,cp_rect bounds,cp_layer *out,cp_rect *out_rect){
    cp_scene *s=c?c->recorder:NULL;if(!s||!s->active||!s->valid||s->direct||!owner)return false;
    return capture_commands_to_layer(s,&s->previous,0,s->previous.count,owner,bounds,out,out_rect);
}
static bool flush_overlay(cp_scene *s){
    s->overlay_depth=0;if(!s->overlay.count)return true;
    buffer *dst=&s->current,*src=&s->overlay;
    if(dst->used>SIZE_MAX-15){s->failed=true;src->count=src->used=0;return false;}
    size_t base=(dst->used+15)&~(size_t)15;
    if(src->count>SIZE_MAX-dst->count||src->used>SIZE_MAX-base){s->failed=true;src->count=src->used=0;return false;}
    size_t need_cmds=dst->count+src->count,need_data=base+src->used;
    if(need_cmds>dst->capacity){size_t cap=need_cmds<=SIZE_MAX/2?need_cmds*2:need_cmds;if(cap>SIZE_MAX/sizeof(command))cap=need_cmds;command *p=realloc(dst->commands,cap*sizeof *p);if(!p){s->failed=true;src->count=src->used=0;return false;}dst->commands=p;dst->capacity=cap;s->allocations++;}
    if(need_data>dst->data_capacity){size_t cap=need_data<=SIZE_MAX/2?need_data*2:need_data;unsigned char *p=realloc(dst->data,cap);if(!p){s->failed=true;src->count=src->used=0;return false;}dst->data=p;dst->data_capacity=cap;s->allocations++;}
    if(src->used)memcpy(dst->data+base,src->data,src->used);
    for(size_t i=0;i<src->count;i++){command c=src->commands[i];c.offset+=base;dst->commands[dst->count++]=c;}
    dst->used=need_data;src->count=src->used=0;return true;
}
static bool record(cp_canvas *c,cp_scene_draw draw,void *user,cp_irect bounds,bool opaque,const void *data,size_t bytes,const void *extra,size_t more,bool parallel,cp_scene_shift_equal shift,cp_scene_uniform uniform){
    cp_scene *s=c?c->recorder:NULL;if(!s)return false;
    if(s->failed)return true;
    buffer *b=s->overlay_depth?&s->overlay:&s->current;bounds=cut(bounds,cut(c->clip,(cp_irect){0,0,c->width,c->height}));if(empty(bounds))return true;
    if(!draw||(bytes&&!data)||(more&&!extra)||bytes>SIZE_MAX-more||b->used>SIZE_MAX-15){s->failed=true;return true;}
    size_t offset=(b->used+15)&~(size_t)15,total=bytes+more;if(total>SIZE_MAX-offset){s->failed=true;return true;}
    if(b->count==b->capacity){size_t cap=b->capacity?b->capacity*2:128;if(cap<b->capacity||cap>SIZE_MAX/sizeof(command)){s->failed=true;return true;}command *p=realloc(b->commands,cap*sizeof *p);if(!p){s->failed=true;return true;}b->commands=p;b->capacity=cap;s->allocations++;}
    if(offset+total>b->data_capacity){size_t cap=offset+total;if(cap<SIZE_MAX/2)cap*=2;unsigned char *p=realloc(b->data,cap);if(!p){s->failed=true;return true;}b->data=p;b->data_capacity=cap;s->allocations++;}
    if(bytes)memcpy(b->data+offset,data,bytes);if(more)memcpy(b->data+offset+bytes,extra,more);
    uint64_t owner=s->overlay_depth?s->overlay_owners[s->overlay_depth-1]:0;
    b->commands[b->count++]=(command){draw,user,bounds,c->clip,offset,total,opaque,parallel,shift,uniform,owner};b->used=offset+total;if(!parallel)s->parallel_only=false;return true;
}
void cp_scene_set_threads(cp_scene *s,unsigned threads){if(s)s->threads=threads>16?16:threads;}
bool cp_scene_set_tile_size(cp_scene *s,unsigned pixels){if(!s||s->active||(pixels&&(pixels<16||pixels>512)))return false;s->tile_size=pixels;return true;}
bool cp_scene_record(cp_canvas *c,cp_scene_draw draw,void *user,cp_irect bounds,bool opaque,const void *data,size_t bytes,const void *extra,size_t more){return record(c,draw,user,bounds,opaque,data,bytes,extra,more,false,NULL,NULL);}
bool cp_scene_record_parallel(cp_canvas *c,cp_scene_draw draw,void *user,cp_irect bounds,bool opaque,const void *data,size_t bytes,const void *extra,size_t more){return record(c,draw,user,bounds,opaque,data,bytes,extra,more,true,NULL,NULL);}
bool cp_scene_record_builtin(cp_canvas *c,cp_scene_draw draw,void *user,cp_irect bounds,bool opaque,const void *data,size_t bytes,const void *extra,size_t more,cp_scene_shift_equal shift,cp_scene_uniform uniform){return record(c,draw,user,bounds,opaque,data,bytes,extra,more,true,shift,uniform);}
static bool equal(const buffer *a,size_t ai,const buffer *b,size_t bi){
    const command *x=a->commands+ai,*y=b->commands+bi;return x->draw==y->draw&&!memcmp(&x->user,&y->user,sizeof x->user)&&x->opaque==y->opaque&&x->parallel==y->parallel&&same_rect(x->bounds,y->bounds)&&same_rect(x->clip,y->clip)&&x->bytes==y->bytes&&(!x->bytes||!memcmp(a->data+x->offset,b->data+y->offset,x->bytes));
}
static void replay(cp_scene *s,cp_irect damage){
    cp_canvas *c=s->canvas;cp_irect clip=c->clip;c->recorder=NULL;
    buffer *b=&s->current;
    for(size_t i=0;i<b->count;i++){
        command *cmd=b->commands+i;cp_irect seen=cut(cmd->bounds,damage);if(empty(seen)){s->stats.skipped++;continue;}
        /* Search only a bounded suffix. Missing an occluder costs drawing time,
         * never correctness. Translucent/rounded commands cannot hide a rect. */
        bool covered=false;size_t stop=i+65;if(stop>b->count)stop=b->count;
        for(size_t j=i+1;j<stop;j++){command *later=b->commands+j;if(later->opaque&&contains(later->bounds,seen)){covered=true;break;}}
        if(covered){s->stats.skipped++;continue;}
        c->clip=cut(cmd->clip,damage);cmd->draw(c,cmd->user,b->data?b->data+cmd->offset:NULL,cmd->bytes);s->stats.executed++;
    }
    c->clip=clip;
}
enum {MAX_DAMAGE_REGIONS=128,MAX_RASTER_TASKS=256};
typedef struct {cp_irect rects[MAX_DAMAGE_REGIONS];size_t count;} damage_regions;
static uint64_t pixels(cp_irect r){return empty(r)?0:(uint64_t)(r.x1-r.x0)*(uint64_t)(r.y1-r.y0);}
static bool parallel_safe(const cp_scene *s){return s->parallel_only;}
cp_scene_worker_stats cp_scene_workers_stats(void){cp_parallel_stats p=cp_parallel_get_stats();return (cp_scene_worker_stats){p.objects,p.creations};}
void cp_scene_workers_trim(void){cp_parallel_trim();}
typedef struct {const cp_scene *base_scene;const cp_irect *tasks;uint64_t executed[16];uint64_t skipped[16];} raster_job_ctx;
static void raster_task_cb(size_t idx,unsigned slot,void *user){
    raster_job_ctx *job=user;
    cp_canvas canvas=*job->base_scene->canvas;canvas.recorder=NULL;
    cp_scene sc=*job->base_scene;sc.canvas=&canvas;sc.stats=(cp_scene_stats){0};
    replay(&sc,job->tasks[idx]);
    job->executed[slot]+=sc.stats.executed;
    job->skipped[slot]+=sc.stats.skipped;
}
static void raster(cp_scene *s,const damage_regions *regions){
    uint64_t area=0;for(size_t i=0;i<regions->count;i++)area+=pixels(regions->rects[i]);s->stats.regions=regions->count;s->stats.raster_pixels+=area;s->stats.workers=1;
#ifdef _WIN32
    unsigned workers=s->threads;
    if(!workers){
        if(s->stats.scroll_reused>0){
            if(area>=4u*1024u*1024u){workers=GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);if(workers>4)workers=4;}
        }else if(area>=262144){
            size_t dirty_cmds=0;
            for(size_t i=0;i<s->current.count;i++){
                if(!empty(cut(s->current.commands[i].bounds,s->stats.damage))){if(++dirty_cmds>=12)break;}
            }
            if(dirty_cmds>=12){workers=GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);if(workers>4)workers=4;}
        }
    }
    if(workers>16)workers=16;if(area<workers)workers=(unsigned)area;
    if(workers>1&&parallel_safe(s)){
        cp_irect tasks[MAX_RASTER_TASKS];size_t count=regions->count;memcpy(tasks,regions->rects,count*sizeof *tasks);
        /* Preserve equal-fraction band boundaries for a single rectangle.
         * Recursive midpoint rounding shifts some seams by one pixel and
         * can replay an extra complete row of commands at those seams. */
        if(count==1&&(unsigned)(tasks[0].y1-tasks[0].y0)>=workers){cp_irect whole=tasks[0];for(unsigned i=0;i<workers;i++){tasks[i]=whole;tasks[i].y0=whole.y0+(int)((int64_t)(whole.y1-whole.y0)*i/workers);tasks[i].y1=whole.y0+(int)((int64_t)(whole.y1-whole.y0)*(i+1)/workers);}count=workers;}
        while(count<(size_t)workers&&count<MAX_RASTER_TASKS){size_t best=SIZE_MAX;uint64_t largest=0;for(size_t i=0;i<count;i++){uint64_t a=pixels(tasks[i]);if(a>largest&&(tasks[i].y1-tasks[i].y0>1||tasks[i].x1-tasks[i].x0>1)){best=i;largest=a;}}if(best==SIZE_MAX)break;cp_irect a=tasks[best],b=a;if(a.y1-a.y0>1){int split=a.y0+(a.y1-a.y0)/2;a.y1=split;b.y0=split;}else{int split=a.x0+(a.x1-a.x0)/2;a.x1=split;b.x0=split;}tasks[best]=a;tasks[count++]=b;}
        raster_job_ctx job={s,tasks,{0},{0}};
        unsigned used=cp_parallel_run(workers,count,raster_task_cb,&job);
        for(unsigned w=0;w<16;w++){s->stats.executed+=job.executed[w];s->stats.skipped+=job.skipped[w];}
        s->stats.workers=used?used:1;return;
    }
#endif
    for(size_t i=0;i<regions->count;i++)replay(s,regions->rects[i]);
}
static bool tile_grid(cp_scene *s,size_t *columns,size_t *rows,size_t *count){
    if(!s->tile_size||s->width<=0||s->height<=0)return false;*columns=((size_t)s->width-1)/s->tile_size+1;*rows=((size_t)s->height-1)/s->tile_size+1;
    if(*columns>SIZE_MAX/ *rows)return false;*count=*columns* *rows;s->stats.tiles=*count;if(*count>1048576)return false;
    if(*count>s->dirty_capacity){unsigned char *p=realloc(s->dirty,*count);if(!p)return false;s->dirty=p;s->dirty_capacity=*count;s->allocations++;}memset(s->dirty,0,*count);return true;
}
static void mark_tiles(cp_scene *s,cp_irect r,size_t columns){r=cut(r,(cp_irect){0,0,s->width,s->height});if(empty(r))return;size_t x0=(size_t)r.x0/s->tile_size,x1=((size_t)r.x1-1)/s->tile_size,y0=(size_t)r.y0/s->tile_size,y1=((size_t)r.y1-1)/s->tile_size;for(size_t y=y0;y<=y1;y++)memset(s->dirty+y*columns+x0,1,x1-x0+1);}
static bool coalesce(cp_scene *s,size_t columns,size_t rows,damage_regions *regions){
    for(size_t y=0;y<rows;y++)for(size_t x=0;x<columns;){if(!s->dirty[y*columns+x]){x++;continue;}size_t from=x;while(x<columns&&s->dirty[y*columns+x])x++;
        cp_irect r={(int)(from*s->tile_size),(int)(y*s->tile_size),(int)(x*s->tile_size),(int)((y+1)*s->tile_size)};if(r.x1>s->width)r.x1=s->width;if(r.y1>s->height)r.y1=s->height;bool merged=false;
        for(size_t i=regions->count;i>0;i--){cp_irect *old=regions->rects+i-1;if(old->y1==r.y0&&old->x0==r.x0&&old->x1==r.x1){old->y1=r.y1;merged=true;break;}}
        if(!merged){if(regions->count==MAX_DAMAGE_REGIONS)return false;regions->rects[regions->count++]=r;}
    }return true;
}
void cp_scene_direct(cp_canvas *c){
    cp_scene *s=c?c->recorder:NULL;if(!s)return;flush_overlay(s);invalidate_scroll(s);s->direct=true;s->valid=false;s->stats.fallback=true;
    s->stats.damage=(cp_irect){0,0,c->width,c->height};s->stats.regions=1;s->stats.workers=1;s->stats.raster_pixels=pixels(s->stats.damage);if(!s->failed)replay(s,s->stats.damage);c->recorder=NULL;
}
bool cp_scene_replay(cp_scene *s,cp_canvas *canvas){
    if(!s||!canvas||s->active||!s->valid||canvas->recorder||canvas->width!=s->width||canvas->height!=s->height||canvas->scale!=s->scale)return false;
    buffer current=s->current;s->current=s->previous;cp_canvas *original=s->canvas;cp_scene_stats stats=s->stats;s->canvas=canvas;
    replay(s,canvas->clip);s->canvas=original;s->current=current;s->stats=stats;return true;
}
bool cp_scene_end(cp_scene *s,cp_scene_stats *out){
    if(!s||!s->active)return false;if(s->group_depth){s->group_depth=0;invalidate_scroll(s);s->valid=false;}flush_overlay(s);cp_canvas *c=s->canvas;c->recorder=NULL;s->stats.commands=s->current.count;
    if(s->failed){s->valid=false;s->active=false;if(out)*out=s->stats;return false;}
    if(!s->direct){
        cp_irect damage={0};size_t count=s->current.count>s->previous.count?s->current.count:s->previous.count;damage_regions regions={0};size_t columns=0,rows=0,tiles=0;
        bool tiled=false,tile_checked=false,tile_eligible=s->valid&&parallel_safe(s)&&s->tile_size!=0;
        if(!s->valid)damage=(cp_irect){0,0,c->width,c->height};
        else for(size_t i=0;i<count;i++){
            if(i<s->current.count&&i<s->previous.count&&equal(&s->current,i,&s->previous,i))continue;
            if(!tile_checked){tile_checked=true;tiled=tile_eligible&&tile_grid(s,&columns,&rows,&tiles);}
            if(i<s->current.count){cp_irect r=s->current.commands[i].bounds;damage=unite(damage,r);if(tiled)mark_tiles(s,r,columns);}
            if(i<s->previous.count){cp_irect r=s->previous.commands[i].bounds;damage=unite(damage,r);if(tiled)mark_tiles(s,r,columns);}
        }
        s->stats.damage=cut(damage,(cp_irect){0,0,c->width,c->height});
        if(!empty(s->stats.damage)){
            if(tiled)for(size_t i=0;i<tiles;i++)s->stats.dirty_tiles+=s->dirty[i]!=0;
            if(!tiled||!coalesce(s,columns,rows,&regions)){regions.count=1;regions.rects[0]=s->stats.damage;s->stats.tile_fallback=s->valid&&s->tile_size!=0;}
            else{uint64_t tiled_area=0;for(size_t i=0;i<regions.count;i++)tiled_area+=pixels(regions.rects[i]);/* A marginal pixel saving does not justify scanning/replaying the
                 * command stream for multiple regions and extra band seams.
                 * Require at least one eighth less raster area; otherwise keep
                 * the exact union and its stable equal-fraction worker bands. */
                uint64_t union_area=pixels(s->stats.damage);
                if(tiled_area>=union_area-union_area/8){regions.count=1;regions.rects[0]=s->stats.damage;}}
            raster(s,&regions);
        }else s->stats.skipped=s->current.count;
        s->valid=true;
    }
    buffer swap=s->previous;s->previous=s->current;s->current=swap;s->active=false;s->stats.allocations=s->allocations;
    s->stats.scroll_cache_bytes=cache_bytes(s);s->stats.retained_bytes=s->previous.capacity*sizeof(command)+s->previous.data_capacity+s->current.capacity*sizeof(command)+s->current.data_capacity;
    if(out)*out=s->stats;return true;
}

/* Scroll groups own opaque pixels, so later overlays never contaminate reuse. */
static cp_irect shifted(cp_irect r,int x,int y){return (cp_irect){r.x0+x,r.y0+y,r.x1+x,r.y1+y};}
static bool whole_pixel(float value,float scale,int *out){double n=(double)value*scale;if(!isfinite(n)||fabs(n)>16777216)return false;double r=round(n);if(fabs(n-r)>1e-4)return false;*out=(int)r;return true;}
void *cp_scene_scroll_begin(cp_canvas *c,uint64_t id,cp_rect r,float x,float y){cp_scene *s=c?c->recorder:NULL;if(!s||!s->scroll_budget||!id||s->direct||s->overlay_depth)return NULL;if(s->group_depth)s->groups[s->group_depth-1].nested=true;if(s->group_depth==SCROLL_DEPTH)return NULL;
 double lx0=floor((double)r.x*c->scale),ly0=floor((double)r.y*c->scale),lx1=ceil(((double)r.x+r.w)*c->scale),ly1=ceil(((double)r.y+r.h)*c->scale);
 bool finite_r=isfinite(lx0)&&isfinite(ly0)&&isfinite(lx1)&&isfinite(ly1)&&fabs(lx0)<=16777216&&fabs(ly0)<=16777216&&fabs(lx1)<=16777216&&fabs(ly1)<=16777216&&isfinite(x)&&isfinite(y);
 cp_irect viewport=finite_r?cut((cp_irect){(int)lx0,(int)ly0,(int)lx1,(int)ly1},cut(c->clip,(cp_irect){0,0,c->width,c->height})):(cp_irect){0};
 s->groups[s->group_depth++]=(scroll_group){id,s->current.count,viewport,x,y,false,finite_r&&!empty(viewport)};return s;}
static bool background(cp_scene *s,size_t end,cp_irect tested,uint32_t *color){bool known=false;for(size_t i=0;i<end;i++){command *c=s->current.commands+i;if(empty(cut(c->bounds,tested)))continue;uint32_t value=0;known=c->uniform&&contains(c->bounds,tested)&&c->uniform(s->current.data+c->offset,c->bytes,s->scale,tested,&value);if(known)*color=value;}return known;}
static scroll_cache *cache_slot(cp_scene *s,uint64_t id){scroll_cache *oldest=NULL;for(unsigned i=0;i<SCROLL_SLOTS;i++){scroll_cache *c=s->scroll+i;if(c->id==id)return c->stamp==s->frame?NULL:c;if(!c->id)return c;if(c->stamp!=s->frame&&(!oldest||c->stamp<oldest->stamp))oldest=c;}if(oldest){free_cache(oldest);s->valid=false;}return oldest;}
static bool room(cp_scene *s,scroll_cache *keep,size_t extra){if(extra>s->scroll_budget)return false;size_t used=cache_bytes(s);for(unsigned i=0;used>s->scroll_budget-extra&&i<SCROLL_SLOTS;i++){scroll_cache *c=s->scroll+i;if(c==keep||c->stamp==s->frame)continue;size_t before=cache_bytes(s);free_cache(c);used-=before-cache_bytes(s);s->valid=false;}return used<=s->scroll_budget-extra;}
static bool prepare_cache(cp_scene *s,scroll_cache *c,int vw,int vh,size_t count,size_t data){if(vw<=0||vh<=0||(size_t)vw>SIZE_MAX/4/(size_t)vh||count>SIZE_MAX/sizeof(command))return false;size_t image=(size_t)vw*(size_t)vh;
 /* Reject an impossible cache before allocating a large pixel plane. */
 size_t minimum=image*4,metadata=count*sizeof(command);if(metadata>SIZE_MAX-minimum||data>SIZE_MAX-minimum-metadata||minimum+metadata+data>s->scroll_budget)return false;
 if(image>c->capacity){size_t extra=(image-c->capacity)*4;if(!room(s,c,extra))return false;uint32_t *p=realloc(c->pixels,image*4);if(!p)return false;c->pixels=p;c->capacity=image;c->valid=false;s->allocations++;}
 if(count>c->saved.capacity){size_t cap=count<=SIZE_MAX/2?count*2:count;if(cap>SIZE_MAX/sizeof(command))return false;size_t extra=(cap-c->saved.capacity)*sizeof(command);if(!room(s,c,extra)){cap=count;extra=(cap-c->saved.capacity)*sizeof(command);if(!room(s,c,extra))return false;}command *p=realloc(c->saved.commands,cap*sizeof *p);if(!p)return false;c->saved.commands=p;c->saved.capacity=cap;s->allocations++;}
 if(data>c->saved.data_capacity){size_t cap=data<=SIZE_MAX/2?data*2:data,extra=cap-c->saved.data_capacity;if(!room(s,c,extra)){cap=data;extra=cap-c->saved.data_capacity;if(!room(s,c,extra))return false;}unsigned char *p=realloc(c->saved.data,cap);if(!p)return false;c->saved.data=p;c->saved.data_capacity=cap;s->allocations++;}return true;}
static bool patch_add(damage_regions *patches,cp_irect rect){if(empty(rect))return true;
 for(size_t i=0;i<patches->count;){cp_irect p=patches->rects[i];if(rect.x0<=p.x1&&rect.x1>=p.x0&&rect.y0<=p.y1&&rect.y1>=p.y0){rect=unite(rect,p);patches->rects[i]=patches->rects[--patches->count];i=0;}else i++;}
 if(patches->count==16)return false;patches->rects[patches->count++]=rect;return true;
}
static bool cmd_shift_same(const scroll_cache *cache,const buffer *now,size_t a,size_t fb,cp_irect overlap,int dx,int dy,float scale,cp_irect *ar_out,cp_irect *br_out){
 const buffer *old=&cache->saved;const command *x=old->commands+a,*y=now->commands+fb;
 cp_irect ar=cut(shifted(x->bounds,dx,dy),overlap),br=cut(y->bounds,overlap);
 if(ar_out)*ar_out=ar;if(br_out)*br_out=br;
 return x->draw==y->draw&&x->user==y->user&&x->opaque==y->opaque&&x->parallel==y->parallel&&x->shift==y->shift&&y->shift&&same_rect(ar,br)&&same_rect(cut(shifted(x->clip,dx,dy),overlap),cut(y->clip,overlap))&&y->shift(old->data+x->offset,x->bytes,now->data+y->offset,y->bytes,dx,dy,scale,ar);
}
static bool translated(cp_scene *s,const scroll_cache *cache,size_t first,size_t count,cp_irect overlap,int dx,int dy,damage_regions *patches){size_t a=0,b=0;const buffer *old=&cache->saved,*now=&s->current;
 for(;;){cp_irect ar={0},br={0};while(a<old->count){ar=cut(shifted(old->commands[a].bounds,dx,dy),overlap);if(!empty(ar))break;a++;}while(b<count){br=cut(now->commands[first+b].bounds,overlap);if(!empty(br))break;b++;}if(a==old->count&&b==count)break;
 bool same=false;if(a<old->count&&b<count)same=cmd_shift_same(cache,now,a,first+b,overlap,dx,dy,s->scale,&ar,&br);
 if(!same&&a<old->count&&b<count){
  size_t na=a+1;while(na<old->count&&empty(cut(shifted(old->commands[na].bounds,dx,dy),overlap)))na++;
  if(na<old->count&&cmd_shift_same(cache,now,na,first+b,overlap,dx,dy,s->scale,NULL,NULL)){if(!patch_add(patches,ar))return false;a=na;continue;}
  size_t nb=b+1;while(nb<count&&empty(cut(now->commands[first+nb].bounds,overlap)))nb++;
  if(nb<count&&cmd_shift_same(cache,now,a,first+nb,overlap,dx,dy,s->scale,NULL,NULL)){if(!patch_add(patches,br))return false;b=nb;continue;}
 }
 if(!same&&(!patch_add(patches,a<old->count?ar:(cp_irect){0})||!patch_add(patches,b<count?br:(cp_irect){0})))return false;if(a<old->count)a++;if(b<count)b++;
 }
 uint64_t area=0;for(size_t i=0;i<patches->count;i++)area+=pixels(patches->rects[i]);return area<=(pixels(overlap)*3)/4;
}
static void save_commands(scroll_cache *c,const buffer *b,size_t first,size_t count,size_t base,size_t bytes){for(size_t i=0;i<count;i++){c->saved.commands[i]=b->commands[first+i];c->saved.commands[i].offset-=base;}if(bytes)memcpy(c->saved.data,b->data+base,bytes);c->saved.count=count;c->saved.used=bytes;}
static void group_raster(cp_scene *s,scroll_cache *cache,cp_irect vp,size_t first,size_t count,cp_irect area,uint32_t bg){if(empty(area))return;int vw=vp.x1-vp.x0;cp_canvas canvas={cache->pixels,s->width,s->height,vw,s->scale,area,NULL,vp.x0,vp.y0};for(int y=area.y0;y<area.y1;y++)for(int x=area.x0;x<area.x1;x++)canvas.pixels[(size_t)(y-vp.y0)*vw+(size_t)(x-vp.x0)]=bg;cp_scene replay_scene=*s;replay_scene.canvas=&canvas;replay_scene.current.commands=s->current.commands+first;replay_scene.current.count=count;replay_scene.stats=(cp_scene_stats){0};replay(&replay_scene,area);s->stats.scroll_executed+=replay_scene.stats.executed;s->stats.scroll_raster_pixels+=pixels(area);}
typedef struct {cp_irect viewport;uint64_t generation;} cache_blit;
static void replay_cache(cp_canvas *c,void *user,const void *payload,size_t bytes){(void)bytes;const scroll_cache *cache=user;const cache_blit *d=payload;cp_irect vp=d->viewport,r=cut(vp,c->clip);int vw=vp.x1-vp.x0;for(int y=r.y0;y<r.y1;y++)memcpy(c->pixels+(size_t)(y-c->origin_y)*c->stride+(size_t)(r.x0-c->origin_x),cache->pixels+(size_t)(y-vp.y0)*vw+(size_t)(r.x0-vp.x0),(size_t)(r.x1-r.x0)*4);}
void cp_scene_scroll_end(cp_canvas *canvas,void *token){cp_scene *s=token;if(!s||!s->active||s->canvas!=canvas||!s->group_depth)return;scroll_group g=s->groups[--s->group_depth];if(s->direct||s->failed)return;s->stats.scroll_groups++;size_t count=s->current.count-g.first;uint32_t bg=0;bool eligible=count!=0&&g.whole&&!g.nested&&background(s,g.first,g.viewport,&bg);
 for(size_t i=g.first;eligible&&i<s->current.count;i++){const command *cmd=s->current.commands+i;if(!cmd->shift||!contains(g.viewport,cmd->bounds))eligible=false;}
 scroll_cache *cache=cache_slot(s,g.id);if(!eligible||!cache){if(cache)cache->valid=false;s->stats.scroll_fallbacks++;return;}
 size_t base=count?s->current.commands[g.first].offset:s->current.used,end=count?s->current.commands[g.first+count-1].offset+s->current.commands[g.first+count-1].bytes:base;
 int vw=g.viewport.x1-g.viewport.x0,vh=g.viewport.y1-g.viewport.y0;
 if(!prepare_cache(s,cache,vw,vh,count,end-base)){cache->valid=false;s->stats.scroll_fallbacks++;return;}
 int dx=0,dy=0;bool reusable=cache->valid&&cache->id==g.id&&cache->width==s->width&&cache->height==s->height&&cache->scale==s->scale&&same_rect(cache->viewport,g.viewport)&&cache->background==bg&&whole_pixel(cache->x-g.x,s->scale,&dx)&&whole_pixel(cache->y-g.y,s->scale,&dy)&&abs(dx)<vw&&abs(dy)<vh;cp_irect overlap=reusable?cut(g.viewport,shifted(g.viewport,dx,dy)):(cp_irect){0};
 damage_regions patches={0};reusable=reusable&&translated(s,cache,g.first,count,overlap,dx,dy,&patches);if(reusable){s->stats.scroll_reused++;if(dx||dy){int vx0=g.viewport.x0,vy0=g.viewport.y0,from=dy>0?overlap.y1-1:overlap.y0,to=dy>0?overlap.y0-1:overlap.y1,step=dy>0?-1:1;for(int y=from;y!=to;y+=step)memmove(cache->pixels+(size_t)(y-vy0)*vw+(size_t)(overlap.x0-vx0),cache->pixels+(size_t)(y-dy-vy0)*vw+(size_t)(overlap.x0-dx-vx0),(size_t)(overlap.x1-overlap.x0)*4);s->stats.scroll_copied_pixels+=pixels(overlap);group_raster(s,cache,g.viewport,g.first,count,(cp_irect){g.viewport.x0,g.viewport.y0,g.viewport.x1,overlap.y0},bg);group_raster(s,cache,g.viewport,g.first,count,(cp_irect){g.viewport.x0,overlap.y1,g.viewport.x1,g.viewport.y1},bg);group_raster(s,cache,g.viewport,g.first,count,(cp_irect){g.viewport.x0,overlap.y0,overlap.x0,overlap.y1},bg);group_raster(s,cache,g.viewport,g.first,count,(cp_irect){overlap.x1,overlap.y0,g.viewport.x1,overlap.y1},bg);}for(size_t i=0;i<patches.count;i++){group_raster(s,cache,g.viewport,g.first,count,patches.rects[i],bg);s->stats.scroll_patch_pixels+=pixels(patches.rects[i]);}s->stats.scroll_patch_regions+=patches.count;}
 else{s->stats.scroll_fallbacks++;group_raster(s,cache,g.viewport,g.first,count,g.viewport,bg);}save_commands(cache,&s->current,g.first,count,base,end-base);cache->id=g.id;cache->stamp=s->frame;cache->width=s->width;cache->height=s->height;cache->scale=s->scale;cache->viewport=g.viewport;cache->x=g.x;cache->y=g.y;cache->background=bg;cache->valid=true;if(!reusable||dx||dy||patches.count)cache->generation=++s->cache_generation;
 s->current.count=g.first;s->current.used=g.first?s->current.commands[g.first-1].offset+s->current.commands[g.first-1].bytes:0;cache_blit data;memset(&data,0,sizeof data);data.viewport=g.viewport;data.generation=cache->generation;cp_irect clip=canvas->clip;canvas->clip=g.viewport;record(canvas,replay_cache,cache,g.viewport,true,&data,sizeof data,NULL,0,true,NULL,NULL);canvas->clip=clip;}
