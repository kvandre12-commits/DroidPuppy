#include <dlfcn.h>
#include <media/NdkMediaCodecInfo.h>
#include <media/NdkMediaCodecStore.h>
#include <media/NdkMediaFormat.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define LOAD(name) auto p_##name = reinterpret_cast<decltype(&name)>(dlsym(library, #name)); if (!p_##name) fail("missing " #name)

static void fail(const char *message) {
    std::fprintf(stderr, "%s\n", message);
    std::exit(1);
}

static void json_string(const char *value) {
    std::putchar('"');
    for (auto p = reinterpret_cast<const unsigned char *>(value ? value : ""); *p; ++p) {
        if (*p == '"' || *p == '\\') std::putchar('\\');
        if (*p >= 0x20) std::putchar(*p);
    }
    std::putchar('"');
}

static void print_codecs(
    const char *label,
    AMediaFormat *format,
    media_status_t (*next)(const AMediaFormat *, const AMediaCodecInfo **),
    const char *(*name)(const AMediaCodecInfo *),
    const char *(*media_type)(const AMediaCodecInfo *),
    AMediaCodecKind (*kind)(const AMediaCodecInfo *),
    int32_t (*vendor)(const AMediaCodecInfo *),
    int32_t (*instances)(const AMediaCodecInfo *)
) {
    std::printf("\"%s\":[", label);
    const AMediaCodecInfo *info = nullptr;
    bool first = true;
    while (next(format, &info) == AMEDIA_OK && info) {
        if (!first) std::putchar(',');
        first = false;
        std::printf("{\"name\":"); json_string(name(info));
        std::printf(",\"media_type\":"); json_string(media_type(info));
        std::printf(",\"kind\":%d,\"vendor\":%s,\"max_instances\":%d}",
                    static_cast<int>(kind(info)), vendor(info) ? "true" : "false",
                    instances(info));
    }
    std::putchar(']');
}

int main(int argc, char **argv) {
    const char *mime = argc > 1 ? argv[1] : "video/avc";
    void *library = dlopen("/system/lib64/libmediandk.so", RTLD_NOW | RTLD_LOCAL);
    if (!library) fail(dlerror());
    LOAD(AMediaCodecStore_getSupportedMediaTypes);
    LOAD(AMediaCodecStore_findNextDecoderForFormat);
    LOAD(AMediaCodecStore_findNextEncoderForFormat);
    LOAD(AMediaCodecInfo_getCanonicalName);
    LOAD(AMediaCodecInfo_getMediaType);
    LOAD(AMediaCodecInfo_getKind);
    LOAD(AMediaCodecInfo_isVendor);
    LOAD(AMediaCodecInfo_getMaxSupportedInstances);
    LOAD(AMediaFormat_new);
    LOAD(AMediaFormat_delete);
    LOAD(AMediaFormat_setString);

    const AMediaCodecSupportedMediaType *types = nullptr;
    size_t type_count = 0;
    media_status_t status = p_AMediaCodecStore_getSupportedMediaTypes(&types, &type_count);
    if (status != AMEDIA_OK) fail("supported media type enumeration failed");
    AMediaFormat *format = p_AMediaFormat_new();
    if (!format) fail("format allocation failed");
    p_AMediaFormat_setString(format, "mime", mime);

    std::printf("{\"library\":\"/system/lib64/libmediandk.so\",\"supported_type_count\":%zu,\"supported_types\":[", type_count);
    for (size_t i = 0; i < type_count; ++i) {
        if (i) std::putchar(',');
        std::printf("{\"mime\":"); json_string(types[i].mMediaType);
        std::printf(",\"decoder\":%s,\"encoder\":%s}",
                    (types[i].mMode & AMediaCodecSupportedMediaType::FLAG_DECODER) ? "true" : "false",
                    (types[i].mMode & AMediaCodecSupportedMediaType::FLAG_ENCODER) ? "true" : "false");
    }
    std::printf("],\"query_mime\":"); json_string(mime); std::putchar(',');
    print_codecs("decoders", format, p_AMediaCodecStore_findNextDecoderForFormat,
                 p_AMediaCodecInfo_getCanonicalName, p_AMediaCodecInfo_getMediaType,
                 p_AMediaCodecInfo_getKind, p_AMediaCodecInfo_isVendor,
                 p_AMediaCodecInfo_getMaxSupportedInstances);
    std::putchar(',');
    print_codecs("encoders", format, p_AMediaCodecStore_findNextEncoderForFormat,
                 p_AMediaCodecInfo_getCanonicalName, p_AMediaCodecInfo_getMediaType,
                 p_AMediaCodecInfo_getKind, p_AMediaCodecInfo_isVendor,
                 p_AMediaCodecInfo_getMaxSupportedInstances);
    std::printf("}\n");
    p_AMediaFormat_delete(format);
    dlclose(library);
    return 0;
}
