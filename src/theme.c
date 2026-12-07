/* Theme constants/math adapted from CPUI theme.rs. Copyright 2026 Chenyme
 * and DEEIX AI. Apache-2.0. C canvas colors round to 8 bits per channel. */
#include "c_port_theme.h"
#include "c_port_core.h"
#include <math.h>
static cp_color unpack(uint32_t c){cp_color v=cp_color_hex(c);v.a=(c>>24)/255.0f;return v;}
static float snap(float v,float steps){return roundf(v*steps)/steps;}
static float even(float v){return roundf(v*.5f)*2;}
static float more(float base,float body){return fmaxf(fmaxf(body,14)-fmaxf(base,14),0);}
static float scale_size(float v,float base,float body,float scale){return snap(v<=base?v*scale:v+(body-base),1024);}
static float unheight(float h,float grow){float below=floorf((h-grow)*.5f)*2;if(even(below+grow)==h)return below;if(even(below+2+grow)==h)return below+2;return snap(h-grow,64);}
static cp_theme unscaled(cp_theme t){
    float scale=t.text_scale;if(!isfinite(scale)||scale<=0){t.text_scale=1;return t;}if(scale==1)return t;
    float body=t.font_size,base=snap(body/scale,64),grow=more(base,body);
    t.font_size=base;t.font_size_sm=t.font_size_sm<=body?snap(t.font_size_sm/scale,64):snap(t.font_size_sm-(body-base),64);
    t.font_size_heading=t.font_size_heading<=body?snap(t.font_size_heading/scale,64):snap(t.font_size_heading-(body-base),64);
    t.font_size_title=t.font_size_title<=body?snap(t.font_size_title/scale,64):snap(t.font_size_title-(body-base),64);t.text_scale=1;
    if(grow!=0){t.control_height_sm=unheight(t.control_height_sm,grow);t.control_height=unheight(t.control_height,grow);t.control_height_lg=unheight(t.control_height_lg,grow);t.row_height=unheight(t.row_height,grow);}return t;
}
bool cp_theme_is_dark(cp_theme t){cp_color c=unpack(t.background);return .2126f*c.r+.7152f*c.g+.0722f*c.b<.5f;}
cp_theme cp_theme_text_scale(cp_theme t,float scale){
    if(!isfinite(scale))scale=1;scale=fminf(3,fmaxf(.5f,scale));if(scale==t.text_scale)return t;t=unscaled(t);if(scale==1)return t;
    float base=t.font_size,body=snap(base*scale,1024),grow=more(base,body);t.font_size=body;
    t.font_size_sm=scale_size(t.font_size_sm,base,body,scale);t.font_size_heading=scale_size(t.font_size_heading,base,body,scale);t.font_size_title=scale_size(t.font_size_title,base,body,scale);t.text_scale=scale;
    if(grow!=0){t.control_height_sm=even(t.control_height_sm+grow);t.control_height=even(t.control_height+grow);t.control_height_lg=even(t.control_height_lg+grow);t.row_height=even(t.row_height+grow);}return t;
}
cp_theme cp_theme_font_size(cp_theme t,float size){
    if(!isfinite(size)||size<=0||size>4096)return t;float scale=t.text_scale;cp_theme base=unscaled(t);if(base.font_size<=0)return t;
    float ratio=size/base.font_size,grow=fmaxf(size,14)/fmaxf(base.font_size,14);base.font_size=size;
    base.font_size_sm=roundf(base.font_size_sm*ratio);base.font_size_heading=roundf(base.font_size_heading*ratio);base.font_size_title=roundf(base.font_size_title*ratio);
    base.control_height_sm=even(base.control_height_sm*grow);base.control_height=even(base.control_height*grow);base.control_height_lg=even(base.control_height_lg*grow);base.row_height=even(base.row_height*grow);return cp_theme_text_scale(base,scale);
}
cp_theme cp_theme_radius(cp_theme t,float radius){if(!isfinite(radius))return t;radius=fmaxf(0,radius);t.radius=radius;t.radius_sm=roundf(radius*2/3);t.radius_lg=roundf(radius*5/3);return t;}
cp_theme cp_theme_compact(cp_theme t){float scale=t.text_scale;cp_theme base=unscaled(t);base.spacing=roundf(t.spacing*.75f);base.gap=base.spacing;
    base.control_height_sm=even(base.control_height_sm*.875f);base.control_height=even(base.control_height*.875f);base.control_height_lg=even(base.control_height_lg*.875f);base.row_height=even(base.row_height*.875f);return cp_theme_text_scale(base,scale);}
