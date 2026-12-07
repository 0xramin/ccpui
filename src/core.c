/* Copyright 2026 Chenyme and DEEIX AI. Apache-2.0.
 * C adaptations of CPUI date.rs, motion.rs, inertia.rs, color.rs and id.rs.
 * Changes: C11 APIs, explicit clock/state, validation, ISO parsing.
 */
#include "c_port_core.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <limits.h>
static float clamp(float x,float low,float high){return x<low?low:x>high?high:x;}
int cp_date_month_days(int y,int m){
    if(y<1||y>9999||m<1||m>12)return 0;
    if(m==2)return y%4==0&&(y%100!=0||y%400==0)?29:28;
    return m==4||m==6||m==9||m==11?30:31;
}
bool cp_date_make(int y,int m,int d,cp_date *out){
    int n=cp_date_month_days(y,m);if(!out||!n||d<1||d>n)return false;*out=(cp_date){y,m,d};return true;
}
int64_t cp_date_days(cp_date d){
    int64_t y=(int64_t)d.year-(d.month<=2),era=y/400,yr=y%400;
    int64_t m=(d.month+9)%12,dy=(153*m+2)/5+d.day-1;
    return era*146097+yr*365+yr/4-yr/100+dy-719468;
}
cp_date cp_date_from_days(int64_t days){
    if(days<-719162)days=-719162;if(days>2932896)days=2932896;
    int64_t z=days+719468,era=z/146097,doe=z%146097;
    int64_t year=(doe-doe/1460+doe/36524-doe/146096)/365;
    int64_t doy=doe-(365*year+year/4-year/100),mp=(5*doy+2)/153;
    int day=(int)(doy-(153*mp+2)/5+1),month=(int)(mp<10?mp+3:mp-9);
    return (cp_date){(int)(year+era*400+(month<=2)),month,day};
}
cp_date cp_date_add_days(cp_date d,int64_t n){
    int64_t start=cp_date_days(d);
    if(n>2932896-start)return (cp_date){9999,12,31};
    if(n<-719162-start)return (cp_date){1,1,1};
    return cp_date_from_days(start+n);
}
cp_date cp_date_add_months(cp_date d,int32_t months){
    int64_t ix=(int64_t)d.year*12+d.month-1+months;
    if(ix<12)ix=12;if(ix>119999)ix=119999;
    int y=(int)(ix/12),m=(int)(ix%12+1),last=cp_date_month_days(y,m);
    return (cp_date){y,m,d.day>last?last:d.day};
}
int cp_date_weekday(cp_date d){int n=(int)((cp_date_days(d)+3)%7);return n<0?n+7:n;}
int64_t cp_date_days_until(cp_date from,cp_date to){return cp_date_days(to)-cp_date_days(from);}
cp_date cp_date_today(void){
    time_t now=time(NULL);struct tm value={0};
#ifdef _WIN32
    if(localtime_s(&value,&now))return (cp_date){1970,1,1};
#else
    struct tm *p=localtime(&now);if(!p)return (cp_date){1970,1,1};value=*p;
#endif
    cp_date d;if(!cp_date_make(value.tm_year+1900,value.tm_mon+1,value.tm_mday,&d))return (cp_date){1970,1,1};return d;
}
bool cp_date_parse(const char *s,cp_date *out){
    if(!s||strlen(s)!=10||s[4]!='-'||s[7]!='-')return false;
    int values[3]={0},j=0;for(int i=0;i<10;i++){if(i==4||i==7){j++;continue;}if(s[i]<'0'||s[i]>'9')return false;values[j]=values[j]*10+s[i]-'0';}
    return cp_date_make(values[0],values[1],values[2],out);
}
void cp_date_format(cp_date d,char out[11]){if(out)snprintf(out,11,"%04d-%02d-%02d",d.year,d.month,d.day);}
static float bezier(float c1,float c2,float s){float r=1-s;return 3*r*r*s*c1+3*r*s*s*c2+s*s*s;}
static float param(float x1,float x2,float x){
    float s=x;
    for(int i=0;i<8;i++){
        float error=bezier(x1,x2,s)-x;if(fabsf(error)<1e-6f)return s;
        float r=1-s,slope=3*r*r*x1+6*r*s*(x2-x1)+3*s*s*(1-x2);
        if(fabsf(slope)<1e-6f)break;s-=error/slope;if(s<0||s>1)break;
    }
    float lo=0,hi=1;s=x;for(int i=0;i<32;i++){
        float found=bezier(x1,x2,s);if(fabsf(found-x)<1e-6f)break;
        if(found<x)lo=s;else hi=s;s=(lo+hi)*0.5f;
    }return s;
}
float cp_easing_at(cp_easing e,float t){
    if(!isfinite(t))t=0;t=clamp(t,0,1);
    switch(e.kind){
    case CP_LINEAR:return t;case CP_EASE_IN:return t*t;case CP_EASE_OUT:return 1-(1-t)*(1-t);
    case CP_EASE_IN_OUT:return t<0.5f?2*t*t:1-2*(1-t)*(1-t);
    case CP_CUBIC_BEZIER:
        if(!isfinite(e.x1)||!isfinite(e.x2)||!isfinite(e.y1)||!isfinite(e.y2))return t;
        return bezier(e.y1,e.y2,param(clamp(e.x1,0,1),clamp(e.x2,0,1),t));
    default:return t;
    }
}
cp_motion cp_motion_make(float seconds){return (cp_motion){seconds,{CP_EASE_OUT,0,0,0,0}};}
void cp_transition_start(cp_transition *p,float value,float target,cp_motion motion){
    if(!p)return;
    float seconds=isfinite(motion.seconds)&&motion.seconds>0?motion.seconds:0;
    seconds*=fabsf(target-value);
    *p=(cp_transition){value,target,0,seconds,motion.easing,seconds>0&&value!=target};
}
float cp_transition_step(cp_transition *p,float dt){
    if(!p)return 0;if(!p->active)return p->target;
    if(isfinite(dt)&&dt>0)p->elapsed+=dt;
    float t=clamp(p->elapsed/p->duration,0,1);
    if(t>=1){p->active=false;return p->target;}
    return p->from+(p->target-p->from)*cp_easing_at(p->easing,t);
}
void cp_inertia_drag(cp_inertia *p,uint64_t id,float delta,double now){
    if(!p||!id||!isfinite(delta)||!isfinite(now))return;p->fling_id=0;
    if(p->drag_id!=id){memset(p,0,sizeof *p);p->drag_id=id;}
    p->total+=delta;p->samples[p->count%8]=(cp_drag_sample){now,p->total};p->count++;
}
void cp_inertia_release(cp_inertia *p,double now){
    if(!p||!p->drag_id)return;
    uint64_t id=p->drag_id;p->drag_id=0;uint64_t n=p->count<8?p->count:8;
    if(n<2||!isfinite(now))return;
    cp_drag_sample newest=p->samples[(p->count-1)%8];if(now-newest.time>0.04)return;
    for(uint64_t back=n-1;back>=1;back--){
        cp_drag_sample old=p->samples[(p->count-1-back)%8];
        if(now-old.time>0.1)continue;
        double elapsed=newest.time-old.time;if(elapsed<=0)return;
        float speed=(newest.total-old.total)/(float)elapsed;
        if(fabsf(speed)>=50){p->speed=clamp(speed,-8000,8000);p->fling_id=id;}return;
    }
}
bool cp_inertia_catch(cp_inertia *p){if(!p)return false;bool stopped=p->fling_id!=0;memset(p,0,sizeof *p);return stopped;}
void cp_inertia_stop(cp_inertia *p,uint64_t id){if(p&&p->fling_id==id)p->fling_id=0;}
bool cp_inertia_step(cp_inertia *p,float dt,uint64_t *id,float *delta){
    if(!p||!p->fling_id||!isfinite(dt)||dt<0)return false;
    if(id)*id=p->fling_id;if(delta)*delta=p->speed*dt;p->speed*=powf(0.998f,dt*1000);
    if(fabsf(p->speed)<50)p->fling_id=0;return true;
}
cp_color cp_color_hex(uint32_t rgb){return (cp_color){((rgb>>16)&255)/255.0f,((rgb>>8)&255)/255.0f,(rgb&255)/255.0f,1};}
cp_color cp_color_alpha(cp_color c,float a){c.a=a;return c;}
cp_color cp_color_mix(cp_color a,cp_color b,float t){t=clamp(t,0,1);return (cp_color){a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t,a.a+(b.a-a.a)*t};}
static uint32_t channel(float v){if(!isfinite(v))return 0;return (uint32_t)(clamp(v,0,1)*255+0.5f);}
uint32_t cp_color_argb(cp_color c){return (channel(c.a)<<24)|(channel(c.r)<<16)|(channel(c.g)<<8)|channel(c.b);}
uint64_t cp_id_u64(uint64_t parent,uint64_t key){return (((parent<<5)|(parent>>59))^key)*UINT64_C(0x517cc1b727220a95);}
uint64_t cp_id_bytes(uint64_t parent,const void *bytes,size_t n){
    const uint8_t *p=bytes;if(!p&&n)return 0;
    while(n>=8){uint64_t value=0;for(int i=0;i<8;i++)value|=(uint64_t)p[i]<<(8*i);parent=cp_id_u64(parent,value);p+=8;n-=8;}
    while(n--)parent=cp_id_u64(parent,*p++);return parent;
}
