/* Native UI Automation providers written in C. The COM threading model routes
 * provider calls to the window's STA. Snapshots are published at frame end. */
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ole2.h>
#include <UIAutomation.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#include "c_port_access.h"
typedef struct provider provider;
static LONG attached_windows;
size_t cp_uia_attached_windows(void){return (size_t)InterlockedCompareExchange(&attached_windows,0,0);}
typedef struct {int kind;uint64_t id;double number;char text[1024];} action;
typedef struct {
    LONG references;HWND hwnd;cp_ui *ui;provider *root,*providers;bool com;
    action actions[32];unsigned count;uint64_t focus;size_t nodes;uint64_t nodes_hash;
} bridge;
struct provider {
    IRawElementProviderSimple simple;IRawElementProviderFragment fragment;IRawElementProviderFragmentRoot root;
    IInvokeProvider invoke;IValueProvider value;IRangeValueProvider range;IToggleProvider toggle;ISelectionItemProvider selection;ISelectionProvider selection_group;IExpandCollapseProvider expand;
    LONG references;bridge *bridge;provider *previous,*next;uint64_t id;cp_access_role role;
};
static provider *create(bridge *,uint64_t);
static HRESULT query(provider *,REFIID,void **);
static ULONG release(provider *p){LONG refs=InterlockedDecrement(&p->references);if(!refs){bridge *b=p->bridge;if(p->previous)p->previous->next=p->next;else b->providers=p->next;if(p->next)p->next->previous=p->previous;free(p);if(!InterlockedDecrement(&b->references))free(b);}return (ULONG)refs;}
#define OWNER(p,field) ((provider *)((char *)(p)-offsetof(provider,field)))
#define COM_METHODS(prefix,Type,field) \
static HRESULT STDMETHODCALLTYPE prefix##_query(Type *self,REFIID iid,void **out){return query(OWNER(self,field),iid,out);} \
static ULONG STDMETHODCALLTYPE prefix##_add(Type *self){return (ULONG)InterlockedIncrement(&OWNER(self,field)->references);} \
static ULONG STDMETHODCALLTYPE prefix##_release(Type *self){return release(OWNER(self,field));}
COM_METHODS(simple,IRawElementProviderSimple,simple)
COM_METHODS(fragment,IRawElementProviderFragment,fragment)
COM_METHODS(root,IRawElementProviderFragmentRoot,root)
COM_METHODS(invoke,IInvokeProvider,invoke)
COM_METHODS(value,IValueProvider,value)
COM_METHODS(range,IRangeValueProvider,range)
COM_METHODS(toggle,IToggleProvider,toggle)
COM_METHODS(selection,ISelectionItemProvider,selection)
COM_METHODS(expand,IExpandCollapseProvider,expand)
COM_METHODS(selection_group,ISelectionProvider,selection_group)
static HRESULT node(provider *p,cp_access_node *out){
    if(!p->bridge->ui||!p->bridge->hwnd)return UIA_E_ELEMENTNOTAVAILABLE;
    if(!p->id){RECT r;GetClientRect(p->bridge->hwnd,&r);float scale=p->bridge->ui->canvas?p->bridge->ui->canvas->scale:1;
        *out=(cp_access_node){0,0,CP_ACCESS_GROUP,{0,0,(r.right-r.left)/scale,(r.bottom-r.top)/scale},"C Port Lab","",0,0,0,0};return S_OK;}
    return cp_access_find(p->bridge->ui,p->id,out)?S_OK:UIA_E_ELEMENTNOTAVAILABLE;
}
static BSTR bstr(const char *text){
    if(!text)text="";int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,NULL,0);if(!n)return SysAllocString(L"");
    BSTR result=SysAllocStringLen(NULL,(UINT)n-1);if(result)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,result,n);return result;
}
static bool invokable(cp_access_role r){return r==CP_ACCESS_ROW||r==CP_ACCESS_COLUMNHEADER||r==CP_ACCESS_LINK||r==CP_ACCESS_BUTTON||r==CP_ACCESS_RADIO||r==CP_ACCESS_TAB||r==CP_ACCESS_TREEITEM||r==CP_ACCESS_LISTITEM||r==CP_ACCESS_MENUITEM;}
static bool selectable(cp_access_role r){return r==CP_ACCESS_ROW||r==CP_ACCESS_RADIO||r==CP_ACCESS_TAB||r==CP_ACCESS_LISTITEM||r==CP_ACCESS_TREEITEM;}
static HRESULT query(provider *p,REFIID iid,void **out){
    if(!out)return E_POINTER;*out=NULL;
    if(IsEqualIID(iid,&IID_IUnknown)||IsEqualIID(iid,&IID_IRawElementProviderSimple))*out=&p->simple;
    else if(IsEqualIID(iid,&IID_IRawElementProviderFragment))*out=&p->fragment;
    else if(!p->id&&IsEqualIID(iid,&IID_IRawElementProviderFragmentRoot))*out=&p->root;
    else if(invokable(p->role)&&IsEqualIID(iid,&IID_IInvokeProvider))*out=&p->invoke;
    else if((p->role==CP_ACCESS_EDIT||p->role==CP_ACCESS_SPINBUTTON)&&IsEqualIID(iid,&IID_IValueProvider))*out=&p->value;
    else if((p->role==CP_ACCESS_SLIDER||p->role==CP_ACCESS_SPINBUTTON||p->role==CP_ACCESS_PROGRESS)&&IsEqualIID(iid,&IID_IRangeValueProvider))*out=&p->range;
    else if((p->role==CP_ACCESS_CHECKBOX||p->role==CP_ACCESS_MENUITEM_CHECKBOX||p->role==CP_ACCESS_SWITCH)&&IsEqualIID(iid,&IID_IToggleProvider))*out=&p->toggle;
    else if(selectable(p->role)&&IsEqualIID(iid,&IID_ISelectionItemProvider))*out=&p->selection;
    else if(IsEqualIID(iid,&IID_ISelectionProvider)){cp_access_node n;if(SUCCEEDED(node(p,&n))&&(n.flags&CP_ACCESS_SELECTION_CONTAINER))*out=&p->selection_group;}
    else if(IsEqualIID(iid,&IID_IExpandCollapseProvider)){cp_access_node n;if(SUCCEEDED(node(p,&n))&&(n.flags&(CP_ACCESS_EXPANDED|CP_ACCESS_COLLAPSED)))*out=&p->expand;}
    if(!*out)return E_NOINTERFACE;InterlockedIncrement(&p->references);return S_OK;
}
static HRESULT queue(provider *p,int kind,double number,const wchar_t *text){
    cp_access_node n;HRESULT hr=node(p,&n);if(FAILED(hr))return hr;if(n.flags&CP_ACCESS_DISABLED)return UIA_E_ELEMENTNOTENABLED;
    bridge *b=p->bridge;if(b->count==32)return HRESULT_FROM_WIN32(ERROR_BUSY);action a={kind,p->id,number,{0}};
    if(text){int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text,-1,NULL,0,NULL,NULL);if(size<1||size>(int)sizeof a.text)return E_INVALIDARG;WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text,-1,a.text,size,NULL,NULL);}
    b->actions[b->count++]=a;PostMessageW(b->hwnd,WM_APP+0x31,0,0);return S_OK;
}
static HRESULT STDMETHODCALLTYPE options(IRawElementProviderSimple *self,enum ProviderOptions *out){(void)self;if(!out)return E_POINTER;*out=ProviderOptions_ServerSideProvider|ProviderOptions_UseComThreading;return S_OK;}
static HRESULT STDMETHODCALLTYPE pattern(IRawElementProviderSimple *self,PATTERNID id,IUnknown **out){
    if(!out)return E_POINTER;*out=NULL;provider *p=OWNER(self,simple);cp_access_node n;HRESULT hr=node(p,&n);if(FAILED(hr))return hr;
    const IID *iid=id==UIA_InvokePatternId?&IID_IInvokeProvider:id==UIA_ValuePatternId?&IID_IValueProvider:id==UIA_RangeValuePatternId?&IID_IRangeValueProvider:id==UIA_TogglePatternId?&IID_IToggleProvider:id==UIA_SelectionItemPatternId?&IID_ISelectionItemProvider:id==UIA_ExpandCollapsePatternId?&IID_IExpandCollapseProvider:id==UIA_SelectionPatternId?&IID_ISelectionProvider:NULL;
    if(iid){hr=query(p,iid,(void **)out);if(hr==E_NOINTERFACE)return S_OK;return hr;}return S_OK;
}
static int control_type(cp_access_role role){
    switch(role){case CP_ACCESS_LIST:return UIA_ListControlTypeId;case CP_ACCESS_TREE:return UIA_TreeControlTypeId;case CP_ACCESS_TABLIST:return UIA_TabControlTypeId;case CP_ACCESS_TABLE:return UIA_TableControlTypeId;case CP_ACCESS_ROW:return UIA_DataItemControlTypeId;case CP_ACCESS_COLUMNHEADER:return UIA_HeaderItemControlTypeId;case CP_ACCESS_LINK:return UIA_HyperlinkControlTypeId;case CP_ACCESS_TEXT:return UIA_TextControlTypeId;case CP_ACCESS_BUTTON:return UIA_ButtonControlTypeId;case CP_ACCESS_CHECKBOX:case CP_ACCESS_SWITCH:return UIA_CheckBoxControlTypeId;
    case CP_ACCESS_RADIO:return UIA_RadioButtonControlTypeId;case CP_ACCESS_SLIDER:return UIA_SliderControlTypeId;case CP_ACCESS_EDIT:return UIA_EditControlTypeId;case CP_ACCESS_SPINBUTTON:return UIA_SpinnerControlTypeId;case CP_ACCESS_TAB:return UIA_TabItemControlTypeId;
    case CP_ACCESS_PROGRESS:return UIA_ProgressBarControlTypeId;case CP_ACCESS_ALERT:return UIA_TextControlTypeId;case CP_ACCESS_TOOLTIP:return UIA_ToolTipControlTypeId;case CP_ACCESS_TREEITEM:return UIA_TreeItemControlTypeId;case CP_ACCESS_LISTITEM:return UIA_ListItemControlTypeId;case CP_ACCESS_MENUITEM:case CP_ACCESS_MENUITEM_CHECKBOX:return UIA_MenuItemControlTypeId;case CP_ACCESS_MENU:return UIA_MenuControlTypeId;case CP_ACCESS_MENUBAR:return UIA_MenuBarControlTypeId;case CP_ACCESS_GROUP:return UIA_GroupControlTypeId;case CP_ACCESS_DIALOG:return UIA_WindowControlTypeId;default:return UIA_CustomControlTypeId;}
}
static HRESULT STDMETHODCALLTYPE property(IRawElementProviderSimple *self,PROPERTYID id,VARIANT *out){
    if(!out)return E_POINTER;VariantInit(out);provider *p=OWNER(self,simple);cp_access_node n;HRESULT hr=node(p,&n);if(FAILED(hr))return hr;
    if(id==UIA_NamePropertyId){out->vt=VT_BSTR;if(!p->id){wchar_t title[512];GetWindowTextW(p->bridge->hwnd,title,512);out->bstrVal=SysAllocString(title);}else out->bstrVal=bstr(n.name);return out->bstrVal?S_OK:E_OUTOFMEMORY;}
    if(id==UIA_HelpTextPropertyId||id==UIA_FullDescriptionPropertyId||id==UIA_AcceleratorKeyPropertyId){out->vt=VT_BSTR;out->bstrVal=bstr(id==UIA_HelpTextPropertyId?(n.placeholder&&*n.placeholder?n.placeholder:n.description):id==UIA_AcceleratorKeyPropertyId?n.shortcut:n.description);return out->bstrVal?S_OK:E_OUTOFMEMORY;}
    if(id==UIA_LiveSettingPropertyId){out->vt=VT_I4;out->lVal=n.live==CP_ACCESS_LIVE_POLITE?Polite:n.live==CP_ACCESS_LIVE_ASSERTIVE?Assertive:Off;return S_OK;}
    if(id==UIA_AriaPropertiesPropertyId){const char *currents[]={"","true","page","step","location","date","time"},*sorts[]={"","ascending","descending","other"};char text[192]="";if(n.current>CP_ACCESS_CURRENT_NONE&&n.current<=CP_ACCESS_CURRENT_TIME)snprintf(text,sizeof text,"current=%s;",currents[n.current]);if(n.sort>CP_ACCESS_SORT_NONE&&n.sort<=CP_ACCESS_SORT_OTHER){size_t used=strlen(text);snprintf(text+used,sizeof text-used,"sort=%s;",sorts[n.sort]);}out->vt=VT_BSTR;out->bstrVal=bstr(text);return out->bstrVal?S_OK:E_OUTOFMEMORY;}
    if(id==UIA_IsRequiredForFormPropertyId||id==UIA_IsDataValidForFormPropertyId){out->vt=VT_BOOL;bool value=id==UIA_IsRequiredForFormPropertyId?(n.flags&CP_ACCESS_REQUIRED)!=0:(n.flags&CP_ACCESS_INVALID)==0;out->boolVal=value?VARIANT_TRUE:VARIANT_FALSE;return S_OK;}
    if(id==UIA_SizeOfSetPropertyId||id==UIA_PositionInSetPropertyId||id==UIA_LevelPropertyId){size_t value=id==UIA_SizeOfSetPropertyId?n.size_of_set:id==UIA_PositionInSetPropertyId?n.position_in_set:n.level;if(value&&value<=INT_MAX){out->vt=VT_I4;out->lVal=(LONG)value;}return S_OK;}
    if(id==UIA_IsSelectionPatternAvailablePropertyId){out->vt=VT_BOOL;out->boolVal=n.flags&CP_ACCESS_SELECTION_CONTAINER?VARIANT_TRUE:VARIANT_FALSE;return S_OK;}
    if(id==UIA_AutomationIdPropertyId){char key[32];snprintf(key,sizeof key,"%016llx",(unsigned long long)p->id);out->vt=VT_BSTR;out->bstrVal=bstr(key);return out->bstrVal?S_OK:E_OUTOFMEMORY;}
    if(id==UIA_FrameworkIdPropertyId){out->vt=VT_BSTR;out->bstrVal=SysAllocString(L"C Port Lab");return out->bstrVal?S_OK:E_OUTOFMEMORY;}
    if(id==UIA_BoundingRectanglePropertyId||id==UIA_ClickablePointPropertyId){
        POINT origin={0};ClientToScreen(p->bridge->hwnd,&origin);float scale=p->bridge->ui->canvas?p->bridge->ui->canvas->scale:1;
        double rectangle[]={origin.x+n.rect.x*scale,origin.y+n.rect.y*scale,n.rect.w*scale,n.rect.h*scale};
        double point[]={rectangle[0]+rectangle[2]*0.5,rectangle[1]+rectangle[3]*0.5};
        int count=id==UIA_BoundingRectanglePropertyId?4:2;double *values=count==4?rectangle:point;
        SAFEARRAY *array=SafeArrayCreateVector(VT_R8,0,(ULONG)count);if(!array)return E_OUTOFMEMORY;
        for(LONG i=0;i<count;i++)SafeArrayPutElement(array,&i,values+i);out->vt=VT_ARRAY|VT_R8;out->parray=array;return S_OK;
    }
    if(id==UIA_IsInvokePatternAvailablePropertyId||id==UIA_IsValuePatternAvailablePropertyId||id==UIA_IsRangeValuePatternAvailablePropertyId||id==UIA_IsTogglePatternAvailablePropertyId||id==UIA_IsSelectionItemPatternAvailablePropertyId||id==UIA_IsExpandCollapsePatternAvailablePropertyId){
        bool available=id==UIA_IsInvokePatternAvailablePropertyId?invokable(n.role):id==UIA_IsValuePatternAvailablePropertyId?(n.role==CP_ACCESS_EDIT||n.role==CP_ACCESS_SPINBUTTON):id==UIA_IsRangeValuePatternAvailablePropertyId?(n.role==CP_ACCESS_SLIDER||n.role==CP_ACCESS_SPINBUTTON||n.role==CP_ACCESS_PROGRESS):id==UIA_IsTogglePatternAvailablePropertyId?(n.role==CP_ACCESS_CHECKBOX||n.role==CP_ACCESS_MENUITEM_CHECKBOX||n.role==CP_ACCESS_SWITCH):id==UIA_IsSelectionItemPatternAvailablePropertyId?selectable(n.role):(n.flags&(CP_ACCESS_EXPANDED|CP_ACCESS_COLLAPSED))!=0;
        out->vt=VT_BOOL;out->boolVal=available?VARIANT_TRUE:VARIANT_FALSE;return S_OK;
    }
    if(id==UIA_ControlTypePropertyId){out->vt=VT_I4;out->lVal=p->id?control_type(n.role):UIA_WindowControlTypeId;return S_OK;}
    if(id==UIA_IsEnabledPropertyId||id==UIA_IsKeyboardFocusablePropertyId||id==UIA_HasKeyboardFocusPropertyId||id==UIA_IsControlElementPropertyId||id==UIA_IsContentElementPropertyId||id==UIA_IsPasswordPropertyId||id==UIA_IsOffscreenPropertyId){
        bool value=true;
        if(id==UIA_IsEnabledPropertyId)value=!(n.flags&CP_ACCESS_DISABLED);
        else if(id==UIA_IsKeyboardFocusablePropertyId)value=n.role!=CP_ACCESS_TEXT&&n.role!=CP_ACCESS_GROUP&&n.role!=CP_ACCESS_LIST&&n.role!=CP_ACCESS_TREE&&n.role!=CP_ACCESS_TABLIST&&n.role!=CP_ACCESS_ROW&&n.role!=CP_ACCESS_PROGRESS&&n.role!=CP_ACCESS_ALERT&&n.role!=CP_ACCESS_TOOLTIP&&n.role!=CP_ACCESS_MENU&&n.role!=CP_ACCESS_MENUBAR;
        else if(id==UIA_HasKeyboardFocusPropertyId)value=p->id&&p->bridge->ui->focus==p->id;
        else if(id==UIA_IsPasswordPropertyId)value=(n.flags&CP_ACCESS_PASSWORD)!=0;
        else if(id==UIA_IsOffscreenPropertyId){cp_canvas *c=p->bridge->ui->canvas;value=c&&(n.rect.x+n.rect.w<=0||n.rect.y+n.rect.h<=0||n.rect.x*c->scale>=c->width||n.rect.y*c->scale>=c->height);}
        out->vt=VT_BOOL;out->boolVal=value?VARIANT_TRUE:VARIANT_FALSE;return S_OK;
    }
    if(id==UIA_ValueValuePropertyId&&(n.role==CP_ACCESS_EDIT||n.role==CP_ACCESS_SPINBUTTON)){if(n.flags&CP_ACCESS_PASSWORD)return E_ACCESSDENIED;out->vt=VT_BSTR;out->bstrVal=bstr(n.value);return out->bstrVal?S_OK:E_OUTOFMEMORY;}
    if(n.flags&CP_ACCESS_SELECTION_CONTAINER){if(id==UIA_SelectionCanSelectMultiplePropertyId||id==UIA_SelectionIsSelectionRequiredPropertyId){out->vt=VT_BOOL;out->boolVal=n.flags&(id==UIA_SelectionCanSelectMultiplePropertyId?CP_ACCESS_MULTISELECT:CP_ACCESS_SELECTION_REQUIRED)?VARIANT_TRUE:VARIANT_FALSE;return S_OK;}}
    if(id==UIA_SelectionItemIsSelectedPropertyId&&selectable(n.role)){out->vt=VT_BOOL;out->boolVal=n.flags&CP_ACCESS_SELECTED?VARIANT_TRUE:VARIANT_FALSE;return S_OK;}
    if(id==UIA_ToggleToggleStatePropertyId&&(n.role==CP_ACCESS_CHECKBOX||n.role==CP_ACCESS_MENUITEM_CHECKBOX||n.role==CP_ACCESS_SWITCH)){out->vt=VT_I4;out->lVal=n.flags&CP_ACCESS_MIXED?ToggleState_Indeterminate:n.flags&CP_ACCESS_CHECKED?ToggleState_On:ToggleState_Off;return S_OK;}
    if(id==UIA_ExpandCollapseExpandCollapseStatePropertyId&&(n.flags&(CP_ACCESS_EXPANDED|CP_ACCESS_COLLAPSED))){out->vt=VT_I4;out->lVal=n.flags&CP_ACCESS_EXPANDED?ExpandCollapseState_Expanded:ExpandCollapseState_Collapsed;return S_OK;}
    if((id==UIA_ValueIsReadOnlyPropertyId&&(n.role==CP_ACCESS_EDIT||n.role==CP_ACCESS_SPINBUTTON))||(id==UIA_RangeValueIsReadOnlyPropertyId&&(n.role==CP_ACCESS_SLIDER||n.role==CP_ACCESS_SPINBUTTON||n.role==CP_ACCESS_PROGRESS))){out->vt=VT_BOOL;out->boolVal=n.role==CP_ACCESS_PROGRESS||(n.flags&CP_ACCESS_READONLY)?VARIANT_TRUE:VARIANT_FALSE;return S_OK;}
    if((n.role==CP_ACCESS_SLIDER||n.role==CP_ACCESS_SPINBUTTON||n.role==CP_ACCESS_PROGRESS)&&(id==UIA_RangeValueMinimumPropertyId||id==UIA_RangeValueMaximumPropertyId)){out->vt=VT_R8;out->dblVal=id==UIA_RangeValueMinimumPropertyId?n.min:n.max;return S_OK;}
    if((n.role==CP_ACCESS_SLIDER||n.role==CP_ACCESS_SPINBUTTON||n.role==CP_ACCESS_PROGRESS)&&(id==UIA_RangeValueSmallChangePropertyId||id==UIA_RangeValueLargeChangePropertyId)){out->vt=VT_R8;out->dblVal=id==UIA_RangeValueSmallChangePropertyId?(n.step>0?n.step:(n.max-n.min)*.01):fmax(n.step,(n.max-n.min)*.1);return S_OK;}
    if(id==UIA_RangeValueValuePropertyId&&(n.role==CP_ACCESS_SLIDER||n.role==CP_ACCESS_SPINBUTTON||n.role==CP_ACCESS_PROGRESS)){out->vt=VT_R8;out->dblVal=n.number;return S_OK;}
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE host(IRawElementProviderSimple *self,IRawElementProviderSimple **out){if(!out)return E_POINTER;*out=NULL;provider *p=OWNER(self,simple);if(!p->bridge->hwnd)return UIA_E_ELEMENTNOTAVAILABLE;return p->id?S_OK:UiaHostProviderFromHwnd(p->bridge->hwnd,out);}
static HRESULT child(bridge *b,uint64_t id,IRawElementProviderFragment **out){provider *p=create(b,id);if(!p)return E_OUTOFMEMORY;*out=&p->fragment;return S_OK;}
static HRESULT STDMETHODCALLTYPE navigate(IRawElementProviderFragment *self,enum NavigateDirection direction,IRawElementProviderFragment **out){
    if(!out)return E_POINTER;*out=NULL;provider *p=OWNER(self,fragment);cp_access_node n;HRESULT hr=node(p,&n);if(FAILED(hr))return hr;bridge *b=p->bridge;
    if(direction==NavigateDirection_Parent)return p->id?child(b,n.parent,out):S_OK;
    size_t count=cp_access_count(b->ui);
    if(direction==NavigateDirection_FirstChild||direction==NavigateDirection_LastChild){
        for(size_t j=0;j<count;j++){size_t i=direction==NavigateDirection_FirstChild?j:count-1-j;cp_access_node c;cp_access_get(b->ui,i,&c);if(c.parent==p->id)return child(b,c.id,out);}return S_OK;
    }
    if(!p->id)return S_OK;size_t at=0;for(;at<count;at++){cp_access_node c;cp_access_get(b->ui,at,&c);if(c.id==p->id)break;}
    if(direction==NavigateDirection_NextSibling){for(size_t i=at+1;i<count;i++){cp_access_node c;cp_access_get(b->ui,i,&c);if(c.parent==n.parent)return child(b,c.id,out);}}
    if(direction==NavigateDirection_PreviousSibling){for(size_t i=at;i-->0;){cp_access_node c;cp_access_get(b->ui,i,&c);if(c.parent==n.parent)return child(b,c.id,out);}}
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE runtime_id(IRawElementProviderFragment *self,SAFEARRAY **out){
    if(!out)return E_POINTER;*out=NULL;provider *p=OWNER(self,fragment);if(!p->id)return S_OK;
    SAFEARRAY *a=SafeArrayCreateVector(VT_I4,0,3);if(!a)return E_OUTOFMEMORY;int values[]={UiaAppendRuntimeId,(int)(uint32_t)p->id,(int)(uint32_t)(p->id>>32)};
    for(LONG i=0;i<3;i++)SafeArrayPutElement(a,&i,values+i);*out=a;return S_OK;
}
static HRESULT STDMETHODCALLTYPE bounds(IRawElementProviderFragment *self,struct UiaRect *out){
    if(!out)return E_POINTER;provider *p=OWNER(self,fragment);cp_access_node n;HRESULT hr=node(p,&n);if(FAILED(hr))return hr;
    POINT origin={0};ClientToScreen(p->bridge->hwnd,&origin);float scale=(p->bridge->ui->canvas&&p->bridge->ui->canvas->scale>0)?p->bridge->ui->canvas->scale:1.0f;
    *out=(struct UiaRect){origin.x+n.rect.x*scale,origin.y+n.rect.y*scale,n.rect.w*scale,n.rect.h*scale};return S_OK;
}
static HRESULT STDMETHODCALLTYPE embedded(IRawElementProviderFragment *self,SAFEARRAY **out){(void)self;if(!out)return E_POINTER;*out=NULL;return S_OK;}
static HRESULT STDMETHODCALLTYPE set_focus(IRawElementProviderFragment *self){provider *p=OWNER(self,fragment);SetFocus(p->bridge->hwnd);return queue(p,2,0,NULL);}
static HRESULT STDMETHODCALLTYPE get_root(IRawElementProviderFragment *self,IRawElementProviderFragmentRoot **out){
    if(!out)return E_POINTER;provider *p=OWNER(self,fragment);if(!p->bridge->ui){*out=NULL;return UIA_E_ELEMENTNOTAVAILABLE;}*out=&p->bridge->root->root;InterlockedIncrement(&p->bridge->root->references);return S_OK;
}
static HRESULT STDMETHODCALLTYPE from_point(IRawElementProviderFragmentRoot *self,double x,double y,IRawElementProviderFragment **out){
    if(!out)return E_POINTER;*out=NULL;provider *p=OWNER(self,root);cp_access_node n;HRESULT hr=node(p,&n);if(FAILED(hr))return hr;bridge *b=p->bridge;
    POINT origin={0};ClientToScreen(b->hwnd,&origin);float scale=(b->ui->canvas&&b->ui->canvas->scale>0)?b->ui->canvas->scale:1.0f;double px=(x-origin.x)/scale,py=(y-origin.y)/scale;
    for(size_t i=cp_access_count(b->ui);i-->0;){cp_access_node c;cp_access_get(b->ui,i,&c);if(px>=c.rect.x&&py>=c.rect.y&&px<c.rect.x+c.rect.w&&py<c.rect.y+c.rect.h)return child(b,c.id,out);}
    return child(b,0,out);
}
static HRESULT STDMETHODCALLTYPE get_focus(IRawElementProviderFragmentRoot *self,IRawElementProviderFragment **out){
    if(!out)return E_POINTER;*out=NULL;provider *p=OWNER(self,root);if(!p->bridge->ui)return UIA_E_ELEMENTNOTAVAILABLE;
    cp_access_node n;uint64_t id=p->bridge->ui->focus;if(id&&cp_access_find(p->bridge->ui,id,&n))return child(p->bridge,id,out);return S_OK;
}
static HRESULT STDMETHODCALLTYPE do_invoke(IInvokeProvider *self){return queue(OWNER(self,invoke),1,0,NULL);}
static HRESULT STDMETHODCALLTYPE value_set(IValueProvider *self,LPCWSTR text){provider *p=OWNER(self,value);cp_access_node n;HRESULT hr=node(p,&n);if(FAILED(hr))return hr;if(n.flags&CP_ACCESS_READONLY)return UIA_E_INVALIDOPERATION;return queue(p,3,0,text);}
static HRESULT STDMETHODCALLTYPE value_get(IValueProvider *self,BSTR *out){if(!out)return E_POINTER;*out=NULL;provider *p=OWNER(self,value);cp_access_node n;HRESULT hr=node(p,&n);if(FAILED(hr))return hr;if(n.flags&CP_ACCESS_PASSWORD)return E_ACCESSDENIED;*out=bstr(n.value);return *out?S_OK:E_OUTOFMEMORY;}
static HRESULT read_only(provider *p,BOOL *out){if(!out)return E_POINTER;cp_access_node n;HRESULT hr=node(p,&n);if(SUCCEEDED(hr))*out=n.role==CP_ACCESS_PROGRESS||(n.flags&CP_ACCESS_READONLY)!=0;return hr;}
static HRESULT STDMETHODCALLTYPE value_ro(IValueProvider *self,BOOL *out){return read_only(OWNER(self,value),out);}
static HRESULT STDMETHODCALLTYPE range_set(IRangeValueProvider *self,double value){provider *p=OWNER(self,range);cp_access_node n;HRESULT hr=node(p,&n);if(FAILED(hr))return hr;if(!isfinite(value)||value<n.min||value>n.max)return E_INVALIDARG;if(n.role==CP_ACCESS_PROGRESS||(n.flags&CP_ACCESS_READONLY))return UIA_E_INVALIDOPERATION;return queue(p,4,value,NULL);}
static HRESULT range_get(provider *p,double *out,int field){if(!out)return E_POINTER;cp_access_node n;HRESULT hr=node(p,&n);if(SUCCEEDED(hr))*out=field==0?n.number:field==1?n.min:field==2?n.max:field==3?fmax(n.step,(n.max-n.min)*0.1):n.step>0?n.step:(n.max-n.min)*0.01;return hr;}
#define RANGE_GET(name,field) static HRESULT STDMETHODCALLTYPE name(IRangeValueProvider *self,double *out){return range_get(OWNER(self,range),out,field);}
RANGE_GET(range_value,0) RANGE_GET(range_min,1) RANGE_GET(range_max,2) RANGE_GET(range_large,3) RANGE_GET(range_small,4)
static HRESULT STDMETHODCALLTYPE range_ro(IRangeValueProvider *self,BOOL *out){return read_only(OWNER(self,range),out);}
static HRESULT STDMETHODCALLTYPE do_toggle(IToggleProvider *self){return queue(OWNER(self,toggle),1,0,NULL);}
static HRESULT STDMETHODCALLTYPE toggle_state(IToggleProvider *self,enum ToggleState *out){if(!out)return E_POINTER;cp_access_node n;HRESULT hr=node(OWNER(self,toggle),&n);if(SUCCEEDED(hr))*out=n.flags&CP_ACCESS_MIXED?ToggleState_Indeterminate:n.flags&CP_ACCESS_CHECKED?ToggleState_On:ToggleState_Off;return hr;}
static HRESULT STDMETHODCALLTYPE selection_select(ISelectionItemProvider *self){provider *p=OWNER(self,selection);cp_access_node n;HRESULT hr=node(p,&n);if(FAILED(hr))return hr;return (n.flags&CP_ACCESS_SELECTED)&&p->role!=CP_ACCESS_TREEITEM&&p->role!=CP_ACCESS_ROW?S_OK:queue(p,1,0,NULL);}
static bool multiple_container(provider *p,const cp_access_node *n){cp_access_node parent;return n->parent&&cp_access_find(p->bridge->ui,n->parent,&parent)&&(parent.flags&CP_ACCESS_MULTISELECT);}
static HRESULT STDMETHODCALLTYPE selection_add_item(ISelectionItemProvider *self){provider *p=OWNER(self,selection);cp_access_node n;HRESULT hr=node(p,&n);if(FAILED(hr))return hr;if(n.flags&CP_ACCESS_SELECTED)return S_OK;return (p->role==CP_ACCESS_TREEITEM||p->role==CP_ACCESS_ROW)&&multiple_container(p,&n)?queue(p,6,0,NULL):UIA_E_INVALIDOPERATION;}
static HRESULT STDMETHODCALLTYPE selection_remove_item(ISelectionItemProvider *self){provider *p=OWNER(self,selection);cp_access_node n;HRESULT hr=node(p,&n);if(FAILED(hr))return hr;if(!(n.flags&CP_ACCESS_SELECTED))return S_OK;return (p->role==CP_ACCESS_TREEITEM||p->role==CP_ACCESS_ROW)&&multiple_container(p,&n)?queue(p,6,0,NULL):UIA_E_INVALIDOPERATION;}
static HRESULT STDMETHODCALLTYPE selection_selected(ISelectionItemProvider *self,BOOL *out){if(!out)return E_POINTER;cp_access_node n;HRESULT hr=node(OWNER(self,selection),&n);if(SUCCEEDED(hr))*out=(n.flags&CP_ACCESS_SELECTED)!=0;return hr;}
static HRESULT STDMETHODCALLTYPE selection_container(ISelectionItemProvider *self,IRawElementProviderSimple **out){if(!out)return E_POINTER;*out=NULL;provider *p=OWNER(self,selection);cp_access_node n;HRESULT hr=node(p,&n);if(FAILED(hr))return hr;if(n.parent){provider *parent=create(p->bridge,n.parent);if(!parent)return UIA_E_ELEMENTNOTAVAILABLE;*out=&parent->simple;}return S_OK;}
static HRESULT STDMETHODCALLTYPE selection_group_get(ISelectionProvider *self,SAFEARRAY **out){
    if(!out)return E_POINTER;*out=NULL;provider *p=OWNER(self,selection_group);cp_access_node n;HRESULT hr=node(p,&n);if(FAILED(hr))return hr;bridge *b=p->bridge;ULONG count=0;
    for(size_t i=0;i<cp_access_count(b->ui);i++){cp_access_node c;cp_access_get(b->ui,i,&c);if(c.parent==p->id&&(c.flags&CP_ACCESS_SELECTED)&&selectable(c.role))count++;}
    SAFEARRAY *array=SafeArrayCreateVector(VT_UNKNOWN,0,count);if(!array)return E_OUTOFMEMORY;LONG at=0;
    for(size_t i=0;i<cp_access_count(b->ui);i++){cp_access_node c;cp_access_get(b->ui,i,&c);if(c.parent!=p->id||!(c.flags&CP_ACCESS_SELECTED)||!selectable(c.role))continue;provider *child=create(b,c.id);if(!child){SafeArrayDestroy(array);return E_OUTOFMEMORY;}hr=SafeArrayPutElement(array,&at,&child->simple);release(child);if(FAILED(hr)){SafeArrayDestroy(array);return hr;}at++;}
    *out=array;return S_OK;
}
static HRESULT selection_group_flag(provider *p,BOOL *out,unsigned flag){if(!out)return E_POINTER;cp_access_node n;HRESULT hr=node(p,&n);if(SUCCEEDED(hr))*out=(n.flags&flag)!=0;return hr;}
static HRESULT STDMETHODCALLTYPE selection_group_multi(ISelectionProvider *self,BOOL *out){return selection_group_flag(OWNER(self,selection_group),out,CP_ACCESS_MULTISELECT);}
static HRESULT STDMETHODCALLTYPE selection_group_required(ISelectionProvider *self,BOOL *out){return selection_group_flag(OWNER(self,selection_group),out,CP_ACCESS_SELECTION_REQUIRED);}
static ISelectionProviderVtbl selection_group_vtbl={selection_group_query,selection_group_add,selection_group_release,selection_group_get,selection_group_multi,selection_group_required};
static HRESULT expand_to(provider *p,bool open){cp_access_node n;HRESULT hr=node(p,&n);if(FAILED(hr))return hr;if(!(n.flags&(CP_ACCESS_EXPANDED|CP_ACCESS_COLLAPSED)))return UIA_E_INVALIDOPERATION;return !!(n.flags&CP_ACCESS_EXPANDED)==open?S_OK:queue(p,5,open?1:0,NULL);}
static HRESULT STDMETHODCALLTYPE expand_open(IExpandCollapseProvider *self){return expand_to(OWNER(self,expand),true);}
static HRESULT STDMETHODCALLTYPE expand_close(IExpandCollapseProvider *self){return expand_to(OWNER(self,expand),false);}
static HRESULT STDMETHODCALLTYPE expand_state(IExpandCollapseProvider *self,enum ExpandCollapseState *out){if(!out)return E_POINTER;cp_access_node n;HRESULT hr=node(OWNER(self,expand),&n);if(SUCCEEDED(hr))*out=n.flags&CP_ACCESS_EXPANDED?ExpandCollapseState_Expanded:n.flags&CP_ACCESS_COLLAPSED?ExpandCollapseState_Collapsed:ExpandCollapseState_LeafNode;return hr;}
static ISelectionItemProviderVtbl selection_vtbl={selection_query,selection_add,selection_release,selection_select,selection_add_item,selection_remove_item,selection_selected,selection_container};
static IExpandCollapseProviderVtbl expand_vtbl={expand_query,expand_add,expand_release,expand_open,expand_close,expand_state};
static IRawElementProviderSimpleVtbl simple_vtbl={simple_query,simple_add,simple_release,options,pattern,property,host};
static IRawElementProviderFragmentVtbl fragment_vtbl={fragment_query,fragment_add,fragment_release,navigate,runtime_id,bounds,embedded,set_focus,get_root};
static IRawElementProviderFragmentRootVtbl root_vtbl={root_query,root_add,root_release,from_point,get_focus};
static IInvokeProviderVtbl invoke_vtbl={invoke_query,invoke_add,invoke_release,do_invoke};
static IValueProviderVtbl value_vtbl={value_query,value_add,value_release,value_set,value_get,value_ro};
static IRangeValueProviderVtbl range_vtbl={range_query,range_add,range_release,range_set,range_value,range_ro,range_max,range_min,range_large,range_small};
static IToggleProviderVtbl toggle_vtbl={toggle_query,toggle_add,toggle_release,do_toggle,toggle_state};
static provider *create(bridge *b,uint64_t id){
    cp_access_node n={0};if(id&&!cp_access_find(b->ui,id,&n))return NULL;provider *p=calloc(1,sizeof *p);if(!p)return NULL;
    p->simple.lpVtbl=&simple_vtbl;p->fragment.lpVtbl=&fragment_vtbl;p->root.lpVtbl=&root_vtbl;p->invoke.lpVtbl=&invoke_vtbl;p->value.lpVtbl=&value_vtbl;p->range.lpVtbl=&range_vtbl;p->toggle.lpVtbl=&toggle_vtbl;p->selection.lpVtbl=&selection_vtbl;p->selection_group.lpVtbl=&selection_group_vtbl;p->expand.lpVtbl=&expand_vtbl;
    p->references=1;p->bridge=b;p->next=b->providers;if(p->next)p->next->previous=p;b->providers=p;p->id=id;p->role=id?n.role:CP_ACCESS_GROUP;InterlockedIncrement(&b->references);return p;
}
void *cp_uia_attach(void *hwnd,cp_ui *ui){
    HRESULT hr=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);if(FAILED(hr))return NULL;bridge *b=calloc(1,sizeof *b);if(!b){CoUninitialize();return NULL;}
    b->references=1;b->hwnd=hwnd;b->ui=ui;b->com=true;b->root=create(b,0);if(!b->root){free(b);CoUninitialize();return NULL;}InterlockedIncrement(&attached_windows);return b;
}
void cp_uia_detach(void *data){
    bridge *b=data;if(!b)return;InterlockedDecrement(&attached_windows);b->ui=NULL;b->hwnd=NULL;
    /* UIA clients can cache child providers separately from the root. Disconnect
     * every provider for this window; leave other windows/providers untouched.
     * Hold each item while UIA may release its own references reentrantly. */
    provider *p=b->providers;if(p)InterlockedIncrement(&p->references);
    while(p){UiaDisconnectProvider(&p->simple);provider *next=p->next;if(next)InterlockedIncrement(&next->references);release(p);p=next;}
    release(b->root);bool com=b->com;if(!InterlockedDecrement(&b->references))free(b);if(com)CoUninitialize();
}
intptr_t cp_uia_getobject(void *data,uintptr_t wp,intptr_t lp){bridge *b=data;if(!b)return 0;return UiaReturnRawElementProvider(b->hwnd,(WPARAM)wp,(LPARAM)lp,&b->root->simple);}
bool cp_uia_root_request(intptr_t lp){return (LONG)lp==UiaRootObjectId;}
void cp_uia_input(void *data,cp_input *input){
    bridge *b=data;if(!b||!b->count)return;action a=b->actions[0];memmove(b->actions,b->actions+1,(--b->count)*sizeof *b->actions);
    if(a.kind==1)input->access_invoke=a.id;else if(a.kind==2)input->access_focus=a.id;else if(a.kind==5){input->access_expand=a.id;input->access_expanded=a.number!=0;}else if(a.kind==6){input->access_invoke=a.id;input->access_toggle=true;}else{input->access_setvalue=a.id;input->access_numeric=a.kind==4;input->access_number=a.number;memcpy(input->access_text,a.text,sizeof a.text);}
}
static void changed_bool(provider *p,PROPERTYID id,bool old,bool value){if(old==value)return;VARIANT a,b;VariantInit(&a);VariantInit(&b);a.vt=b.vt=VT_BOOL;a.boolVal=old?VARIANT_TRUE:VARIANT_FALSE;b.boolVal=value?VARIANT_TRUE:VARIANT_FALSE;UiaRaiseAutomationPropertyChangedEvent(&p->simple,id,a,b);}
static void changed_number(provider *p,PROPERTYID id,double old,double value,bool integer){if(old==value)return;VARIANT a,b;VariantInit(&a);VariantInit(&b);a.vt=b.vt=integer?VT_I4:VT_R8;if(integer){a.lVal=(LONG)old;b.lVal=(LONG)value;}else{a.dblVal=old;b.dblVal=value;}UiaRaiseAutomationPropertyChangedEvent(&p->simple,id,a,b);}
static void changed_text(provider *p,PROPERTYID id,const char *old,const char *value){if(!strcmp(old,value))return;VARIANT a,b;VariantInit(&a);VariantInit(&b);a.vt=b.vt=VT_BSTR;a.bstrVal=bstr(old);b.bstrVal=bstr(value);if(a.bstrVal&&b.bstrVal)UiaRaiseAutomationPropertyChangedEvent(&p->simple,id,a,b);VariantClear(&a);VariantClear(&b);}
static void changed_properties(bridge *b){
    for(size_t i=0;i<cp_access_count(b->ui);i++){cp_access_node n,old;cp_access_get(b->ui,i,&n);bool existed=cp_access_previous(b->ui,n.id,&old);if(n.live!=CP_ACCESS_LIVE_OFF&&(!existed||strcmp(n.name,old.name)||strcmp(n.value,old.value))){provider *live=create(b,n.id);if(live){UiaRaiseAutomationEvent(&live->simple,UIA_LiveRegionChangedEventId);release(live);}}if(!existed||n.role!=old.role)continue;
        if(n.current==old.current&&n.sort==old.sort&&n.live==old.live&&n.step==old.step&&!strcmp(n.placeholder,old.placeholder)&&!strcmp(n.shortcut,old.shortcut)&&n.flags==old.flags&&n.number==old.number&&n.min==old.min&&n.max==old.max&&!strcmp(n.name,old.name)&&!strcmp(n.value,old.value)&&!strcmp(n.description,old.description))continue;
        provider *p=create(b,n.id);if(!p)continue;
        changed_text(p,UIA_NamePropertyId,old.name,n.name);changed_text(p,UIA_FullDescriptionPropertyId,old.description,n.description);changed_text(p,UIA_HelpTextPropertyId,*old.placeholder?old.placeholder:old.description,*n.placeholder?n.placeholder:n.description);changed_text(p,UIA_AcceleratorKeyPropertyId,old.shortcut,n.shortcut);changed_number(p,UIA_LiveSettingPropertyId,old.live,n.live,true);
        changed_bool(p,UIA_IsEnabledPropertyId,!(old.flags&CP_ACCESS_DISABLED),!(n.flags&CP_ACCESS_DISABLED));changed_bool(p,UIA_IsRequiredForFormPropertyId,(old.flags&CP_ACCESS_REQUIRED)!=0,(n.flags&CP_ACCESS_REQUIRED)!=0);changed_bool(p,UIA_IsDataValidForFormPropertyId,!(old.flags&CP_ACCESS_INVALID),!(n.flags&CP_ACCESS_INVALID));
        if((n.role==CP_ACCESS_EDIT||n.role==CP_ACCESS_SPINBUTTON)&&!(n.flags&CP_ACCESS_PASSWORD)){changed_text(p,UIA_ValueValuePropertyId,old.value,n.value);changed_bool(p,UIA_ValueIsReadOnlyPropertyId,(old.flags&CP_ACCESS_READONLY)!=0,(n.flags&CP_ACCESS_READONLY)!=0);}
        if(n.role==CP_ACCESS_SLIDER||n.role==CP_ACCESS_SPINBUTTON||n.role==CP_ACCESS_PROGRESS){changed_number(p,UIA_RangeValueValuePropertyId,old.number,n.number,false);changed_number(p,UIA_RangeValueMinimumPropertyId,old.min,n.min,false);changed_number(p,UIA_RangeValueMaximumPropertyId,old.max,n.max,false);}
        if((n.role==CP_ACCESS_CHECKBOX||n.role==CP_ACCESS_MENUITEM_CHECKBOX||n.role==CP_ACCESS_SWITCH))changed_number(p,UIA_ToggleToggleStatePropertyId,(old.flags&CP_ACCESS_MIXED)?ToggleState_Indeterminate:(old.flags&CP_ACCESS_CHECKED)?ToggleState_On:ToggleState_Off,(n.flags&CP_ACCESS_MIXED)?ToggleState_Indeterminate:(n.flags&CP_ACCESS_CHECKED)?ToggleState_On:ToggleState_Off,true);
        if((n.flags|old.flags)&(CP_ACCESS_EXPANDED|CP_ACCESS_COLLAPSED))changed_number(p,UIA_ExpandCollapseExpandCollapseStatePropertyId,(old.flags&CP_ACCESS_EXPANDED)?ExpandCollapseState_Expanded:(old.flags&CP_ACCESS_COLLAPSED)?ExpandCollapseState_Collapsed:ExpandCollapseState_LeafNode,(n.flags&CP_ACCESS_EXPANDED)?ExpandCollapseState_Expanded:(n.flags&CP_ACCESS_COLLAPSED)?ExpandCollapseState_Collapsed:ExpandCollapseState_LeafNode,true);
        if(selectable(n.role)&&((n.flags^old.flags)&CP_ACCESS_SELECTED)){bool selected=(n.flags&CP_ACCESS_SELECTED)!=0;changed_bool(p,UIA_SelectionItemIsSelectedPropertyId,!selected,selected);cp_access_node parent;bool multi=cp_access_find(b->ui,n.parent,&parent)&&(parent.flags&CP_ACCESS_MULTISELECT);UiaRaiseAutomationEvent(&p->simple,selected?(multi?UIA_SelectionItem_ElementAddedToSelectionEventId:UIA_SelectionItem_ElementSelectedEventId):UIA_SelectionItem_ElementRemovedFromSelectionEventId);}
        release(p);
    }
}
void cp_uia_frame(void *data){
    bridge *b=data;if(!b||!b->ui)return;size_t count=cp_access_count(b->ui);
    bool listening=UiaClientsAreListening()!=FALSE;
    uint64_t hash=UINT64_C(14695981039346656037);for(size_t i=0;i<count;i++){cp_access_node n;cp_access_get(b->ui,i,&n);hash=(hash^n.id)*UINT64_C(1099511628211);hash=(hash^n.parent^(uint64_t)n.role)*UINT64_C(1099511628211);}
    if(count!=b->nodes||hash!=b->nodes_hash){if(listening)UiaRaiseStructureChangedEvent(&b->root->simple,StructureChangeType_ChildrenInvalidated,NULL,0);b->nodes=count;b->nodes_hash=hash;}
    if(b->focus!=b->ui->focus){b->focus=b->ui->focus;provider *p=listening&&b->focus?create(b,b->focus):NULL;if(p){UiaRaiseAutomationEvent(&p->simple,UIA_AutomationFocusChangedEventId);release(p);}}
    if(listening)changed_properties(b);
    if(b->count)PostMessageW(b->hwnd,WM_APP+0x31,0,0);
}

#ifdef CP_ACCESS_TEST
#include "c_port_widgets.h"
#include "c_port_table.h"
static float access_test_text(void *user,cp_canvas *c,cp_rect r,const char *s,float size,uint32_t color,bool draw){(void)user;(void)c;(void)r;(void)size;(void)color;(void)draw;return (float)strlen(s)*8;}
static void access_test_row(cp_ui *u,size_t row,cp_rect r,void *user){(void)user;char label[64];snprintf(label,sizeof label,"Virtual row %zu",row);cp_label(u,r,label,u->theme.text);}
static void access_test_cell(cp_ui *u,size_t row,size_t column,cp_rect rect,void *user){(void)user;char text[32];snprintf(text,sizeof text,"%zu:%zu",row,column);cp_table_text(u,rect,text,u->theme.text);}
static void access_test_frame(cp_ui *u,cp_canvas *c,cp_input input,size_t *tab,cp_tree_item *items,float *scroll,cp_row_selection *selection,size_t *current){const char *labels[]={"One","Two","Three"};cp_ui_begin(u,c,&input,0,.016f);cp_tabs(u,100,(cp_rect){0,0,300,32},labels,3,tab);cp_tree(u,200,(cp_rect){0,50,250,180},items,3,28,scroll);float list_scroll=0;cp_virtual_list(u,300,(cp_rect){300,0,100,100},100000,20,&list_scroll,access_test_row,NULL);cp_table_column columns[]={{"Value",0,false,false,CP_CELL_START,0,0}};cp_table_options options=cp_table_default_options();options.selection=selection;options.selected=current;float table_scroll=0;cp_table_ex(u,400,(cp_rect){0,240,300,60},columns,1,10,20,&table_scroll,options,access_test_cell,NULL);
    cp_access_put(u,500,CP_ACCESS_CHECKBOX,(cp_rect){500,200,100,30},"Mixed","",0,0,0,CP_ACCESS_MIXED);
    cp_access_put(u,501,CP_ACCESS_EDIT,(cp_rect){500,240,100,30},"Search","",0,0,0,0);cp_access_set_details(u,501,(cp_access_details){.placeholder="Search words",.shortcut="Ctrl+F"});
    cp_access_put(u,502,CP_ACCESS_COLUMNHEADER,(cp_rect){500,280,100,30},"Sorted","",0,0,0,0);cp_access_set_details(u,502,(cp_access_details){.sort=CP_ACCESS_SORT_DESCENDING});
    cp_access_put(u,503,CP_ACCESS_LINK,(cp_rect){500,320,100,30},"Current page","",0,0,0,0);cp_access_set_details(u,503,(cp_access_details){.current=CP_ACCESS_CURRENT_PAGE});
    cp_access_put(u,504,CP_ACCESS_ALERT,(cp_rect){500,360,100,30},"Saved","",0,0,0,CP_ACCESS_READONLY);cp_access_set_details(u,504,(cp_access_details){.live=CP_ACCESS_LIVE_POLITE});
    cp_access_put(u,505,CP_ACCESS_SPINBUTTON,(cp_rect){500,400,100,30},"Quantity","2",2,0,10,0);cp_access_set_details(u,505,(cp_access_details){.step=.5});
    cp_access_put(u,506,CP_ACCESS_SWITCH,(cp_rect){500,440,100,30},"Switch","",0,0,0,CP_ACCESS_CHECKED);cp_access_put(u,507,CP_ACCESS_MENUITEM_CHECKBOX,(cp_rect){500,480,100,30},"Menu toggle","",0,0,0,CP_ACCESS_CHECKED);
    cp_access_put(u,508,CP_ACCESS_MENU,(cp_rect){0,0,100,100},"Menu","",0,0,0,0);cp_access_put(u,509,CP_ACCESS_MENUBAR,(cp_rect){0,0,100,30},"Menu bar","",0,0,0,0);
    cp_ui_end(u);}
static ULONG access_test_selection(ISelectionProvider *pattern){SAFEARRAY *array=NULL;HRESULT hr=pattern->lpVtbl->GetSelection(pattern,&array);if(FAILED(hr)||!array)return ULONG_MAX;ULONG count=array->rgsabound[0].cElements;SafeArrayDestroy(array);return count;}
int cp_access_native_self_test(void){
    int failures=0;uint32_t pixels[400*300];cp_canvas c;cp_canvas_init(&c,pixels,400,300,400,1);cp_ui u;cp_ui_init(&u,access_test_text,NULL);size_t tab=0;float scroll=0;cp_tree_item items[]={{1,"Root",0,true,true,true},{2,"Child",1,false,false,true},{3,"Other",0,false,false,false}};
    cp_row_selection rows={0};cp_row_selection_resize(&rows,10);cp_row_selection_set(&rows,0,true);cp_row_selection_set(&rows,1,true);size_t current=SIZE_MAX;
    access_test_frame(&u,&c,(cp_input){0},&tab,items,&scroll,&rows,&current);HWND hwnd=CreateWindowExW(0,L"STATIC",L"C accessibility validation",WS_POPUP,0,0,400,300,NULL,NULL,GetModuleHandleW(NULL),NULL);if(!hwnd)return 1;
    bridge *b=cp_uia_attach(hwnd,&u);if(!b){DestroyWindow(hwnd);cp_ui_dispose(&u);return 1;}provider *tabs=create(b,100),*tree=create(b,200);ISelectionProvider *tp=NULL,*tr=NULL;
    if(!tabs||!tree||FAILED(query(tabs,&IID_ISelectionProvider,(void **)&tp))||FAILED(query(tree,&IID_ISelectionProvider,(void **)&tr))){failures++;goto done;}
    size_t virtual_labels=0;for(size_t i=0;i<cp_access_count(&u);i++){cp_access_node n;cp_access_get(&u,i,&n);if(n.role==CP_ACCESS_TEXT&&n.parent==300&&!strncmp(n.name,"Virtual row ",12))virtual_labels++;}if(virtual_labels!=5){fprintf(stderr,"virtual labels=%zu expected=5\n",virtual_labels);for(size_t i=0;i<cp_access_count(&u);i++){cp_access_node n;cp_access_get(&u,i,&n);fprintf(stderr,"node role=%d parent=%llu name=%s\n",n.role,(unsigned long long)n.parent,n.name);}failures++;}
    BOOL multiple=TRUE,required=FALSE;tp->lpVtbl->get_CanSelectMultiple(tp,&multiple);tp->lpVtbl->get_IsSelectionRequired(tp,&required);if(multiple||!required||access_test_selection(tp)!=1)failures++;
    tr->lpVtbl->get_CanSelectMultiple(tr,&multiple);if(!multiple||access_test_selection(tr)!=2)failures++;
    uint64_t second_tab=0,root_item=0,child_item=0;for(size_t i=0;i<cp_access_count(&u);i++){cp_access_node n;cp_access_get(&u,i,&n);if(n.role==CP_ACCESS_TAB&&n.position_in_set==2)second_tab=n.id;if(n.role==CP_ACCESS_TREEITEM&&!strcmp(n.name,"Root"))root_item=n.id;if(n.role==CP_ACCESS_TREEITEM&&!strcmp(n.name,"Child"))child_item=n.id;}
    provider *other=create(b,second_tab),*root_node=create(b,root_item),*child_node=create(b,child_item);if(!other||!root_node||!child_node){if(other)release(other);if(root_node)release(root_node);if(child_node)release(child_node);failures++;goto done;}
    IRawElementProviderSimple *container=NULL;if(FAILED(selection_container(&other->selection,&container))||!container)failures++;else{VARIANT id;VariantInit(&id);container->lpVtbl->GetPropertyValue(container,UIA_ControlTypePropertyId,&id);if(id.vt!=VT_I4||id.lVal!=UIA_TabControlTypeId)failures++;VariantClear(&id);container->lpVtbl->Release(container);}
    if(FAILED(selection_select(&other->selection)))failures++;cp_input input={0};cp_uia_input(b,&input);access_test_frame(&u,&c,input,&tab,items,&scroll,&rows,&current);if(tab!=1||access_test_selection(tp)!=1)failures++;
    if(FAILED(selection_select(&root_node->selection)))failures++;input=(cp_input){0};cp_uia_input(b,&input);access_test_frame(&u,&c,input,&tab,items,&scroll,&rows,&current);if(!items[0].selected||items[1].selected||access_test_selection(tr)!=1)failures++;
    if(FAILED(selection_add_item(&child_node->selection)))failures++;input=(cp_input){0};cp_uia_input(b,&input);access_test_frame(&u,&c,input,&tab,items,&scroll,&rows,&current);if(!items[0].selected||!items[1].selected||access_test_selection(tr)!=2)failures++;
    if(FAILED(selection_remove_item(&root_node->selection)))failures++;input=(cp_input){0};cp_uia_input(b,&input);access_test_frame(&u,&c,input,&tab,items,&scroll,&rows,&current);if(items[0].selected||!items[1].selected||access_test_selection(tr)!=1)failures++;
    provider *table=create(b,400);ISelectionProvider *table_selection=NULL;if(!table||FAILED(query(table,&IID_ISelectionProvider,(void **)&table_selection)))failures++;else{
        uint64_t row_ids[2]={0};for(size_t i=0;i<cp_access_count(&u);i++){cp_access_node n;cp_access_get(&u,i,&n);if(n.role==CP_ACCESS_ROW&&n.position_in_set<=2)row_ids[n.position_in_set-1]=n.id;}
        provider *a=create(b,row_ids[0]),*z=create(b,row_ids[1]);if(!a||!z||access_test_selection(table_selection)!=2)failures++;else{
            if(FAILED(selection_select(&a->selection)))failures++;input=(cp_input){0};cp_uia_input(b,&input);access_test_frame(&u,&c,input,&tab,items,&scroll,&rows,&current);if(rows.count!=1||current!=0||access_test_selection(table_selection)!=1)failures++;
            if(FAILED(selection_add_item(&z->selection)))failures++;input=(cp_input){0};cp_uia_input(b,&input);access_test_frame(&u,&c,input,&tab,items,&scroll,&rows,&current);if(rows.count!=2||current!=1||access_test_selection(table_selection)!=2)failures++;
            if(FAILED(selection_remove_item(&a->selection)))failures++;input=(cp_input){0};cp_uia_input(b,&input);access_test_frame(&u,&c,input,&tab,items,&scroll,&rows,&current);if(rows.count!=1||!cp_row_selection_contains(&rows,1))failures++;
        }if(a)release(a);if(z)release(z);table_selection->lpVtbl->Release(table_selection);
    }if(table)release(table);
    for(uint64_t id=500;id<=509;id++){provider *p=create(b,id);if(!p){failures++;continue;}VARIANT v;VariantInit(&v);HRESULT hr=S_OK;
        if(id==500){hr=property(&p->simple,UIA_ToggleToggleStatePropertyId,&v);if(FAILED(hr)||v.vt!=VT_I4||v.lVal!=ToggleState_Indeterminate)failures++;enum ToggleState state;if(FAILED(toggle_state(&p->toggle,&state))||state!=ToggleState_Indeterminate)failures++;}
        else if(id==506||id==507){hr=property(&p->simple,UIA_ControlTypePropertyId,&v);if(FAILED(hr)||v.vt!=VT_I4||v.lVal!=(id==506?UIA_CheckBoxControlTypeId:UIA_MenuItemControlTypeId))failures++;IToggleProvider *toggle=NULL;if(FAILED(query(p,&IID_IToggleProvider,(void **)&toggle)))failures++;if(toggle){enum ToggleState state;if(FAILED(toggle->lpVtbl->get_ToggleState(toggle,&state))||state!=ToggleState_On)failures++;toggle->lpVtbl->Release(toggle);}}
        else if(id==508||id==509){hr=property(&p->simple,UIA_ControlTypePropertyId,&v);if(FAILED(hr)||v.vt!=VT_I4||v.lVal!=(id==508?UIA_MenuControlTypeId:UIA_MenuBarControlTypeId))failures++;VariantClear(&v);hr=property(&p->simple,UIA_IsKeyboardFocusablePropertyId,&v);if(FAILED(hr)||v.vt!=VT_BOOL||v.boolVal)failures++;}
        else if(id==501){hr=property(&p->simple,UIA_HelpTextPropertyId,&v);if(FAILED(hr)||v.vt!=VT_BSTR||wcscmp(v.bstrVal,L"Search words"))failures++;VariantClear(&v);hr=property(&p->simple,UIA_AcceleratorKeyPropertyId,&v);if(FAILED(hr)||v.vt!=VT_BSTR||wcscmp(v.bstrVal,L"Ctrl+F"))failures++;}
        else if(id==502||id==503){hr=property(&p->simple,UIA_AriaPropertiesPropertyId,&v);if(FAILED(hr)||v.vt!=VT_BSTR||!wcsstr(v.bstrVal,id==502?L"sort=descending":L"current=page"))failures++;}
        else if(id==505){hr=property(&p->simple,UIA_ControlTypePropertyId,&v);if(FAILED(hr)||v.vt!=VT_I4||v.lVal!=UIA_SpinnerControlTypeId)failures++;IValueProvider *vp=NULL;IRangeValueProvider *rp=NULL;if(FAILED(query(p,&IID_IValueProvider,(void **)&vp))||FAILED(query(p,&IID_IRangeValueProvider,(void **)&rp)))failures++;if(rp){double step=0;if(FAILED(rp->lpVtbl->get_SmallChange(rp,&step))||step!=.5)failures++;if(FAILED(rp->lpVtbl->SetValue(rp,3.5)))failures++;cp_input numeric={0};cp_uia_input(b,&numeric);if(numeric.access_setvalue!=505||!numeric.access_numeric||numeric.access_number!=3.5)failures++;rp->lpVtbl->Release(rp);}if(vp){if(FAILED(vp->lpVtbl->SetValue(vp,L"")))failures++;cp_input string={0};cp_uia_input(b,&string);if(string.access_setvalue!=505||string.access_numeric||string.access_text[0])failures++;vp->lpVtbl->Release(vp);}}
        else{hr=property(&p->simple,UIA_LiveSettingPropertyId,&v);if(FAILED(hr)||v.vt!=VT_I4||v.lVal!=Polite)failures++;}VariantClear(&v);release(p);
    }
    release(other);release(root_node);release(child_node);
done:
    cp_uia_detach(b);if(tp){SAFEARRAY *array=NULL;if(tp->lpVtbl->GetSelection(tp,&array)!=UIA_E_ELEMENTNOTAVAILABLE)failures++;if(array)SafeArrayDestroy(array);tp->lpVtbl->Release(tp);}if(tr)tr->lpVtbl->Release(tr);if(tabs)release(tabs);if(tree)release(tree);DestroyWindow(hwnd);cp_ui_dispose(&u);cp_row_selection_dispose(&rows);
    printf("native UIA selection/container/detach failures=%d\n",failures);return failures;
}
#endif
