/* Flex/tree C adaptation based on CPUI layout.rs. Apache-2.0.
 * Preorder nodes, bottom-up fit, top-down growth and final placement.
 */
#include "c_port_layout.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
static float minf(float a,float b){return a<b?a:b;}
static float maxf(float a,float b){return a>b?a:b;}
static bool detached(const cp_box_node *n){return n->style.place.kind!=CP_IN_FLOW;}
static bool along(const cp_box_node *n,int axis){return (n->style.direction==CP_ROW&&axis==0)||(n->style.direction==CP_COLUMN&&axis==1);}
static float get(const cp_box_node *n,int axis){return axis?n->rect.h:n->rect.w;}
static void set(cp_box_node *n,int axis,float v){if(axis)n->rect.h=v;else n->rect.w=v;}
static cp_sizing sizing(const cp_box_node *n,int axis){return axis?n->style.height:n->style.width;}
static float pad(const cp_box_style *s,int axis){return axis?s->padding.top+s->padding.bottom:s->padding.left+s->padding.right;}
static float gap(const cp_box_style *s,int axis){return axis?(s->gap_y>=0?s->gap_y:s->gap):(s->gap_x>=0?s->gap_x:s->gap);}
static float limit(const cp_box_node *n,int axis,float v){
    float lo=axis?n->style.min_height:n->style.min_width,hi=axis?n->style.max_height:n->style.max_width;
    return maxf(lo,minf(v,hi));
}
cp_sizing cp_fixed(float x){return (cp_sizing){CP_FIXED,x};}
cp_sizing cp_grow(float x){return (cp_sizing){CP_GROW,x};}
cp_sizing cp_percent(float x){return (cp_sizing){CP_PERCENT,x};}
cp_box_style cp_style(cp_direction direction){
    cp_box_style s={0};s.direction=direction;s.max_width=s.max_height=FLT_MAX;s.cross=direction==CP_ROW?CP_CENTER:CP_START;s.gap_x=s.gap_y=-1;s.col_span=1;return s;
}
bool cp_boxes_init(cp_boxes *b,size_t reserve){
    if(!b||reserve>UINT32_MAX||reserve>SIZE_MAX/sizeof(cp_box_node))return false;
    *b=(cp_boxes){0};if(!reserve)reserve=32;b->nodes=malloc(reserve*sizeof *b->nodes);if(!b->nodes)return false;b->capacity=reserve;return true;
}
void cp_boxes_dispose(cp_boxes *b){if(b){free(b->nodes);*b=(cp_boxes){0};}}
static uint32_t append(cp_boxes *b,cp_box_style s,float w,float h){
    if(b->failed||b->count>=UINT32_MAX){b->failed=true;return CP_BOX_NONE;}
    if(b->count==b->capacity){
        size_t cap=b->capacity?b->capacity*2:32;
        if(cap>UINT32_MAX||cap>SIZE_MAX/sizeof *b->nodes){b->failed=true;return CP_BOX_NONE;}
        cp_box_node *nodes=realloc(b->nodes,cap*sizeof *nodes);if(!nodes){b->failed=true;return CP_BOX_NONE;}b->nodes=nodes;b->capacity=cap;
    }
    uint32_t ix=(uint32_t)b->count++;
    b->nodes[ix]=(cp_box_node){.style=s,.content_w=w,.content_h=h,.baseline=-1,.parent=CP_BOX_NONE,.first=CP_BOX_NONE,.last=CP_BOX_NONE,.next=CP_BOX_NONE};
    if(b->depth){
        uint32_t parent=b->stack[b->depth-1];cp_box_node *p=b->nodes+parent;b->nodes[ix].parent=parent;
        if(p->last==CP_BOX_NONE)p->first=ix;else b->nodes[p->last].next=ix;p->last=ix;
    }return ix;
}
static bool valid_style(cp_box_style s){
    return s.direction>=CP_ROW&&s.direction<=CP_STACK&&s.width.kind>=CP_FIT&&s.width.kind<=CP_PERCENT&&s.height.kind>=CP_FIT&&s.height.kind<=CP_PERCENT&&
        isfinite(s.width.value)&&isfinite(s.height.value)&&isfinite(s.min_width)&&isfinite(s.min_height)&&isfinite(s.max_width)&&isfinite(s.max_height)&&
        isfinite(s.gap)&&isfinite(s.gap_x)&&isfinite(s.gap_y)&&isfinite(s.aspect_ratio)&&isfinite(s.column_min)&&
        isfinite(s.padding.left)&&isfinite(s.padding.right)&&isfinite(s.padding.top)&&isfinite(s.padding.bottom)&&
        isfinite(s.offset_x)&&isfinite(s.offset_y)&&isfinite(s.layout_priority)&&s.col_span<=1000000&&s.columns<=1000000;
}
bool cp_boxes_begin(cp_boxes *b,cp_rect bounds){
    if(!b||!isfinite(bounds.x)||!isfinite(bounds.y)||!isfinite(bounds.w)||!isfinite(bounds.h)||bounds.w<0||bounds.h<0)return false;
    b->count=0;b->depth=0;b->failed=false;cp_box_style root=cp_style(CP_COLUMN);root.width=cp_fixed(bounds.w);root.height=cp_fixed(bounds.h);
    if(append(b,root,0,0)==CP_BOX_NONE)return false;b->nodes[0].rect=bounds;b->stack[b->depth++]=0;return true;
}
uint32_t cp_box_open(cp_boxes *b,cp_box_style s){
    if(!b||!b->depth||b->depth>=128||!valid_style(s)){if(b)b->failed=true;return CP_BOX_NONE;}
    uint32_t ix=append(b,s,0,0);if(ix!=CP_BOX_NONE)b->stack[b->depth++]=ix;return ix;
}
bool cp_box_close(cp_boxes *b){if(!b||b->depth<=1)return false;b->depth--;return true;}
uint32_t cp_box_leaf(cp_boxes *b,cp_box_style s,float w,float h){
    if(!b||!b->depth||!valid_style(s)||!isfinite(w)||!isfinite(h)||w<0||h<0){if(b)b->failed=true;return CP_BOX_NONE;}return append(b,s,w,h);
}
uint32_t cp_box_text(cp_boxes *b,cp_box_style s,float w,float h,float minimum,float baseline){
    if(!isfinite(minimum)||!isfinite(baseline)||minimum<0){if(b)b->failed=true;return CP_BOX_NONE;}
    uint32_t ix=cp_box_leaf(b,s,w,h);if(ix!=CP_BOX_NONE){b->nodes[ix].shrink=true;b->nodes[ix].min_content=minimum;b->nodes[ix].baseline=baseline;}return ix;
}
const cp_box_node *cp_box_get(const cp_boxes *b,uint32_t ix){return b&&ix<b->count?b->nodes+ix:NULL;}
bool cp_box_content_height(cp_boxes *b,uint32_t ix,float h){if(!b||ix>=b->count||!isfinite(h)||h<0)return false;b->nodes[ix].content_h=h;return true;}
static void fit(cp_boxes *b,int axis){
    for(size_t i=b->count;i-->0;){
        cp_box_node *n=b->nodes+i;float sum=0,big=0,min_sum=0,min_big=0,above=0,below=0,lines=0,line_big=0;uint32_t count=0,line=0;bool shrink=false;
        for(uint32_t j=n->first;j!=CP_BOX_NONE;j=b->nodes[j].next){
            cp_box_node *c=b->nodes+j;if(detached(c))continue;float v=get(c,axis);
            if(c->line!=line){lines+=line_big+gap(&n->style,1);line_big=0;line=c->line;}
            line_big=maxf(line_big,v);sum+=v;big=maxf(big,v);min_sum+=c->min_w;min_big=maxf(min_big,c->min_w);shrink|=c->shrink;count++;
            cp_align ca=c->style.has_align_self?c->style.align_self:n->style.cross;
            if(axis==1&&n->style.direction==CP_ROW&&!n->style.wrap&&ca==CP_BASELINE){float baseline=c->baseline>=0?c->baseline+c->style.padding.top:v;above=maxf(above,baseline);below=maxf(below,v-baseline);}
        }
        float inner=axis?n->content_h:n->content_w,min_inner=n->shrink?n->min_content:inner;
        float gaps=gap(&n->style,along(n,1)?1:0)*(count?count-1:0);
        if(count){
            if(n->style.clip){inner=0;min_inner=0;}
            else if(axis==1&&n->style.direction==CP_ROW&&n->style.wrap){inner=lines+line_big;min_inner=inner;}
            else if(along(n,axis)){inner=sum+gaps;min_inner=min_sum+gaps;}
            else{inner=maxf(big,above+below);min_inner=min_big;}
        }
        cp_sizing s=sizing(n,axis);float v=inner+pad(&n->style,axis),mv=min_inner+pad(&n->style,axis);
        bool fixed=s.kind==CP_FIXED;
        if(fixed)v=mv=s.value;
        else if(n->style.aspect_ratio>0){
            if(axis==1)v=mv=n->rect.w/n->style.aspect_ratio;
            else if(n->style.height.kind==CP_FIXED)v=mv=n->style.height.value*n->style.aspect_ratio;
        }
        set(n,axis,limit(n,axis,v));
        if(axis==0){n->min_w=limit(n,axis,mv);n->shrink=!fixed&&(shrink||(!count&&n->shrink)||(n->style.wrap&&count));}
    }
}
static bool grower(const cp_box_node *c,int axis){cp_sizing s=sizing(c,axis);return !detached(c)&&!c->frozen&&s.kind==CP_GROW&&s.value>0;}
static void share(cp_boxes *b,uint32_t first,uint32_t end,int axis,float avail,float weight){
    while(weight>0){
        float unit=avail/weight,excess=0;
        for(uint32_t j=first;j!=end;j=b->nodes[j].next){cp_box_node *c=b->nodes+j;if(grower(c,axis)){
            float target=unit*sizing(c,axis).value,floor=axis==0&&c->shrink?c->min_w:get(c,axis);
            float hi=axis?c->style.max_height:c->style.max_width;excess+=maxf(floor,minf(target,hi))-target;}}
        if(fabsf(excess)<0.00001f)break;
        bool froze=false;
        for(uint32_t j=first;j!=end;j=b->nodes[j].next){cp_box_node *c=b->nodes+j;if(grower(c,axis)){
            float w=sizing(c,axis).value,target=unit*w,floor=axis==0&&c->shrink?c->min_w:get(c,axis),hi=axis?c->style.max_height:c->style.max_width;
            float value=maxf(floor,minf(target,hi)),violation=value-target;
            if((excess>0&&violation>0)||(excess<0&&violation<0)){c->frozen=true;set(c,axis,value);avail-=value;weight-=w;froze=true;}}}
        if(!froze)break;
    }
    if(weight<=0)return;float unit=maxf(avail,0)/weight;
    for(uint32_t j=first;j!=end;j=b->nodes[j].next){cp_box_node *c=b->nodes+j;if(grower(c,axis))set(c,axis,limit(c,axis,unit*sizing(c,axis).value));}
}
static void shrink(cp_boxes *b,cp_box_node *n,float avail){
    float used=0;for(uint32_t j=n->first;j!=CP_BOX_NONE;j=b->nodes[j].next)if(!detached(b->nodes+j))used+=b->nodes[j].rect.w;
    float over=used-avail,done=-INFINITY;
    while(over>0){
        float level=INFINITY,slack=0;
        for(uint32_t j=n->first;j!=CP_BOX_NONE;j=b->nodes[j].next){cp_box_node *c=b->nodes+j;
            if(detached(c)||!c->shrink||c->style.width.kind!=CP_FIT||c->style.layout_priority<=done)continue;
            float priority=c->style.layout_priority,room=maxf(c->rect.w-c->min_w,0);
            if(priority<level){level=priority;slack=room;}else if(priority==level)slack+=room;}
        if(!isfinite(level))return;done=level;if(slack<=0)continue;float k=minf(over/slack,1);
        for(uint32_t j=n->first;j!=CP_BOX_NONE;j=b->nodes[j].next){cp_box_node *c=b->nodes+j;if(!detached(c)&&c->shrink&&c->style.width.kind==CP_FIT&&c->style.layout_priority==level)c->rect.w-=maxf(c->rect.w-c->min_w,0)*k;}
        over-=slack*k;
    }
}
static void wrap_widths(cp_boxes *b,cp_box_node *n,float inner){
    float gx=gap(&n->style,0),used=0,weight=0;unsigned column=0,line=0,columns=n->style.columns;uint32_t first=CP_BOX_NONE,last=CP_BOX_NONE;
    if(!columns&&n->style.column_min>0)columns=(unsigned)maxf(1,floorf((inner+gx)/(n->style.column_min+gx)));
    for(uint32_t j=n->first;j!=CP_BOX_NONE;j=b->nodes[j].next){cp_box_node *c=b->nodes+j;if(detached(c))continue;
        unsigned span=c->style.col_span?c->style.col_span:1;if(columns&&span>columns)span=columns;
        if(columns)c->rect.w=limit(c,0,((inner-gx*(columns-1))/columns)*span+gx*(span-1));
        bool full=first!=CP_BOX_NONE&&(columns?column+span>columns:used+gx+c->rect.w>inner);
        if(full){if(weight>0)share(b,first,j,0,inner-used,weight);line++;used=0;weight=0;column=0;first=CP_BOX_NONE;}
        c->line=line;if(first==CP_BOX_NONE)first=j;else used+=gx;
        if(!columns&&c->style.width.kind==CP_GROW&&c->style.width.value>0)weight+=c->style.width.value;else used+=c->rect.w;
        column+=span;last=j;
    }
    if(weight>0&&first!=CP_BOX_NONE)share(b,first,last==CP_BOX_NONE?CP_BOX_NONE:b->nodes[last].next,0,inner-used,weight);
}
static void grow(cp_boxes *b,int axis){
    for(size_t i=0;i<b->count;i++){
        cp_box_node *n=b->nodes+i;float inner=maxf(get(n,axis)-pad(&n->style,axis),0),fixed=0,weight=0;unsigned count=0;
        for(uint32_t j=n->first;j!=CP_BOX_NONE;j=b->nodes[j].next){cp_box_node *c=b->nodes+j;c->frozen=false;
            if(detached(c)){
                if(c->style.place.kind==CP_WINDOW_FILL)set(c,axis,get(b->nodes,axis));
                else if(axis==0&&c->shrink)set(c,axis,maxf(c->min_w,minf(c->rect.w,b->nodes[0].rect.w-8)));
                continue;
            }
            cp_sizing s=sizing(c,axis);cp_align align=c->style.has_align_self?c->style.align_self:n->style.cross;
            if(n->style.direction==CP_STACK&&axis==0)align=c->style.has_justify_self?c->style.justify_self:n->style.main;
            if(s.kind==CP_PERCENT)set(c,axis,limit(c,axis,inner*s.value));
            else if(!along(n,axis)&&!n->style.wrap&&(s.kind==CP_GROW||(s.kind==CP_FIT&&align==CP_STRETCH)))set(c,axis,limit(c,axis,inner));
            else if(axis==0&&!along(n,axis)&&s.kind==CP_FIT&&c->shrink)set(c,axis,maxf(c->min_w,minf(c->rect.w,inner)));
            if(along(n,axis)&&s.kind==CP_GROW&&s.value>0)weight+=s.value;else fixed+=get(c,axis);count++;
        }
        if(n->style.wrap&&n->style.direction==CP_ROW){
            if(axis==0)wrap_widths(b,n,inner);
            else{
                for(uint32_t j=n->first;j!=CP_BOX_NONE;){
                    unsigned line=b->nodes[j].line;float height=0;uint32_t end=j;
                    while(end!=CP_BOX_NONE&&b->nodes[end].line==line){if(!detached(b->nodes+end))height=maxf(height,b->nodes[end].rect.h);end=b->nodes[end].next;}
                    for(uint32_t k=j;k!=end;k=b->nodes[k].next){cp_box_node *c=b->nodes+k;cp_align a=c->style.has_align_self?c->style.align_self:n->style.cross;
                        if(!detached(c)&&(c->style.height.kind==CP_GROW||(c->style.height.kind==CP_FIT&&a==CP_STRETCH)))c->rect.h=limit(c,1,height);}
                    j=end;
                }
            }continue;
        }
        if(!along(n,axis))continue;float gaps=gap(&n->style,axis)*(count?count-1:0);
        if(weight>0)share(b,n->first,CP_BOX_NONE,axis,inner-fixed-gaps,weight);
        if(axis==0&&!n->style.clip)shrink(b,n,inner-gaps);
    }
}
static float offset(cp_align a,float free,unsigned n){
    free=maxf(free,0);if(a==CP_CENTER||a==CP_BASELINE)return free*0.5f;if(a==CP_END)return free;
    if(a==CP_AROUND)return n?free/(2*n):0;if(a==CP_EVENLY)return free/(n+1);return 0;
}
static float spread(cp_align a,float free,unsigned n){
    free=maxf(free,0);if(a==CP_BETWEEN)return n>1?free/(n-1):0;if(a==CP_AROUND)return n?free/n:0;if(a==CP_EVENLY)return free/(n+1);return 0;
}
static cp_rect intersection(cp_rect a,cp_rect b){float x=maxf(a.x,b.x),y=maxf(a.y,b.y),right=minf(a.x+a.w,b.x+b.w),bottom=minf(a.y+a.h,b.y+b.h);return (cp_rect){x,y,maxf(right-x,0),maxf(bottom-y,0)};}
static void float_place(cp_box_node *c,cp_rect parent,cp_rect window){
    cp_place p=c->style.place;float x=p.x,y=p.y,w=c->rect.w,h=c->rect.h;
    if(p.kind==CP_WINDOW_CENTER){x=window.x+(window.w-w)*0.5f;y=window.y+(window.h-h)*0.5f;}
    else if(p.kind==CP_WINDOW_FILL){x=window.x;y=window.y;}
    else if(p.kind==CP_PIN_RIGHT){x=parent.x+parent.w-p.x-w;y=parent.y+p.y;}
    else if(p.kind==CP_PIN_BOTTOM){x=parent.x+p.x;y=parent.y+parent.h-p.y-h;}
    else if(p.kind==CP_WINDOW_EDGE){x=window.x;y=window.y;if(p.side==CP_SIDE_RIGHT)x+=window.w-w;if(p.side==CP_SIDE_BOTTOM)y+=window.h-h;}
    else if(p.kind==CP_ANCHORED){
        cp_rect a=p.anchor;bool vertical=p.side==CP_SIDE_TOP||p.side==CP_SIDE_BOTTOM;
        float along=vertical?a.w-w:a.h-h,align=p.align==CP_CENTER?along*0.5f:p.align==CP_END?along:0;
        if(vertical){x=a.x+align;y=p.side==CP_SIDE_BOTTOM?a.y+a.h+4:a.y-4-h;
            if(p.side==CP_SIDE_BOTTOM&&y+h>window.y+window.h-4&&a.y-4-h>=window.y+4)y=a.y-4-h;
            if(p.side==CP_SIDE_TOP&&y<window.y+4&&a.y+a.h+4+h<=window.y+window.h-4)y=a.y+a.h+4;
        }else{x=p.side==CP_SIDE_RIGHT?a.x+a.w+4:a.x-4-w;y=a.y+align;
            if(p.side==CP_SIDE_RIGHT&&x+w>window.x+window.w-4&&a.x-4-w>=window.x+4)x=a.x-4-w;
            if(p.side==CP_SIDE_LEFT&&x<window.x+4&&a.x+a.w+4+w<=window.x+window.w-4)x=a.x+a.w+4;
        }
        x=maxf(window.x+4,minf(x,window.x+window.w-4-w));y=maxf(window.y+4,minf(y,window.y+window.h-4-h));
    }
    c->rect.x=x+c->style.offset_x;c->rect.y=y+c->style.offset_y;
}
static void place(cp_boxes *b){
    b->nodes[0].clip=b->nodes[0].rect;
    for(size_t i=0;i<b->count;i++){
        cp_box_node *n=b->nodes+i;cp_rect inner={n->rect.x+n->style.padding.left,n->rect.y+n->style.padding.top,maxf(n->rect.w-pad(&n->style,0),0),maxf(n->rect.h-pad(&n->style,1),0)};
        cp_rect clip=n->style.clip?intersection(n->clip,n->rect):n->clip;
        float cursor=0,line_y=0;uint32_t begin=n->first;
        while(begin!=CP_BOX_NONE){
            uint32_t end=CP_BOX_NONE;unsigned count=0;float used=0,line_h=0,baseline=0;
            bool wraps=n->style.direction==CP_ROW&&n->style.wrap;
            if(wraps){end=begin;while(end!=CP_BOX_NONE&&b->nodes[end].line==b->nodes[begin].line)end=b->nodes[end].next;}
            for(uint32_t j=begin;j!=end;j=b->nodes[j].next){cp_box_node *c=b->nodes+j;if(detached(c))continue;
                used+=n->style.direction==CP_COLUMN?c->rect.h:c->rect.w;line_h=maxf(line_h,c->rect.h);count++;
                cp_align ca=c->style.has_align_self?c->style.align_self:n->style.cross;
                if(ca==CP_BASELINE)baseline=maxf(baseline,c->baseline>=0?c->baseline+c->style.padding.top:c->rect.h);
            }
            float g=gap(&n->style,n->style.direction==CP_COLUMN?1:0),length=n->style.direction==CP_COLUMN?inner.h:inner.w;
            float free=length-used-g*(count?count-1:0);cursor=offset(n->style.main,free,count);
            float extra=spread(n->style.main,free,count);
            for(uint32_t j=begin;j!=end;j=b->nodes[j].next){cp_box_node *c=b->nodes+j;c->clip=clip;
                if(detached(c)){float_place(c,n->rect,b->nodes[0].rect);if(c->style.place.kind!=CP_PIN_BOTTOM&&c->style.place.kind!=CP_PIN_RIGHT)c->clip=b->nodes[0].rect;continue;}
                cp_align cross=c->style.has_align_self?c->style.align_self:n->style.cross;
                float x=inner.x,y=inner.y;
                if(n->style.direction==CP_STACK){cp_align main=c->style.has_justify_self?c->style.justify_self:n->style.main;x+=offset(main,inner.w-c->rect.w,1);y+=offset(cross,inner.h-c->rect.h,1);}
                else if(n->style.direction==CP_COLUMN){y+=cursor-n->scroll;x+=offset(cross,inner.w-c->rect.w,1);cursor+=c->rect.h+g+extra;}
                else{x+=cursor-n->scroll;y+=line_y+(cross==CP_BASELINE?baseline-(c->baseline>=0?c->baseline+c->style.padding.top:c->rect.h):offset(cross,(wraps?line_h:inner.h)-c->rect.h,1));cursor+=c->rect.w+g+extra;}
                c->rect.x=x+c->style.offset_x;c->rect.y=y+c->style.offset_y;
            }
            if(!wraps)break;line_y+=line_h+gap(&n->style,1);begin=end;
        }
    }
}
bool cp_boxes_widths(cp_boxes *b){if(!b||b->failed||b->depth!=1||!b->count)return false;fit(b,0);grow(b,0);return true;}
bool cp_boxes_finish(cp_boxes *b){if(!b||b->failed||b->depth!=1||!b->count)return false;fit(b,1);grow(b,1);place(b);return true;}
bool cp_boxes_layout(cp_boxes *b){return cp_boxes_widths(b)&&cp_boxes_finish(b);}
cp_boxes *cp_ui_boxes(cp_ui *u){
    if(!u)return NULL;
    if(!u->boxes_store){
        cp_boxes *b=malloc(sizeof *b);if(!b)return NULL;
        if(!cp_boxes_init(b,32)){free(b);return NULL;}
        u->boxes_store=b;
    }
    return (cp_boxes *)u->boxes_store;
}
void cp_ui_boxes_dispose(cp_ui *u){
    if(u&&u->boxes_store){cp_boxes_dispose((cp_boxes *)u->boxes_store);free(u->boxes_store);u->boxes_store=NULL;}
}
bool cp_ui_boxes_begin(cp_ui *u,cp_rect bounds){
    cp_boxes *b=cp_ui_boxes(u);return b&&cp_boxes_begin(b,bounds);
}
uint32_t cp_ui_box_open(cp_ui *u,cp_box_style style){
    return u&&u->boxes_store?cp_box_open((cp_boxes *)u->boxes_store,style):CP_BOX_NONE;
}
bool cp_ui_box_close(cp_ui *u){
    return u&&u->boxes_store&&cp_box_close((cp_boxes *)u->boxes_store);
}
uint32_t cp_ui_box_leaf(cp_ui *u,cp_box_style style,float width,float height){
    return u&&u->boxes_store?cp_box_leaf((cp_boxes *)u->boxes_store,style,width,height):CP_BOX_NONE;
}
static bool ui_ws_byte(unsigned char c){return c==' '||c=='\t'||c=='\n'||c=='\r';}
static float ui_measure_span(cp_ui *u,const char *s,size_t n,float size){
    if(!n)return 0.0f;
    if(!u->text_backend)return (float)n*8.0f;
    char local[256],*buf=n<sizeof local?local:malloc(n+1);
    if(!buf){u->failed=true;return 0.0f;}
    memcpy(buf,s,n);buf[n]=0;
    float w=u->text_backend(u->text_user,u->canvas,(cp_rect){0},buf,size,0,false);
    if(buf!=local)free(buf);
    return (!isfinite(w)||w<0)?0.0f:w;
}
uint32_t cp_ui_box_text(cp_ui *u,cp_box_style style,const char *utf8,float font_size,float line_height){
    if(!u||!u->boxes_store||!utf8)return CP_BOX_NONE;
    cp_boxes *b=(cp_boxes *)u->boxes_store;
    float sz=font_size>0?font_size:u->theme.font_size;
    float lh=line_height>0?line_height:sz*1.5f;
    if(!isfinite(sz)||sz<=0||!isfinite(lh)||lh<0){b->failed=true;return CP_BOX_NONE;}
    size_t len=strlen(utf8);
    float full_w=ui_measure_span(u,utf8,len,sz);
    float min_w=0.0f;
    for(size_t i=0;i<len;){
        while(i<len&&ui_ws_byte((unsigned char)utf8[i]))i++;
        size_t start=i;
        while(i<len&&!ui_ws_byte((unsigned char)utf8[i]))i++;
        if(i>start){float tw=ui_measure_span(u,utf8+start,i-start,sz);if(tw>min_w)min_w=tw;}
    }
    if(min_w>full_w)min_w=full_w;
    return cp_box_text(b,style,full_w,lh,min_w,lh*0.8f);
}
bool cp_ui_boxes_layout(cp_ui *u){
    return u&&u->boxes_store&&cp_boxes_layout((cp_boxes *)u->boxes_store);
}
cp_rect cp_ui_box_rect(const cp_ui *u,uint32_t id){
    const cp_box_node *n=(u&&u->boxes_store)?cp_box_get((const cp_boxes *)u->boxes_store,id):NULL;
    return n?n->rect:(cp_rect){0};
}
cp_rect cp_ui_box_clip(const cp_ui *u,uint32_t id){
    const cp_box_node *n=(u&&u->boxes_store)?cp_box_get((const cp_boxes *)u->boxes_store,id):NULL;
    return n?n->clip:(cp_rect){0};
}
