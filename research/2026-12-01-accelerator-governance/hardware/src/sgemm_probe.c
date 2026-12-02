// Real FP32 SGEMM workload on the Adreno GPU, reached from unprivileged
// Termux by dlopen()ing the Android system Vulkan loader. Computes
// C = A*B (1024^3), verifies against a double-precision CPU reference on a
// sample of outputs, and reports measured GPU throughput in GFLOP/s.
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define VK_SUCCESS 0
#define VK_STRUCTURE_TYPE_APPLICATION_INFO 0
#define VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO 1
#define VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO 2
#define VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO 3
#define VK_STRUCTURE_TYPE_SUBMIT_INFO 4
#define VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO 5
#define VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO 12
#define VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO 16
#define VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO 18
#define VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO 29
#define VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO 30
#define VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO 32
#define VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO 33
#define VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO 34
#define VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET 35
#define VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO 39
#define VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO 40
#define VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO 42
#define VK_QUEUE_COMPUTE_BIT 0x00000002
#define VK_BUFFER_USAGE_STORAGE_BUFFER_BIT 0x00000020
#define VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT 0x00000002
#define VK_MEMORY_PROPERTY_HOST_COHERENT_BIT 0x00000004
#define VK_DESCRIPTOR_TYPE_STORAGE_BUFFER 7
#define VK_SHADER_STAGE_COMPUTE_BIT 0x00000020
#define VK_PIPELINE_BIND_POINT_COMPUTE 1
#define VK_COMMAND_BUFFER_LEVEL_PRIMARY 0
#define VK_SHARING_MODE_EXCLUSIVE 0

typedef int32_t VkResult;
typedef uint32_t VkFlags;
typedef uint64_t VkDeviceSize;
typedef void *VkInstance;
typedef void *VkPhysicalDevice;
typedef void *VkDevice;
typedef void *VkQueue;
typedef void *VkBuffer;
typedef void *VkDeviceMemory;
typedef void *VkDescriptorSetLayout;
typedef void *VkPipelineLayout;
typedef void *VkShaderModule;
typedef void *VkPipeline;
typedef void *VkDescriptorPool;
typedef void *VkDescriptorSet;
typedef void *VkCommandPool;
typedef void *VkCommandBuffer;
typedef void *VkPipelineCache;
typedef void *VkFence;
typedef void *VkSemaphore;

