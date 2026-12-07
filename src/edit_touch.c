/* Touch selection overlay, adapted from CPUI ui/touch_select.rs and context/touch.rs. */
#include "edit_touch.h"
#include "c_port_access.h"
#include "c_port_widgets.h"
#include "c_port_draw.h"
#include "control_visual.h"
#include <stdlib.h>
#include <math.h>
#include <string.h>
typedef struct {uint64_t owner,frame;cp_edit_touch_end ends[2];cp_rect handles[2],buttons[4];uint64_t ids[6];bool showing,readonly,password,collapsed,dragging,menu_down;uint64_t popup_scope;unsigned end,menu,command;float grab_x,grab_y,x,y;cp_theme theme;cp_font_desc font;cp_locale locale;} touch_edit;
static bool contains(cp_rect r,float x,float y){return r.w>0&&r.h>0&&x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
static uint64_t ident(uint64_t owner,unsigned item){return cp_id_u64(owner,UINT64_C(0x746f7563680000)+item);}
void cp_edit_touch_dispose(cp_ui *u){free(u->touch_edit_store);u->touch_edit_store=NULL;}
void cp_edit_touch_open(cp_ui *u,uint64_t owner){touch_edit *s=u->touch_edit_store;if(!s){s=calloc(1,sizeof *s);if(!s){u->failed=true;return;}u->touch_edit_store=s;}if(s->owner!=owner)memset(s,0,sizeof *s);s->owner=owner;s->showing=true;s->dragging=false;}
void cp_edit_touch_close(cp_ui *u,uint64_t owner){touch_edit *s=u->touch_edit_store;if(s&&s->owner==owner)s->showing=false;}
void cp_edit_touch_begin(cp_ui *u){touch_edit *s=u->touch_edit_store;if(!s||!s->showing)return;s->command=0;if(s->frame+1!=u->frame||(u->input.pressed&&!u->input.touch)){s->showing=false;return;}
 cp_input *in=&u->input;float x=in->mouse_x,y=in->mouse_y;
 for(unsigned i=0;i<4;i++)if(in->access_invoke&&in->access_invoke==s->ids[i+2]){s->command=i+1;in->access_invoke=0;u->focus=s->owner;}
 if(in->touch_started||in->pressed){
  bool caught=false;for(unsigned i=0;i<2;i++)if(!s->collapsed&&contains(s->handles[i],x,y)){s->dragging=true;s->end=i;s->grab_x=s->ends[i].x-x;s->grab_y=(s->ends[i].top+s->ends[i].bottom)*.5f-y;caught=true;break;}
  if(!caught)for(unsigned i=0;i<4;i++)if(contains(s->buttons[i],x,y)){s->menu_down=true;s->menu=i;caught=true;break;}
  if(caught){in->pressed=false;u->input_used=true;u->focus=s->owner;u->active=0;}else if(in->touch_started){s->showing=false;return;}
 }
 if(s->dragging){s->x=x+s->grab_x;s->y=y+s->grab_y;u->input_used=true;in->pressed=false;u->focus=s->owner;u->repaint=true;}
 if(s->menu_down){u->input_used=true;in->pressed=false;u->focus=s->owner;if(in->released||in->touch_ended){if(!in->cancel&&contains(s->buttons[s->menu],x,y))s->command=s->menu+1;s->menu_down=false;}}
 if(in->touch_cancelled){s->dragging=false;s->menu_down=false;}
}
bool cp_edit_touch_drag(cp_ui *u,uint64_t owner,unsigned *end,float *x,float *y){touch_edit *s=u->touch_edit_store;if(!s||!s->showing||s->owner!=owner||!s->dragging)return false;*end=s->end;*x=s->x;*y=s->y;return true;}
unsigned cp_edit_touch_command(cp_ui *u,uint64_t owner){touch_edit *s=u->touch_edit_store;if(!s||!s->showing||s->owner!=owner)return 0;unsigned command=s->command;s->command=0;if((s->password&&(command==1||command==2))||(s->readonly&&(command==1||command==3))||(s->collapsed&&(command==1||command==2)))command=0;if(command&&command!=4)s->showing=false;return command;}
void cp_edit_touch_write(cp_ui *u,uint64_t owner,cp_edit_touch_end first,cp_edit_touch_end last,bool readonly,bool password,bool collapsed){touch_edit *s=u->touch_edit_store;if(!s||s->owner!=owner||!s->showing)return;s->frame=u->frame;s->popup_scope=u->popup_scope;s->ends[0]=first;s->ends[1]=last;s->readonly=readonly;s->password=password;s->collapsed=collapsed;s->theme=u->theme;s->font=u->font;s->locale=u->locale;}
void cp_edit_touch_finish(cp_ui *u){touch_edit *s=u->touch_edit_store;if(!s||!s->showing)return;if(s->frame!=u->frame||u->focus!=s->owner||(u->modal_id&&s->popup_scope!=u->modal_id)){s->showing=false;return;}
 cp_canvas *c=u->canvas;if(!c)return;cp_irect clip=c->clip;c->clip=(cp_irect){0,0,c->width,c->height};cp_theme old=u->theme;cp_font_desc oldfont=u->font;cp_locale oldlocale=u->locale;u->theme=s->theme;u->locale=s->locale;u->theme.font_size=u->theme.font_size_sm;cp_set_font(u,s->font.family,s->font.weight,s->font.italic);
 memset(s->handles,0,sizeof s->handles);memset(s->buttons,0,sizeof s->buttons);
 for(unsigned i=0;i<2;i++){s->ids[i]=ident(s->owner,i);cp_edit_touch_end e=s->ends[i];if(s->collapsed||!e.visible)continue;float top=i?e.top:e.top-12;float line=fmaxf(e.bottom-e.top,1);s->handles[i]=(cp_rect){e.x-14,top,28,line+12};cp_fill_rect(c,(cp_rect){e.x-1,e.top,2,line},u->theme.accent);cp_rounded(c,(cp_rect){e.x-6,i?e.bottom:e.top-12,12,12},6,u->theme.accent);cp_access_put_resolved(u,(cp_access_node){.id=s->ids[i],.parent=s->owner,.role=CP_ACCESS_CUSTOM,.rect=s->handles[i],.name=i?"Selection end":"Selection start",.flags=CP_ACCESS_DRAGGABLE});}
 bool menu=!s->dragging&&(!u->input.down||s->menu_down);if(menu){cp_edit_touch_end first=s->ends[0],last=s->ends[1];if(!first.visible)first=last;if(!last.visible)last=first;if(first.visible||last.visible){const char *labels[4]={u->locale.cut,u->locale.copy,u->locale.paste,u->locale.select_all};bool enabled[4]={!s->readonly&&!s->collapsed,!s->collapsed,!s->readonly,true};if(s->password)enabled[0]=enabled[1]=false;
 float widths[4]={0},width=8,height=u->theme.control_height_sm+8,pad=u->theme.spacing*1.25f;for(unsigned i=0;i<4;i++)if((!s->collapsed||i>=2)&&(!s->readonly||i==1||i==3)){widths[i]=u->text_backend?u->text_backend(u->text_user,c,(cp_rect){0,0,10000,height},labels[i],u->theme.font_size,u->theme.text,false)+2*pad:(float)strlen(labels[i])*8+2*pad;width+=widths[i];}
 float middle=fabsf(first.top-last.top)<1?(first.x+last.x)*.5f:first.x;float x=fmaxf(0,fminf(middle-width*.5f,c->width/c->scale-width));float y=first.top-12-8-height;if(y<8)y=last.bottom+20;y=fmaxf(0,fminf(y,c->height/c->scale-height));cp_rect r={x,y,width,height};cp_shadow(c,(cp_rect){x,y+4,width,height},u->theme.radius,16,u->theme.shadow);cp_rounded(c,r,u->theme.radius,u->theme.border);cp_rounded(c,(cp_rect){r.x+1,r.y+1,r.w-2,r.h-2},fmaxf(u->theme.radius-1,0),u->theme.surface);x+=4;
 for(unsigned i=0;i<4;i++){s->ids[i+2]=ident(s->owner,i+2);if(!widths[i])continue;s->buttons[i]=(cp_rect){x,y+4,widths[i],height-8};cp_response response={.id=s->ids[i+2],.rect=s->buttons[i],.hovered=!u->input.touch&&contains(s->buttons[i],u->input.mouse_x,u->input.mouse_y),.pressed=s->menu_down&&s->menu==i};bool disabled=u->disabled;u->disabled=!enabled[i];if(response.hovered||response.pressed)cp_rounded(c,s->buttons[i],u->theme.radius_sm,response.pressed?cp_control_mix(u->theme.hover,u->theme.text,.06f):u->theme.hover);cp_access_put_resolved(u,(cp_access_node){.id=s->ids[i+2],.parent=s->owner,.role=CP_ACCESS_BUTTON,.rect=s->buttons[i],.name=labels[i],.flags=enabled[i]?0:CP_ACCESS_DISABLED});cp_control_text(u,c,(cp_rect){s->buttons[i].x+pad,s->buttons[i].y,s->buttons[i].w-2*pad,s->buttons[i].h},labels[i],u->theme.font_size,enabled[i]?u->theme.text:u->theme.muted);u->disabled=disabled;x+=widths[i];}
 }}
 if(u->input.released||u->input.touch_ended||u->input.touch_cancelled)s->dragging=false;u->theme=old;u->locale=oldlocale;cp_set_font(u,oldfont.family,oldfont.weight,oldfont.italic);c->clip=clip;
}
