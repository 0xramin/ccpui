#include "c_port_widgets.h"
#include "c_port_access.h"
#include <math.h>
#include <string.h>
static float measure(cp_ui *u,const char *text){if(!text)text="";float width=u->text_backend?u->text_backend(u->text_user,u->canvas,(cp_rect){0},text,u->theme.font_size,u->theme.text,false):(float)strlen(text)*8;return isfinite(width)?ceilf(fmaxf(width,0)):0;}
static float label_width(cp_ui *u,const cp_field_desc *field){cp_font_desc font=u->font;cp_set_font(u,font.family,500,false);float width=measure(u,field->label);if(field->required)width+=2+measure(u,"*");cp_set_font(u,font.family,font.weight,font.italic);return width;}
static cp_form_result render(cp_ui *u,uint64_t id,cp_rect r,const cp_field_desc *field,float column,bool inline_label){
    cp_form_result result={0};if(!field||!cp_key_begin(u,id))return result;
    float control=field->control_height>0?field->control_height:36,gap=u->theme.gap*0.75f,width=label_width(u,field);
    float left=inline_label?column+u->theme.gap*1.5f:0,top=inline_label?0:24+gap;
    cp_rect label={inline_label?r.x+column-width:r.x,r.y,width,inline_label?control:24};
    cp_font_desc font=u->font;cp_set_font(u,font.family,500,false);
    cp_label(u,(cp_rect){label.x,label.y,field->required?fmaxf(label.w-2-measure(u,"*"),0):label.w,label.h},field->label?field->label:"",u->theme.text);
    if(field->required)cp_label(u,(cp_rect){label.x+width-measure(u,"*"),label.y,measure(u,"*"),label.h},"*",cp_tone_color(u,CP_DANGER));
    cp_set_font(u,font.family,font.weight,font.italic);
    bool clicked=cp_hit(u,label)&&u->input.pressed&&!u->input_used;if(clicked)u->input_used=true;
    size_t before=cp_access_build_count(u);bool invalid=u->invalid;u->invalid=field->error&&!field->no_error_frame;
    if(field->control)result.changed=field->control(u,(cp_rect){r.x+left,r.y+top,fmaxf(r.w-left,1),control},field->user);u->invalid=invalid;
    uint64_t focus=cp_access_annotate_field(u,before,field->label,field->error?field->error:field->description,(field->required?CP_ACCESS_REQUIRED:0)|(field->error?CP_ACCESS_INVALID:0));
    if(clicked&&focus){u->focus=focus;u->focus_seen=true;u->focus_next=false;u->repaint=true;}
    float y=r.y+top+control;if(field->description){y+=gap;cp_label(u,(cp_rect){r.x+left,y,fmaxf(r.w-left,1),22},field->description,u->theme.muted);y+=22;}
    if(field->error){y+=gap;cp_label(u,(cp_rect){r.x+left,y,fmaxf(r.w-left,1),22},field->error,cp_tone_color(u,CP_DANGER));y+=22;result.invalid_fields=1;result.first_invalid=focus;}
    result.height=y-r.y;result.label_width=width;cp_key_end(u);return result;
}
cp_form_result cp_field_render(cp_ui *u,uint64_t id,cp_rect r,const cp_field_desc *field){
    if(!u||!u->canvas||!field||!isfinite(r.x)||!isfinite(r.y)||!isfinite(r.w)||r.w<=0||!isfinite(field->control_height))return (cp_form_result){0};return render(u,id,r,field,0,false);
}
cp_form_result cp_form(cp_ui *u,uint64_t id,cp_rect r,const cp_field_desc *fields,size_t count){
    cp_form_result result={0};if(!u||!u->canvas||(!fields&&count)||!isfinite(r.x)||!isfinite(r.y)||!isfinite(r.w)||r.w<=0)return result;
    float column=0;for(size_t i=0;i<count;i++){if(!isfinite(fields[i].control_height))return result;column=fmaxf(column,label_width(u,fields+i));}
    result.label_width=column;if(!cp_key_begin(u,id))return result;float y=r.y;
    for(size_t i=0;i<count;i++){cp_form_result field=render(u,fields[i].id?fields[i].id:i+1,(cp_rect){r.x,y,r.w,r.h},fields+i,column,true);result.changed|=field.changed;
        result.invalid_fields+=field.invalid_fields;if(!result.first_invalid)result.first_invalid=field.first_invalid;y+=field.height;if(i+1<count)y+=u->theme.gap*1.5f;}
    result.height=y-r.y;cp_key_end(u);return result;
}