typedef struct { uint32_t width, height, depth; } VkExtent3D;
typedef struct {
    uint32_t sType; const void *pNext; const char *pApplicationName;
    uint32_t applicationVersion; const char *pEngineName;
    uint32_t engineVersion; uint32_t apiVersion;
} VkApplicationInfo;
typedef struct {
    uint32_t sType; const void *pNext; VkFlags flags;
    const VkApplicationInfo *pApplicationInfo; uint32_t enabledLayerCount;
    const char *const *ppEnabledLayerNames; uint32_t enabledExtensionCount;
    const char *const *ppEnabledExtensionNames;
} VkInstanceCreateInfo;
typedef struct {
    VkFlags queueFlags; uint32_t queueCount; uint32_t timestampValidBits;
    VkExtent3D minImageTransferGranularity;
} VkQueueFamilyProperties;
typedef struct { uint32_t propertyFlags; uint32_t heapIndex; } VkMemoryType;
typedef struct { VkDeviceSize size; VkFlags flags; } VkMemoryHeap;
typedef struct {
    uint32_t memoryTypeCount; VkMemoryType memoryTypes[32];
    uint32_t memoryHeapCount; VkMemoryHeap memoryHeaps[16];
} VkPhysicalDeviceMemoryProperties;
typedef struct {
    uint32_t sType; const void *pNext; VkFlags flags; uint32_t queueFamilyIndex;
    uint32_t queueCount; const float *pQueuePriorities;
} VkDeviceQueueCreateInfo;
typedef struct {
    uint32_t sType; const void *pNext; VkFlags flags;
    uint32_t queueCreateInfoCount; const VkDeviceQueueCreateInfo *pQueueCreateInfos;
    uint32_t enabledLayerCount; const char *const *ppEnabledLayerNames;
    uint32_t enabledExtensionCount; const char *const *ppEnabledExtensionNames;
    const void *pEnabledFeatures;
} VkDeviceCreateInfo;
typedef struct {
    uint32_t sType; const void *pNext; VkFlags flags; VkDeviceSize size;
    VkFlags usage; uint32_t sharingMode; uint32_t queueFamilyIndexCount;
    const uint32_t *pQueueFamilyIndices;
} VkBufferCreateInfo;
typedef struct {
    VkDeviceSize size; VkDeviceSize alignment; uint32_t memoryTypeBits;
} VkMemoryRequirements;
typedef struct {
    uint32_t sType; const void *pNext; VkDeviceSize allocationSize;
    uint32_t memoryTypeIndex;
} VkMemoryAllocateInfo;
typedef struct {
    uint32_t binding; uint32_t descriptorType; uint32_t descriptorCount;
    VkFlags stageFlags; const void *pImmutableSamplers;
} VkDescriptorSetLayoutBinding;
typedef struct {
    uint32_t sType; const void *pNext; VkFlags flags; uint32_t bindingCount;
    const VkDescriptorSetLayoutBinding *pBindings;
} VkDescriptorSetLayoutCreateInfo;
typedef struct {
    uint32_t sType; const void *pNext; VkFlags flags; uint32_t setLayoutCount;
    const VkDescriptorSetLayout *pSetLayouts; uint32_t pushConstantRangeCount;
    const void *pPushConstantRanges;
} VkPipelineLayoutCreateInfo;
typedef struct {
    uint32_t sType; const void *pNext; VkFlags flags; size_t codeSize;
    const uint32_t *pCode;
} VkShaderModuleCreateInfo;
typedef struct {
    uint32_t sType; const void *pNext; VkFlags flags; VkFlags stage;
    VkShaderModule module; const char *pName; const void *pSpecializationInfo;
} VkPipelineShaderStageCreateInfo;
typedef struct {
    uint32_t sType; const void *pNext; VkFlags flags;
    VkPipelineShaderStageCreateInfo stage; VkPipelineLayout layout;
    VkPipeline basePipelineHandle; int32_t basePipelineIndex;
} VkComputePipelineCreateInfo;
typedef struct { uint32_t type; uint32_t descriptorCount; } VkDescriptorPoolSize;
typedef struct {
    uint32_t sType; const void *pNext; VkFlags flags; uint32_t maxSets;
    uint32_t poolSizeCount; const VkDescriptorPoolSize *pPoolSizes;
} VkDescriptorPoolCreateInfo;
typedef struct {
    uint32_t sType; const void *pNext; VkDescriptorPool descriptorPool;
    uint32_t descriptorSetCount; const VkDescriptorSetLayout *pSetLayouts;
} VkDescriptorSetAllocateInfo;
typedef struct {
    VkBuffer buffer; VkDeviceSize offset; VkDeviceSize range;
} VkDescriptorBufferInfo;
typedef struct {
    uint32_t sType; const void *pNext; VkDescriptorSet dstSet;
    uint32_t dstBinding; uint32_t dstArrayElement; uint32_t descriptorCount;
    uint32_t descriptorType; const void *pImageInfo;
    const VkDescriptorBufferInfo *pBufferInfo; const void *pTexelBufferView;
} VkWriteDescriptorSet;
typedef struct {
    uint32_t sType; const void *pNext; VkFlags flags; uint32_t queueFamilyIndex;
} VkCommandPoolCreateInfo;
typedef struct {
    uint32_t sType; const void *pNext; VkCommandPool commandPool;
    uint32_t level; uint32_t commandBufferCount;
} VkCommandBufferAllocateInfo;
typedef struct {
    uint32_t sType; const void *pNext; VkFlags flags;
    const void *pInheritanceInfo;
} VkCommandBufferBeginInfo;
typedef struct {
    uint32_t sType; const void *pNext; uint32_t waitSemaphoreCount;
    const VkSemaphore *pWaitSemaphores; const VkFlags *pWaitDstStageMask;
    uint32_t commandBufferCount; const VkCommandBuffer *pCommandBuffers;
    uint32_t signalSemaphoreCount; const VkSemaphore *pSignalSemaphores;
} VkSubmitInfo;

