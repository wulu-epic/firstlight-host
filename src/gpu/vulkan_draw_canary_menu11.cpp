// G12-190: the canary child's EXECUTION cycle for the flow-capable
// producer pair. ADR-023's containment gated pipeline CREATION; the
// G12-187/188 device loss fires at queue-execution time with the real
// #11 modules + the live binding shape. This child mirrors the live
// chain path as exactly as possible with dummy-or-real resources: the
// 12-binding descriptor layout (vulkan_draw_init.cpp), sampled images
// with the BGR/A-swizzled views, the clamp-to-edge point/linear
// sampler pair, five uniform texel buffers, the 64-byte push-constant
// range, and an R16G16B16A16_SFLOAT 480x270 target (the #11 MRT
// shape). A device loss here = the shader/descriptor shape is the
// killer and iterates in seconds; a green child with a live loss =
// a live-only process shape (investigation 8's class).
//
// FL_G12_CANARY_CONTENT=1 upgrades the dummies to the REAL #11 user
// data (the captured push words, the 256-byte descriptor block as
// binding 3's bytes, nonzero scalar records, and NaN-filled
// prior/history targets - #10's all-NaN output class). The descriptor
// dwords are configuration-class values (addresses and formats), not
// game assets.
#include "gpu/vulkan_draw.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../base/log.h"

