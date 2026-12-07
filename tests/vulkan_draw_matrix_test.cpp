// G5 slice 4 diagnosis: the pipeline-creation matrix. The G4 law: a
// module that vkCreateShaderModule accepts can still kill the driver's
// pipeline compiler - the matrix (a tiny-fixture pair x the real
// movie pair, per stage) isolates the killer. The canaries = the real
// translators on trivial fixtures (no hand-built SPIR-V). Synthetic
// fixtures only; the test skips without the runtime.
#include "gpu/vulkan_loader.h"
#include "shaders/gcn_inst.h"
#include "shaders/gcn_spirv.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "test_harness.h"

namespace {

using fl::shaders::GcnInst;
using fl::shaders::GcnSpirvIntr;
using fl::shaders::VsSpirvIntr;

// The tiny fixtures (the simplest modules each translator accepts).
// VS: one MTBUF fetch + the EXP position export; PS: the interp +
// sample + EXP MRT0 movie shape reduced to its head.
const uint32_t kTinyVs[] = {
    0xBEEB03FFu, 0x0000000Bu,  // s_mov_b32 vcc_hi, 11
    0xEBF32000u, 0x80000100u,  // tbuffer_load_format_xyzw v[0:3]
    0x7E000280u,               // v_mov_b32 v1, v0
    0xF800020Fu, 0x00000605u,  // exp pos0 (x/y/z/w from v0..v3)
    0xBF810000u,               // s_endpgm
};
const uint32_t kTinyPs[] = {
    0xC8080000u, 0xC8090001u,  // interp_p1/p2 v8.x attr0
    0xF8001C0Fu, 0x00000100u,  // exp mrt0
    0xBF810000u,               // s_endpgm
};

uint32_t DecodeInto(const uint32_t* code, uint32_t dwords, GcnInst* isa) {
    // The literal-aware walk to s_endpgm (the g4 decode loop).
    uint32_t n = 0;
    for (uint32_t d = 0; d < dwords && n < 32;) {
        const GcnInst inst = fl::shaders::DecodeInstruction(code + d,
                                                            dwords - d);
        if (inst.encoding == fl::shaders::InstEncoding::SOPP &&
            inst.opcode == 1) {
            break;
        }
        isa[n++] = inst;
        d += inst.lengthDwords;
    }
    return n;
}

void RunMatrix(const char* sel) {
    const char* slash = std::strchr(sel, '/');
    const std::string scaffoldName =
        slash ? std::string(sel, slash) : std::string(sel);
    const std::string variantName = slash ? std::string(slash + 1) : "";

    fl::gpu::VulkanRt rt;
    if (!rt.Load()) {
        std::printf("vulkan runtime absent - skipping the matrix\n");
        return;
    }
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_1;
    const char* iexts[] = {"VK_KHR_surface", "VK_KHR_win32_surface",
                           "VK_EXT_debug_utils"};
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = 3;
    ici.ppEnabledExtensionNames = iexts;
    VkInstance instance = VK_NULL_HANDLE;
    if (rt.vkCreateInstance(&ici, nullptr, &instance) != VK_SUCCESS ||
        !rt.InitInstanceLevel(instance)) {
        std::printf("matrix: instance unavailable\\n");
        return;
    }
    // The driver's own mouth: a debug messenger prints its messages
    // (and any pipeline-compile diagnostics) before we see the result.
    const PFN_vkGetInstanceProcAddr getProc = rt.instanceProcAddr;
    if (getProc) {
        auto cb = +[](VkDebugUtilsMessageSeverityFlagBitsEXT,
                      VkDebugUtilsMessageTypeFlagsEXT,
                      const VkDebugUtilsMessengerCallbackDataEXT* d,
                      void*) -> VkBool32 {
            if (d && d->pMessage) {
                std::printf("[vk-msg] %s\\n", d->pMessage);
                std::fflush(stdout);
            }
            return VK_FALSE;
        };
        VkDebugUtilsMessengerCreateInfoEXT mi{
            VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        mi.messageSeverity = 0xfu;
        mi.messageType = 0x7u;
        mi.pfnUserCallback =
            reinterpret_cast<PFN_vkDebugUtilsMessengerCallbackEXT>(cb);
        VkDebugUtilsMessengerEXT msg = VK_NULL_HANDLE;
        const auto create =
            reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
                getProc(instance, "vkCreateDebugUtilsMessengerEXT"));
        if (create) {
            create(instance, &mi, nullptr, &msg);
            std::printf("matrix: debug messenger attached\\n");
        } else {
            std::printf("matrix: debug messenger unavailable\\n");
        }
    }
    uint32_t nd = 0;
    static VkPhysicalDevice devs[8];
    rt.vkEnumeratePhysicalDevices(instance, &nd, nullptr);
    nd = nd < 8 ? nd : 8;
    rt.vkEnumeratePhysicalDevices(instance, &nd, devs);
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
        std::printf("matrix: device unavailable\n");
        return;
    }

