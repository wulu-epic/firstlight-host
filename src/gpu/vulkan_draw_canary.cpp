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

}  // namespace

// The canary child's main (flboot --g5canary). Returns 0 only when
// the whole chain - through vkCreateGraphicsPipelines - succeeded.
int VulkanDrawRenderer::CanaryMain() {
    VulkanRt rt;
    if (!rt.Load()) {
        FL_LOG("[g5-canary] runtime absent");
        return 1;
    }
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_1;
    const char* iexts[] = {"VK_KHR_surface", "VK_KHR_win32_surface"};
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = 2;
    ici.ppEnabledExtensionNames = iexts;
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
    // Translate the synthetic pair.
    fl::shaders::GcnInst isa[32];
    std::vector<uint32_t> vsWords, psWords;
    const uint32_t vn = DecodeInto(kCanaryVs, 7, isa);
    fl::shaders::VsSpirvIntr vsIface{};
    vsIface.texBufBinding = 2;
    const bool vsOk =
        fl::shaders::TranslateVsToSpirv(isa, vn, vsIface, &vsWords);
    const uint32_t pn = DecodeInto(kCanaryPs, 5, isa);
    fl::shaders::GcnSpirvIntr psIface{};
    const bool psOk =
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
    VkDescriptorSetLayoutBinding binds[3] = {};
    binds[0] = {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    binds[1] = {1, VK_DESCRIPTOR_TYPE_SAMPLER, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    binds[2] = {2, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1,
                VK_SHADER_STAGE_VERTEX_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo dli{
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dli.bindingCount = 3;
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
