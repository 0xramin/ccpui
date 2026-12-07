/* Pure C WinRT toast backend, based on cpui-notify's Windows behavior.
 * Copyright 2026 Chenyme and DEEIX AI, Apache-2.0; C ownership/API adaptations. */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <windows.ui.notifications.h>
#include <windows.data.xml.dom.h>
#include <shobjidl.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "c_port_notify.h"
#include "c_port_edit.h"
#include "notify_ids.h"
typedef __x_ABI_CWindows_CUI_CNotifications_CIToastNotification Toast;
typedef __x_ABI_CWindows_CUI_CNotifications_CIToastNotification2 Toast2;
typedef __x_ABI_CWindows_CUI_CNotifications_CIToastNotificationFactory ToastFactory;
typedef __x_ABI_CWindows_CUI_CNotifications_CIToastNotificationManagerStatics Manager;
typedef __x_ABI_CWindows_CUI_CNotifications_CIToastNotificationManagerStatics2 Manager2;
typedef __x_ABI_CWindows_CUI_CNotifications_CIToastNotificationHistory History;
typedef __x_ABI_CWindows_CUI_CNotifications_CIToastNotifier Notifier;
typedef __x_ABI_CWindows_CData_CXml_CDom_CIXmlDocument Xml;
typedef __x_ABI_CWindows_CData_CXml_CDom_CIXmlDocumentIO XmlIO;
typedef __FITypedEventHandler_2_Windows__CUI__CNotifications__CToastNotification_IInspectable Handler;
static const IID id_handler={0xab54de2d,0x97d9,0x5528,{0xb6,0xad,0x10,0x5a,0xfe,0x15,0x65,0x30}};
typedef struct click {struct click *next;char *key;} click;
typedef struct {LONG refs;SRWLOCK lock;bool closed;cp_waker waker;click *first,*last;cp_notify_permission permission;} shared;
typedef struct {Handler iface;LONG refs;shared *state;char *key;} handler;
typedef struct entry {struct entry *next;Toast *toast;EventRegistrationToken token;char *key;bool registered;} entry;
struct cp_notifications {SRWLOCK call_lock;DWORD owner;bool initialized;HSTRING id;Notifier *notifier;Manager2 *manager2;ToastFactory *factory;shared *state;entry *entries;};
static void release(void *object){if(object)((IUnknown *)object)->lpVtbl->Release(object);}
static char *duplicate(const char *text){size_t n=strlen(text)+1;char *p=malloc(n);if(p)memcpy(p,text,n);return p;}
static bool owned(cp_notifications *n){return n&&n->owner==GetCurrentThreadId();}
static void shared_release(shared *s){if(InterlockedDecrement(&s->refs)==0){while(s->first){click *next=s->first->next;free(s->first->key);free(s->first);s->first=next;}free(s);}}
static ULONG STDMETHODCALLTYPE handler_add(Handler *iface){return (ULONG)InterlockedIncrement(&((handler *)iface)->refs);}
static ULONG STDMETHODCALLTYPE handler_release(Handler *iface){handler *h=(handler *)iface;LONG refs=InterlockedDecrement(&h->refs);if(!refs){shared_release(h->state);free(h->key);free(h);}return (ULONG)refs;}
static HRESULT STDMETHODCALLTYPE handler_query(Handler *iface,REFIID iid,void **out){if(!out)return E_POINTER;*out=NULL;if(IsEqualIID(iid,&IID_IUnknown)||IsEqualIID(iid,&IID_IAgileObject)||IsEqualIID(iid,&id_handler)){*out=iface;handler_add(iface);return S_OK;}return E_NOINTERFACE;}
static HRESULT STDMETHODCALLTYPE handler_invoke(Handler *iface,Toast *sender,IInspectable *args){(void)sender;(void)args;handler *h=(handler *)iface;shared *s=h->state;HRESULT result=S_OK;bool wake=false;
    AcquireSRWLockExclusive(&s->lock);if(!s->closed){click *c=calloc(1,sizeof *c);if(c)c->key=duplicate(h->key);if(!c||!c->key){free(c);result=E_OUTOFMEMORY;}else{if(s->last)s->last->next=c;else s->first=c;s->last=c;wake=true;}}ReleaseSRWLockExclusive(&s->lock);if(wake)cp_wake(s->waker);return result;}
