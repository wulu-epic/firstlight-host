// G5 slice 4: the pipeline-compile canary. The discovery that drove
// this: the driver's pipeline compiler dies (an unhandled fault in
// the injected-hook ecosystem on the dev host; VK_ERROR_UNKNOWN
// otherwise) and the death takes the whole live process down. The
// remedy = the live renderer never compiles a pipeline in its own
// process unless the same compile succeeded in a disposable child
// process first. The child runs "flboot --g5canary": the full chain
// (modules -> layout -> render pass -> vkCreateGraphicsPipelines)
// on the smallest synthetic pair. Any fault = contained to the
// child; the parent stays dormant and the counter-executed path
// keeps presenting (ADR: values never silence).
#include "gpu/vulkan_draw.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

#include "../base/log.h"
#include "../hle/libgnm_shblob.h"
#include "shaders/gcn_inst.h"
#include "shaders/gcn_spirv.h"

namespace fl::gpu {
namespace {

// The tiny fixtures (the simplest pair each translator accepts).
constexpr uint32_t kCanaryVs[] = {
    0xBEEB03FFu, 0x0000000Bu,  // s_mov_b32 vcc_hi, 11
    0xEBF32000u, 0x80000100u,  // tbuffer_load_format_xyzw v[0:3]
    0x7E000280u,               // v_mov_b32 v1, v0
    0xF800020Fu, 0x00000605u,  // exp pos0
    0xBF810000u,               // s_endpgm
};
constexpr uint32_t kCanaryPs[] = {
    0xC8080000u, 0xC8090001u,  // interp_p1/p2 v8.x attr0
    0xF8001C0Fu, 0x00000100u,  // exp mrt0
    0xBF810000u,               // s_endpgm
};

uint32_t DecodeInto(const uint32_t* code, uint32_t dwords,
                    fl::shaders::GcnInst* isa) {
    uint32_t n = 0;
    for (uint32_t d = 0; d < dwords && n < 32;) {
        const fl::shaders::GcnInst inst =
            fl::shaders::DecodeInstruction(code + d, dwords - d);
        if (inst.encoding == fl::shaders::InstEncoding::SOPP &&
            inst.opcode == 1) {
            break;
        }
        isa[n++] = inst;
        d += inst.lengthDwords;
    }
    return n;
}

// E111 (--g5rec, instrumentation - revert with investigation 8):
// the full per-frame record+submit cycle in the canary-child-shaped
// plain process, on the SAME pipeline it just created. Green = the
// fault is not reachable outside the live process shape.
bool G5RecordCycle(const VulkanRt& rt, VkDevice device, VkPhysicalDevice pd,
                   VkPipeline pipe, VkPipelineLayout playout,
                   VkRenderPass pass) {
    VkQueue queue = VK_NULL_HANDLE;
    rt.vkGetDeviceQueue(device, 0, 0, &queue);
    VkCommandPoolCreateInfo pci{
        VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    VkCommandPool pool = VK_NULL_HANDLE;
    if (rt.vkCreateCommandPool(device, &pci, nullptr, &pool) !=
        VK_SUCCESS) {
        FL_LOG("[g5-rec] pool failed");
        return false;
    }
    VkCommandBufferAllocateInfo cbi{
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cbi.commandPool = pool;
    cbi.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbi.commandBufferCount = 1;
    VkCommandBuffer cb = VK_NULL_HANDLE;
    if (rt.vkAllocateCommandBuffers(device, &cbi, &cb) != VK_SUCCESS) {
        FL_LOG("[g5-rec] alloc failed");
        return false;
    }
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_B8G8R8A8_UNORM;
    ici.extent = {960, 540, 1};
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    VkImage img = VK_NULL_HANDLE;
    if (rt.vkCreateImage(device, &ici, nullptr, &img) != VK_SUCCESS) {
        FL_LOG("[g5-rec] image failed");
        return false;
    }
    VkMemoryRequirements mrq{};
    rt.vkGetImageMemoryRequirements(device, img, &mrq);
    VkPhysicalDeviceMemoryProperties mp{};
    rt.vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    uint32_t mt = 0;
    for (uint32_t m = 0; m < mp.memoryTypeCount; ++m) {
        if ((mp.memoryTypes[m].propertyFlags &
             VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) != 0) {
            mt = m;
            break;
        }
    }
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize = mrq.size;
    mai.memoryTypeIndex = mt;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    if (rt.vkAllocateMemory(device, &mai, nullptr, &mem) != VK_SUCCESS) {
        FL_LOG("[g5-rec] mem failed");
        return false;
    }
    rt.vkBindImageMemory(device, img, mem, 0);
    VkImageViewCreateInfo vici{
        VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vici.image = img;
    vici.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vici.format = VK_FORMAT_B8G8R8A8_UNORM;
    vici.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vici.subresourceRange.levelCount = 1;
    vici.subresourceRange.layerCount = 1;
    VkImageView view = VK_NULL_HANDLE;
    if (rt.vkCreateImageView(device, &vici, nullptr, &view) !=
        VK_SUCCESS) {
        FL_LOG("[g5-rec] view failed");
        return false;
    }
    VkFramebufferCreateInfo fbi{
        VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fbi.renderPass = pass;
    fbi.attachmentCount = 1;
    fbi.pAttachments = &view;
    fbi.width = 960;
    fbi.height = 540;
    fbi.layers = 1;
    VkFramebuffer fb = VK_NULL_HANDLE;
    if (rt.vkCreateFramebuffer(device, &fbi, nullptr, &fb) !=
        VK_SUCCESS) {
        FL_LOG("[g5-rec] fb failed");
        return false;
    }
    FL_LOG("[g5-rec] objects ok");
    char fb2[8] = {0};
    unsigned frames = 8;
    if (GetEnvironmentVariableA("FL_G5_REC_FRAMES", fb2, sizeof fb2)) {
        frames = strtoul(fb2, nullptr, 10);
        if (frames == 0 || frames > 4096) frames = 8;
    }
    for (unsigned f = 0; f < frames; ++f) {
        rt.vkResetCommandBuffer(cb, 0);
        VkCommandBufferBeginInfo bi{
            VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        if (rt.vkBeginCommandBuffer(cb, &bi) != VK_SUCCESS) {
            FL_LOG("[g5-rec] begin failed");
            return false;
        }
        VkClearValue clr{};
        VkRenderPassBeginInfo rbi{
            VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rbi.renderPass = pass;
        rbi.framebuffer = fb;
        rbi.renderArea.extent = {960, 540};
        rbi.clearValueCount = 1;
        rbi.pClearValues = &clr;
        rt.vkCmdBeginRenderPass(cb, &rbi, VK_SUBPASS_CONTENTS_INLINE);
        rt.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        (void)playout;
        VkViewport vp{0.f, 0.f, 960.f, 540.f, 0.f, 1.f};
        VkRect2D sc{{0, 0}, {960, 540}};
        rt.vkCmdSetViewport(cb, 0, 1, &vp);
        rt.vkCmdSetScissor(cb, 0, 1, &sc);
        rt.vkCmdDraw(cb, 3, 1, 0, 0);
        rt.vkCmdEndRenderPass(cb);
        if (rt.vkEndCommandBuffer(cb) != VK_SUCCESS) {
            FL_LOG("[g5-rec] end failed");
            return false;
        }
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cb;
        VkResult qrc = rt.vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE);
        FL_LOG("[g5-rec] f%u submit rc=%d", f, static_cast<int>(qrc));
        rt.vkQueueWaitIdle(queue);
    }
    FL_LOG("[g5-rec] all frames done");
    rt.vkDestroyFramebuffer(device, fb, nullptr);
    rt.vkDestroyImageView(device, view, nullptr);
    rt.vkFreeMemory(device, mem, nullptr);
    rt.vkDestroyImage(device, img, nullptr);
    rt.vkDestroyCommandPool(device, pool, nullptr);
    return true;
}

}  // namespace

// The canary child's main (flboot --g5canary). Returns 0 only when
// the whole chain - through vkCreateGraphicsPipelines - succeeded.
int VulkanDrawRenderer::CanaryMain() {
    VulkanRt rt;
    if (!rt.Load()) {
        FL_LOG("[g5-canary] runtime absent");
        return 1;
    }
    // E111 (--g5rec, revert with investigation 8): replay the LIVE
    // process's reservation+commit trace BEFORE any Vulkan work, so
    // the VA field shape matches the live process (the machine's own
    // spanning-commit semantics, per granule).
    {
        char tr[8] = {0};
        if (GetEnvironmentVariableA("FL_G5_FIELDTRACE", tr,
                                    sizeof tr) != 0 &&
            tr[0] == '1') {
            FILE* fp = fopen("C:\\Users\\cente\\AppData\\Local\\Temp\\"
                             "g5_dm_trace.txt",
                             "r");
            unsigned long long nr = 0, nc = 0, nfail = 0;
            if (fp != nullptr) {
                char line[128];
                while (fgets(line, sizeof line, fp) != nullptr) {
                    unsigned long long a = 0, sz = 0;
                    if (line[0] == 'R') {
                        if (sscanf(line + 2, "%llx %llx", &a, &sz) == 2) {
                            void* p = VirtualAlloc(
                                reinterpret_cast<void*>(a),
                                static_cast<SIZE_T>(sz), MEM_RESERVE,
                                PAGE_NOACCESS);
                            if (p != nullptr)
                                ++nr;
                            else
                                ++nfail;
                        }
                    } else if (line[0] == 'C') {
                        if (sscanf(line + 2, "%llx %llx", &a, &sz) == 2) {
                            // per-granule reserve+commit, exactly like
                            // the machine's AllocHostAt
                            const unsigned long long g0 =
                                a & ~0xFFFFull;
                            const unsigned long long ge = a + sz;
                            bool ok = true;
                            for (unsigned long long g = g0; g < ge && ok;
                                 g += 0x10000) {
                                unsigned long long lo =
                                    g > a ? g : a;
                                unsigned long long hi =
                                    (g + 0x10000) < ge ? (g + 0x10000)
                                                       : ge;
                                void* p = VirtualAlloc(
                                    reinterpret_cast<void*>(lo),
                                    static_cast<SIZE_T>(hi - lo),
                                    MEM_RESERVE | MEM_COMMIT,
                                    PAGE_READWRITE);
                                if (p == nullptr) ok = false;
                            }
                            if (ok) {
                                ++nc;
                            } else {
                                ++nfail;
                            }
                        }
                    }
                }
                fclose(fp);
                FL_LOG("[g5-rec-field] reserves=%llu commits=%llu "
                       "fail=%llu",
                       nr, nc, nfail);
            } else {
                FL_LOG("[g5-rec-field] no trace file");
            }
        }
    }
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_1;
    const char* iexts[] = {"VK_KHR_surface", "VK_KHR_win32_surface"};
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = 2;
    ici.ppEnabledExtensionNames = iexts;
    // G12-194: the live runs that device-lost had the Khronos
    // validation layer on; the child never enabled it. FL_G5_VALIDATE
    // mirrors the live shape here too.
    {
        const char* kValLayer = "VK_LAYER_KHRONOS_validation";
        char v[4] = {0};
        if (GetEnvironmentVariableA("FL_G5_VALIDATE", v, sizeof v) != 0 &&
            v[0] == '1') {
            static const char* layers[] = {kValLayer};
            ici.enabledLayerCount = 1;
            ici.ppEnabledLayerNames = layers;
            FL_LOG("[g5-canary] validation layer requested");
        }
    }
    VkInstance instance = VK_NULL_HANDLE;
    if (rt.vkCreateInstance(&ici, nullptr, &instance) != VK_SUCCESS ||
        !rt.InitInstanceLevel(instance)) {
        FL_LOG("[g5-canary] instance failed");
        return 1;
    }
    uint32_t nd = 0;
    VkPhysicalDevice devs[8] = {};
    rt.vkEnumeratePhysicalDevices(instance, &nd, nullptr);
    nd = nd < 8 ? nd : 8;
    rt.vkEnumeratePhysicalDevices(instance, &nd, devs);
    if (nd == 0) {
        FL_LOG("[g5-canary] no devices");
        return 1;
    }
    float prio = 1.0f;
    VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    q.queueFamilyIndex = 0;
    q.queueCount = 1;
    q.pQueuePriorities = &prio;
    const char* dexts[] = {"VK_KHR_swapchain"};
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &q;
    dci.enabledExtensionCount = 1;
    dci.ppEnabledExtensionNames = dexts;
    VkDevice device = VK_NULL_HANDLE;
    if (rt.vkCreateDevice(devs[0], &dci, nullptr, &device) != VK_SUCCESS ||
        !rt.InitDeviceLevel(device)) {
        FL_LOG("[g5-canary] device failed");
        return 1;
    }
    // Translate the synthetic pair. (--g5rec may override with the
    // REAL dumped modules via FL_G5_REC_VS / FL_G5_REC_PS.)
    fl::shaders::GcnInst isa[32];
    std::vector<uint32_t> vsWords, psWords;
    char recVs[MAX_PATH] = {0};
    char recPs[MAX_PATH] = {0};
    const bool useRealPair =
        GetEnvironmentVariableA("FL_G5_REC_VS", recVs, sizeof recVs) !=
            0 &&
        strncmp(recVs, "", 1) != 0 &&
        GetEnvironmentVariableA("FL_G5_REC_PS", recPs, sizeof recPs) !=
            0 &&
        strncmp(recPs, "", 1) != 0;
    if (useRealPair) {
        auto loadSpv = [](const char* path, std::vector<uint32_t>& w) {
            FILE* fp = fopen(path, "rb");
            if (fp == nullptr) return false;
            fseek(fp, 0, SEEK_END);
            long bytes = ftell(fp);
            fseek(fp, 0, SEEK_SET);
            w.resize(static_cast<size_t>(bytes) / 4);
            size_t got = fread(w.data(), 4, w.size(), fp);
            fclose(fp);
            return w.size() >= 5 && w[0] == 0x07230203u &&
                   got == w.size();
        };
        if (!loadSpv(recVs, vsWords) || !loadSpv(recPs, psWords)) {
            FL_LOG("[g5-canary] real-pair files unreadable");
            rt.vkDestroyDevice(device, nullptr);
            rt.vkDestroyInstance(instance, nullptr);
            return 1;
        }
        FL_LOG("[g5-canary] real pair vs=%u w ps=%u w", vsWords.size(),
               psWords.size());
        // G12-190: FL_G12_CANARY_EXEC=1 runs the EXECUTION cycle
        // (the live binding shape with dummy resources) instead of
        // the movie-pair compile check. A false verdict = the
        // shader/descriptor shape kills the device; contained here.
        {
            char exec[8] = {0};
            if (GetEnvironmentVariableA("FL_G12_CANARY_EXEC", exec,
                                        sizeof exec) != 0 &&
                exec[0] == '1') {
                // G12-195 thread A/B (FL_G12_CANARY_THREAD=1): the
                // live renderer does ALL of its Vulkan work on a
                // worker thread; run the whole cycle there.
                char th[8] = {0};
                const bool onThread =
                    GetEnvironmentVariableA("FL_G12_CANARY_THREAD", th,
                                            sizeof th) != 0 &&
                    th[0] == '1';
                if (!onThread) {
                    const bool execOk = G12Menu11ExecCycle(
                        rt, device, devs[0], vsWords, psWords);
                    FL_LOG("[g12-canary] exec verdict=%d",
                           execOk ? 1 : 0);
                    rt.vkDestroyDevice(device, nullptr);
                    rt.vkDestroyInstance(instance, nullptr);
                    return execOk ? 0 : 2;
                }
                bool execOk = false;
                std::thread worker([&] {
                    execOk = G12Menu11ExecCycle(rt, device, devs[0],
                                                vsWords, psWords);
                });
                worker.join();
                FL_LOG("[g12-canary] exec verdict=%d (thread)",
                       execOk ? 1 : 0);
                rt.vkDestroyDevice(device, nullptr);
                rt.vkDestroyInstance(instance, nullptr);
                return execOk ? 0 : 2;
            }
        }
    }
    const uint32_t vn =
        useRealPair ? 0u : DecodeInto(kCanaryVs, 7, isa);
    fl::shaders::VsSpirvIntr vsIface{};
    vsIface.texBufBinding = 2;
    const bool vsOk =
        useRealPair ||
        fl::shaders::TranslateVsToSpirv(isa, vn, vsIface, &vsWords);
    const uint32_t pn =
        useRealPair ? 0u : DecodeInto(kCanaryPs, 5, isa);
    fl::shaders::GcnSpirvIntr psIface{};
    const bool psOk =
        useRealPair ||
        fl::shaders::TranslatePsToSpirv(isa, pn, psIface, &psWords);
    if (!vsOk || !psOk) {
        FL_LOG("[g5-canary] translate failed");
        rt.vkDestroyDevice(device, nullptr);
        rt.vkDestroyInstance(instance, nullptr);
        return 1;
    }
    VkShaderModule mods[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    bool built = true;
    VkShaderModuleCreateInfo mi{
        VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    for (int k = 0; k < 2 && built; ++k) {
        const auto& words = k == 0 ? vsWords : psWords;
        mi.pCode = words.data();
        mi.codeSize = words.size() * 4;
        if (rt.vkCreateShaderModule(device, &mi, nullptr, &mods[k]) !=
            VK_SUCCESS) {
            built = false;
        }
    }
    if (!built) {
        FL_LOG("[g5-canary] module failed");
        rt.vkDestroyDevice(device, nullptr);
        rt.vkDestroyInstance(instance, nullptr);
        return 1;
    }
    VkDescriptorSetLayoutBinding binds[4] = {};
    binds[0] = {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    binds[1] = {1, VK_DESCRIPTOR_TYPE_SAMPLER, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    binds[2] = {2, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1,
                VK_SHADER_STAGE_VERTEX_BIT, nullptr};
    binds[3] = {kScalarBufferBinding, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,
                1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo dli{
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dli.bindingCount = 4;
    dli.pBindings = binds;
    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    VkPushConstantRange pc{};
    pc.stageFlags = VK_SHADER_STAGE_VERTEX_BIT |
                    VK_SHADER_STAGE_FRAGMENT_BIT;
    pc.offset = 0;
    pc.size = 64;
    VkPipelineLayoutCreateInfo pli{
        VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pli.setLayoutCount = 1;
    pli.pSetLayouts = &dsl;
    pli.pushConstantRangeCount = 1;
    pli.pPushConstantRanges = &pc;
    VkPipelineLayout playout = VK_NULL_HANDLE;
    if (rt.vkCreateDescriptorSetLayout(device, &dli, nullptr, &dsl) ==
            VK_SUCCESS &&
        rt.vkCreatePipelineLayout(device, &pli, nullptr, &playout) ==
            VK_SUCCESS) {
        VkAttachmentDescription att{};
        att.format = VK_FORMAT_B8G8R8A8_UNORM;
        att.samples = VK_SAMPLE_COUNT_1_BIT;
        att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        att.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        VkAttachmentReference ref{0,
                                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &ref;
        VkRenderPassCreateInfo rpi{
            VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        rpi.attachmentCount = 1;
        rpi.pAttachments = &att;
        rpi.subpassCount = 1;
        rpi.pSubpasses = &sub;
        VkRenderPass pass = VK_NULL_HANDLE;
        if (rt.vkCreateRenderPass(device, &rpi, nullptr, &pass) ==
            VK_SUCCESS) {
            VkPipelineShaderStageCreateInfo stages[2] = {};
            stages[0].sType =
                VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
            stages[0].module = mods[0];
            stages[0].pName = "main";
            stages[1].sType =
                VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
            stages[1].module = mods[1];
            stages[1].pName = "main";
            VkPipelineVertexInputStateCreateInfo vi{
                VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
            VkPipelineInputAssemblyStateCreateInfo ia{
                VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
            ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
            VkPipelineViewportStateCreateInfo vp{
                VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
            vp.viewportCount = 1;
            vp.scissorCount = 1;
            VkPipelineRasterizationStateCreateInfo rs{
                VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
            rs.polygonMode = VK_POLYGON_MODE_FILL;
            rs.lineWidth = 1.0f;
            VkPipelineMultisampleStateCreateInfo ms{
                VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
            ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
            VkPipelineColorBlendAttachmentState ca{};
            ca.colorWriteMask = 0xFu;
            VkPipelineColorBlendStateCreateInfo cb{
                VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
            cb.attachmentCount = 1;
            cb.pAttachments = &ca;
            VkDynamicState dyns[2] = {VK_DYNAMIC_STATE_VIEWPORT,
                                      VK_DYNAMIC_STATE_SCISSOR};
            VkPipelineDynamicStateCreateInfo dyn{
                VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
            dyn.dynamicStateCount = 2;
            dyn.pDynamicStates = dyns;
            VkGraphicsPipelineCreateInfo pi{
                VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
            pi.stageCount = 2;
            pi.pStages = stages;
            pi.pVertexInputState = &vi;
            pi.pInputAssemblyState = &ia;
            pi.pViewportState = &vp;
            pi.pRasterizationState = &rs;
            pi.pMultisampleState = &ms;
            pi.pColorBlendState = &cb;
            pi.pDynamicState = &dyn;
            pi.layout = playout;
            pi.renderPass = pass;
            FL_LOG("[g5-canary] creating...");
            const VkResult rc = rt.vkCreateGraphicsPipelines(
                device, VK_NULL_HANDLE, 1, &pi, nullptr,
                &canary_pipe_scratch);
            if (rc == VK_SUCCESS && canary_pipe_scratch != VK_NULL_HANDLE) {
                // E111 (--g5rec): FL_G5_REC=1 -> the record cycle on
                // the just-built pipeline, then the child reports.
                char rec[8] = {0};
                if (GetEnvironmentVariableA("FL_G5_REC", rec, sizeof rec) !=
                        0 &&
                    rec[0] == '1') {
                    const bool recOk =
                        G5RecordCycle(rt, device, devs[0],
                                      canary_pipe_scratch, playout,
                                      pass);
                    FL_LOG("[g5-rec] cycle rc=%d", recOk ? 1 : 0);
                }
                rt.vkDestroyPipeline(device, canary_pipe_scratch, nullptr);
            }
            canary_pipe_scratch = VK_NULL_HANDLE;
            FL_LOG("[g5-canary] rc=%d", static_cast<int>(rc));
            rt.vkDestroyRenderPass(device, pass, nullptr);
            if (rc == VK_SUCCESS) {
                rt.vkDestroyShaderModule(device, mods[0], nullptr);
                rt.vkDestroyShaderModule(device, mods[1], nullptr);
                rt.vkDestroyPipelineLayout(device, playout, nullptr);
                rt.vkDestroyDescriptorSetLayout(device, dsl, nullptr);
                rt.vkDestroyDevice(device, nullptr);
                rt.vkDestroyInstance(instance, nullptr);
                return 0;
            }
        }
    }
    FL_LOG("[g5-canary] chain failed");
    if (mods[0] != VK_NULL_HANDLE) {
        rt.vkDestroyShaderModule(device, mods[0], nullptr);
    }
    if (mods[1] != VK_NULL_HANDLE) {
        rt.vkDestroyShaderModule(device, mods[1], nullptr);
    }
    if (playout != VK_NULL_HANDLE) {
        rt.vkDestroyPipelineLayout(device, playout, nullptr);
    }
    if (dsl != VK_NULL_HANDLE) {
        rt.vkDestroyDescriptorSetLayout(device, dsl, nullptr);
    }
    rt.vkDestroyDevice(device, nullptr);
    rt.vkDestroyInstance(instance, nullptr);
    return 1;
}

bool VulkanDrawRenderer::PipelineCanaryOk() {
    if (canaryChecked_) return canaryOk_;
    canaryChecked_ = true;
    canaryOk_ = false;
    // E108 A/B probe (revert with investigation 8): FL_NO_CANARY=1
    // skips the child spawn entirely so the live process's first
    // in-process compile is the process's FIRST-EVER driver compile
    // of the pair (no cross-process shader-cache event before it).
    {
        char dis[8] = {0};
        if (GetEnvironmentVariableA("FL_NO_CANARY", dis, sizeof dis) != 0 &&
            dis[0] == '1') {
            FL_LOG("[g5-draw] canary bypassed (FL_NO_CANARY=1)");
            canaryOk_ = true;
            return true;
        }
    }
    // The child = this same binary with --g5canary. The injected-hook
    // environment differs per process the same way for both, so the
    // child's verdict = the live process's fate.
    char exePath[MAX_PATH] = {};
    if (GetModuleFileNameA(nullptr, exePath, MAX_PATH) == 0) {
        FL_LOG("[g5-draw] canary spawn failed (no exe path)");
        dormant_ = true;
        return false;
    }
    std::string cmd = std::string("\"") + exePath + "\" --g5canary";
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    // The child never inherits the guest context; a plain env is fine.
    char envBuf[512];
    const char* extra =
        "DISABLE_VULKAN_OBS_CAPTURE=1\0"
        "DISABLE_VK_LAYER_VALVE_steam_fossilize_1=1\0"
        "DISABLE_VK_LAYER_VALVE_steam_overlay_1=1\0";
    memcpy(envBuf, extra, strlen(extra) + 1);
    memcpy(envBuf + strlen(extra) + 1, extra, 1);  // the env double-NUL
    envBuf[strlen(extra) + 2] = '\0';
    BOOL spawned = CreateProcessA(nullptr, cmd.data(), nullptr, nullptr,
                                  FALSE, 0, nullptr, nullptr, &si, &pi);
    if (!spawned) {
        FL_LOG("[g5-draw] canary spawn failed rc=%lu", GetLastError());
        dormant_ = true;
        return false;
    }
    WaitForSingleObject(pi.hProcess, 45000);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    canaryOk_ = (code == 0);
    FL_LOG("[g5-draw] pipeline canary exit=%lu ok=%d", code,
           canaryOk_ ? 1 : 0);
    dormant_ = !canaryOk_;
    return canaryOk_;
}

}  // namespace fl::gpu
