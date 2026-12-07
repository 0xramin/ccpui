/* Built-in text adapted from CPUI locale.rs. Copyright 2026 Chenyme and DEEIX AI.
 * Apache-2.0. New C API and Windows language enumeration. */
#include "c_port_locale.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
static bool token(const char *p,size_t n,const char *s){if(strlen(s)!=n)return false;for(size_t i=0;i<n;i++){unsigned char c=(unsigned char)p[i];if(c>='A'&&c<='Z')c+='a'-'A';if(c!=(unsigned char)s[i])return false;}return true;}
bool cp_locale_for_language(const char *tag,cp_locale *output){
    if(!tag||!output)return false;const char *end=tag+strcspn(tag,".@"),*part=tag;size_t n=0;while(part+n<end&&part[n]!='-'&&part[n]!='_')n++;
    cp_locale l;if(token(part,n,"en"))l=cp_locale_en();else if(token(part,n,"ja"))l=cp_locale_ja();else if(token(part,n,"ko"))l=cp_locale_ko();else if(token(part,n,"zh")){
        bool traditional=false;part+=n;while(part<end){part++;n=0;while(part+n<end&&part[n]!='-'&&part[n]!='_')n++;if(token(part,n,"hans")){traditional=false;break;}if(token(part,n,"hant")||token(part,n,"tw")||token(part,n,"hk")||token(part,n,"mo"))traditional=true;part+=n;}
        l=traditional?cp_locale_zh_tw():cp_locale_zh_cn();
    }else return false;*output=l;return true;
}
cp_language_list cp_preferred_languages(void){
    cp_language_list result={0};
#ifdef _WIN32
    ULONG count=0,length=0;if(!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME,&count,NULL,&length)||!length)return result;
    wchar_t *wide=calloc((size_t)length+1,sizeof *wide);if(!wide)return result;
    if(!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME,&count,wide,&length)){free(wide);return result;}
    int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,(int)length,NULL,0,NULL,NULL);
    if(bytes>0){result.tags=calloc((size_t)bytes+1,1);if(result.tags&&WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,(int)length,result.tags,bytes,NULL,NULL)){
        size_t at=0;while(at<(size_t)bytes&&result.tags[at]){result.count++;at+=strlen(result.tags+at)+1;}
    }else{free(result.tags);result.tags=NULL;}}free(wide);
