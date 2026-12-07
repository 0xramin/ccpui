/* Visual caret stops and word endpoints adapted from CPUI text_input/editor.rs. */
#include "text_visual.h"
#include "c_port_edit.h"
#include <string.h>
#include <math.h>
typedef struct {cp_visual_point point;void *user;cp_text_position best;float from,distance;int direction;size_t bytes;bool far;} search;
static size_t units(const char *s,size_t from,size_t to){size_t n=0;for(size_t i=from;i<to;i++){unsigned char c=(unsigned char)s[i];if((c&0xc0)!=0x80)n+=c>=0xf0?2:1;}return n;}
static void consider(search *s,size_t byte,size_t unit,bool before){
    if((!byte&&before)||(byte==s->bytes&&!before))return;float x=0,other=0;if(!s->point(s->user,unit,before,&x,&other)||!isfinite(x))return;
    float distance=s->direction<0?s->from-x:x-s->from;if(distance<=1.f/1024)return;bool far=s->direction<0?x<=other+1.f/1024:x>=other-1.f/1024;
    if(s->best.byte==SIZE_MAX||distance<s->distance-1.f/1024||(fabsf(distance-s->distance)<=1.f/1024&&far&&!s->far)){s->best=(cp_text_position){byte,before};s->distance=distance;s->far=far;}
}
cp_text_position cp_visual_neighbor(const char *text,cp_text_position from,int direction,bool word,cp_visual_point point,void *user){
    cp_text_position none={SIZE_MAX,true};if(!text||!point||!direction)return none;size_t bytes=strlen(text);if(!bytes)return none;if(from.byte>bytes)from.byte=bytes;
    float origin=0,other=0;if(!point(user,units(text,0,from.byte),from.before,&origin,&other))return none;search s={point,user,none,origin,0,direction,bytes,false};
    consider(&s,0,0,false);size_t at=0,unit=0;
    while(at<bytes){size_t next=word?cp_word_next(text,bytes,at):cp_grapheme_next(text,bytes,at);if(next<=at)break;size_t end=unit+units(text,at,next);
        if(word){if(cp_word_has_letters(text+at,next-at)){float left=0,right=0;point(user,unit,false,&left,&other);point(user,end,true,&right,&other);bool to_end=(direction>0)==(right>=left);size_t target=to_end?next:at,target_unit=to_end?end:unit;consider(&s,target,target_unit,false);consider(&s,target,target_unit,true);}}
        else{consider(&s,at,unit,false);consider(&s,at,unit,true);}at=next;unit=end;
    }consider(&s,bytes,unit,true);return s.best;
}