float cp_theme_text_size(cp_theme t,float size){if(t.text_scale==1)return size;cp_theme base=unscaled(t);return scale_size(size,base.font_size,t.font_size,t.text_scale);}
float cp_theme_taller(cp_theme t,float height){return t.text_scale==1?height:even(height+more(unscaled(t).font_size,t.font_size));}
float cp_theme_taller_rows(cp_theme t,float height){cp_theme base=unscaled(t);return t.text_scale==1?height:even(height*t.row_height/base.row_height);}
float cp_theme_wider(cp_theme t,float width){cp_theme base=unscaled(t);return t.text_scale==1?width:even(width*t.font_size/base.font_size);}
cp_theme cp_theme_accent(cp_theme t,uint32_t argb){cp_color c=unpack(argb),black=cp_color_hex(0),white=cp_color_hex(0xffffff);bool dark=cp_theme_is_dark(t);
    t.accent=argb;t.accent_hover=cp_color_argb(cp_color_mix(c,dark?white:black,dark?.16f:.14f));t.accent_active=cp_color_argb(cp_color_mix(c,black,dark?.16f:.28f));
    t.accent_foreground=.2126f*c.r+.7152f*c.g+.0722f*c.b>.6f?0xff000000:0xffffffff;t.ring=(t.ring&0xff000000)|(argb&0xffffff);t.selection=(t.selection&0xff000000)|(argb&0xffffff);return t;
}
cp_theme cp_light_theme(void){return (cp_theme){
    .background=0xffffffffu,
    .text=0xff18181bu,
    .surface=0xffffffffu,
    .hover=0xfff4f4f5u,
    .muted=0xff71717au,
    .border=0xffe4e4e7u,
    .border_strong=0xffc4c4ccu,
    .accent=0xff2563ebu,
    .accent_hover=0xff1d4ed8u,
    .accent_active=0xff1e40afu,
    .accent_foreground=0xffffffffu,
    .secondary=0xffe9e9ebu,
    .secondary_foreground=0xff18181bu,
    .danger=0xffdc2626u,
    .danger_hover=0xffb91c1cu,
    .danger_active=0xff991b1bu,
    .danger_foreground=0xffffffffu,
    .success=0xff16a34au,
    .success_foreground=0xffffffffu,
    .warning=0xffd97706u,
    .warning_foreground=0xffffffffu,
    .ring=0x472563ebu,
    .shadow=0x12000000u,
    .scrim=0x52000000u,
    .tooltip=0xff18181bu,
    .tooltip_foreground=0xfffafafau,
    .selection=0x382563ebu,
    .font_size=14.0f,
    .font_size_sm=12.0f,
    .font_size_heading=18.0f,
    .font_size_title=24.0f,
    .text_scale=1.0f,
    .radius_sm=4.0f,
    .radius=6.0f,
    .radius_lg=10.0f,
    .control_height_sm=24.0f,
    .control_height=32.0f,
    .control_height_lg=40.0f,
    .row_height=28.0f,
    .spacing=8.0f,
    .motion=0.12f,
    .disabled_opacity=0.5f,
    .padding=12,.gap=8};}
