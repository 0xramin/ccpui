#include "c_port_theme.h"
#include <stdio.h>
#include <math.h>
static int checks,failures;
#define CHECK(x) do{checks++;if(!(x)){if(failures<15)fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
int main(int argc,char **argv){
    if(argc!=2)return 2;FILE *file=fopen(argv[1],"r");if(!file)return 2;char kind;int cases=0;
    while(fscanf(file," %c",&kind)==1){
        if(kind=='C'){int dark,base,accent;if(fscanf(file,"%d%d%d",&dark,&base,&accent)!=3)return 3;
            cp_theme t=cp_theme_base(dark?cp_dark_theme():cp_light_theme(),(cp_base_color)base);if(accent)t=cp_theme_accent(t,accent==1?0xff16a34a:0xfffdea35);
            uint32_t colors[]={t.background,t.text,t.surface,t.hover,t.muted,t.border,t.border_strong,t.accent,t.accent_hover,t.accent_active,t.accent_foreground,t.secondary,t.secondary_foreground,t.danger,t.danger_hover,t.danger_active,t.danger_foreground,t.success,t.success_foreground,t.warning,t.warning_foreground,t.ring,t.shadow,t.scrim,t.tooltip,t.tooltip_foreground,t.selection};
            for(size_t i=0;i<sizeof colors/sizeof colors[0];i++){unsigned expected;if(fscanf(file,"%x",&expected)!=1)return 3;CHECK(colors[i]==expected);}
        }else if(kind=='S'){float size,scale;int compact;if(fscanf(file,"%f%f%d",&size,&scale,&compact)!=3)return 3;
            cp_theme t=cp_theme_text_scale(cp_theme_font_size(cp_light_theme(),size),scale);if(compact)t=cp_theme_compact(t);
            float sizes[]={t.font_size,t.font_size_sm,t.font_size_heading,t.font_size_title,t.text_scale,t.radius_sm,t.radius,t.radius_lg,t.control_height_sm,t.control_height,t.control_height_lg,t.row_height,t.spacing,t.motion,t.disabled_opacity,cp_theme_text_size(t,20)};
            for(size_t i=0;i<sizeof sizes/sizeof sizes[0];i++){float expected;if(fscanf(file,"%f",&expected)!=1)return 3;CHECK(fabsf(sizes[i]-expected)<.0001f);}
        }else return 3;cases++;
    }fclose(file);
    cp_theme t=cp_theme_radius(cp_light_theme(),9);CHECK(t.radius==9&&t.radius_sm==6&&t.radius_lg==15);
    t=cp_theme_radius(t,-1);CHECK(!t.radius&&!t.radius_sm&&!t.radius_lg);t=cp_theme_text_scale(cp_light_theme(),NAN);CHECK(t.text_scale==1);
    CHECK(cp_theme_is_dark(cp_dark_theme())&&!cp_theme_is_dark(cp_light_theme()));
    t=cp_theme_blend(cp_dark_theme(),cp_light_theme(),1);CHECK(t.background==cp_light_theme().background);t=cp_theme_blend(cp_dark_theme(),cp_light_theme(),0);CHECK(t.background==cp_dark_theme().background);
    printf("original theme cases=%d checks=%d failures=%d\n",cases,checks,failures);return failures?1:0;
}