    // The four modules: tiny + real, per stage.
    GcnInst isa[32];
    std::vector<uint32_t> tinyVs, tinyPs, realVs, realPs;
    const uint32_t tn = DecodeInto(kTinyVs, 7, isa);
    if (!fl::shaders::TranslateVsToSpirv(isa, tn, VsSpirvIntr{}, &tinyVs)) {
        std::printf("matrix: tiny vs translate failed\n");
        return;
    }
    const uint32_t pn = DecodeInto(kTinyPs, 5, isa);
    if (!fl::shaders::TranslatePsToSpirv(isa, pn, GcnSpirvIntr{},
                                         &tinyPs)) {
        std::printf("matrix: tiny ps translate failed\n");
        return;
    }
    static const uint32_t kMovieVs[] = {
        0xBEEB03FFu, 0x0000000Bu, 0xBEFC03FFu, 0xEAC4ED47u,
        0xBF960000u, 0xEBF32000u, 0x80000100u, 0xD2BA0000u,
        0x04010084u, 0xEBF12000u, 0x80000500u, 0x7E000280u,
        0xBF8C0F71u, 0xF80008CFu, 0x04030201u, 0xBF8C0F70u,
        0xF800020Fu, 0x00000605u, 0xBF810000u,
    };
    static const uint32_t kMoviePs[] = {
        0xC8080000u, 0xC8090001u, 0xC80C0100u, 0xC80D0101u,
        0xF0800701u, 0x00000100u,
        0xD34E0100u, 0x00000100u,
        0x7E004B00u,
        0x42000103u, 0x3ED55555u,
        0xF8001C0Fu, 0x00000100u,
        0xBF810000u,
    };
    const uint32_t vn = DecodeInto(kMovieVs, 19, isa);
    if (!fl::shaders::TranslateVsToSpirv(isa, vn, VsSpirvIntr{}, &realVs)) {
        std::printf("matrix: real vs translate failed\n");
        return;
    }
    const uint32_t rn = DecodeInto(kMoviePs, 14, isa);
    if (!fl::shaders::TranslatePsToSpirv(isa, rn, GcnSpirvIntr{},
                                         &realPs)) {
        std::printf("matrix: real ps translate failed\n");
        return;
    }
    std::vector<uint32_t> nullVs, nullPs;
    if (!fl::shaders::TranslateVsToSpirv(isa, 0, VsSpirvIntr{}, &nullVs) ||
        !fl::shaders::TranslatePsToSpirv(isa, 0, GcnSpirvIntr{}, &nullPs)) {
        std::printf("matrix: null translate failed\\n");
        return;
    }
    // Word-level surgery: rebuild a module without a class of
    // instructions (the driver-crash bisect - the signal = crash vs
    // a clean pipeline error).
    auto filter = [](const std::vector<uint32_t>& in,
                     const uint32_t* dropOps, uint32_t nDrop,
                     std::vector<uint32_t>* out) {
        out->clear();
        for (uint32_t i = 0; i < 5; ++i) out->push_back(in[i]);
        size_t j = 5;
        while (j < in.size()) {
            const uint32_t wc = in[j] >> 16;
            const uint32_t op = in[j] & 0xFFFF;
            if (wc == 0) break;
            bool drop = false;
            for (uint32_t k = 0; k < nDrop; ++k) drop |= op == dropOps[k];
            if (!drop) {
                for (uint32_t k = 0; k < wc; ++k) out->push_back(in[j + k]);
            }
            j += wc;
        }
    };
    std::vector<uint32_t> psNoName, psNoDeco, psNoSamp;
    {
        const uint32_t d1[3] = {10, 11, 12};
        filter(realPs, d1, 3, &psNoName);
        const uint32_t d2[2] = {71, 72};
        filter(realPs, d2, 2, &psNoDeco);
        const uint32_t d3[3] = {27, 26, 21};
        filter(realPs, d3, 3, &psNoSamp);  // sampled image, sampler, array
    }
    // Dump the modules for offline word inspection.
    if (const char* dumpDir = std::getenv("FL_G5_DUMP")) {
        FILE* f = nullptr;
        char path[512];
        std::snprintf(path, sizeof(path), "%s/null_vs.spv", dumpDir);
        f = std::fopen(path, "wb");
        std::fwrite(nullVs.data(), 4, nullVs.size(), f);
        std::fclose(f);
        std::snprintf(path, sizeof(path), "%s/null_ps.spv", dumpDir);
        f = std::fopen(path, "wb");
        std::fwrite(nullPs.data(), 4, nullPs.size(), f);
        std::fclose(f);
        std::snprintf(path, sizeof(path), "%s/tiny_vs.spv", dumpDir);
        f = std::fopen(path, "wb");
        std::fwrite(tinyVs.data(), 4, tinyVs.size(), f);
        std::fclose(f);
        std::snprintf(path, sizeof(path), "%s/tiny_ps.spv", dumpDir);
        f = std::fopen(path, "wb");
        std::fwrite(tinyPs.data(), 4, tinyPs.size(), f);
        std::fclose(f);
        std::snprintf(path, sizeof(path), "%s/real_vs.spv", dumpDir);
        f = std::fopen(path, "wb");
        std::fwrite(realVs.data(), 4, realVs.size(), f);
        std::fclose(f);
        std::snprintf(path, sizeof(path), "%s/real_ps.spv", dumpDir);
        f = std::fopen(path, "wb");
        std::fwrite(realPs.data(), 4, realPs.size(), f);
        std::fclose(f);
        std::printf("matrix: dumped the six modules\\n");
    }
    // The Khronos-compiled reference pair (glslang.exe output) - the
    // control group that separates our translator from the pipeline
    // state itself.
    std::vector<uint32_t> refVs, refPs;
    bool haveRef = false;
    if (const char* dumpDir = std::getenv("FL_G5_DUMP")) {
        auto load = [&](const char* leaf, std::vector<uint32_t>* out) {
            char path[512];
            std::snprintf(path, sizeof(path), "%s/%s", dumpDir, leaf);
            FILE* f = std::fopen(path, "rb");
            if (!f) return false;
            uint32_t hdr[5];
            if (std::fread(hdr, 4, 5, f) != 5 || hdr[0] != 0x07230203u) {
                std::fclose(f);
                return false;
            }
            std::fseek(f, 0, SEEK_END);
            const size_t words = std::ftell(f) / 4;
            std::fseek(f, 20, SEEK_SET);
            out->resize(words);
            const size_t got = std::fread(out->data(), 4, words - 5, f);
            std::fclose(f);
            return got == words - 5;
        };
        haveRef = load("ref_vs.spv", &refVs) && load("ref_ps.spv", &refPs);
        std::printf("matrix: reference pair loaded=%d\\n", haveRef ? 1 : 0);
    }
    struct Variant {
        const char* name;
        const std::vector<uint32_t>* vs;
        const std::vector<uint32_t>* ps;
    };
    const Variant variants[13] = {
        {"ref+ref", &refVs, &refPs},
        {"myvs+refps", &realVs, &refPs},
        {"refvs+myps", &refVs, &realPs},
        {"null+null", &nullVs, &nullPs},
        {"myps-noname", &refVs, &psNoName},
        {"myps-nodeco", &refVs, &psNoDeco},
        {"myps-nosamp", &refVs, &psNoSamp},
        {"tiny+tiny", &tinyVs, &tinyPs},
        {"real+tiny", &realVs, &tinyPs},
        {"tiny+real", &tinyVs, &realPs},
        {"real+real", &realVs, &realPs},
        {"null+null-2nd", &nullVs, &nullPs},
        {"refvs+nullps", &refVs, &nullPs},
    };
    // The shared scaffolding (the renderer's shapes).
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
    if (rt.vkCreateDescriptorSetLayout(device, &dli, nullptr, &dsl) !=
        VK_SUCCESS) {
        std::printf("matrix: dsl failed\n");
        return;
    }
    VkPushConstantRange pc{};
    pc.stageFlags = VK_SHADER_STAGE_VERTEX_BIT |
                    VK_SHADER_STAGE_FRAGMENT_BIT;
    pc.offset = 0;
    pc.size = 64;
    struct Scaffold {
        const char* name;
        int sets;
        int pcs;
    };
    // Scaffold variants: s0 = full, s1 = no descriptor set, s2 = no
    // push constants, s3 = an empty pipeline layout.
    const Scaffold scaffolds[6] = {{"s0-full", 1, 1},
                                   {"s1-nodsl", 0, 1},
                                   {"s2-nopc", 1, 0},
                                   {"s3-empty", 0, 0},
                                   {"s4-nodyn", 1, 1},
                                   {"s5-noatt", 1, 1}};
    VkAttachmentDescription att{};
    att.format = VK_FORMAT_B8G8R8A8_UNORM;
    att.samples = VK_SAMPLE_COUNT_1_BIT;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    att.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &ref;
    VkRenderPassCreateInfo rpi{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rpi.attachmentCount = 1;
    rpi.pAttachments = &att;
    rpi.subpassCount = 1;
    rpi.pSubpasses = &sub;
    VkRenderPass pass = VK_NULL_HANDLE;
    if (rt.vkCreateRenderPass(device, &rpi, nullptr, &pass) != VK_SUCCESS) {
        std::printf("matrix: render pass failed\n");
        return;
    }
    VkViewport staticVp{0.0f, 0.0f, 1920.0f, 1080.0f, 0.0f, 1.0f};
    VkRect2D staticSc{{0, 0}, {1920, 1080}};
    VkPipelineViewportStateCreateInfo vpStatic{
        VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vpStatic.viewportCount = 1;
    vpStatic.pViewports = &staticVp;
    vpStatic.scissorCount = 1;
    vpStatic.pScissors = &staticSc;
    // A single subpass with NO color attachments: strips the render
    // pass axis out of the -13 bisect.
    VkSubpassDescription subNoAtt{};
    subNoAtt.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    VkRenderPassCreateInfo rpiNoAtt{
        VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rpiNoAtt.subpassCount = 1;
    rpiNoAtt.pSubpasses = &subNoAtt;
    VkRenderPass passNoAtt = VK_NULL_HANDLE;
    rt.vkCreateRenderPass(device, &rpiNoAtt, nullptr, &passNoAtt);
    for (const Scaffold& sc : scaffolds) {
      if (!scaffoldName.empty() && scaffoldName != sc.name) continue;
      for (const Variant& v : variants) {
        if (!variantName.empty() && variantName != v.name) continue;
        // The pipeline layout for this scaffold.
        VkPipelineLayoutCreateInfo pli{
            VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        if (sc.sets) {
            pli.setLayoutCount = 1;
            pli.pSetLayouts = &dsl;
        }
        if (sc.pcs) {
            pli.pushConstantRangeCount = 1;
            pli.pPushConstantRanges = &pc;
        }
        VkPipelineLayout playout = VK_NULL_HANDLE;
        if (rt.vkCreatePipelineLayout(device, &pli, nullptr, &playout) !=
            VK_SUCCESS) {
            std::printf("matrix: playout failed\n");
            return;
        }
        VkShaderModule mods[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
        VkShaderModuleCreateInfo mi{
            VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        bool built = true;
        for (int k = 0; k < 2; ++k) {
            const auto& words = k == 0 ? *v.vs : *v.ps;
            mi.pCode = words.data();
            mi.codeSize = words.size() * 4;
            if (rt.vkCreateShaderModule(device, &mi, nullptr, &mods[k]) !=
                VK_SUCCESS) {
                built = false;
            }
        }
        if (!built) {
            std::printf("matrix[%s/%s]: module failed\n", sc.name,
                        v.name);
            continue;
        }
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
        if (std::strcmp(sc.name, "s4-nodyn") == 0) {
            // Static viewport/scissor: no dynamic-state struct.
            pi.pViewportState = &vpStatic;
        } else {
            pi.pViewportState = &vp;
            pi.pDynamicState = &dyn;
        }
        pi.pRasterizationState = &rs;
        pi.pMultisampleState = &ms;
        pi.pColorBlendState = &cb;
        pi.layout = playout;
        pi.renderPass = std::strcmp(sc.name, "s5-noatt") == 0
                            ? passNoAtt
                            : pass;
        std::printf("matrix[%s/%s]: creating...\n", sc.name, v.name);
        std::fflush(stdout);
        VkPipeline pipe = VK_NULL_HANDLE;
        const VkResult rc = rt.vkCreateGraphicsPipelines(
            device, VK_NULL_HANDLE, 1, &pi, nullptr, &pipe);
        std::printf("matrix[%s/%s]: rc=%d\n", sc.name, v.name,
                    static_cast<int>(rc));
        std::fflush(stdout);
        if (pipe != VK_NULL_HANDLE) {
            rt.vkDestroyPipeline(device, pipe, nullptr);
        }
        rt.vkDestroyShaderModule(device, mods[0], nullptr);
        rt.vkDestroyShaderModule(device, mods[1], nullptr);
        rt.vkDestroyPipelineLayout(device, playout, nullptr);
      }
    }
    rt.vkDestroyRenderPass(device, pass, nullptr);
    rt.vkDestroyDescriptorSetLayout(device, dsl, nullptr);
    rt.vkDestroyDevice(device, nullptr);
    rt.vkDestroyInstance(instance, nullptr);
}

}  // namespace

TEST(vulkan_draw_pipeline_creation_matrix) {
    // One combo per process: FL_G5_MATRIX=<scaffold>/<variant> (the
    // driver crash takes the process down, so the matrix is driven
    // from a loop that runs this binary once per combo).
    const char* sel = std::getenv("FL_G5_MATRIX");
    if (!sel) {
        std::printf("matrix: set FL_G5_MATRIX=<scaffold>/<variant>\\n");
        CHECK_TRUE(true);
        return;
    }
    RunMatrix(sel);
    CHECK_TRUE(true);
}
