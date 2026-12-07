#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include "c_port_widgets.h"
#include "c_port_edit.h"
#include "c_port_rich.h"
#include "c_port_action.h"
#include "c_port_effects.h"
#include "c_port_wallpaper.h"
#include "c_port_theme.h"
#include "c_port_style.h"
#include "c_port_intl.h"
#include "c_port_i18n.h"
#include "c_port_notify.h"
#include "c_port_table.h"
#include "c_port_draw.h"
#include "c_port_layout.h"
#include "capture.h"
typedef struct {
    cp_translations *translations;float translation_count;size_t translation_language;
    cp_notifications *notifications;char notification_status[160];cp_row_selection rows;size_t selected_row;float column_widths[3];
    size_t page,tab,selected,language,base_color;bool base_open,compact,custom_accent;float font_size,text_scale,corner_radius;cp_color accent;int radio,accordion;
    bool language_open;float attention_at;cp_wallpaper *wallpaper[4];
    bool light,enabled,toggle,choices[3],select_open,combo_open,date_open,dialog_open,menu_open,collapse,sheet_open,drawer_open,alert_open,range_open;
    float slider,low,high,table_scroll,tree_scroll,split;
    double number;cp_color color;cp_date month,date,start,end;bool choosing;
    cp_keymap *keymap;char bindings[2048];size_t key_problems;cp_layer layer,blur;float opacity;uint64_t last_action;cp_sort sort;cp_toasts toasts;cp_boxes boxes;
    char name[256],password[128],multiline[4096],query[128];cp_tree_item tree[6];
    bool smoke;unsigned frames;
} gallery;
static void caption(cp_ui *u,cp_rect r,const char *text){cp_label(u,(cp_rect){r.x,r.y,r.w,28},text,u->theme.muted);}
static void cell(cp_ui *u,size_t row,size_t column,cp_rect r,void *user){
    gallery *g=user;if(g->sort.direction==CP_SORT_DESCENDING)row=99999-row;
    char value[80];if(column==0)snprintf(value,sizeof value,"Row %05zu",row);else if(column==1)snprintf(value,sizeof value,"%.2f",(double)row*1.25);else snprintf(value,sizeof value,"%s",row%3?"Ready":"Pending");
    cp_table_text(u,(cp_rect){r.x+8,r.y,r.w-16,r.h},value,u->theme.text);
}
static const char *validate(const char *text,void *user){(void)user;return strlen(text)<3?"Enter at least 3 UTF-8 bytes":NULL;}
static void dialog_body(cp_ui *u,size_t row,cp_rect r,void *user){
    (void)row;gallery *g=user;caption(u,r,"A modal dialog with focus isolation and Escape handling.");
    cp_field(u,400,(cp_rect){r.x,r.y+40,r.w,100},"Name",g->name,sizeof g->name,validate,NULL);
    if(cp_button(u,401,(cp_rect){r.x,r.y+r.h-40,120,36},"Save")){g->dialog_open=false;cp_toast_push(&g->toasts,"Saved locally",CP_SUCCESS,u->time,3);}
}
static void layer_paint(cp_canvas *c,void *user){(void)user;cp_rounded(c,(cp_rect){8,8,90,65},14,0xa069b8ff);cp_rounded(c,(cp_rect){40,30,80,55},12,0xaaff7744);}
static bool form_name(cp_ui *u,cp_rect r,void *user){gallery *g=user;return cp_text_input(u,1,r,g->name,sizeof g->name);}
static bool form_password(cp_ui *u,cp_rect r,void *user){gallery *g=user;return cp_text_input_ex(u,1,r,g->password,sizeof g->password,(cp_edit_options){.password=true,.revealable=true});}
static bool form_enabled(cp_ui *u,cp_rect r,void *user){gallery *g=user;return cp_switch(u,1,r,"Enabled",&g->enabled);}
static void frame(cp_ui *u,void *user){
    gallery *g=user;cp_window *window=cp_window_from_ui(u);cp_window_state window_state={0};cp_window_get_state(window,&window_state);
    if(g->notifications){char *clicked;while((clicked=cp_notifications_clicked(g->notifications))!=NULL){snprintf(g->notification_status,sizeof g->notification_status,"Clicked: %s",clicked);cp_notification_free(clicked);cp_window_focus(window);}}
    if(u->input.escape&&window_state.fullscreen)cp_window_set_fullscreen(window,false);
    if(g->attention_at>0){if(u->time>=g->attention_at){cp_window_request_attention(window,CP_ATTENTION_INFORMATIONAL);g->attention_at=0;}else u->wake_after=fminf(u->wake_after,g->attention_at-u->time);}
    if(u->translations!=g->translations)cp_ui_translations(u,g->translations);
    cp_ui_keymap(u,g->keymap);cp_action_enable(u,1,strlen(g->name)>=3);
    if(cp_action_take(u,1))cp_toast_push(&g->toasts,"Saved through action",CP_SUCCESS,u->time,3);
    if(cp_action_take(u,2))g->light=!g->light;
    u->theme=cp_theme_radius(cp_theme_text_scale(cp_theme_font_size(cp_theme_base(g->light?cp_light_theme():cp_dark_theme(),(cp_base_color)g->base_color),g->font_size),g->text_scale),g->corner_radius);if(g->compact)u->theme=cp_theme_compact(u->theme);if(g->custom_accent)u->theme=cp_theme_accent(u->theme,cp_color_argb(g->accent));u->theme=cp_animate_theme(u,UINT64_C(0x7468656d6567616c),u->theme,.2f);cp_clear(u->canvas,u->theme.background);
    float width=u->canvas->width/u->canvas->scale,height=u->canvas->height/u->canvas->scale;
    cp_boxes_begin(&g->boxes,(cp_rect){20,20,fmaxf(width-40,300),fmaxf(height-40,300)});
    cp_box_style row=cp_style(CP_ROW);row.width=cp_grow(1);row.height=cp_grow(1);row.gap=24;row.cross=CP_STRETCH;cp_box_open(&g->boxes,row);
    cp_box_style left=cp_style(CP_COLUMN);left.width=cp_fixed(160);left.height=cp_grow(1);uint32_t left_id=cp_box_leaf(&g->boxes,left,0,0);
    cp_box_style right=cp_style(CP_COLUMN);right.width=cp_grow(1);right.height=cp_grow(1);uint32_t right_id=cp_box_leaf(&g->boxes,right,0,0);cp_box_close(&g->boxes);cp_boxes_layout(&g->boxes);
    cp_rect nav=cp_box_get(&g->boxes,left_id)->rect,content=cp_box_get(&g->boxes,right_id)->rect;
    cp_label(u,(cp_rect){nav.x,nav.y,nav.w,32},"C Port Lab",u->theme.text);
    cp_label(u,(cp_rect){nav.x,nav.y+32,nav.w,24},"Widget gallery",u->theme.muted);
    const char *pages[]={"Controls","Text / Persian","Calendar","Data / 100k rows","Popups / feedback","Rich text / effects","Forms / shortcuts","Wallpaper / locale","Native window","Theme / scaling","Fluent translations"};
    for(size_t i=0;i<11;i++)if(cp_sidebar_item(u,10+i,(cp_rect){nav.x,nav.y+84+(float)i*40,nav.w,38},pages[i],g->page==i))g->page=i;
    cp_switch(u,30,(cp_rect){nav.x,nav.y+548,nav.w,36},"Light theme",&g->light);
    cp_label(u,(cp_rect){content.x,content.y,content.w,36},pages[g->page],u->theme.text);content.y+=52;content.h-=88;
    cp_key_begin(u,1000+g->page);
    if(g->page==0){
        float w=fminf(340,content.w*0.5f-12),x=content.x,y=content.y;
        cp_switch(u,1,(cp_rect){x,y,w,36},"Enabled",&g->enabled);y+=44;
        bool old=cp_ui_set_enabled(u,g->enabled);
        cp_toggle(u,2,(cp_rect){x,y,w,36},"Toggle",&g->toggle);y+=48;
        for(int i=0;i<3;i++){char label[24];snprintf(label,sizeof label,"Option %d",i+1);cp_radio(u,3+i,(cp_rect){x,y,w,32},label,&g->radio,i);y+=34;}
        caption(u,(cp_rect){x,y,w,24},"Single and range sliders");y+=28;
        cp_slider(u,8,(cp_rect){x,y,w,32},&g->slider,0,1);y+=40;
        cp_range_slider(u,9,(cp_rect){x,y,w,32},&g->low,&g->high,0,1);y+=42;
        cp_number_input(u,10,(cp_rect){x,y,w,36},&g->number,-100,100,0.5);y+=50;
        cp_progress(u,(cp_rect){x,y,w,12},g->slider);cp_ui_set_enabled(u,old);
        cp_rect picker={x+w+24,content.y,content.w-w-24,260};caption(u,picker,"HSV + alpha");picker.y+=34;cp_color_picker(u,20,picker,&g->color);
        const char *tabs[]={"First","Second","Third"};cp_tabs(u,21,(cp_rect){x+w+24,content.y+330,content.w-w-24,40},tabs,3,&g->tab);
        cp_toggle_group(u,22,(cp_rect){x+w+24,content.y+390,content.w-w-24,40},tabs,3,g->choices);
        const char *variants[]={"Secondary","Primary","Outline","Ghost","Danger","Link"};float bw=(content.w-w-40)*.5f;
        for(int i=0;i<6;i++)cp_button_ex(u,100+i,(cp_rect){x+w+24+(i%2)*(bw+16),content.y+448+(i/2)*44,bw,36},variants[i],(cp_button_options){.variant=(cp_button_variant)i,.icon=i==1?"Check":NULL});
    }else if(g->page==1){
        caption(u,content,"Single line / max 40 Unicode characters / selection, clipboard, undo, bidi");
        cp_text_input_ex(u,1,(cp_rect){content.x,content.y+34,content.w,40},g->name,sizeof g->name,(cp_edit_options){.clearable=true,.has_max_length=true,.max_length=40,.icon="Search"});
        caption(u,(cp_rect){content.x,content.y+88,content.w,28},"Password (copy blocked while hidden)");
        cp_text_input_ex(u,2,(cp_rect){content.x,content.y+120,content.w,40},g->password,sizeof g->password,(cp_edit_options){.password=true,.revealable=true});
        caption(u,(cp_rect){content.x,content.y+178,content.w,28},"Multiline UTF-8 / Unicode wrapping / IME composition");
        cp_textarea(u,3,(cp_rect){content.x,content.y+212,content.w,fmaxf(content.h-250,120)},g->multiline,sizeof g->multiline);
    }else if(g->page==2){
        cp_calendar(u,1,(cp_rect){content.x,content.y,320,310},&g->month,&g->date);
        cp_calendar_range(u,2,(cp_rect){content.x+350,content.y,320,310},&g->month,&g->start,&g->end,&g->choosing);
        cp_date_range_picker(u,4,(cp_rect){content.x+350,content.y+410,320,40},&g->start,&g->end,&g->range_open);
        cp_date_picker(u,3,(cp_rect){content.x,content.y+350,320,40},&g->date,&g->date_open);
        char range[80],a[11],b[11];cp_date_format(g->start,a);cp_date_format(g->end,b);snprintf(range,sizeof range,"Range: %s to %s",a,b);caption(u,(cp_rect){content.x+350,content.y+350,320,40},range);
    }else if(g->page==3){
        char selection[128];snprintf(selection,sizeof selection,"Selected: %zu / Ctrl toggles / Shift selects range / resize header edges",g->rows.count);caption(u,content,selection);content.y+=40;content.h-=40;
        cp_rect first,second;cp_resizable(u,1,content,true,&g->split,0.35f,0.8f,&first,&second);
        cp_table_column columns[]={{"Name",0,true,true,CP_CELL_START,0,0},{"Value",90,false,true,CP_CELL_END,0,0},{"Status",90,false,false,CP_CELL_START,0,0}};
        cp_table_options options=cp_table_default_options();options.sort=&g->sort;options.selected=&g->selected_row;options.selection=&g->rows;options.column_widths=g->column_widths;options.width_count=3;
        cp_table_result result=cp_table_ex(u,2,first,columns,3,100000,28,&g->table_scroll,options,cell,g);
        if(result.activated!=SIZE_MAX){char message[80];snprintf(message,sizeof message,"Activated view row %zu",result.activated);cp_toast_push(&g->toasts,message,CP_SUCCESS,u->time,3);}
        cp_tree(u,3,second,g->tree,6,30,&g->tree_scroll);
    }else if(g->page==4){
        cp_badge(u,(cp_rect){content.x,content.y,140,30},"Success",CP_SUCCESS);
        cp_alert(u,(cp_rect){content.x,content.y+48,content.w,82},"Local controls","These are rendered on the CPU.",CP_ACCENT);
        if(cp_button(u,1,(cp_rect){content.x,content.y+154,180,38},"Open dialog"))g->dialog_open=true;
        if(cp_button(u,2,(cp_rect){content.x+200,content.y+154,180,38},"Show toast"))cp_toast_push(&g->toasts,"Operation completed",CP_SUCCESS,u->time,3);
        cp_tooltip(u,3,(cp_rect){content.x+200,content.y+154,180,38},"This toast owns its message",0.4f);
        const char *items[]={"Apple","Banana","Cherry","\xd8\xb3\xdb\x8c\xd8\xa8","\xc3\x84pfel"};
        cp_select(u,4,(cp_rect){content.x,content.y+220,240,40},items,5,&g->selected,&g->select_open);
        cp_combobox(u,5,(cp_rect){content.x+264,content.y+220,240,40},items,5,&g->selected,&g->combo_open,g->query,sizeof g->query);
        if(cp_collapsible(u,6,(cp_rect){content.x,content.y+290,content.w,36},"Details",&g->collapse))cp_label(u,(cp_rect){content.x+28,content.y+330,content.w-28,32},"Content follows the open state.",u->theme.text);
        cp_kbd(u,(cp_rect){content.x,content.y+400,120,32},"Ctrl + Z");
        if(cp_button(u,8,(cp_rect){content.x+144,content.y+400,150,36},"Open sheet"))g->sheet_open=true;
        if(cp_button(u,9,(cp_rect){content.x+310,content.y+400,150,36},"Open drawer"))g->drawer_open=true;
        if(cp_button(u,10,(cp_rect){content.x+476,content.y+400,150,36},"Confirm action"))g->alert_open=true;
        const char *initials[]={"AB","CD","EF","GH","IJ"};cp_avatar_group(u,(cp_rect){content.x,content.y+460,280,44},initials,NULL,5,3);
        cp_panel_token panel=cp_sheet_begin(u,11,CP_SIDE_RIGHT,360,"Side panel",&g->sheet_open);
        if(panel.popup.open){cp_label(u,panel.body,"Escape or click outside to close.",u->theme.text);cp_panel_end(u,panel);}
        panel=cp_drawer_begin(u,12,480,300,"Drag the handle down",&g->drawer_open);
        if(panel.popup.open){cp_label(u,panel.body,"Drag, Escape, or click outside.",u->theme.text);cp_panel_end(u,panel);}
        cp_alert_result result=cp_alert_dialog(u,13,"Confirm action?","This demo changes only local state.","Cancel","Confirm",true,&g->alert_open);
        if(result==CP_ALERT_CONFIRMED)cp_toast_push(&g->toasts,"Confirmed locally",CP_SUCCESS,u->time,3);
        if(g->dialog_open)cp_dialog(u,7,(cp_rect){width*0.5f-220,height*0.5f-160,440,320},"Edit details",&g->dialog_open,dialog_body,g);
    }
    if(g->page==5){
        cp_rich_run runs[]={{"Styled paragraph: ",CP_RICH_TEXT,CP_RICH_BOLD,0,0},{"italic",CP_RICH_TEXT,CP_RICH_ITALIC,0,0},{", ",CP_RICH_TEXT,0,0,0},{"code",CP_RICH_CODE,0,0,0},{", ",CP_RICH_TEXT,0,0,0},{"open a link",CP_RICH_LINK,0,0,101},{" and ",CP_RICH_TEXT,0,0,0},{"@mention",CP_RICH_TAG,0,0,102},{". Select across these runs.\n",CP_RICH_TEXT,0,0,0},{"متن فارسی با ",CP_RICH_TEXT,0,0,0},{"پیوند",CP_RICH_LINK,CP_RICH_BOLD,0,103}};
        cp_rich_result rich=cp_rich_text(u,1,(cp_rect){content.x,content.y+40,content.w,110},runs,sizeof runs/sizeof runs[0],(cp_rich_options){true,true,18,28,0,CP_TEXT_START});if(rich.clicked_key)g->last_action=rich.clicked_key;
        if(!g->layer.pixels)cp_layer_render(&g->layer,256,192,2,layer_paint,NULL);
        cp_checker(u->canvas,(cp_rect){content.x,content.y+180,content.w,220},12,0xff29384c,0xff40536b);
        cp_layer_draw(u->canvas,(cp_rect){content.x+20,content.y+190,256,192},&g->layer,g->opacity);
        cp_backdrop_blur(u->canvas,(cp_rect){content.x+320,content.y+225,content.w-340,110},5,3,0x443399ff,&g->blur);
        caption(u,(cp_rect){content.x+332,content.y+245,content.w-360,60},"Backdrop blur + tint");
        cp_slider(u,2,(cp_rect){content.x,content.y+430,320,36},&g->opacity,0,1);
        cp_menu_node nested[]={{"Nested action",true,false,false,202,NULL,0}};
        cp_menu_node actions[]={{"Choose action",true,false,false,201,NULL,0},{"More",true,false,false,0,nested,1}};
        cp_menu_node menu[]={{"Actions",true,false,false,0,actions,2},{"Disabled",false,false,false,0,actions,2}};
        uint64_t action=cp_menu_bar(u,3,(cp_rect){content.x,content.y,content.w,34},menu,2);if(action)g->last_action=action;
    }
    if(g->page==6){
        cp_field_desc fields[]={{.id=1,.label="Name",.description="The label names and focuses its control.",.error=strlen(g->name)<3?"Enter at least 3 UTF-8 bytes":NULL,.required=true,.control=form_name,.user=g},{.id=2,.label="Password",.description="Accessible value stays hidden.",.control=form_password,.user=g},{.id=3,.label="Notifications",.control=form_enabled,.user=g}};
        cp_form_result form=cp_form(u,1,(cp_rect){content.x,content.y,content.w,260},fields,3);
        cp_action_button(u,2,(cp_rect){content.x+form.label_width+12,content.y+240,180,38},"Save / Ctrl+S",1);
        caption(u,(cp_rect){content.x,content.y+300,content.w,28},"Keymap overrides: name = key, key (F6 toggles theme)");
        cp_textarea(u,3,(cp_rect){content.x,content.y+338,content.w,110},g->bindings,sizeof g->bindings);
        if(cp_button(u,4,(cp_rect){content.x,content.y+466,200,36},"Apply key bindings")){cp_action_def defs[]={{1,"save"},{2,"theme"}};g->key_problems=cp_keymap_overrides(g->keymap,g->bindings,defs,2,NULL,NULL);}
        char status[96];snprintf(status,sizeof status,"Invalid fields: %zu / keymap problems: %zu",form.invalid_fields,g->key_problems);caption(u,(cp_rect){content.x+224,content.y+466,content.w-224,36},status);
    }
    if(g->page==7){
        const char *names[]={"English","简体中文","繁體中文","日本語","한국어"};
        const char *tags[]={"en","zh-CN","zh-TW","ja","ko"};
        caption(u,content,"Framework language and calendar");
        cp_rect picker={content.x,content.y+42,260,38};
        cp_calendar(u,81,(cp_rect){content.x+350,content.y+46,320,280},&g->month,&g->date);
        caption(u,(cp_rect){content.x,content.y+120,280,28},"Four wallpaper mappings.");
        caption(u,(cp_rect){content.x,content.y+148,280,28},"Panels reveal a shared image");
        caption(u,(cp_rect){content.x,content.y+176,280,28},"anchored to the canvas.");
        const char *fits[]={"Fill","Fit","Stretch","Tile"};
        for(int i=0;i<4;i++){float w=(content.w-24)*.5f;cp_rect card={content.x+(i%2)*(w+24),content.y+358+(i/2)*126,w,108};
            if(g->wallpaper[i])cp_wallpaper_surface(u->canvas,g->wallpaper[i],card,12,u->theme.surface);
            cp_label(u,(cp_rect){card.x+12,card.y+8,card.w-24,28},fits[i],u->theme.text);}
        if(cp_select(u,80,picker,names,5,&g->language,&g->language_open)){cp_locale locale;if(cp_locale_for_language(tags[g->language],&locale))cp_set_locale(u,&locale);}
    }
    if(g->page==8){
        float x=content.x,y=content.y;cp_window_state state={0};cp_window_get_state(window,&state);
        char info[192];snprintf(info,sizeof info,"Client %.0f x %.0f / position %.0f, %.0f / fullscreen %s",state.width,state.height,state.x,state.y,state.fullscreen?"yes":"no");caption(u,(cp_rect){x,y,content.w,30},info);y+=50;
        if(cp_button(u,1,(cp_rect){x,y,220,38},state.fullscreen?"Leave fullscreen":"Enter fullscreen"))cp_window_set_fullscreen(window,!state.fullscreen);
        caption(u,(cp_rect){x+244,y,content.w-244,38},"Escape leaves fullscreen");y+=56;
        if(cp_button(u,2,(cp_rect){x,y,220,38},state.topmost?"Disable always on top":"Keep window on top"))cp_window_set_topmost(window,!state.topmost);y+=56;
        if(cp_button(u,3,(cp_rect){x,y,220,38},"Resize to 900 x 650"))cp_window_set_size(window,900,650);
        if(cp_button(u,4,(cp_rect){x+244,y,220,38},"Resize to 1100 x 760"))cp_window_set_size(window,1100,760);y+=56;
        if(cp_button(u,5,(cp_rect){x,y,220,38},"Show taskbar badge"))cp_app_set_badge("12",0xffcc3355,0xffffffff);
        if(cp_button(u,6,(cp_rect){x+244,y,220,38},"Clear badge"))cp_app_set_badge(NULL,0,0);y+=56;
        if(cp_button(u,7,(cp_rect){x,y,220,38},"Attention after 3 seconds")){g->attention_at=u->time+3;u->wake_after=fminf(u->wake_after,3);}
        y+=50;caption(u,(cp_rect){x,y,content.w,28},"Switch to another app to see attention. Windows controls taskbar badge visibility.");y+=44;
        if(!g->notifications){if(cp_button(u,8,(cp_rect){x,y,240,38},"Enable desktop notifications")){int32_t error=0;cp_notifications_desc options={"C Port Lab", "CPUI.C.Port.Lab",true,cp_window_waker(window)};g->notifications=cp_notifications_open(&options,&error);snprintf(g->notification_status,sizeof g->notification_status,g->notifications?"Desktop notifications ready":"Windows error: %08lx",(unsigned long)(uint32_t)error);}}
        else{
            if(cp_button(u,9,(cp_rect){x,y,200,38},"Send / replace toast")){cp_notification notification={"C Port Lab","This notification was sent from pure C.",true,true};int32_t error=cp_notifications_send(g->notifications,"gallery-task",&notification);snprintf(g->notification_status,sizeof g->notification_status,"Send result: %08lx",(unsigned long)(uint32_t)error);}
            if(cp_button(u,10,(cp_rect){x+224,y,180,38},"Remove toast"))cp_notifications_remove(g->notifications,"gallery-task");
            if(cp_button(u,11,(cp_rect){x+428,y,180,38},"Clear app history"))cp_notifications_clear(g->notifications);
        }
        caption(u,(cp_rect){x,y+48,content.w,28},g->notification_status);
    }
    if(g->page==9){
        float x=content.x,y=content.y,w=fminf(320,content.w*.5f-12);caption(u,(cp_rect){x,y,content.w,30},"Theme settings apply across all pages");y+=44;
        const char *bases[]={"Neutral","Stone","Zinc","Gray","Slate"};
        caption(u,(cp_rect){x,y,w,28},"Gray palette");cp_rect base_picker={x,y+32,w,36};y+=90;
        char label[80];snprintf(label,sizeof label,"Body text: %.1f px",g->font_size);caption(u,(cp_rect){x,y,w,28},label);cp_slider(u,2,(cp_rect){x,y+32,w,32},&g->font_size,10,24);y+=90;
        snprintf(label,sizeof label,"Text scale: %.2f",g->text_scale);caption(u,(cp_rect){x,y,w,28},label);cp_slider(u,3,(cp_rect){x,y+32,w,32},&g->text_scale,.5f,3);y+=90;
        snprintf(label,sizeof label,"Corner radius: %.1f",g->corner_radius);caption(u,(cp_rect){x,y,w,28},label);cp_slider(u,4,(cp_rect){x,y+32,w,32},&g->corner_radius,0,18);y+=86;
        cp_checkbox(u,5,(cp_rect){x,y,w,36},"Compact density",&g->compact);
        caption(u,(cp_rect){x+w+32,content.y+44,w,28},"Custom accent");if(cp_color_picker(u,6,(cp_rect){x+w+32,content.y+80,w,280},&g->accent))g->custom_accent=true;
        if(cp_button(u,7,(cp_rect){x+w+32,content.y+390,w,36},"Restore defaults")){g->base_color=CP_BASE_ZINC;g->font_size=14;g->text_scale=1;g->corner_radius=6;g->compact=g->custom_accent=false;}
        cp_select(u,1,base_picker,bases,5,&g->base_color,&g->base_open);
    }
    if(g->page==10){const char *languages[]={"English","فارسی","العربية","Français"};const char *tags[]={"en-US","fa","ar","fr"};float x=content.x,y=content.y;
        caption(u,content,"Switch language; references, arguments and plural forms come from Fluent.");y+=44;
        for(size_t i=0;i<4;i++)if(cp_button_ex(u,1+i,(cp_rect){x+(float)i*140,y,126,38},languages[i],(cp_button_options){.variant=g->translation_language==i?CP_BUTTON_PRIMARY:CP_BUTTON_SECONDARY})){g->translation_language=i;cp_ui_set_language(u,tags[i]);}y+=64;
        cp_text_input(u,8,(cp_rect){x,y,content.w,40},g->name,sizeof g->name);y+=60;
        cp_translation_arg args[]={{"name",CP_ARG_STRING,g->name,0},{"n",CP_ARG_NUMBER,NULL,floorf(g->translation_count)}};char translated[2048];size_t n=cp_translate(g->translations,"hello",args,2,translated,sizeof translated);if(n&&n<=sizeof translated)cp_label(u,(cp_rect){x,y,content.w,48},translated,u->theme.text);y+=64;
        cp_slider(u,9,(cp_rect){x,y,content.w,36},&g->translation_count,0,12);y+=56;args[1].number=floorf(g->translation_count);n=cp_translate(g->translations,"files",args,2,translated,sizeof translated);if(n&&n<=sizeof translated)cp_label(u,(cp_rect){x,y,content.w,48},translated,u->theme.text);y+=72;
        caption(u,(cp_rect){x,y,content.w,48},"Missing messages fall back to the source language. Framework labels follow the selected locale.");
    }
    cp_key_end(u);cp_toast_draw(u,&g->toasts,(cp_rect){0,0,width,height});
    cp_state_stats stats=cp_ui_state_stats(u);char footer[128];snprintf(footer,sizeof footer,"Local state: %zu entries / %zu bytes",stats.entries,stats.bytes);
    cp_label(u,(cp_rect){nav.x,height-50,width-40,28},footer,u->theme.muted);
    if(g->smoke&&++g->frames==1){char path[64];snprintf(path,sizeof path,"gallery-%zu.bmp",g->page);PostQuitMessage(cp_capture_frame(u->canvas,path)?0:5);}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous,PWSTR command,int show){
    (void)instance;(void)previous;(void)show;gallery g={0};g.selected_row=SIZE_MAX;g.base_color=CP_BASE_ZINC;g.font_size=14;g.text_scale=1;g.corner_radius=6;g.accent=(cp_color){.23f,.51f,.96f,1};g.enabled=true;g.slider=0.4f;g.low=0.2f;g.high=0.8f;g.number=3.5;g.color=(cp_color){0.2f,0.5f,0.8f,1};g.split=0.7f;g.opacity=0.8f;
    g.date=cp_date_today();g.month=(cp_date){g.date.year,g.date.month,1};g.start=g.end=g.date;
    strcpy_s(g.name,sizeof g.name,"سلام دنیا / Hello");strcpy_s(g.password,sizeof g.password,"Unicode password");
    strcpy_s(g.multiline,sizeof g.multiline,"این یک متن فارسی است.\nSelection and undo work on complete Unicode graphemes.\nEmoji: 👨‍👩‍👧‍👦  é  🇮🇷\n\nUse Ctrl+A, Shift+arrows, Ctrl+Z and Ctrl+Y.");
    cp_tree_item nodes[]={{1,"Project",0,true,true,false},{2,"Source",1,true,true,false},{3,"render.c",2,false,false,false},{4,"widgets.c",2,false,false,false},{5,"Tests",1,true,false,false},{6,"README",0,false,false,false}};memcpy(g.tree,nodes,sizeof nodes);
    g.smoke=wcsstr(command,L"--smoke")!=NULL;const wchar_t *page=wcsstr(command,L"--page=");if(page)g.page=(size_t)_wtoi(page+7)%11;
    g.keymap=cp_keymap_create();cp_shortcut key;if(!g.keymap)return 2;
    cp_shortcut_parse("mod-s",&key);cp_keymap_bind(g.keymap,key,1,NULL);cp_shortcut_parse("f6",&key);cp_keymap_bind(g.keymap,key,2,NULL);
    strcpy_s(g.bindings,sizeof g.bindings,"save = mod-s\ntheme = f6\n");
    if(!cp_boxes_init(&g.boxes,16)){cp_keymap_destroy(g.keymap);return 2;}uint8_t rgba[64*32*4];for(int y=0;y<32;y++)for(int x=0;x<64;x++){size_t at=((size_t)y*64+x)*4;rgba[at]=(uint8_t)(x*4);rgba[at+1]=(uint8_t)(y*8);rgba[at+2]=(uint8_t)(((x/8+y/8)%2)?224:64);rgba[at+3]=255;}
    for(int i=0;i<4;i++)g.wallpaper[i]=cp_wallpaper_create(64,32,rgba,sizeof rgba,.55f,(cp_wall_fit)i);
    g.translations=cp_translations_create();if(!g.translations)return 2;g.translation_count=3;
    cp_translations_add(g.translations,"en-US","hello = Hello, { $name }!\nfiles = { $n ->\n [one] One file\n *[other] { $n } files\n}\n");
    cp_translations_add(g.translations,"fa","hello = سلام، { $name }!\nfiles = { $n } پرونده\n");
    cp_translations_add(g.translations,"ar","hello = مرحباً، { $name }!\nfiles = { $n ->\n [zero] لا ملفات\n [one] ملف واحد\n [two] ملفان\n [few] { $n } ملفات\n *[other] { $n } ملفاً\n}\n");
    cp_translations_add(g.translations,"fr","hello = Bonjour, { $name } !\nfiles = { $n ->\n [one] { $n } fichier\n *[other] { $n } fichiers\n}\n");cp_translations_set_language(g.translations,"en-US");
    cp_window_desc desc={"C Port Lab - Widget gallery",1100,760,false,frame,&g};int result=cp_run(&desc);
    cp_translations_destroy(g.translations);cp_notifications_destroy(g.notifications);cp_row_selection_dispose(&g.rows);
    for(int i=0;i<4;i++)cp_wallpaper_destroy(g.wallpaper[i]);
    cp_keymap_destroy(g.keymap);cp_layer_dispose(&g.layer);cp_layer_dispose(&g.blur);cp_boxes_dispose(&g.boxes);cp_toasts_dispose(&g.toasts);return result;
}