static __FITypedEventHandler_2_Windows__CUI__CNotifications__CToastNotification_IInspectableVtbl handler_vtable={handler_query,handler_add,handler_release,handler_invoke};
static handler *handler_create(shared *s,const char *key){handler *h=calloc(1,sizeof *h);if(!h)return NULL;h->key=duplicate(key);if(!h->key){free(h);return NULL;}h->iface.lpVtbl=&handler_vtable;h->refs=1;h->state=s;InterlockedIncrement(&s->refs);return h;}
static HRESULT string_wide(const wchar_t *text,HSTRING *out){return WindowsCreateString(text,(UINT32)wcslen(text),out);}
static HRESULT string_utf8(const char *text,HSTRING *out){*out=NULL;if(!text)return E_INVALIDARG;int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,NULL,0);if(!n)return E_INVALIDARG;wchar_t *w=malloc((size_t)n*sizeof *w);if(!w)return E_OUTOFMEMORY;MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,w,n);HRESULT hr=WindowsCreateString(w,(UINT32)(n-1),out);free(w);return hr;}
static HRESULT factory(const wchar_t *name,REFIID iid,void **out){HSTRING text=NULL;HRESULT hr=string_wide(name,&text);if(SUCCEEDED(hr))hr=RoGetActivationFactory(text,iid,out);WindowsDeleteString(text);return hr;}
static HRESULT register_app(HSTRING id,const char *name){HSTRING display=NULL;HRESULT hr=string_utf8(name,&display);if(FAILED(hr))return hr;const wchar_t *key=WindowsGetStringRawBuffer(id,NULL),*value=WindowsGetStringRawBuffer(display,NULL);size_t length=wcslen(key)+64;wchar_t *path=calloc(length,sizeof *path);if(!path){WindowsDeleteString(display);return E_OUTOFMEMORY;}swprintf_s(path,length,L"Software\\Classes\\AppUserModelId\\%s",key);HKEY registry=NULL;
    LONG error=RegCreateKeyExW(HKEY_CURRENT_USER,path,0,NULL,REG_OPTION_NON_VOLATILE,KEY_SET_VALUE,NULL,&registry,NULL);if(error==ERROR_SUCCESS){error=RegSetValueExW(registry,L"DisplayName",0,REG_SZ,(const BYTE *)value,(DWORD)((wcslen(value)+1)*sizeof *value));RegCloseKey(registry);}free(path);WindowsDeleteString(display);return HRESULT_FROM_WIN32(error);}
static HRESULT default_id(HSTRING *id){PWSTR explicit_id=NULL;HRESULT hr=GetCurrentProcessExplicitAppUserModelID(&explicit_id);if(SUCCEEDED(hr)&&explicit_id&&*explicit_id){hr=string_wide(explicit_id,id);CoTaskMemFree(explicit_id);return hr;}CoTaskMemFree(explicit_id);
    wchar_t path[32768];DWORD length=GetModuleFileNameW(NULL,path,32768);if(!length||length==32768)return E_FAIL;wchar_t *stem=wcsrchr(path,L'\\');stem=stem?stem+1:path;wchar_t *dot=wcsrchr(stem,L'.');if(dot)*dot=0;int bytes=WideCharToMultiByte(CP_UTF8,0,stem,-1,NULL,0,NULL,NULL);char *text=malloc((size_t)bytes);if(!text)return E_OUTOFMEMORY;WideCharToMultiByte(CP_UTF8,0,stem,-1,text,bytes,NULL,NULL);char *safe=cp_notification_app_id(text);free(text);if(!safe)return E_OUTOFMEMORY;hr=string_utf8(safe,id);free(safe);return hr;}
