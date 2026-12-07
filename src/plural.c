#include "ftl_internal.h"
#include <string.h>
#include <math.h>
#include <stdlib.h>
#define d2s_buffered_n cp_ryu_d2s_buffered_n
#include "ryu/ryu.h"
#include "plural_data.h"
size_t ftl_number(double number,char *out,size_t capacity,unsigned minimum){
    char scientific[32],digits[24],expanded[400];size_t used=0,count=0;bool negative=signbit(number)!=0;double absolute=fabs(number);
    if(isnan(number)){if(out&&capacity>3)memcpy(out,"NaN",4);return 3;}if(isinf(number)){const char *s=negative?"-inf":"inf";size_t n=strlen(s);if(out&&capacity>n)memcpy(out,s,n+1);return n;}
    int n=cp_ryu_d2s_buffered_n(absolute,scientific);scientific[n]=0;char *e=strchr(scientific,'E');if(!e)return SIZE_MAX;int exponent=atoi(e+1);for(char *p=scientific;p<e;p++)if(*p!='.')digits[count++]=*p;
    if(negative)expanded[used++]='-';int point=exponent+1;
    if(point<=0){expanded[used++]='0';expanded[used++]='.';for(int i=0;i<-point;i++)expanded[used++]='0';memcpy(expanded+used,digits,count);used+=count;}
    else{for(int i=0;i<point;i++)expanded[used++]=(size_t)i<count?digits[i]:'0';if((size_t)point<count){expanded[used++]='.';memcpy(expanded+used,digits+point,count-(size_t)point);used+=count-(size_t)point;}}
    expanded[used]=0;char *dot=strchr(expanded,'.');size_t fractions=dot?used-(size_t)(dot-expanded)-1:0,missing=minimum>fractions?minimum-fractions:0;
    size_t required=used+missing+((missing&&!dot)?1:0);if(out&&capacity>required){memcpy(out,expanded,used);if(missing){if(!dot)out[used++]='.';memset(out+used,'0',missing);}out[required]=0;}return required;
}
cp_plural_category ftl_plural(const char *tag,double n,unsigned minimum){
    if(!isfinite(n))return CP_PLURAL_OTHER;char number[1400];size_t length=ftl_number(fabs(n),number,sizeof number,0);if(length==SIZE_MAX)return CP_PLURAL_OTHER;
    cp_plural_operands po={0};po.n=fabs(n);po.i=po.n>=18446744073709551616.0?UINT64_MAX:(uint64_t)po.n;char *dot=strchr(number,'.');
    if(dot){size_t digits=strlen(dot+1);po.v=digits;for(char *s=dot+1;*s;s++)po.f=po.f*10+(unsigned)(*s-'0');char *end=dot+1+digits;while(end>dot+1&&end[-1]=='0')end--;po.w=(uint64_t)(end-dot-1);for(char *s=dot+1;s<end;s++)po.t=po.t*10+(unsigned)(*s-'0');}
    if(po.v<minimum){uint64_t power=1,base=10,exponent=minimum-po.v;while(exponent){if(exponent&1)power*=base;base*=base;exponent>>=1;}po.f*=power;po.v=minimum;}
    char lower[128];size_t at=0;for(;tag&&tag[at]&&at+1<sizeof lower;at++){char c=tag[at];lower[at]=c>='A'&&c<='Z'?(char)(c+32):c;}lower[at]=0;
    for(size_t i=0;i<sizeof cardinal_rules/sizeof *cardinal_rules;i++){const char *a=cardinal_rules[i].tag;size_t j=0;for(;a[j]&&lower[j];j++){char c=a[j];if(c>='A'&&c<='Z')c=(char)(c+32);if(c!=lower[j])break;}if(!a[j]&&!lower[j])return cardinal_rules[i].rule(po);}
    char *dash=strchr(lower,'-');if(dash)*dash=0;for(size_t i=0;i<sizeof cardinal_rules/sizeof *cardinal_rules;i++)if(!strcmp(cardinal_rules[i].tag,lower))return cardinal_rules[i].rule(po);
    for(size_t i=0;i<sizeof cardinal_rules/sizeof *cardinal_rules;i++)if(!strcmp(cardinal_rules[i].tag,"en"))return cardinal_rules[i].rule(po);return CP_PLURAL_OTHER;
}