cp_theme cp_dark_theme(void){return (cp_theme){
    .background=0xff18181bu,
    .text=0xfff4f4f5u,
    .surface=0xff1f1f23u,
    .hover=0xff27272au,
    .muted=0xffa1a1aau,
    .border=0xff2e2e33u,
    .border_strong=0xff46464eu,
    .accent=0xff3b82f6u,
    .accent_hover=0xff5b95f7u,
    .accent_active=0xff2563ebu,
    .accent_foreground=0xffffffffu,
    .secondary=0xff333337u,
    .secondary_foreground=0xfff4f4f5u,
    .danger=0xffef4444u,
    .danger_hover=0xfff26363u,
    .danger_active=0xffdc2626u,
    .danger_foreground=0xffffffffu,
    .success=0xff22c55eu,
    .success_foreground=0xff052e16u,
    .warning=0xfff59e0bu,
    .warning_foreground=0xff451a03u,
    .ring=0x663b82f6u,
    .shadow=0x59000000u,
    .scrim=0x99000000u,
    .tooltip=0xfff4f4f5u,
    .tooltip_foreground=0xff18181bu,
    .selection=0x613b82f6u,
    .font_size=14.0f,
    .font_size_sm=12.0f,
    .font_size_heading=18.0f,
    .font_size_title=24.0f,
    .text_scale=1.0f,
    .radius_sm=4.0f,
    .radius=6.0f,
    .radius_lg=10.0f,
    .control_height_sm=24.0f,
    .control_height=32.0f,
    .control_height_lg=40.0f,
    .row_height=28.0f,
    .spacing=8.0f,
    .motion=0.12f,
    .disabled_opacity=0.5f,
    .padding=12,.gap=8};}