static cp_notify_permission permission_impl(cp_notifications *);
static int32_t send_impl(cp_notifications *,const char *,const cp_notification *);
static int32_t remove_impl(cp_notifications *,const char *);
static int32_t clear_impl(cp_notifications *);
static int32_t validate_impl(cp_notifications *,const char *,const cp_notification *);
static char *clicked_impl(cp_notifications *);
static void entry_dispose(entry *e){if(!e)return;if(e->registered)e->toast->lpVtbl->remove_Activated(e->toast,e->token);release(e->toast);free(e->key);free(e);}
void cp_notifications_destroy(cp_notifications *n){if(!owned(n))return;AcquireSRWLockExclusive(&n->call_lock);if(n->state){AcquireSRWLockExclusive(&n->state->lock);n->state->closed=true;ReleaseSRWLockExclusive(&n->state->lock);}
    while(n->entries){entry *next=n->entries->next;entry_dispose(n->entries);n->entries=next;}release(n->notifier);release(n->factory);release(n->manager2);WindowsDeleteString(n->id);if(n->state)shared_release(n->state);bool uninit=n->initialized;ReleaseSRWLockExclusive(&n->call_lock);free(n);if(uninit)RoUninitialize();}
cp_notifications *cp_notifications_open(const cp_notifications_desc *d,int32_t *error){HRESULT hr=E_INVALIDARG;if(error)*error=(int32_t)hr;if(!d||!d->app_name||!cp_utf8_valid(d->app_name,strlen(d->app_name)))return NULL;
    cp_notifications *n=calloc(1,sizeof *n);if(!n){if(error)*error=(int32_t)E_OUTOFMEMORY;return NULL;}n->owner=GetCurrentThreadId();InitializeSRWLock(&n->call_lock);hr=RoInitialize(RO_INIT_SINGLETHREADED);n->initialized=SUCCEEDED(hr);if(FAILED(hr)&&hr!=RPC_E_CHANGED_MODE)goto done;
    n->state=calloc(1,sizeof *n->state);if(!n->state){hr=E_OUTOFMEMORY;goto done;}n->state->refs=1;n->state->waker=d->waker;InitializeSRWLock(&n->state->lock);
    hr=d->app_id?string_utf8(d->app_id,&n->id):default_id(&n->id);if(FAILED(hr))goto done;UINT32 units=0;WindowsGetStringRawBuffer(n->id,&units);if(!units||units>128){hr=E_INVALIDARG;goto done;}if(d->register_app){hr=register_app(n->id,d->app_name);if(FAILED(hr))goto done;}
    Manager *manager=NULL;hr=factory(L"Windows.UI.Notifications.ToastNotificationManager",&id_IToastNotificationManagerStatics,(void **)&manager);if(FAILED(hr))goto done;
    hr=manager->lpVtbl->CreateToastNotifierWithId(manager,n->id,&n->notifier);release(manager);if(FAILED(hr))goto done;
    hr=factory(L"Windows.UI.Notifications.ToastNotificationManager",&id_IToastNotificationManagerStatics2,(void **)&n->manager2);if(FAILED(hr))goto done;
    hr=factory(L"Windows.UI.Notifications.ToastNotification",&id_IToastNotificationFactory,(void **)&n->factory);if(SUCCEEDED(hr))permission_impl(n);
done:if(error)*error=(int32_t)hr;if(FAILED(hr)){cp_notifications_destroy(n);return NULL;}return n;}
static cp_notify_permission permission_impl(cp_notifications *n){if(!n)return CP_NOTIFY_UNDETERMINED;enum __x_ABI_CWindows_CUI_CNotifications_CNotificationSetting setting;HRESULT hr=n->notifier->lpVtbl->get_Setting(n->notifier,&setting);cp_notify_permission permission=SUCCEEDED(hr)&&setting!=0?CP_NOTIFY_DENIED:CP_NOTIFY_GRANTED;
    AcquireSRWLockExclusive(&n->state->lock);bool changed=n->state->permission!=permission;n->state->permission=permission;ReleaseSRWLockExclusive(&n->state->lock);if(changed)cp_wake(n->state->waker);return permission;}