#define LOAD(name) typeof(name) *p_##name = dlsym(library, #name); if (!p_##name) fail("missing " #name, -1)
#define CHECK(call) do { VkResult s_ = (call); if (s_ != VK_SUCCESS) fail(#call, s_); } while (0)

static void fail(const char *op, int status) {
    fprintf(stderr, "%s failed: %d\n", op, status);
    exit(1);
}
static uint32_t *read_words(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) fail("open shader", -1);
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    rewind(f);
    uint32_t *w = malloc((size_t)len);
    if (!w || fread(w, 1, (size_t)len, f) != (size_t)len) fail("read shader", -1);
    fclose(f);
    *size = (size_t)len;
    return w;
}
static double secs(struct timespec a, struct timespec b) {
    return (double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) / 1e9;
}
// Deterministic, non-degenerate fill so the CPU reference is meaningful.
static float gen_a(uint32_t r, uint32_t k) { return (float)(((r * 131u + k * 17u) % 13u)) * 0.125f - 0.75f; }
static float gen_b(uint32_t k, uint32_t c) { return (float)(((k * 7u + c * 29u) % 11u)) * 0.0625f - 0.3125f; }

int main(int argc, char **argv) {
    const uint32_t M = 1024, N = 1024, K = 1024; // must match sgemm.comp
    const char *shader_path = "sgemm.spv";
    uint32_t iters = argc > 1 ? (uint32_t)strtoul(argv[1], NULL, 10) : 30;
    if (iters == 0 || iters > 10000) fail("iters out of range", -1);

    void *library = dlopen("/system/lib64/libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (!library) { fprintf(stderr, "dlopen failed: %s\n", dlerror()); return 1; }

    VkResult vkCreateInstance(const VkInstanceCreateInfo *, const void *, VkInstance *);
    VkResult vkEnumeratePhysicalDevices(VkInstance, uint32_t *, VkPhysicalDevice *);
    void vkGetPhysicalDeviceQueueFamilyProperties(VkPhysicalDevice, uint32_t *, VkQueueFamilyProperties *);
    void vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice, VkPhysicalDeviceMemoryProperties *);
    VkResult vkCreateDevice(VkPhysicalDevice, const VkDeviceCreateInfo *, const void *, VkDevice *);
    void vkGetDeviceQueue(VkDevice, uint32_t, uint32_t, VkQueue *);
    VkResult vkCreateBuffer(VkDevice, const VkBufferCreateInfo *, const void *, VkBuffer *);
    void vkGetBufferMemoryRequirements(VkDevice, VkBuffer, VkMemoryRequirements *);
    VkResult vkAllocateMemory(VkDevice, const VkMemoryAllocateInfo *, const void *, VkDeviceMemory *);
    VkResult vkBindBufferMemory(VkDevice, VkBuffer, VkDeviceMemory, VkDeviceSize);
    VkResult vkMapMemory(VkDevice, VkDeviceMemory, VkDeviceSize, VkDeviceSize, VkFlags, void **);
    void vkUnmapMemory(VkDevice, VkDeviceMemory);
    VkResult vkCreateDescriptorSetLayout(VkDevice, const VkDescriptorSetLayoutCreateInfo *, const void *, VkDescriptorSetLayout *);
    VkResult vkCreatePipelineLayout(VkDevice, const VkPipelineLayoutCreateInfo *, const void *, VkPipelineLayout *);
    VkResult vkCreateShaderModule(VkDevice, const VkShaderModuleCreateInfo *, const void *, VkShaderModule *);
    VkResult vkCreateComputePipelines(VkDevice, VkPipelineCache, uint32_t, const VkComputePipelineCreateInfo *, const void *, VkPipeline *);
    VkResult vkCreateDescriptorPool(VkDevice, const VkDescriptorPoolCreateInfo *, const void *, VkDescriptorPool *);
    VkResult vkAllocateDescriptorSets(VkDevice, const VkDescriptorSetAllocateInfo *, VkDescriptorSet *);
    void vkUpdateDescriptorSets(VkDevice, uint32_t, const VkWriteDescriptorSet *, uint32_t, const void *);
    VkResult vkCreateCommandPool(VkDevice, const VkCommandPoolCreateInfo *, const void *, VkCommandPool *);
    VkResult vkAllocateCommandBuffers(VkDevice, const VkCommandBufferAllocateInfo *, VkCommandBuffer *);
    VkResult vkBeginCommandBuffer(VkCommandBuffer, const VkCommandBufferBeginInfo *);
    void vkCmdBindPipeline(VkCommandBuffer, uint32_t, VkPipeline);
    void vkCmdBindDescriptorSets(VkCommandBuffer, uint32_t, VkPipelineLayout, uint32_t, uint32_t, const VkDescriptorSet *, uint32_t, const uint32_t *);
    void vkCmdDispatch(VkCommandBuffer, uint32_t, uint32_t, uint32_t);
    VkResult vkEndCommandBuffer(VkCommandBuffer);
    VkResult vkQueueSubmit(VkQueue, uint32_t, const VkSubmitInfo *, VkFence);
    VkResult vkQueueWaitIdle(VkQueue);
    VkResult vkDeviceWaitIdle(VkDevice);
    void vkDestroyDevice(VkDevice, const void *);
    void vkDestroyInstance(VkInstance, const void *);

    LOAD(vkCreateInstance); LOAD(vkEnumeratePhysicalDevices);
    LOAD(vkGetPhysicalDeviceQueueFamilyProperties); LOAD(vkGetPhysicalDeviceMemoryProperties);
    LOAD(vkCreateDevice); LOAD(vkGetDeviceQueue); LOAD(vkCreateBuffer);
    LOAD(vkGetBufferMemoryRequirements); LOAD(vkAllocateMemory); LOAD(vkBindBufferMemory);
    LOAD(vkMapMemory); LOAD(vkUnmapMemory); LOAD(vkCreateDescriptorSetLayout);
    LOAD(vkCreatePipelineLayout); LOAD(vkCreateShaderModule); LOAD(vkCreateComputePipelines);
    LOAD(vkCreateDescriptorPool); LOAD(vkAllocateDescriptorSets); LOAD(vkUpdateDescriptorSets);
    LOAD(vkCreateCommandPool); LOAD(vkAllocateCommandBuffers); LOAD(vkBeginCommandBuffer);
    LOAD(vkCmdBindPipeline); LOAD(vkCmdBindDescriptorSets); LOAD(vkCmdDispatch);
    LOAD(vkEndCommandBuffer); LOAD(vkQueueSubmit); LOAD(vkQueueWaitIdle);
    LOAD(vkDeviceWaitIdle); LOAD(vkDestroyDevice); LOAD(vkDestroyInstance);

    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, NULL, "sgemm-probe", 1, "none", 1, 1u << 22};
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, NULL, 0, &app, 0, NULL, 0, NULL};
    VkInstance instance = NULL;
    CHECK(p_vkCreateInstance(&ici, NULL, &instance));

    uint32_t pcount = 0;
    CHECK(p_vkEnumeratePhysicalDevices(instance, &pcount, NULL));
    if (!pcount) fail("no physical devices", -1);
    VkPhysicalDevice *pds = calloc(pcount, sizeof(*pds));
    CHECK(p_vkEnumeratePhysicalDevices(instance, &pcount, pds));
    VkPhysicalDevice physical = pds[0];

    uint32_t fcount = 0;
    p_vkGetPhysicalDeviceQueueFamilyProperties(physical, &fcount, NULL);
    VkQueueFamilyProperties *fams = calloc(fcount, sizeof(*fams));
    p_vkGetPhysicalDeviceQueueFamilyProperties(physical, &fcount, fams);
    uint32_t family = UINT32_MAX;
    for (uint32_t i = 0; i < fcount; ++i)
        if ((fams[i].queueFlags & VK_QUEUE_COMPUTE_BIT) && fams[i].queueCount) { family = i; break; }
    if (family == UINT32_MAX) fail("no compute queue", -1);

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, NULL, 0, family, 1, &prio};
    VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, NULL, 0, 1, &qci, 0, NULL, 0, NULL, NULL};
    VkDevice device = NULL;
    CHECK(p_vkCreateDevice(physical, &dci, NULL, &device));
    VkQueue queue = NULL;
    p_vkGetDeviceQueue(device, family, 0, &queue);

    VkPhysicalDeviceMemoryProperties mp;
    p_vkGetPhysicalDeviceMemoryProperties(physical, &mp);

    const VkDeviceSize szA = (VkDeviceSize)M * K * sizeof(float);
    const VkDeviceSize szB = (VkDeviceSize)K * N * sizeof(float);
    const VkDeviceSize szC = (VkDeviceSize)M * N * sizeof(float);
    VkDeviceSize sizes[3] = {szA, szB, szC};
    VkBuffer bufs[3]; VkDeviceMemory mems[3]; void *ptrs[3];

    for (int b = 0; b < 3; ++b) {
        VkBufferCreateInfo bci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, sizes[b], VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_SHARING_MODE_EXCLUSIVE, 0, NULL};
        CHECK(p_vkCreateBuffer(device, &bci, NULL, &bufs[b]));
        VkMemoryRequirements req;
        p_vkGetBufferMemoryRequirements(device, bufs[b], &req);
        uint32_t mt = UINT32_MAX;
        VkFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
            if ((req.memoryTypeBits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) { mt = i; break; }
        if (mt == UINT32_MAX) fail("no host-visible coherent memory", -1);
        VkMemoryAllocateInfo mai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, req.size, mt};
        CHECK(p_vkAllocateMemory(device, &mai, NULL, &mems[b]));
        CHECK(p_vkBindBufferMemory(device, bufs[b], mems[b], 0));
    }

    // Fill A and B deterministically.
    CHECK(p_vkMapMemory(device, mems[0], 0, szA, 0, &ptrs[0]));
    CHECK(p_vkMapMemory(device, mems[1], 0, szB, 0, &ptrs[1]));
    float *A = ptrs[0], *B = ptrs[1];
    for (uint32_t r = 0; r < M; ++r) for (uint32_t k = 0; k < K; ++k) A[r * K + k] = gen_a(r, k);
    for (uint32_t k = 0; k < K; ++k) for (uint32_t c = 0; c < N; ++c) B[k * N + c] = gen_b(k, c);
    p_vkUnmapMemory(device, mems[0]);
    p_vkUnmapMemory(device, mems[1]);

    VkDescriptorSetLayoutBinding binds[3] = {
        {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL},
    };
    VkDescriptorSetLayoutCreateInfo slci = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, NULL, 0, 3, binds};
    VkDescriptorSetLayout slayout = NULL;
    CHECK(p_vkCreateDescriptorSetLayout(device, &slci, NULL, &slayout));
    VkPipelineLayoutCreateInfo plci = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0, 1, &slayout, 0, NULL};
    VkPipelineLayout playout = NULL;
    CHECK(p_vkCreatePipelineLayout(device, &plci, NULL, &playout));

    size_t ssize = 0;
    uint32_t *swords = read_words(shader_path, &ssize);
    VkShaderModuleCreateInfo smci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0, ssize, swords};
    VkShaderModule shader = NULL;
    CHECK(p_vkCreateShaderModule(device, &smci, NULL, &shader));
    VkPipelineShaderStageCreateInfo stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_COMPUTE_BIT, shader, "main", NULL};
    VkComputePipelineCreateInfo cpci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, NULL, 0, stage, playout, NULL, -1};
    VkPipeline pipeline = NULL;
    CHECK(p_vkCreateComputePipelines(device, NULL, 1, &cpci, NULL, &pipeline));

    VkDescriptorPoolSize psz = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 3};
    VkDescriptorPoolCreateInfo dpci = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, NULL, 0, 1, 1, &psz};
    VkDescriptorPool pool = NULL;
    CHECK(p_vkCreateDescriptorPool(device, &dpci, NULL, &pool));
    VkDescriptorSetAllocateInfo dsai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL, pool, 1, &slayout};
    VkDescriptorSet set = NULL;
    CHECK(p_vkAllocateDescriptorSets(device, &dsai, &set));
    VkDescriptorBufferInfo dbi[3] = {{bufs[0], 0, szA}, {bufs[1], 0, szB}, {bufs[2], 0, szC}};
    VkWriteDescriptorSet writes[3];
    for (int b = 0; b < 3; ++b)
        writes[b] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, set, (uint32_t)b, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, NULL, &dbi[b], NULL};
    p_vkUpdateDescriptorSets(device, 3, writes, 0, NULL);

    VkCommandPoolCreateInfo cpi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, 0, family};
    VkCommandPool cpool = NULL;
    CHECK(p_vkCreateCommandPool(device, &cpi, NULL, &cpool));
    VkCommandBufferAllocateInfo cbai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, cpool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    VkCommandBuffer cmd = NULL;
    CHECK(p_vkAllocateCommandBuffers(device, &cbai, &cmd));
    VkCommandBufferBeginInfo cbbi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, 0, NULL};
    CHECK(p_vkBeginCommandBuffer(cmd, &cbbi));
    p_vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    p_vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, playout, 0, 1, &set, 0, NULL);
    for (uint32_t i = 0; i < iters; ++i) p_vkCmdDispatch(cmd, N / 16, M / 16, 1);
    CHECK(p_vkEndCommandBuffer(cmd));

    // Warm-up submit (driver JIT / first-touch) then timed submit.
    VkSubmitInfo submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO, NULL, 0, NULL, NULL, 1, &cmd, 0, NULL};
    CHECK(p_vkQueueSubmit(queue, 1, &submit, NULL));
    CHECK(p_vkQueueWaitIdle(queue));

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    CHECK(p_vkQueueSubmit(queue, 1, &submit, NULL));
    CHECK(p_vkQueueWaitIdle(queue));
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double elapsed = secs(t0, t1);

    // Verify a sample of C against a double-precision CPU reference.
    CHECK(p_vkMapMemory(device, mems[2], 0, szC, 0, &ptrs[2]));
    float *C = ptrs[2];
    uint32_t checks = 0, failures = 0;
    double max_abs_err = 0.0;
    uint32_t sample_rows[8] = {0, 1, 17, 128, 511, 512, 777, 1023};
    uint32_t sample_cols[8] = {0, 3, 64, 200, 511, 512, 900, 1023};
    for (int si = 0; si < 8; ++si) {
        for (int sj = 0; sj < 8; ++sj) {
            uint32_t r = sample_rows[si], c = sample_cols[sj];
            double ref = 0.0;
            for (uint32_t k = 0; k < K; ++k) ref += (double)gen_a(r, k) * (double)gen_b(k, c);
            double got = (double)C[r * N + c];
            double err = fabs(got - ref);
            if (err > max_abs_err) max_abs_err = err;
            ++checks;
            if (err > 1e-2) ++failures; // fp32 accumulation tolerance over K=1024
        }
    }
    p_vkUnmapMemory(device, mems[2]);

    double flop = 2.0 * (double)M * (double)N * (double)K * (double)iters;
    double gflops = (flop / elapsed) / 1e9;
    printf("{\"backend\":\"/system/lib64/libvulkan.so\",\"device\":\"Adreno\","
           "\"op\":\"sgemm_fp32\",\"M\":%u,\"N\":%u,\"K\":%u,\"iters\":%u,"
           "\"elapsed_s\":%.6f,\"gflop_total\":%.3f,\"gflops\":%.2f,"
           "\"checks\":%u,\"failures\":%u,\"max_abs_err\":%.6e}\n",
           M, N, K, iters, elapsed, flop / 1e9, gflops, checks, failures, max_abs_err);

    CHECK(p_vkDeviceWaitIdle(device));
    p_vkDestroyDevice(device, NULL);
    p_vkDestroyInstance(instance, NULL);
    free(swords); free(pds); free(fams);
    return failures ? 2 : 0;
}