static const uint32_t light_grays[5][7]={
    {0xff171717u,0xfff5f5f5u,0xff737373u,0xffe5e5e5u,0xffc5c5c5u,0xffeaeaeau,0xfffafafau},
    {0xff1c1917u,0xfff5f5f4u,0xff78716cu,0xffe7e5e4u,0xffc8c4c2u,0xffebeae9u,0xfffafaf9u},
    {0xff18181bu,0xfff4f4f5u,0xff71717au,0xffe4e4e7u,0xffc4c4ccu,0xffe9e9ebu,0xfffafafau},
    {0xff111827u,0xfff3f4f6u,0xff6b7280u,0xffe5e7ebu,0xffc1c6ceu,0xffe9ebeeu,0xfff9fafbu},
    {0xff0f172au,0xfff1f5f9u,0xff64748bu,0xffe2e8f0u,0xffbbc6d5u,0xffe7ecf3u,0xfff8fafcu},
};
static const uint32_t dark_grays[5][8]={
    {0xff171717u,0xfff5f5f5u,0xff1e1e1eu,0xff262626u,0xffa3a3a3u,0xff2e2e2eu,0xff474747u,0xff333333u},
    {0xff1c1917u,0xfff5f5f4u,0xff221f1du,0xff292524u,0xffa8a29eu,0xff312d2bu,0xff4b4743u,0xff363230u},
    {0xff18181bu,0xfff4f4f5u,0xff1f1f23u,0xff27272au,0xffa1a1aau,0xff2e2e33u,0xff46464eu,0xff333337u},
    {0xff111827u,0xfff3f4f6u,0xff18202fu,0xff1f2937u,0xff9ca3afu,0xff26303fu,0xff3e4858u,0xff2b3544u},
    {0xff0f172au,0xfff1f5f9u,0xff162032u,0xff1e293bu,0xff94a3b8u,0xff243043u,0xff3a485cu,0xff283548u},
};
cp_theme cp_theme_base(cp_theme t,cp_base_color base){
    if(base<CP_BASE_NEUTRAL||base>CP_BASE_SLATE)return t;
    if(cp_theme_is_dark(t)){const uint32_t *p=dark_grays[base];t.background=p[0];t.text=p[1];t.surface=p[2];t.hover=p[3];t.muted=p[4];t.border=p[5];t.border_strong=p[6];t.secondary=p[7];t.tooltip=t.text;t.tooltip_foreground=t.background;
    }else{const uint32_t *p=light_grays[base];t.background=t.surface=0xffffffff;t.text=p[0];t.hover=p[1];t.muted=p[2];t.border=p[3];t.border_strong=p[4];t.secondary=p[5];t.tooltip=t.text;t.tooltip_foreground=p[6];}t.secondary_foreground=t.text;return t;
}
cp_theme cp_theme_blend(cp_theme from,cp_theme to,float factor){
    if(!isfinite(factor))factor=0;factor=fminf(1,fmaxf(0,factor));cp_theme result=to;
    result.background=cp_color_argb(cp_color_mix(unpack(from.background),unpack(to.background),factor));
    result.text=cp_color_argb(cp_color_mix(unpack(from.text),unpack(to.text),factor));
    result.surface=cp_color_argb(cp_color_mix(unpack(from.surface),unpack(to.surface),factor));
    result.hover=cp_color_argb(cp_color_mix(unpack(from.hover),unpack(to.hover),factor));
    result.muted=cp_color_argb(cp_color_mix(unpack(from.muted),unpack(to.muted),factor));
    result.border=cp_color_argb(cp_color_mix(unpack(from.border),unpack(to.border),factor));
    result.border_strong=cp_color_argb(cp_color_mix(unpack(from.border_strong),unpack(to.border_strong),factor));
    result.accent=cp_color_argb(cp_color_mix(unpack(from.accent),unpack(to.accent),factor));
    result.accent_hover=cp_color_argb(cp_color_mix(unpack(from.accent_hover),unpack(to.accent_hover),factor));
    result.accent_active=cp_color_argb(cp_color_mix(unpack(from.accent_active),unpack(to.accent_active),factor));
    result.accent_foreground=cp_color_argb(cp_color_mix(unpack(from.accent_foreground),unpack(to.accent_foreground),factor));
    result.secondary=cp_color_argb(cp_color_mix(unpack(from.secondary),unpack(to.secondary),factor));
    result.secondary_foreground=cp_color_argb(cp_color_mix(unpack(from.secondary_foreground),unpack(to.secondary_foreground),factor));
    result.danger=cp_color_argb(cp_color_mix(unpack(from.danger),unpack(to.danger),factor));
    result.danger_hover=cp_color_argb(cp_color_mix(unpack(from.danger_hover),unpack(to.danger_hover),factor));
    result.danger_active=cp_color_argb(cp_color_mix(unpack(from.danger_active),unpack(to.danger_active),factor));
    result.danger_foreground=cp_color_argb(cp_color_mix(unpack(from.danger_foreground),unpack(to.danger_foreground),factor));
    result.success=cp_color_argb(cp_color_mix(unpack(from.success),unpack(to.success),factor));
    result.success_foreground=cp_color_argb(cp_color_mix(unpack(from.success_foreground),unpack(to.success_foreground),factor));
    result.warning=cp_color_argb(cp_color_mix(unpack(from.warning),unpack(to.warning),factor));
    result.warning_foreground=cp_color_argb(cp_color_mix(unpack(from.warning_foreground),unpack(to.warning_foreground),factor));
    result.ring=cp_color_argb(cp_color_mix(unpack(from.ring),unpack(to.ring),factor));
    result.shadow=cp_color_argb(cp_color_mix(unpack(from.shadow),unpack(to.shadow),factor));
    result.scrim=cp_color_argb(cp_color_mix(unpack(from.scrim),unpack(to.scrim),factor));
    result.tooltip=cp_color_argb(cp_color_mix(unpack(from.tooltip),unpack(to.tooltip),factor));
    result.tooltip_foreground=cp_color_argb(cp_color_mix(unpack(from.tooltip_foreground),unpack(to.tooltip_foreground),factor));
    result.selection=cp_color_argb(cp_color_mix(unpack(from.selection),unpack(to.selection),factor));
    return result;
}
