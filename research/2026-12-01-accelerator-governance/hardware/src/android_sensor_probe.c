#include <android/looper.h>
#include <android/sensor.h>
#include <dlfcn.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define LOAD(name) typeof(name) *p_##name = dlsym(library, #name); if (!p_##name) fail("missing " #name)

static void fail(const char *message) {
    fprintf(stderr, "%s\n", message);
    exit(1);
}

static double now_seconds(void) {
    struct timespec value;
    clock_gettime(CLOCK_MONOTONIC, &value);
    return value.tv_sec + value.tv_nsec / 1000000000.0;
}

static void json_string(const char *value) {
    putchar('"');
    for (const unsigned char *p = (const unsigned char *)(value ? value : ""); *p; ++p) {
        if (*p == '"' || *p == '\\') putchar('\\');
        if (*p >= 0x20) putchar(*p);
    }
    putchar('"');
}

int main(int argc, char **argv) {
    const char *sample_type = argc > 1 ? argv[1] : "android.sensor.pressure";
    double duration = argc > 2 ? strtod(argv[2], NULL) : 3.0;
    if (duration < 0.1 || duration > 10.0) fail("duration must be 0.1..10 seconds");

    void *library = dlopen("/system/lib64/libandroid.so", RTLD_NOW | RTLD_LOCAL);
    if (!library) fail(dlerror());
    LOAD(ASensorManager_getInstanceForPackage);
    LOAD(ASensorManager_getSensorList);
    LOAD(ASensor_getName);
    LOAD(ASensor_getVendor);
    LOAD(ASensor_getStringType);
    LOAD(ASensor_getType);
    LOAD(ASensor_getMinDelay);
    LOAD(ASensor_getFifoMaxEventCount);
    LOAD(ASensor_getReportingMode);
    LOAD(ASensor_getHighestDirectReportRateLevel);
    LOAD(ASensor_isWakeUpSensor);
    LOAD(ALooper_prepare);
    LOAD(ALooper_pollOnce);
    LOAD(ASensorManager_createEventQueue);
    LOAD(ASensorManager_destroyEventQueue);
    LOAD(ASensorEventQueue_enableSensor);
    LOAD(ASensorEventQueue_disableSensor);
    LOAD(ASensorEventQueue_setEventRate);
    LOAD(ASensorEventQueue_getEvents);

    ASensorManager *manager = p_ASensorManager_getInstanceForPackage("com.termux");
    if (!manager) fail("sensor manager unavailable");
    ASensorList list = NULL;
    int count = p_ASensorManager_getSensorList(manager, &list);
    if (count < 0) fail("sensor list failed");

    const ASensor *selected = NULL;
    printf("{\"sensor_count\":%d,\"sensors\":[", count);
    for (int i = 0; i < count; ++i) {
        const ASensor *sensor = list[i];
        const char *string_type = p_ASensor_getStringType(sensor);
        if (i) putchar(',');
        printf("{\"name\":"); json_string(p_ASensor_getName(sensor));
        printf(",\"vendor\":"); json_string(p_ASensor_getVendor(sensor));
        printf(",\"string_type\":"); json_string(string_type);
        printf(",\"type\":%d,\"min_delay_us\":%d,\"fifo_max\":%d,\"reporting_mode\":%d,\"direct_rate_level\":%d,\"wake_up\":%s}",
               p_ASensor_getType(sensor), p_ASensor_getMinDelay(sensor),
               p_ASensor_getFifoMaxEventCount(sensor), p_ASensor_getReportingMode(sensor),
               p_ASensor_getHighestDirectReportRateLevel(sensor),
               p_ASensor_isWakeUpSensor(sensor) ? "true" : "false");
        if (!selected && string_type && strcmp(string_type, sample_type) == 0) selected = sensor;
    }
    printf("],\"sample\":");
    if (!selected) {
        printf("{\"status\":\"unavailable\",\"string_type\":");
        json_string(sample_type);
        printf("}}\n");
        return 0;
    }

    ALooper *looper = p_ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
    if (!looper) fail("looper unavailable");
    ASensorEventQueue *queue = p_ASensorManager_createEventQueue(manager, looper, 1, NULL, NULL);
    if (!queue) fail("event queue unavailable");
    if (p_ASensorEventQueue_enableSensor(queue, selected) < 0) fail("enable sensor failed");
    int min_delay = p_ASensor_getMinDelay(selected);
    int rate = min_delay > 0 ? min_delay : 20000;
    if (rate < 20000) rate = 20000;
    p_ASensorEventQueue_setEventRate(queue, selected, rate);

    double started = now_seconds();
    uint64_t events = 0;
    int64_t first_timestamp = 0, last_timestamp = 0;
    float first_values[4] = {0};
    while (now_seconds() - started < duration) {
        p_ALooper_pollOnce(100, NULL, NULL, NULL);
        ASensorEvent batch[16];
        ssize_t received;
        while ((received = p_ASensorEventQueue_getEvents(queue, batch, 16)) > 0) {
            for (ssize_t i = 0; i < received; ++i) {
                if (!events) {
                    first_timestamp = batch[i].timestamp;
                    memcpy(first_values, batch[i].data, sizeof(first_values));
                }
                last_timestamp = batch[i].timestamp;
                ++events;
            }
        }
    }
    p_ASensorEventQueue_disableSensor(queue, selected);
    p_ASensorManager_destroyEventQueue(manager, queue);
    double elapsed = now_seconds() - started;
    printf("{\"status\":\"ok\",\"string_type\":"); json_string(sample_type);
    printf(",\"events\":%" PRIu64 ",\"elapsed_s\":%.6f,\"first_timestamp_ns\":%" PRId64 ",\"last_timestamp_ns\":%" PRId64 ",\"first_values\":[%.6f,%.6f,%.6f,%.6f]}}\n",
           events, elapsed, first_timestamp, last_timestamp,
           first_values[0], first_values[1], first_values[2], first_values[3]);
    return 0;
}