#endif
    return result;
}
void cp_languages_dispose(cp_language_list *list){if(list){free(list->tags);*list=(cp_language_list){0};}}
cp_locale cp_locale_system(void){cp_locale locale=cp_locale_en();cp_language_list list=cp_preferred_languages();const char *tag=list.tags;for(size_t i=0;i<list.count;i++){if(cp_locale_for_language(tag,&locale))break;tag+=strlen(tag)+1;}cp_languages_dispose(&list);return locale;}
size_t cp_locale_month_heading(const cp_locale *locale,int year,int month,char *output,size_t capacity){
    if(output&&capacity)output[0]=0;if(!locale||year<1||year>9999||month<1||month>12||!locale->month_heading||!locale->months[month-1])return 0;
    char number[16];snprintf(number,sizeof number,"%d",year);const char *format=locale->month_heading;size_t required=0;
    for(int pass=0;pass<2;pass++){size_t at=0;for(size_t i=0;format[i];){const char *part=format+i;size_t n=1,skip=1;
        if(!strncmp(part,"{month}",7)){part=locale->months[month-1];n=strlen(part);skip=7;}else if(!strncmp(part,"{year}",6)){part=number;n=strlen(part);skip=6;}
        if(pass)memcpy(output+at,part,n);at+=n;i+=skip;
    }if(!pass){required=at;if(!output||capacity<=required)break;}else output[at]=0;}
    return required;
}
cp_locale cp_locale_en(void){return (cp_locale){
    .ok="OK",
    .cancel="Cancel",
    .cut="Cut",
    .copy="Copy",
    .paste="Paste",
    .select_all="Select All",
    .decrease="Decrease",
    .increase="Increase",
    .clear="Clear",
    .close="Close",
    .show_password="Show password",
    .hide_password="Hide password",
    .search="Search…",
    .no_results="No results",
    .months={
                "January",
                "February",
                "March",
                "April",
                "May",
                "June",
                "July",
                "August",
                "September",
                "October",
                "November",
                "December",
            },
    .weekdays={"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"},
    .month_heading="{month} {year}",
    .week_starts_on_sunday=true,
    .previous_month="Previous month",
    .next_month="Next month",
    .pick_date="Pick a date",
    .pick_date_range="Pick a date range",
    .saturation_brightness="Saturation and brightness",
    .hue="Hue",
    .opacity="Opacity",
};}
cp_locale cp_locale_zh_cn(void){return (cp_locale){
    .ok="确定",
    .cancel="取消",
    .cut="剪切",
    .copy="拷贝",
    .paste="粘贴",
    .select_all="全选",
    .decrease="减少",
    .increase="增加",
    .clear="清除",
    .close="关闭",
    .show_password="显示密码",
    .hide_password="隐藏密码",
    .search="搜索…",
    .no_results="没有匹配的选项",
    .months={
                "1月", "2月", "3月", "4月", "5月", "6月", "7月", "8月", "9月", "10月", "11月",
                "12月",
            },
    .weekdays={"一", "二", "三", "四", "五", "六", "日"},
    .month_heading="{year}年{month}",
    .week_starts_on_sunday=false,
    .previous_month="上个月",
    .next_month="下个月",
    .pick_date="选择日期",
    .pick_date_range="选择日期范围",
    .saturation_brightness="饱和度和亮度",
    .hue="色相",
    .opacity="不透明度",
};}
cp_locale cp_locale_zh_tw(void){return (cp_locale){
    .ok="確定",
    .cancel="取消",
    .cut="剪下",
    .copy="拷貝",
    .paste="貼上",
    .select_all="全選",
    .decrease="減少",
    .increase="增加",
    .clear="清除",
    .close="關閉",
    .show_password="顯示密碼",
    .hide_password="隱藏密碼",
    .search="搜尋…",
    .no_results="沒有符合的選項",
    .months={
                "1月", "2月", "3月", "4月", "5月", "6月", "7月", "8月", "9月", "10月", "11月",
                "12月",
            },
    .weekdays={"一", "二", "三", "四", "五", "六", "日"},
    .month_heading="{year}年{month}",
    .week_starts_on_sunday=true,
    .previous_month="上個月",
    .next_month="下個月",
    .pick_date="選擇日期",
    .pick_date_range="選擇日期範圍",
    .saturation_brightness="飽和度與亮度",
    .hue="色相",
    .opacity="不透明度",
};}
cp_locale cp_locale_ja(void){return (cp_locale){
    .ok="OK",
    .cancel="キャンセル",
    .cut="カット",
    .copy="コピー",
    .paste="ペースト",
    .select_all="すべてを選択",
    .decrease="減らす",
    .increase="増やす",
    .clear="消去",
    .close="閉じる",
    .show_password="パスワードを表示",
    .hide_password="パスワードを隠す",
    .search="検索…",
    .no_results="一致する項目はありません",
    .months={
                "1月", "2月", "3月", "4月", "5月", "6月", "7月", "8月", "9月", "10月", "11月",
                "12月",
            },
    .weekdays={"月", "火", "水", "木", "金", "土", "日"},
    .month_heading="{year}年{month}",
    .week_starts_on_sunday=true,
    .previous_month="前の月",
    .next_month="次の月",
    .pick_date="日付を選択",
    .pick_date_range="期間を選択",
    .saturation_brightness="彩度と明度",
    .hue="色相",
    .opacity="不透明度",
};}
cp_locale cp_locale_ko(void){return (cp_locale){
    .ok="확인",
    .cancel="취소",
    .cut="오려두기",
    .copy="복사하기",
    .paste="붙여넣기",
    .select_all="모두 선택",
    .decrease="줄이기",
    .increase="늘리기",
    .clear="지우기",
    .close="닫기",
    .show_password="암호 보기",
    .hide_password="암호 숨기기",
    .search="검색…",
    .no_results="일치하는 항목 없음",
    .months={
                "1월", "2월", "3월", "4월", "5월", "6월", "7월", "8월", "9월", "10월", "11월",
                "12월",
            },
    .weekdays={"월", "화", "수", "목", "금", "토", "일"},
    .month_heading="{year}년 {month}",
    .week_starts_on_sunday=true,
    .previous_month="이전 달",
    .next_month="다음 달",
    .pick_date="날짜 선택",
    .pick_date_range="기간 선택",
    .saturation_brightness="채도 및 밝기",
    .hue="색상",
    .opacity="불투명도",
};}
