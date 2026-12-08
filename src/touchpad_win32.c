/* Windows Precision Touchpad pan and pinch via Direct Manipulation; C COM ABI only. */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <objbase.h>
#include <directmanipulation.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "touchpad_win32.h"

static const float DM_SIDE=1000.0f;
static const float DM_STEADY=0.002f;
static const double DM_PATIENCE=1.0;

static const GUID clsid_dm_manager={0x54E211B6,0x3650,0x4F75,{0x83,0x34,0xFA,0x35,0x95,0x98,0xE1,0xC5}};
static const GUID iid_dm_manager={0xFBF5D3B4,0x70C7,0x4163,{0x93,0x22,0x5A,0x6F,0x66,0x0D,0x6F,0xBC}};
static const GUID iid_dm_viewport={0x28b85a3d,0x60a0,0x48bd,{0x9b,0xa1,0x5c,0xe8,0xd9,0xea,0x3a,0x6d}};
static const GUID iid_dm_handler={0x952121DA,0xD69F,0x45F9,{0xB0,0xF9,0xF2,0x39,0x44,0x32,0x1A,0x6D}};
static const GUID iid_dm_updates={0xB0AE62FD,0xBE34,0x46E7,{0x9C,0xAA,0xD3,0x61,0xFA,0xCB,0xB9,0xCC}};

typedef struct dm_handler dm_handler;

struct cp_touchpad {
    HWND hwnd;
    IDirectManipulationManager *manager;
    IDirectManipulationUpdateManager *updates;
    IDirectManipulationViewport *viewport;
    dm_handler *handler;
    DWORD cookie;
    bool has_cookie,activated,com_init,running;
    cp_touchpad_tracker tracker;
    cp_touchpad_wake_fn wake;
    void *wake_user;
    LARGE_INTEGER freq,touched;
};

struct dm_handler {
    IDirectManipulationViewportEventHandler iface;
    LONG refs;
    cp_touchpad *tp;
};

void cp_touchpad_tracker_init(cp_touchpad_tracker *t){
    if(!t)return;
    memset(t,0,sizeof *t);
    t->from_scale=1.0f;
    t->motion.zoom=1.0f;
}

void cp_touchpad_tracker_begin(cp_touchpad_tracker *t){
    if(t)t->gesture=0;
}

void cp_touchpad_tracker_content(cp_touchpad_tracker *t,float scale,float x,float y){
    if(!t)return;
    t->away=fabsf(scale-1.0f)>=DM_STEADY||fabsf(x)>=0.5f||fabsf(y)>=0.5f;
    if(t->from_scale>0.0f&&fabsf(scale/t->from_scale-1.0f)>=DM_STEADY){
        t->gesture=2;
        t->motion.zoom*=scale/t->from_scale;
        t->from_scale=scale;
        t->from_x=x;
        t->from_y=y;
    }else if(t->gesture!=2&&(x!=t->from_x||y!=t->from_y)){
        t->motion.began|=(t->gesture==0);
        t->gesture=1;
        t->motion.pan_x+=x-t->from_x;
        t->motion.pan_y+=y-t->from_y;
        t->from_x=x;
        t->from_y=y;
    }
}

bool cp_touchpad_tracker_end(cp_touchpad_tracker *t){
    if(!t)return false;
    t->gesture=0;
    t->from_scale=1.0f;
    t->from_x=0.0f;
    t->from_y=0.0f;
    bool away=t->away;
    t->away=false;
    return away;
}

bool cp_touchpad_tracker_take(cp_touchpad_tracker *t,cp_touchpad_motion *out){
    if(!t)return false;
    cp_touchpad_motion m=t->motion;
    t->motion=(cp_touchpad_motion){0.0f,0.0f,1.0f,false};
    if(out)*out=m;
    return m.pan_x!=0.0f||m.pan_y!=0.0f||m.zoom!=1.0f||m.began;
}