namespace fl::gpu {
namespace {

constexpr uint32_t kTargetW = 480;
constexpr uint32_t kTargetH = 270;
constexpr VkDeviceSize kScalarBytes = 65536;
constexpr VkDeviceSize kVsTexelBytes = 4096;

uint32_t FindMemoryType(const VulkanRt& rt, VkPhysicalDevice pd,
                        VkMemoryPropertyFlags required) {
    VkPhysicalDeviceMemoryProperties mp{};
    rt.vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    for (uint32_t m = 0; m < mp.memoryTypeCount; ++m) {
        if ((mp.memoryTypes[m].propertyFlags & required) == required) {
            return m;
        }
    }
    return 0;
}

VkImage AllocImageLocal(const VulkanRt& rt, VkDevice device,
                        VkPhysicalDevice pd, uint32_t w, uint32_t h,
                        VkFormat format, uint32_t usage,
                        VkDeviceMemory* outMem) {
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = format;
    ici.extent = {w, h, 1};
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = usage;
    VkImage img = VK_NULL_HANDLE;
    if (rt.vkCreateImage(device, &ici, nullptr, &img) != VK_SUCCESS) {
        FL_LOG("[g12-canary] image create failed");
        return VK_NULL_HANDLE;
    }
    VkMemoryRequirements mrq{};
    rt.vkGetImageMemoryRequirements(device, img, &mrq);
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize = mrq.size;
    mai.memoryTypeIndex =
        FindMemoryType(rt, pd, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (rt.vkAllocateMemory(device, &mai, nullptr, outMem) != VK_SUCCESS) {
        FL_LOG("[g12-canary] image memory failed");
        rt.vkDestroyImage(device, img, nullptr);
        return VK_NULL_HANDLE;
    }
    rt.vkBindImageMemory(device, img, *outMem, 0);
    return img;
}

VkImageView MakeView(const VulkanRt& rt, VkDevice device, VkImage img,
                     VkFormat format) {
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = img;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = format;
    // The live path's captured selector swizzle {6,5,4,7} = B,G,R,A.
    vi.components = {VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_G,
                     VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_A};
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkImageView view = VK_NULL_HANDLE;
    if (rt.vkCreateImageView(device, &vi, nullptr, &view) != VK_SUCCESS) {
        FL_LOG("[g12-canary] view create failed");
        return VK_NULL_HANDLE;
    }
    return view;
}

// HOST_VISIBLE: the child fills the texel buffers from the host.
VkBuffer AllocBufferHost(const VulkanRt& rt, VkDevice device,
                         VkPhysicalDevice pd, VkDeviceSize bytes,
                         uint32_t usage, VkDeviceMemory* outMem,
                         void** outMap) {
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = bytes;
    bi.usage = usage;
    VkBuffer buf = VK_NULL_HANDLE;
    if (rt.vkCreateBuffer(device, &bi, nullptr, &buf) != VK_SUCCESS) {
        FL_LOG("[g12-canary] buffer create failed");
        return VK_NULL_HANDLE;
    }
    VkMemoryRequirements mrq{};
    rt.vkGetBufferMemoryRequirements(device, buf, &mrq);
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize = mrq.size;
    mai.memoryTypeIndex =
        FindMemoryType(rt, pd, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                   VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    if (rt.vkAllocateMemory(device, &mai, nullptr, outMem) != VK_SUCCESS) {
        FL_LOG("[g12-canary] buffer memory failed");
        rt.vkDestroyBuffer(device, buf, nullptr);
        return VK_NULL_HANDLE;
    }
    rt.vkBindBufferMemory(device, buf, *outMem, 0);
    if (rt.vkMapMemory(device, *outMem, 0, bytes, 0, outMap) != VK_SUCCESS) {
        FL_LOG("[g12-canary] buffer map failed");
        *outMap = nullptr;
    }
    return buf;
}

VkBufferView MakeTexelView(const VulkanRt& rt, VkDevice device,
                           VkBuffer buf, VkDeviceSize bytes,
                           VkFormat format) {
    VkBufferViewCreateInfo vi{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
    vi.buffer = buf;
    vi.format = format;
    vi.range = bytes;
    VkBufferView view = VK_NULL_HANDLE;
    if (rt.vkCreateBufferView(device, &vi, nullptr, &view) != VK_SUCCESS) {
        FL_LOG("[g12-canary] buffer view failed");
        return VK_NULL_HANDLE;
    }
    return view;
}

VkSampler MakeSampler(const VulkanRt& rt, VkDevice device, bool linear) {
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    si.minFilter = si.magFilter;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW =
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.maxLod = 15.99609375f;
    si.maxAnisotropy = 1.0f;
    VkSampler s = VK_NULL_HANDLE;
    if (rt.vkCreateSampler(device, &si, nullptr, &s) != VK_SUCCESS) {
        FL_LOG("[g12-canary] sampler failed");
        return VK_NULL_HANDLE;
    }
    return s;
}

}  // namespace

// Returns true when 8 recorded frames of the real modules against the
// live binding shape all submitted AND waited clean. Any failure
// (including VK_ERROR_DEVICE_LOST at the wait) returns false.
bool G12Menu11ExecCycle(VulkanRt& rt, VkDevice device, VkPhysicalDevice pd,
                        const std::vector<uint32_t>& vsWords,
                        const std::vector<uint32_t>& psWords) {
    char contentFlag[8] = {0};
    const bool realContent =
        GetEnvironmentVariableA("FL_G12_CANARY_CONTENT", contentFlag,
                                sizeof contentFlag) != 0 &&
        contentFlag[0] == '1';
    // The live 12-binding layout (vulkan_draw_init.cpp): 0/6/7 the
    // PS sampled images, 1/9 the samplers, 2 the VS texel buffer,
    // 3/8/10/11 the scalar texel buffers, 4/5 declared-but-unused.
    VkDescriptorSetLayoutBinding binds[12] = {};
    binds[0] = {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    binds[1] = {1, VK_DESCRIPTOR_TYPE_SAMPLER, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    binds[2] = {2, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1,
                VK_SHADER_STAGE_VERTEX_BIT, nullptr};
    binds[3] = {3, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    binds[4] = {4, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    binds[5] = {5, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    binds[6] = {6, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    binds[7] = {7, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    binds[8] = {8, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    binds[9] = {9, VK_DESCRIPTOR_TYPE_SAMPLER, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    binds[10] = {10, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1,
                 VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    binds[11] = {11, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1,
                 VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo dli{
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dli.bindingCount = 12;
    dli.pBindings = binds;
    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    if (rt.vkCreateDescriptorSetLayout(device, &dli, nullptr, &dsl) !=
        VK_SUCCESS) {
        FL_LOG("[g12-canary] set layout failed");
        return false;
    }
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
    if (rt.vkCreatePipelineLayout(device, &pli, nullptr, &playout) !=
        VK_SUCCESS) {
        FL_LOG("[g12-canary] pipeline layout failed");
        rt.vkDestroyDescriptorSetLayout(device, dsl, nullptr);
        return false;
    }
    // The live render pass (EnsureRenderPass): CLEAR/STORE, final
    // layout TRANSFER_SRC, one color subpass.
    VkAttachmentDescription att{};
    att.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    att.samples = VK_SAMPLE_COUNT_1_BIT;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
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
        FL_LOG("[g12-canary] render pass failed");
        rt.vkDestroyPipelineLayout(device, playout, nullptr);
        rt.vkDestroyDescriptorSetLayout(device, dsl, nullptr);
        return false;
    }
    VkShaderModule mods[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkShaderModuleCreateInfo mi{
        VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    bool built = true;
    for (int k = 0; k < 2 && built; ++k) {
        const auto& words = k == 0 ? vsWords : psWords;
        mi.pCode = words.data();
        mi.codeSize = words.size() * 4;
        if (rt.vkCreateShaderModule(device, &mi, nullptr, &mods[k]) !=
            VK_SUCCESS) {
            built = false;
        }
    }
    VkPipeline pipe = VK_NULL_HANDLE;
    if (built) {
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
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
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
        FL_LOG("[g12-canary] creating...");
        const VkResult rc = rt.vkCreateGraphicsPipelines(
            device, VK_NULL_HANDLE, 1, &pi, nullptr, &pipe);
        FL_LOG("[g12-canary] create rc=%d", static_cast<int>(rc));
        built = rc == VK_SUCCESS && pipe != VK_NULL_HANDLE;
    }
    if (!built) {
        FL_LOG("[g12-canary] build failed");
        if (pipe != VK_NULL_HANDLE) {
            rt.vkDestroyPipeline(device, pipe, nullptr);
        }
        for (auto m : mods) {
            if (m != VK_NULL_HANDLE) {
                rt.vkDestroyShaderModule(device, m, nullptr);
            }
        }
        rt.vkDestroyRenderPass(device, pass, nullptr);
        rt.vkDestroyPipelineLayout(device, playout, nullptr);
        rt.vkDestroyDescriptorSetLayout(device, dsl, nullptr);
        return false;
    }
    // The resources: entry 1920x1080 RGBA16F-UNORM (the 12/0 entry
    // T# shape), prior + history 480x270 RGBA16F-SFLOAT (the 12/7
    // shapes), five texel buffers, two samplers.
    struct ImgRes {
        VkImage img = VK_NULL_HANDLE;
        VkDeviceMemory mem = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
    };
    ImgRes imgs[3] = {};
    imgs[0].format = VK_FORMAT_R16G16B16A16_UNORM;
    imgs[1].format = VK_FORMAT_R16G16B16A16_SFLOAT;
    imgs[2].format = VK_FORMAT_R16G16B16A16_SFLOAT;
    const uint32_t dims[3][2] = {{1920, 1080},
                                 {kTargetW, kTargetH},
                                 {kTargetW, kTargetH}};
    bool ok = true;
    for (int i = 0; i < 3 && ok; ++i) {
        imgs[i].img = AllocImageLocal(rt, device, pd, dims[i][0],
                                      dims[i][1], imgs[i].format,
                                      VK_IMAGE_USAGE_SAMPLED_BIT |
                                          VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                      &imgs[i].mem);
        if (imgs[i].img != VK_NULL_HANDLE) {
            imgs[i].view =
                MakeView(rt, device, imgs[i].img, imgs[i].format);
            ok = imgs[i].view != VK_NULL_HANDLE;
        } else {
            ok = false;
        }
    }
    // Texel buffers: [0]=binding 2 (VS), [1]=binding 3 (the
    // descriptor block's bytes), [2..4]=bindings 8/10/11 (the
    // scalar V# records' bytes). Host-visible so the child can fill
    // them from the host.
    VkBuffer texBufs[5] = {};
    VkDeviceMemory texMems[5] = {};
    VkBufferView texViews[5] = {};
    void* texMaps[5] = {};
    if (ok) {
        const VkDeviceSize sizes[5] = {kVsTexelBytes, 4096, kScalarBytes,
                                       kScalarBytes, kScalarBytes};
        for (int i = 0; i < 5 && ok; ++i) {
            texBufs[i] = AllocBufferHost(rt, device, pd, sizes[i],
                                         VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                                         &texMems[i], &texMaps[i]);
            if (texBufs[i] != VK_NULL_HANDLE && texMaps[i] != nullptr) {
                // Binding 2 (the VS texbuf) is RGBA float in the
                // live path (vulkan_draw_res.cpp vbufView_); the
                // scalar buffers are R32_UINT.
                texViews[i] = MakeTexelView(
                    rt, device, texBufs[i], sizes[i],
                    i == 0 ? VK_FORMAT_R32G32B32A32_SFLOAT
                           : VK_FORMAT_R32_UINT);
                ok = texViews[i] != VK_NULL_HANDLE;
            } else {
                ok = false;
            }
        }
    }
    VkSampler samplers[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    if (ok) {
        samplers[0] = MakeSampler(rt, device, false);
        samplers[1] = MakeSampler(rt, device, true);
        ok = samplers[0] != VK_NULL_HANDLE &&
             samplers[1] != VK_NULL_HANDLE;
    }
    VkImage targetImg = VK_NULL_HANDLE;
    VkDeviceMemory targetMem = VK_NULL_HANDLE;
    VkImageView targetView = VK_NULL_HANDLE;
    VkFramebuffer fb = VK_NULL_HANDLE;
    VkDescriptorPool dpool = VK_NULL_HANDLE;
    VkDescriptorSet dset = VK_NULL_HANDLE;
    VkCommandPool cmdPool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    if (ok) {
        targetImg = AllocImageLocal(rt, device, pd, kTargetW, kTargetH,
                                    VK_FORMAT_R16G16B16A16_SFLOAT,
                                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                    &targetMem);
        ok = targetImg != VK_NULL_HANDLE;
        if (ok) {
            // The attachment view carries NO swizzle (the live
            // path's chain-target framebuffer views do not either).
            VkImageViewCreateInfo vi{
                VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image = targetImg;
            vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
            vi.format = VK_FORMAT_R16G16B16A16_SFLOAT;
            vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            ok = rt.vkCreateImageView(device, &vi, nullptr,
                                      &targetView) == VK_SUCCESS;
        }
        if (ok) {
            VkFramebufferCreateInfo fbi{
                VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fbi.renderPass = pass;
            fbi.attachmentCount = 1;
            fbi.pAttachments = &targetView;
            fbi.width = kTargetW;
            fbi.height = kTargetH;
            fbi.layers = 1;
            ok = rt.vkCreateFramebuffer(device, &fbi, nullptr, &fb) ==
                 VK_SUCCESS;
        }
    }
    if (ok) {
        VkDescriptorPoolSize sizes[3] = {};
        sizes[0].type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        sizes[0].descriptorCount = 4;
        sizes[1].type = VK_DESCRIPTOR_TYPE_SAMPLER;
        sizes[1].descriptorCount = 2;
        sizes[2].type = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
        sizes[2].descriptorCount = 6;
        VkDescriptorPoolCreateInfo dpi{
            VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpi.poolSizeCount = 3;
        dpi.pPoolSizes = sizes;
        dpi.maxSets = 1;
        VkDescriptorSetAllocateInfo dai{
            VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        dai.descriptorSetCount = 1;
        dai.pSetLayouts = &dsl;
        ok = rt.vkCreateDescriptorPool(device, &dpi, nullptr, &dpool) ==
             VK_SUCCESS;
        dai.descriptorPool = dpool;
        ok = ok && rt.vkAllocateDescriptorSets(device, &dai, &dset) ==
                       VK_SUCCESS;
    }
    // Hoisted so the mix A/B (FL_G12_CANARY_MIX=1) can re-apply the
    // writes between draws in one command buffer - the live chain
    // rewrites the SHARED descriptor set between the per-pass draws.
    VkDescriptorImageInfo imageInfo[3] = {};
    VkDescriptorImageInfo samplerInfo[2] = {};
    VkWriteDescriptorSet writes[10]{};
    int wn = 0;
    if (ok) {
        // The live writes (EnsureMenu11Inputs): 0=entry, 6=prior,
        // 7=history, 1=point, 9=linear, 2/3/8/10/11 texel buffers.
        const uint32_t imageBindings[3] = {0, 6, 7};
        for (int i = 0; i < 3; ++i) {
            imageInfo[i].imageView = imgs[i].view;
            imageInfo[i].imageLayout =
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
        samplerInfo[0].sampler = samplers[0];
        samplerInfo[1].sampler = samplers[1];
        for (int i = 0; i < 3; ++i) {
            auto& w = writes[wn++];
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = dset;
            w.dstBinding = imageBindings[i];
            w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            w.descriptorCount = 1;
            w.pImageInfo = &imageInfo[i];
        }
        const uint32_t samplerBindings[2] = {1, 9};
        for (int i = 0; i < 2; ++i) {
            auto& w = writes[wn++];
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = dset;
            w.dstBinding = samplerBindings[i];
            w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
            w.descriptorCount = 1;
            w.pImageInfo = &samplerInfo[i];
        }
        const uint32_t texelBindings[5] = {2, 3, 8, 10, 11};
        for (int i = 0; i < 5; ++i) {
            auto& w = writes[wn++];
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = dset;
            w.dstBinding = texelBindings[i];
            w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
            w.descriptorCount = 1;
            w.pTexelBufferView = &texViews[i];
        }
        rt.vkUpdateDescriptorSets(device, wn, writes, 0, nullptr);
    }
    // The REAL #11 user data (config-class descriptor words from the
    // G12-187 loss run's captures).
    const uint32_t psud[16] = {
        0x017a1f00u, 0x00c00000u, 0x710dc77fu, 0x94e00f2eu,
        0x00efe000u, 0, 0, 0,
        0x00000892u, 0x00fff000u, 0x05000000u, 0,
        0xe9e082f0u, 0, 0x0000003au, 0x20077facu};
    const uint32_t block[64] = {
        0x017ec300u, 0x1cc00000u, 0x704341dfu, 0x94e00f2eu,
        0x003fe000u, 0, 0, 0,          // +00 the prior T#
        0x0187ec00u, 0x1cc00000u, 0x704341dfu, 0x94e00f2eu,
        0x003fe000u, 0, 0, 0,          // +20 the history T#
        0x00000892u, 0x00fff000u, 0x06500000u, 0,
        0xc8ed42a0u, 0x00100000u, 0x0000000fu, 0x20077facu,  // +40
        0xc8ed43d0u, 0x00100000u, 0x0000000bu, 0x20077facu,
        0xc8ed44b0u, 0x00100000u, 0x00000006u, 0x20077facu,  // +60
        0x017eaf00u, 0x1cc00000u, 0x704341dfu, 0x94e00f2eu,
        0x003fe000u, 0, 0, 0,          // +80
        0x00ebb000u, 0x10100000u, 0x710dc77fu, 0x94000924u,
        0x00ffe000u, 0, 0, 0,          // +a0
        0x017e9b00u, 0x1cc00000u, 0x704341dfu, 0x94e00f2eu,
        0x003fe000u, 0, 0, 0,          // +c0
        0x017d9c00u, 0x1cc00000u, 0x710dc77fu, 0x94e00f2eu,
        0x00efe000u, 0, 0, 0};         // +e0
    if (ok) {
        VkCommandPoolCreateInfo pci{
            VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        ok = rt.vkCreateCommandPool(device, &pci, nullptr, &cmdPool) ==
             VK_SUCCESS;
        if (ok) {
            VkCommandBufferAllocateInfo cbi{
                VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            cbi.commandPool = cmdPool;
            cbi.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            cbi.commandBufferCount = 1;
            ok = rt.vkAllocateCommandBuffers(device, &cbi, &cmd) ==
                 VK_SUCCESS;
        }
        if (ok) {
            VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            ok = rt.vkCreateFence(device, &fi, nullptr, &fence) ==
                 VK_SUCCESS;
        }
        if (ok) rt.vkGetDeviceQueue(device, 0, 0, &queue);
        ok = ok && queue != VK_NULL_HANDLE;
    }
    if (ok) {
        // The texel fills: with CONTENT=1 the real bytes; otherwise
        // deterministic nonzero patterns (never zeros - the shader's
        // SMRD loads would read them all the same either way).
        if (texMaps[0] != nullptr) {
            std::memset(texMaps[0], 0x11, kVsTexelBytes);
        }
        if (texMaps[1] != nullptr) {
            if (realContent) {
                std::memcpy(texMaps[1], block, sizeof(block));
            } else {
                std::memset(texMaps[1], 0x22, 4096);
            }
        }
        for (int i = 2; i < 5; ++i) {
            if (texMaps[i] != nullptr) {
                std::memset(texMaps[i], 0x30 + i, kScalarBytes);
            }
        }
        // The NaN fills (CONTENT=1): prior + history = #10's
        // all-NaN output class (7fff 7fff 7fff 8000 halfs).
        if (realContent) {
            rt.vkResetCommandBuffer(cmd, 0);
            VkCommandBufferBeginInfo bi{
                VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
            ok = rt.vkBeginCommandBuffer(cmd, &bi) == VK_SUCCESS;
            if (ok) {
                const float nan = std::nanf("1");
                for (int i = 1; i < 3; ++i) {
                    VkClearColorValue cv{};
                    cv.float32[0] = nan;
                    cv.float32[1] = nan;
                    cv.float32[2] = nan;
                    cv.float32[3] = -0.0f;
                    VkImageSubresourceRange rng{
                        VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                    rt.vkCmdClearColorImage(cmd, imgs[i].img,
                                            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                            &cv, 1, &rng);
                    Barrier(rt, cmd, imgs[i].img,
                            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            VK_ACCESS_TRANSFER_WRITE_BIT,
                            VK_ACCESS_SHADER_READ_BIT,
                            VK_PIPELINE_STAGE_TRANSFER_BIT,
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
                }
                rt.vkEndCommandBuffer(cmd);
                VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
                si.commandBufferCount = 1;
                si.pCommandBuffers = &cmd;
                rt.vkResetFences(device, 1, &fence);
                if (rt.vkQueueSubmit(queue, 1, &si, fence) == VK_SUCCESS) {
                    rt.vkWaitForFences(device, 1, &fence, VK_TRUE,
                                       10ull * 1000ull * 1000ull * 1000ull);
                }
            }
            FL_LOG("[g12-canary] content NaN fill done ok=%d",
                   ok ? 1 : 0);
        }
    }
    if (ok) {
        // G12-193 age A/B (FL_G12_CANARY_AGE=1): the live process
        // runs 30+ pipeline create/destroy cycles and 400+ frames of
        // GPU work before #11 executes. Churn the REAL #11 pipeline
        // itself (create/destroy x32, then 400 draws) - if the loss
        // is state-age-triggered, this reproduces it in the child.
        char ageFlag[8] = {0};
        const bool age =
            GetEnvironmentVariableA("FL_G12_CANARY_AGE", ageFlag,
                                    sizeof ageFlag) != 0 &&
            ageFlag[0] == '1';
        unsigned frames = 8;
        if (age) {
            VkPipelineShaderStageCreateInfo ast[2] = {};
            ast[0].sType =
                VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            ast[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
            ast[0].module = mods[0];
            ast[0].pName = "main";
            ast[1].sType =
                VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            ast[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
            ast[1].module = mods[1];
            ast[1].pName = "main";
            VkPipelineVertexInputStateCreateInfo avi{
                VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
            VkPipelineInputAssemblyStateCreateInfo aia{
                VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
            aia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            VkPipelineViewportStateCreateInfo avp{
                VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
            avp.viewportCount = 1;
            avp.scissorCount = 1;
            VkPipelineRasterizationStateCreateInfo ars{
                VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
            ars.lineWidth = 1.0f;
            VkPipelineMultisampleStateCreateInfo ams{
                VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
            ams.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
            VkPipelineColorBlendAttachmentState aca{};
            aca.colorWriteMask = 0xFu;
            VkPipelineColorBlendStateCreateInfo acb{
                VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
            acb.attachmentCount = 1;
            acb.pAttachments = &aca;
            VkDynamicState adyns[2] = {VK_DYNAMIC_STATE_VIEWPORT,
                                       VK_DYNAMIC_STATE_SCISSOR};
            VkPipelineDynamicStateCreateInfo adyn{
                VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
            adyn.dynamicStateCount = 2;
            adyn.pDynamicStates = adyns;
            VkGraphicsPipelineCreateInfo api{
                VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
            api.stageCount = 2;
            api.pStages = ast;
            api.pVertexInputState = &avi;
            api.pInputAssemblyState = &aia;
            api.pViewportState = &avp;
            api.pRasterizationState = &ars;
            api.pMultisampleState = &ams;
            api.pColorBlendState = &acb;
            api.pDynamicState = &adyn;
            api.layout = playout;
            api.renderPass = pass;
            for (int p = 0; p < 32; ++p) {
                VkPipeline ap = VK_NULL_HANDLE;
                if (rt.vkCreateGraphicsPipelines(
                        device, VK_NULL_HANDLE, 1, &api, nullptr,
                        &ap) == VK_SUCCESS &&
                    ap != VK_NULL_HANDLE) {
                    rt.vkDestroyPipeline(device, ap, nullptr);
                }
            }
            FL_LOG("[g12-canary] age churn done");
            frames = 400;
        }
        for (unsigned f = 0; f < frames && ok; ++f) {
            rt.vkResetFences(device, 1, &fence);
            rt.vkResetCommandBuffer(cmd, 0);
            VkCommandBufferBeginInfo bi{
                VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
            if (rt.vkBeginCommandBuffer(cmd, &bi) != VK_SUCCESS) {
                FL_LOG("[g12-canary] f%u begin failed", f);
                ok = false;
                break;
            }
            VkClearValue clr{};
            VkRenderPassBeginInfo rbi{
                VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
            rbi.renderPass = pass;
            rbi.framebuffer = fb;
            rbi.renderArea.extent = {kTargetW, kTargetH};
            rbi.clearValueCount = 1;
            rbi.pClearValues = &clr;
            rt.vkCmdBeginRenderPass(cmd, &rbi, VK_SUBPASS_CONTENTS_INLINE);
            rt.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                 pipe);
            VkViewport vp{0.f, 0.f, static_cast<float>(kTargetW),
                          static_cast<float>(kTargetH), 0.f, 1.f};
            VkRect2D sc{{0, 0}, {kTargetW, kTargetH}};
            rt.vkCmdSetViewport(cmd, 0, 1, &vp);
            rt.vkCmdSetScissor(cmd, 0, 1, &sc);
            float push[16] = {};
            if (realContent) {
                std::memcpy(push, psud, sizeof(psud));
            }
            rt.vkCmdPushConstants(cmd, playout,
                                  VK_SHADER_STAGE_VERTEX_BIT |
                                      VK_SHADER_STAGE_FRAGMENT_BIT,
                                  0, sizeof(push), push);
            rt.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                       playout, 0, 1, &dset, 0, nullptr);
            rt.vkCmdDraw(cmd, 3, 1, 0, 0);
            // G12-195 mix A/B: the live chain rewrites the shared
            // dset_ between the #9/#10/#11 draws of ONE command
            // buffer. Mirror: draw, rewrite, rebind, draw again.
            char mixFlag[8] = {0};
            static const bool mixDraws = [] {
                const char* v = std::getenv("FL_G12_CANARY_MIX");
                return v != nullptr && v[0] == '1';
            }();
            if (mixDraws) {
                rt.vkUpdateDescriptorSets(device, wn, writes, 0, nullptr);
                rt.vkCmdBindDescriptorSets(
                    cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, playout, 0, 1,
                    &dset, 0, nullptr);
                rt.vkCmdDraw(cmd, 3, 1, 0, 0);
            }
            rt.vkCmdEndRenderPass(cmd);
            if (rt.vkEndCommandBuffer(cmd) != VK_SUCCESS) {
                FL_LOG("[g12-canary] f%u end failed", f);
                ok = false;
                break;
            }
            VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            si.commandBufferCount = 1;
            si.pCommandBuffers = &cmd;
            const VkResult src = rt.vkQueueSubmit(queue, 1, &si, fence);
            FL_LOG("[g12-canary] f%u submit rc=%d", f,
                   static_cast<int>(src));
            if (src != VK_SUCCESS) {
                ok = false;
                break;
            }
            const VkResult wrc = rt.vkWaitForFences(
                device, 1, &fence, VK_TRUE, 10ull * 1000ull * 1000ull);
            FL_LOG("[g12-canary] f%u wait rc=%d", f,
                   static_cast<int>(wrc));
            if (wrc != VK_SUCCESS) {
                ok = false;
                break;
            }
        }
        FL_LOG("[g12-canary] cycle rc=%d content=%d", ok ? 1 : 0,
               realContent ? 1 : 0);
    }
    // Cleanup (best effort; a lost device tolerates destroys).
    if (fence != VK_NULL_HANDLE) rt.vkDestroyFence(device, fence, nullptr);
    if (cmdPool != VK_NULL_HANDLE) {
        rt.vkDestroyCommandPool(device, cmdPool, nullptr);
    }
    if (dpool != VK_NULL_HANDLE) {
        rt.vkDestroyDescriptorPool(device, dpool, nullptr);
    }
    if (fb != VK_NULL_HANDLE) rt.vkDestroyFramebuffer(device, fb, nullptr);
    if (targetView != VK_NULL_HANDLE) {
        rt.vkDestroyImageView(device, targetView, nullptr);
    }
    if (targetImg != VK_NULL_HANDLE) {
        rt.vkDestroyImage(device, targetImg, nullptr);
    }
    if (targetMem != VK_NULL_HANDLE) {
        rt.vkFreeMemory(device, targetMem, nullptr);
    }
    for (auto& im : imgs) {
        if (im.view != VK_NULL_HANDLE) {
            rt.vkDestroyImageView(device, im.view, nullptr);
        }
        if (im.img != VK_NULL_HANDLE) {
            rt.vkDestroyImage(device, im.img, nullptr);
        }
        if (im.mem != VK_NULL_HANDLE) {
            rt.vkFreeMemory(device, im.mem, nullptr);
        }
    }
    for (int i = 0; i < 5; ++i) {
        if (texViews[i] != VK_NULL_HANDLE) {
            rt.vkDestroyBufferView(device, texViews[i], nullptr);
        }
        if (texBufs[i] != VK_NULL_HANDLE) {
            rt.vkDestroyBuffer(device, texBufs[i], nullptr);
        }
        if (texMems[i] != VK_NULL_HANDLE) {
            rt.vkFreeMemory(device, texMems[i], nullptr);
        }
    }
    for (auto s : samplers) {
        if (s != VK_NULL_HANDLE) rt.vkDestroySampler(device, s, nullptr);
    }
    if (pipe != VK_NULL_HANDLE) rt.vkDestroyPipeline(device, pipe, nullptr);
    for (auto m : mods) {
        if (m != VK_NULL_HANDLE) rt.vkDestroyShaderModule(device, m, nullptr);
    }
    rt.vkDestroyRenderPass(device, pass, nullptr);
    rt.vkDestroyPipelineLayout(device, playout, nullptr);
    rt.vkDestroyDescriptorSetLayout(device, dsl, nullptr);
    return ok;
}

}  // namespace fl::gpu