static bool payload_valid(const char *key,const cp_notification *d){return key&&d&&d->title&&cp_utf8_valid(key,strlen(key))&&cp_utf8_valid(d->title,strlen(d->title))&&(!d->body||cp_utf8_valid(d->body,strlen(d->body)));}
static HRESULT prepare(cp_notifications *n,const char *key,const cp_notification *d,entry **out){*out=NULL;if(!payload_valid(key,d))return E_INVALIDARG;char *xml=cp_notification_xml(key,d),*tag=cp_notification_tag(key);if(!xml||!tag){free(xml);free(tag);return E_OUTOFMEMORY;}
    HSTRING x=NULL,t=NULL,g=NULL,name=NULL;Xml *document=NULL;XmlIO *io=NULL;IInspectable *instance=NULL;Toast2 *version=NULL;handler *callback=NULL;entry *e=calloc(1,sizeof *e);HRESULT hr=E_OUTOFMEMORY;if(!e)goto done;e->key=duplicate(key);if(!e->key)goto done;
    hr=string_utf8(xml,&x);if(FAILED(hr))goto done;hr=string_wide(L"Windows.Data.Xml.Dom.XmlDocument",&name);if(FAILED(hr))goto done;hr=RoActivateInstance(name,&instance);if(FAILED(hr))goto done;
    hr=instance->lpVtbl->QueryInterface(instance,&id_IXmlDocument,(void **)&document);if(FAILED(hr))goto done;hr=instance->lpVtbl->QueryInterface(instance,&id_IXmlDocumentIO,(void **)&io);if(FAILED(hr))goto done;hr=io->lpVtbl->LoadXml(io,x);if(FAILED(hr))goto done;
    hr=n->factory->lpVtbl->CreateToastNotification(n->factory,document,&e->toast);if(FAILED(hr))goto done;hr=e->toast->lpVtbl->QueryInterface(e->toast,&id_IToastNotification2,(void **)&version);if(FAILED(hr))goto done;
    hr=string_utf8(tag,&t);if(FAILED(hr))goto done;hr=version->lpVtbl->put_Tag(version,t);if(FAILED(hr))goto done;hr=string_wide(L"cpui",&g);if(FAILED(hr))goto done;hr=version->lpVtbl->put_Group(version,g);if(FAILED(hr))goto done;
    callback=handler_create(n->state,key);if(!callback){hr=E_OUTOFMEMORY;goto done;}hr=e->toast->lpVtbl->add_Activated(e->toast,&callback->iface,&e->token);e->registered=SUCCEEDED(hr);
done:if(callback)handler_release(&callback->iface);release(version);release(io);release(document);release(instance);WindowsDeleteString(x);WindowsDeleteString(t);WindowsDeleteString(g);WindowsDeleteString(name);free(xml);free(tag);if(FAILED(hr))entry_dispose(e);else *out=e;return hr;}
static int32_t validate_impl(cp_notifications *n,const char *key,const cp_notification *d){if(!n)return (int32_t)E_INVALIDARG;entry *e=NULL;HRESULT hr=prepare(n,key,d,&e);entry_dispose(e);return (int32_t)hr;}
static bool foreground(void){DWORD process=0;GetWindowThreadProcessId(GetForegroundWindow(),&process);return process==GetCurrentProcessId();}
static int32_t send_impl(cp_notifications *n,const char *key,const cp_notification *d){if(!n||!payload_valid(key,d))return (int32_t)E_INVALIDARG;if(permission_impl(n)==CP_NOTIFY_DENIED)return (int32_t)E_ACCESSDENIED;
    if(!d->show_in_front&&foreground())return remove_impl(n,key);entry *e=NULL;HRESULT hr=prepare(n,key,d,&e);if(FAILED(hr))return (int32_t)hr;hr=n->notifier->lpVtbl->Show(n->notifier,e->toast);if(FAILED(hr)){entry_dispose(e);return (int32_t)hr;}
    entry **link=&n->entries;while(*link&&strcmp((*link)->key,key))link=&(*link)->next;if(*link){entry *old=*link;*link=old->next;entry_dispose(old);}e->next=n->entries;n->entries=e;return (int32_t)hr;}