static HRESULT STDMETHODCALLTYPE dm_query(IDirectManipulationViewportEventHandler *self,REFIID id,void **out){
    dm_handler *h=(dm_handler *)self;
    if(!out)return E_POINTER;
    *out=NULL;
    if(IsEqualGUID(id,&IID_IUnknown)||IsEqualGUID(id,&iid_dm_handler)){
        *out=self;
        InterlockedIncrement(&h->refs);
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE dm_addref(IDirectManipulationViewportEventHandler *self){
    dm_handler *h=(dm_handler *)self;
    return (ULONG)InterlockedIncrement(&h->refs);
}

static ULONG STDMETHODCALLTYPE dm_release(IDirectManipulationViewportEventHandler *self){
    dm_handler *h=(dm_handler *)self;
    ULONG refs=(ULONG)InterlockedDecrement(&h->refs);
    if(refs==0)free(h);
    return refs;
}

static HRESULT STDMETHODCALLTYPE dm_status_changed(IDirectManipulationViewportEventHandler *self,IDirectManipulationViewport *viewport,DIRECTMANIPULATION_STATUS current,DIRECTMANIPULATION_STATUS previous){
    (void)previous;
    dm_handler *h=(dm_handler *)self;
    cp_touchpad *tp=h->tp;
    if(!tp)return S_OK;
    if(current==DIRECTMANIPULATION_RUNNING){
        cp_touchpad_tracker_begin(&tp->tracker);
        tp->running=true;
        if(tp->wake)tp->wake(tp->wake_user);
    }else if(current==DIRECTMANIPULATION_READY){
        if(tp->wake)tp->wake(tp->wake_user);
        bool away=cp_touchpad_tracker_end(&tp->tracker);
        if(!away){
            tp->running=false;
        }else if(viewport){
            IDirectManipulationViewport_ZoomToRect(viewport,0.0f,0.0f,DM_SIDE,DM_SIDE,FALSE);
        }
    }
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dm_viewport_updated(IDirectManipulationViewportEventHandler *self,IDirectManipulationViewport *viewport){
    (void)self;(void)viewport;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dm_content_updated(IDirectManipulationViewportEventHandler *self,IDirectManipulationViewport *viewport,IDirectManipulationContent *content){
    (void)viewport;
    dm_handler *h=(dm_handler *)self;
    cp_touchpad *tp=h->tp;
    if(!tp||!content)return S_OK;
    float m[6]={0};
    if(SUCCEEDED(IDirectManipulationContent_GetContentTransform(content,m,6))&&m[0]>0.0f){
        cp_touchpad_tracker_content(&tp->tracker,m[0],m[4],m[5]);
    }
    return S_OK;
}

static IDirectManipulationViewportEventHandlerVtbl dm_vtbl={
    dm_query,
    dm_addref,
    dm_release,
    dm_status_changed,
    dm_viewport_updated,
    dm_content_updated,
};

cp_touchpad *cp_touchpad_attach(void *hwnd_ptr,cp_touchpad_wake_fn wake,void *wake_user){
    HWND hwnd=(HWND)hwnd_ptr;
    if(!hwnd)return NULL;
    cp_touchpad *tp=calloc(1,sizeof *tp);
    if(!tp)return NULL;
    tp->hwnd=hwnd;
    tp->wake=wake;
    tp->wake_user=wake_user;
    cp_touchpad_tracker_init(&tp->tracker);
    QueryPerformanceFrequency(&tp->freq);
    QueryPerformanceCounter(&tp->touched);

    HRESULT init=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
    if(SUCCEEDED(init)){tp->com_init=true;}
    else if(init!=RPC_E_CHANGED_MODE){free(tp);return NULL;}

    HRESULT hr=CoCreateInstance(&clsid_dm_manager,NULL,CLSCTX_INPROC_SERVER,&iid_dm_manager,(void **)&tp->manager);
    if(SUCCEEDED(hr))hr=IDirectManipulationManager_GetUpdateManager(tp->manager,&iid_dm_updates,(void **)&tp->updates);
    if(SUCCEEDED(hr))hr=IDirectManipulationManager_CreateViewport(tp->manager,NULL,hwnd,&iid_dm_viewport,(void **)&tp->viewport);
    if(SUCCEEDED(hr)){
        DIRECTMANIPULATION_CONFIGURATION cfg=
            DIRECTMANIPULATION_CONFIGURATION_INTERACTION|
            DIRECTMANIPULATION_CONFIGURATION_TRANSLATION_X|
            DIRECTMANIPULATION_CONFIGURATION_TRANSLATION_Y|
            DIRECTMANIPULATION_CONFIGURATION_TRANSLATION_INERTIA|
            DIRECTMANIPULATION_CONFIGURATION_RAILS_X|
            DIRECTMANIPULATION_CONFIGURATION_RAILS_Y|
            DIRECTMANIPULATION_CONFIGURATION_SCALING;
        hr=IDirectManipulationViewport_ActivateConfiguration(tp->viewport,cfg);
    }
    if(SUCCEEDED(hr))hr=IDirectManipulationViewport_SetViewportOptions(tp->viewport,DIRECTMANIPULATION_VIEWPORT_OPTIONS_MANUALUPDATE);
    if(SUCCEEDED(hr)){
        tp->handler=calloc(1,sizeof *tp->handler);
        if(!tp->handler)hr=E_OUTOFMEMORY;
        else{
            tp->handler->iface.lpVtbl=&dm_vtbl;
            tp->handler->refs=1;
            tp->handler->tp=tp;
            hr=IDirectManipulationViewport_AddEventHandler(tp->viewport,hwnd,&tp->handler->iface,&tp->cookie);
            if(SUCCEEDED(hr))tp->has_cookie=true;
        }
    }
    if(SUCCEEDED(hr)){
        RECT r={0,0,(LONG)DM_SIDE,(LONG)DM_SIDE};
        hr=IDirectManipulationViewport_SetViewportRect(tp->viewport,&r);
    }
    if(SUCCEEDED(hr)){
        hr=IDirectManipulationManager_Activate(tp->manager,hwnd);
        if(SUCCEEDED(hr))tp->activated=true;
    }
    if(SUCCEEDED(hr))hr=IDirectManipulationViewport_Enable(tp->viewport);
    if(FAILED(hr)){cp_touchpad_destroy(tp);return NULL;}
    return tp;
}

void cp_touchpad_destroy(cp_touchpad *tp){
    if(!tp)return;
    tp->wake=NULL;
    if(tp->handler)tp->handler->tp=NULL;
    if(tp->viewport){
        IDirectManipulationViewport_Stop(tp->viewport);
        if(tp->has_cookie){IDirectManipulationViewport_RemoveEventHandler(tp->viewport,tp->cookie);tp->has_cookie=false;}
        IDirectManipulationViewport_Abandon(tp->viewport);
    }
    if(tp->activated&&tp->manager&&tp->hwnd){
        IDirectManipulationManager_Deactivate(tp->manager,tp->hwnd);
        tp->activated=false;
    }
    if(tp->viewport){IDirectManipulationViewport_Release(tp->viewport);tp->viewport=NULL;}
    if(tp->updates){IDirectManipulationUpdateManager_Release(tp->updates);tp->updates=NULL;}
    if(tp->manager){IDirectManipulationManager_Release(tp->manager);tp->manager=NULL;}
    if(tp->handler){IDirectManipulationViewportEventHandler_Release(&tp->handler->iface);tp->handler=NULL;}
    bool com=tp->com_init;
    free(tp);
    if(com)CoUninitialize();
}

bool cp_touchpad_contact(cp_touchpad *tp,uint32_t pointer_id){
    if(!tp||!tp->viewport)return false;
    if(FAILED(IDirectManipulationViewport_SetContact(tp->viewport,pointer_id)))return false;
    QueryPerformanceCounter(&tp->touched);
    tp->running=true;
    return true;
}

bool cp_touchpad_running(const cp_touchpad *tp){
    return tp&&tp->running;
}

bool cp_touchpad_poll(cp_touchpad *tp,cp_touchpad_motion *out){
    if(!tp)return false;
    if(tp->running&&tp->updates&&tp->viewport){
        IDirectManipulationUpdateManager_Update(tp->updates,NULL);
        DIRECTMANIPULATION_STATUS status=DIRECTMANIPULATION_READY;
        HRESULT hr=IDirectManipulationViewport_GetStatus(tp->viewport,&status);
        bool moving=SUCCEEDED(hr)&&(status==DIRECTMANIPULATION_RUNNING||status==DIRECTMANIPULATION_INERTIA);
        if(!moving){
            LARGE_INTEGER now;
            QueryPerformanceCounter(&now);
            double elapsed=tp->freq.QuadPart>0?(double)(now.QuadPart-tp->touched.QuadPart)/(double)tp->freq.QuadPart:0.0;
            if(elapsed>DM_PATIENCE)tp->running=false;
        }
    }
    return cp_touchpad_tracker_take(&tp->tracker,out);
}
