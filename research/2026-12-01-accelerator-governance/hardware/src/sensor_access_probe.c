// Tests ACCESS (not just enumeration) for every sensor: attempts to create an
// event queue and enableSensor() on each, records the return code, then
// disables immediately. Does NOT wait for events, so it says nothing about
// whether trigger-based classifiers would fire -- only whether the framework
// accepts a subscription from this unprivileged Termux UID.
#include <android/looper.h>
#include <android/sensor.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>

#define LOAD(name) typeof(name) *p_##name = dlsym(lib, #name); if (!p_##name) { fprintf(stderr, "missing " #name "\n"); return 1; }

static void jstr(const char *v) {
    putchar('"');
    for (const unsigned char *p = (const unsigned char *)(v ? v : ""); *p; ++p) {
        if (*p == '"' || *p == '\\') putchar('\\');
        if (*p >= 0x20) putchar(*p);
    }
    putchar('"');
}

int main(void) {
    void *lib = dlopen("/system/lib64/libandroid.so", RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "%s\n", dlerror()); return 1; }
    LOAD(ASensorManager_getInstanceForPackage);
    LOAD(ASensorManager_getSensorList);
    LOAD(ASensor_getName);
    LOAD(ASensor_getStringType);
    LOAD(ASensor_getType);
    LOAD(ASensor_getReportingMode);
    LOAD(ASensor_isWakeUpSensor);
    LOAD(ALooper_prepare);
    LOAD(ASensorManager_createEventQueue);
    LOAD(ASensorManager_destroyEventQueue);
    LOAD(ASensorEventQueue_enableSensor);
    LOAD(ASensorEventQueue_disableSensor);

    ASensorManager *mgr = p_ASensorManager_getInstanceForPackage("com.termux");
    if (!mgr) { fprintf(stderr, "no sensor manager\n"); return 1; }
    ASensorList list = NULL;
    int n = p_ASensorManager_getSensorList(mgr, &list);
    if (n < 0) { fprintf(stderr, "list failed\n"); return 1; }

    ALooper *looper = p_ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
    ASensorEventQueue *q = p_ASensorManager_createEventQueue(mgr, looper, 1, NULL, NULL);
    if (!q) { fprintf(stderr, "no queue\n"); return 1; }

    int accepted = 0, rejected = 0;
    printf("{\"count\":%d,\"results\":[", n);
    for (int i = 0; i < n; ++i) {
        const ASensor *s = list[i];
        int rc = p_ASensorEventQueue_enableSensor(q, s);
        if (rc >= 0) { ++accepted; p_ASensorEventQueue_disableSensor(q, s); }
        else ++rejected;
        if (i) putchar(',');
        printf("{\"string_type\":"); jstr(p_ASensor_getStringType(s));
        printf(",\"name\":"); jstr(p_ASensor_getName(s));
        printf(",\"type\":%d,\"reporting_mode\":%d,\"wake_up\":%s,\"enable_rc\":%d,\"subscription\":\"%s\"}",
               p_ASensor_getType(s), p_ASensor_getReportingMode(s),
               p_ASensor_isWakeUpSensor(s) ? "true" : "false",
               rc, rc >= 0 ? "accepted" : "rejected");
    }
    printf("],\"accepted\":%d,\"rejected\":%d}\n", accepted, rejected);
    p_ASensorManager_destroyEventQueue(mgr, q);
    dlclose(lib);
    return 0;
}