static int32_t remove_impl(cp_notifications *n,const char *key){if(!n||!key)return (int32_t)E_INVALIDARG;char *tag=cp_notification_tag(key);if(!tag)return (int32_t)E_INVALIDARG;
    entry **link=&n->entries;while(*link&&strcmp((*link)->key,key))link=&(*link)->next;if(*link){entry *old=*link;*link=old->next;n->notifier->lpVtbl->Hide(n->notifier,old->toast);entry_dispose(old);}History *history=NULL;HSTRING t=NULL,g=NULL;HRESULT hr=n->manager2->lpVtbl->get_History(n->manager2,&history);
    if(SUCCEEDED(hr))hr=string_utf8(tag,&t);if(SUCCEEDED(hr))hr=string_wide(L"cpui",&g);if(SUCCEEDED(hr))hr=history->lpVtbl->RemoveGroupedTagWithId(history,t,g,n->id);WindowsDeleteString(t);WindowsDeleteString(g);release(history);free(tag);return (int32_t)hr;}
static int32_t clear_impl(cp_notifications *n){if(!n)return (int32_t)E_INVALIDARG;while(n->entries){entry *old=n->entries;n->entries=old->next;n->notifier->lpVtbl->Hide(n->notifier,old->toast);entry_dispose(old);}History *history=NULL;HRESULT hr=n->manager2->lpVtbl->get_History(n->manager2,&history);if(SUCCEEDED(hr)){hr=history->lpVtbl->ClearWithId(history,n->id);release(history);}return (int32_t)hr;}
static char *clicked_impl(cp_notifications *n){if(!n)return NULL;shared *s=n->state;AcquireSRWLockExclusive(&s->lock);click *c=s->first;if(c){s->first=c->next;if(!s->first)s->last=NULL;}ReleaseSRWLockExclusive(&s->lock);if(!c)return NULL;char *key=c->key;free(c);return key;}

typedef struct {cp_notifications *owner,*active;cp_notifications view;bool initialized,locked;} call;
static void call_end(call *c){if(c->active==&c->view){c->owner->entries=c->view.entries;release(c->view.notifier);release(c->view.factory);release(c->view.manager2);}if(c->locked)ReleaseSRWLockExclusive(&c->owner->call_lock);if(c->initialized)RoUninitialize();}
static HRESULT call_begin(cp_notifications *n,call *c){memset(c,0,sizeof *c);if(!n)return E_INVALIDARG;c->owner=n;bool worker=n->owner!=GetCurrentThreadId();HRESULT hr=S_OK;
    if(worker){hr=RoInitialize(RO_INIT_MULTITHREADED);c->initialized=SUCCEEDED(hr);if(FAILED(hr)&&hr!=RPC_E_CHANGED_MODE)return hr;}
    AcquireSRWLockExclusive(&n->call_lock);c->locked=true;c->active=n;if(!worker)return S_OK;
    /* Activation factories belong to their apartment. Obtain the caller's own
     * interfaces; toast instances shared in the entry map are agile. */
    c->view=*n;c->active=&c->view;c->view.notifier=NULL;c->view.factory=NULL;c->view.manager2=NULL;
    Manager *manager=NULL;hr=factory(L"Windows.UI.Notifications.ToastNotificationManager",&id_IToastNotificationManagerStatics,(void **)&manager);
    if(SUCCEEDED(hr)){hr=manager->lpVtbl->CreateToastNotifierWithId(manager,n->id,&c->view.notifier);release(manager);}
    if(SUCCEEDED(hr))hr=factory(L"Windows.UI.Notifications.ToastNotificationManager",&id_IToastNotificationManagerStatics2,(void **)&c->view.manager2);
    if(SUCCEEDED(hr))hr=factory(L"Windows.UI.Notifications.ToastNotification",&id_IToastNotificationFactory,(void **)&c->view.factory);
    if(FAILED(hr))call_end(c);return hr;
}
#define CALL_BEGIN(n) call state;HRESULT begin_result=call_begin(n,&state);if(FAILED(begin_result))return (int32_t)begin_result
int32_t cp_notifications_validate(cp_notifications *n,const char *key,const cp_notification *d){CALL_BEGIN(n);int32_t result=validate_impl(state.active,key,d);call_end(&state);return result;}
int32_t cp_notifications_send(cp_notifications *n,const char *key,const cp_notification *d){CALL_BEGIN(n);int32_t result=send_impl(state.active,key,d);call_end(&state);return result;}
int32_t cp_notifications_remove(cp_notifications *n,const char *key){CALL_BEGIN(n);int32_t result=remove_impl(state.active,key);call_end(&state);return result;}
int32_t cp_notifications_clear(cp_notifications *n){CALL_BEGIN(n);int32_t result=clear_impl(state.active);call_end(&state);return result;}
cp_notify_permission cp_notifications_permission(cp_notifications *n){call state;if(FAILED(call_begin(n,&state)))return CP_NOTIFY_UNDETERMINED;cp_notify_permission result=permission_impl(state.active);call_end(&state);return result;}
char *cp_notifications_clicked(cp_notifications *n){return clicked_impl(n);}
#ifdef CP_NOTIFY_TEST
static HRESULT history_size(cp_notifications *n,UINT32 *size){History *history=NULL;__x_ABI_CWindows_CUI_CNotifications_CIToastNotificationHistory2 *v2=NULL;__FIVectorView_1_Windows__CUI__CNotifications__CToastNotification *items=NULL;
    HRESULT hr=n->manager2->lpVtbl->get_History(n->manager2,&history);if(SUCCEEDED(hr))hr=history->lpVtbl->QueryInterface(history,&id_IToastNotificationHistory2,(void **)&v2);if(SUCCEEDED(hr))hr=v2->lpVtbl->GetHistoryWithId(v2,n->id,&items);if(SUCCEEDED(hr))hr=items->lpVtbl->get_Size(items,size);release(items);release(v2);release(history);return hr;}
