/* Windows toast notifications; pure C WinRT ABI. */
#ifndef C_PORT_NOTIFY_H
#define C_PORT_NOTIFY_H
#include "c_port.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {const char *title,*body;bool show_in_front,silent;} cp_notification;
/* UTF-8 builders own their result. Free using cp_notification_free. */
char *cp_notification_xml(const char *key,const cp_notification *);
char *cp_notification_tag(const char *key);
char *cp_notification_app_id(const char *executable_stem);
void cp_notification_free(char *);
#ifdef _WIN32
typedef struct cp_notifications cp_notifications;
typedef struct {const char *app_name,*app_id;bool register_app;cp_waker waker;} cp_notifications_desc;
typedef enum {CP_NOTIFY_GRANTED,CP_NOTIFY_DENIED,CP_NOTIFY_UNDETERMINED} cp_notify_permission;
/* Methods may run on any thread; calls serialize and initialize WinRT per worker.
 * Callbacks safely queue clicks from OS threads.
 * register_app writes this app's display name under HKCU AppUserModelId. An
 * installed app can use its existing app_id with register_app=false. HRESULTs
 * are returned unchanged; negative means failure. Destroy on the creating thread after joining callers. */
cp_notifications *cp_notifications_open(const cp_notifications_desc *,int32_t *error);
void cp_notifications_destroy(cp_notifications *);
cp_notify_permission cp_notifications_permission(cp_notifications *);
int32_t cp_notifications_send(cp_notifications *,const char *key,const cp_notification *);
int32_t cp_notifications_remove(cp_notifications *,const char *key);
int32_t cp_notifications_clear(cp_notifications *);
/* Builds and validates an actual WinRT Toast object without showing it. */
int32_t cp_notifications_validate(cp_notifications *,const char *key,const cp_notification *);
/* Takes one queued key, oldest first; NULL when empty. Owns returned UTF-8. */
char *cp_notifications_clicked(cp_notifications *);
/* Destroy stops callbacks; already shown notifications remain unless cleared.
 * Windows permission is changed in system settings, with no request dialog. */
#endif
#ifdef __cplusplus
}
#endif
#endif