static bool wait_history(cp_notifications *n,UINT32 expected){ULONGLONG until=GetTickCount64()+3000;do{UINT32 size=0;if(SUCCEEDED(history_size(n,&size))&&size==expected)return true;Sleep(20);}while(GetTickCount64()<until);return false;}
typedef struct {cp_notifications *notifications;int32_t result;} live_send;
static DWORD WINAPI live_send_thread(void *user){live_send *s=user;cp_notification d={"CPUI C test","Temporary silent notification; removed after verification.",true,true};s->result=cp_notifications_send(s->notifications,"first",&d);return 0;}
int cp_notify_live_test(void){
    char id[128];sprintf_s(id,sizeof id,"CPUI.C.Validation.%lu.%llu",GetCurrentProcessId(),(unsigned long long)GetTickCount64());wchar_t wide_id[128],path[200];MultiByteToWideChar(CP_UTF8,0,id,-1,wide_id,128);swprintf_s(path,200,L"Software\\Classes\\AppUserModelId\\%s",wide_id);
    HKEY existing=NULL;LONG probe=RegOpenKeyExW(HKEY_CURRENT_USER,path,0,KEY_READ,&existing);if(probe==ERROR_SUCCESS){RegCloseKey(existing);return 1;}if(probe!=ERROR_FILE_NOT_FOUND)return 1;
    cp_notifications_desc desc={"CPUI C notification validation",id,true,{0}};int32_t error=0;cp_notifications *n=cp_notifications_open(&desc,&error);int failures=0;
    if(!n){fprintf(stderr,"live WinRT open failed: %08lx\n",(unsigned long)(uint32_t)error);failures++;}else{
        cp_notification d={"CPUI C test","Temporary silent notification; removed after verification.",true,true};
        live_send send={n,(int32_t)E_FAIL};HANDLE worker=CreateThread(NULL,0,live_send_thread,&send,0,NULL);if(worker){WaitForSingleObject(worker,INFINITE);CloseHandle(worker);}error=send.result;if(error<0){fprintf(stderr,"live send failed: %08lx\n",(unsigned long)(uint32_t)error);failures++;}else{
            if(!wait_history(n,1))failures++;d.title="CPUI C replacement";if(cp_notifications_send(n,"first",&d)<0||!wait_history(n,1))failures++;
            if(cp_notifications_send(n,"second",&d)<0||!wait_history(n,2))failures++;if(cp_notifications_remove(n,"first")<0||!wait_history(n,1))failures++;
            if(cp_notifications_clear(n)<0||!wait_history(n,0))failures++;
        }cp_notifications_clear(n);cp_notifications_destroy(n);
    }
    /* Delete only the previously absent, uniquely named registration made above. */
    LONG cleanup=RegDeleteKeyW(HKEY_CURRENT_USER,path);if(cleanup!=ERROR_SUCCESS&&cleanup!=ERROR_FILE_NOT_FOUND){fprintf(stderr,"temporary registration cleanup failed: %ld\n",cleanup);failures++;}
    printf("live toast send/replace/history/remove/clear; temporary registration removed; failures=%d\n",failures);return failures;
}
static DWORD WINAPI test_thread_prepare(void *user){cp_notification d={"Worker toast","Constructed on a worker; never posted",false,true};int32_t result=cp_notifications_validate(user,"worker",&d);if(result<0)fprintf(stderr,"worker prepare HRESULT=%08lx\n",(unsigned long)(uint32_t)result);return result<0?1:0;}
static DWORD WINAPI test_activation(void *user){Handler *h=user;return FAILED(h->lpVtbl->Invoke(h,NULL,NULL))?1:0;}
int cp_notify_self_test(void){
    char id[128];sprintf_s(id,sizeof id,"C.Port.Lab.Validation.%lu",GetCurrentProcessId());cp_notifications_desc d={"C Port Lab validation",id,false,{0}};int32_t error=0;
    cp_notifications *n=cp_notifications_open(&d,&error);if(!n){fprintf(stderr,"WinRT open failed: %08lx\n",(unsigned long)(uint32_t)error);return 1;}
    int failures=0;cp_notification payload={"Title & <XML>","Unicode: \xd8\xb3\xd9\x84\xd8\xa7\xd9\x85",false,true};
    for(int i=0;i<100;i++){error=cp_notifications_validate(n,"task\t42",&payload);if(error<0){fprintf(stderr,"WinRT prepare failed: %08lx\n",(unsigned long)(uint32_t)error);failures++;break;}}
    if(cp_notifications_validate(n,"\xc0\xaf",&payload)>=0)failures++;
    HANDLE prepare_thread=CreateThread(NULL,0,test_thread_prepare,n,0,NULL);if(!prepare_thread)failures++;else{WaitForSingleObject(prepare_thread,INFINITE);DWORD code=1;GetExitCodeThread(prepare_thread,&code);if(code)failures++;CloseHandle(prepare_thread);}
    handler *h=handler_create(n->state,"clicked\t\n\x01");if(!h){cp_notifications_destroy(n);return 1;}
    void *agile=NULL;if(FAILED(handler_query(&h->iface,&IID_IAgileObject,&agile))||!agile)failures++;if(agile)handler_release(agile);
    HANDLE threads[8]={0};for(int i=0;i<8;i++){threads[i]=CreateThread(NULL,0,test_activation,&h->iface,0,NULL);if(!threads[i])failures++;}
    for(int i=0;i<8;i++)if(threads[i]){WaitForSingleObject(threads[i],INFINITE);DWORD code=1;GetExitCodeThread(threads[i],&code);if(code)failures++;CloseHandle(threads[i]);}
    size_t clicks=0;char *key;while((key=cp_notifications_clicked(n))!=NULL){if(strcmp(key,"clicked\t\n\x01"))failures++;free(key);clicks++;}if(clicks!=8)failures++;
    cp_notifications_destroy(n);if(FAILED(handler_invoke(&h->iface,NULL,NULL))||h->state->first)failures++;handler_release(&h->iface);
    printf("WinRT XML/toast construction=100; callback threads=8; no registry writes or notifications posted; failures=%d\n",failures);return failures;
}
#endif
