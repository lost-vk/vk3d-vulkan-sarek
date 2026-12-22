/*
 * Vulkan 1.2 VkRenderPass + VkFramebuffer compatibility layer for VK_KHR_dynamic_rendering.
 */
#define VKD3D_DBG_CHANNEL VKD3D_DBG_CHANNEL_API
#include "vkd3d_private.h"
#include <inttypes.h>
#include <string.h>

#define VKD3D_MAX_RP_ATTACHMENTS (D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT + 1)
#define VKD3D_FB_CACHE_MAX 2048
#define VKD3D_FB_RETIRE_RING 256

struct vkd3d_view_meta_entry
{
    VkImageView view;
    VkFormat format;
    VkSampleCountFlagBits samples;
};

struct vkd3d_rp_key
{
    bool is_template;
    uint32_t color_count;
    bool has_depth;
    bool has_stencil;
    VkFormat color_formats[D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT];
    VkSampleCountFlagBits color_samples[D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT];
    VkAttachmentLoadOp color_load_ops[D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT];
    VkAttachmentStoreOp color_store_ops[D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT];
    VkImageLayout color_layouts[D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT];
    VkFormat ds_format;
    VkSampleCountFlagBits ds_samples;
    VkAttachmentLoadOp depth_load_op;
    VkAttachmentStoreOp depth_store_op;
    VkAttachmentLoadOp stencil_load_op;
    VkAttachmentStoreOp stencil_store_op;
    VkImageLayout ds_layout;
};

struct vkd3d_rp_entry
{
    struct vkd3d_rp_key key;
    VkRenderPass render_pass;
};

struct vkd3d_fb_key
{
    VkRenderPass render_pass;
    uint32_t attachment_count;
    VkImageView attachments[VKD3D_MAX_RP_ATTACHMENTS];
    uint32_t width;
    uint32_t height;
    uint32_t layers;
};

struct vkd3d_fb_entry
{
    uint64_t hash;
    struct vkd3d_fb_key key;
    VkFramebuffer framebuffer;
    uint64_t last_used;
};

struct vkd3d_rp_compat_state
{
    pthread_mutex_t lock;

    struct vkd3d_view_meta_entry *view_map;
    size_t view_map_cap;
    size_t view_map_count;
    bool warned_view_cap;

    struct vkd3d_rp_entry *rp_entries;
    size_t rp_count;
    size_t rp_cap;
    size_t non_template_rp_count;
    uint64_t rp_hits;
    uint64_t rp_misses;
    bool warned_rp_cap;

    struct vkd3d_fb_entry *fb_entries;
    size_t fb_count;
    size_t fb_cap;
    uint64_t fb_clock;
    uint64_t fb_hits;
    uint64_t fb_misses;
    uint64_t fb_evictions;
    VkFramebuffer retired_fbs[VKD3D_FB_RETIRE_RING];
    size_t retired_fb_cursor;
};

static uint64_t hash_u64(uint64_t x)
{
    x ^= x >> 30;
    x *= 0xbf58476d1ce4e5b9ULL;
    x ^= x >> 27;
    x *= 0x94d049bb133111ebULL;
    x ^= x >> 31;
    return x;
}

void vkd3d_rp_compat_init(struct d3d12_device *device)
{
    struct vkd3d_rp_compat_state *state;

    if (!(state = vkd3d_calloc(1, sizeof(*state))))
        return;

    pthread_mutex_init(&state->lock, NULL);
    state->view_map_cap = 4096;
    state->view_map = vkd3d_calloc(state->view_map_cap, sizeof(*state->view_map));
    state->fb_cap = 2048;
    state->fb_entries = vkd3d_calloc(state->fb_cap, sizeof(*state->fb_entries));
    device->rp_compat_state = state;
}

void vkd3d_rp_compat_cleanup(struct d3d12_device *device)
{
    struct vkd3d_rp_compat_state *state = device->rp_compat_state;
    const struct vkd3d_vk_device_procs *vk_procs = &device->vk_procs;
    size_t i;

    if (!state)
        return;

    if (state->rp_hits + state->rp_misses > 0)
    {
        INFO("Vulkan 1.2 RenderPass cache stats: %zu render passes (%zu non-template), hits=%" PRIu64 ", misses=%" PRIu64 ".\n",
                state->rp_count, state->non_template_rp_count, state->rp_hits, state->rp_misses);
    }

    if (state->fb_hits + state->fb_misses > 0)
    {
        INFO("Vulkan 1.2 Framebuffer cache stats: %zu active, hits=%" PRIu64 ", misses=%" PRIu64 ", evictions=%" PRIu64 ".\n",
                state->fb_count, state->fb_hits, state->fb_misses, state->fb_evictions);
    }

    for (i = 0; i < state->fb_count; i++)
    {
        if (state->fb_entries[i].framebuffer)
            VK_CALL(vkDestroyFramebuffer(device->vk_device, state->fb_entries[i].framebuffer, NULL));
    }

    for (i = 0; i < VKD3D_FB_RETIRE_RING; i++)
    {
        if (state->retired_fbs[i])
            VK_CALL(vkDestroyFramebuffer(device->vk_device, state->retired_fbs[i], NULL));
    }

    for (i = 0; i < state->rp_count; i++)
    {
        if (state->rp_entries[i].render_pass)
            VK_CALL(vkDestroyRenderPass(device->vk_device, state->rp_entries[i].render_pass, NULL));
    }

    vkd3d_free(state->fb_entries);
    vkd3d_free(state->rp_entries);
    vkd3d_free(state->view_map);
    pthread_mutex_destroy(&state->lock);
    vkd3d_free(state);
    device->rp_compat_state = NULL;
}

static void vkd3d_view_meta_insert_locked(struct vkd3d_rp_compat_state *state,
        VkImageView view, VkFormat format, VkSampleCountFlagBits samples)
{
    size_t mask, idx;

    if (!state->view_map || !view)
        return;

    if ((state->view_map_count + 1) * 2 >= state->view_map_cap)
    {
        size_t new_cap = state->view_map_cap * 2;
        struct vkd3d_view_meta_entry *new_map = vkd3d_calloc(new_cap, sizeof(*new_map));
        if (new_map)
        {
            size_t i, new_mask = new_cap - 1;
            for (i = 0; i < state->view_map_cap; i++)
            {
                if (state->view_map[i].view)
                {
                    size_t pos = (size_t)hash_u64((uint64_t)(uintptr_t)state->view_map[i].view) & new_mask;
                    while (new_map[pos].view)
                        pos = (pos + 1) & new_mask;
                    new_map[pos] = state->view_map[i];
                }
            }
            vkd3d_free(state->view_map);
            state->view_map = new_map;
            state->view_map_cap = new_cap;
        }
    }

    mask = state->view_map_cap - 1;
    idx = (size_t)hash_u64((uint64_t)(uintptr_t)view) & mask;
    while (state->view_map[idx].view)
    {
        if (state->view_map[idx].view == view)
        {
            state->view_map[idx].format = format;
            state->view_map[idx].samples = samples;
            return;
        }
        idx = (idx + 1) & mask;
    }

    state->view_map[idx].view = view;
    state->view_map[idx].format = format;
    state->view_map[idx].samples = samples;
    state->view_map_count++;

    if (state->view_map_count > 65536 && !state->warned_view_cap)
    {
        WARN("View metadata table exceeded 65536 entries (%zu).\n", state->view_map_count);
        state->warned_view_cap = true;
    }
}

void vkd3d_view_meta_register(struct d3d12_device *device,
        VkImageView view, VkFormat format, VkSampleCountFlagBits samples)
{
    struct vkd3d_rp_compat_state *state = device ? device->rp_compat_state : NULL;
    if (!state || !view)
        return;

    pthread_mutex_lock(&state->lock);
    vkd3d_view_meta_insert_locked(state, view, format, samples ? samples : VK_SAMPLE_COUNT_1_BIT);
    pthread_mutex_unlock(&state->lock);
}

static bool vkd3d_view_meta_lookup_locked(struct vkd3d_rp_compat_state *state,
        VkImageView view, VkFormat *format, VkSampleCountFlagBits *samples)
{
    size_t mask, idx, start;

    if (!state->view_map || !view)
        return false;

    mask = state->view_map_cap - 1;
    start = idx = (size_t)hash_u64((uint64_t)(uintptr_t)view) & mask;
    while (state->view_map[idx].view)
    {
        if (state->view_map[idx].view == view)
        {
            *format = state->view_map[idx].format;
            *samples = state->view_map[idx].samples;
            return true;
        }
        idx = (idx + 1) & mask;
        if (idx == start)
            break;
    }
    return false;
}

static VkRenderPass vkd3d_rp_cache_lookup_or_create_locked(struct d3d12_device *device,
        struct vkd3d_rp_compat_state *state, const struct vkd3d_rp_key *key)
{
    const struct vkd3d_vk_device_procs *vk_procs = &device->vk_procs;
    VkAttachmentDescription attachments[VKD3D_MAX_RP_ATTACHMENTS];
    VkAttachmentReference color_refs[D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT];
    VkAttachmentReference ds_ref;
    VkSubpassDescription subpass;
    VkRenderPassCreateInfo rp_info;
    VkRenderPass render_pass = VK_NULL_HANDLE;
    uint32_t att_count = 0;
    size_t i;
    VkResult vr;

    for (i = 0; i < state->rp_count; i++)
    {
        if (!memcmp(&state->rp_entries[i].key, key, sizeof(*key)))
        {
            state->rp_hits++;
            return state->rp_entries[i].render_pass;
        }
    }

    state->rp_misses++;

    memset(attachments, 0, sizeof(attachments));
    memset(color_refs, 0, sizeof(color_refs));
    memset(&ds_ref, 0, sizeof(ds_ref));
    memset(&subpass, 0, sizeof(subpass));
    memset(&rp_info, 0, sizeof(rp_info));

    for (i = 0; i < key->color_count; i++)
    {
        if (key->color_formats[i] == VK_FORMAT_UNDEFINED)
        {
            color_refs[i].attachment = VK_ATTACHMENT_UNUSED;
            color_refs[i].layout = VK_IMAGE_LAYOUT_UNDEFINED;
            continue;
        }

        attachments[att_count].format = key->color_formats[i];
        attachments[att_count].samples = key->color_samples[i] ? key->color_samples[i] : VK_SAMPLE_COUNT_1_BIT;
        attachments[att_count].loadOp = key->is_template ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : key->color_load_ops[i];
        attachments[att_count].storeOp = key->is_template ? VK_ATTACHMENT_STORE_OP_DONT_CARE : key->color_store_ops[i];
        attachments[att_count].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[att_count].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[att_count].initialLayout = key->is_template ? VK_IMAGE_LAYOUT_GENERAL : key->color_layouts[i];
        attachments[att_count].finalLayout = key->is_template ? VK_IMAGE_LAYOUT_GENERAL : key->color_layouts[i];

        color_refs[i].attachment = att_count;
        color_refs[i].layout = key->is_template ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : key->color_layouts[i];
        att_count++;
    }

    if ((key->has_depth || key->has_stencil) && key->ds_format != VK_FORMAT_UNDEFINED)
    {
        attachments[att_count].format = key->ds_format;
        attachments[att_count].samples = key->ds_samples ? key->ds_samples : VK_SAMPLE_COUNT_1_BIT;
        attachments[att_count].loadOp = key->is_template ? VK_ATTACHMENT_LOAD_OP_DONT_CARE :
                (key->has_depth ? key->depth_load_op : VK_ATTACHMENT_LOAD_OP_DONT_CARE);
        attachments[att_count].storeOp = key->is_template ? VK_ATTACHMENT_STORE_OP_DONT_CARE :
                (key->has_depth ? key->depth_store_op : VK_ATTACHMENT_STORE_OP_DONT_CARE);
        attachments[att_count].stencilLoadOp = key->is_template ? VK_ATTACHMENT_LOAD_OP_DONT_CARE :
                (key->has_stencil ? key->stencil_load_op : VK_ATTACHMENT_LOAD_OP_DONT_CARE);
        attachments[att_count].stencilStoreOp = key->is_template ? VK_ATTACHMENT_STORE_OP_DONT_CARE :
                (key->has_stencil ? key->stencil_store_op : VK_ATTACHMENT_STORE_OP_DONT_CARE);
        attachments[att_count].initialLayout = key->is_template ? VK_IMAGE_LAYOUT_GENERAL : key->ds_layout;
        attachments[att_count].finalLayout = key->is_template ? VK_IMAGE_LAYOUT_GENERAL : key->ds_layout;

        ds_ref.attachment = att_count;
        ds_ref.layout = key->is_template ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL : key->ds_layout;
        att_count++;
    }

    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = key->color_count;
    subpass.pColorAttachments = key->color_count ? color_refs : NULL;
    subpass.pDepthStencilAttachment = ((key->has_depth || key->has_stencil) && key->ds_format != VK_FORMAT_UNDEFINED) ? &ds_ref : NULL;

    rp_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rp_info.attachmentCount = att_count;
    rp_info.pAttachments = att_count ? attachments : NULL;
    rp_info.subpassCount = 1;
    rp_info.pSubpasses = &subpass;

    if ((vr = VK_CALL(vkCreateRenderPass(device->vk_device, &rp_info, NULL, &render_pass))) < 0)
    {
        ERR("Failed to create Vulkan 1.2 compatibility render pass, vr %d.\n", vr);
        return VK_NULL_HANDLE;
    }

    if (state->rp_count == state->rp_cap)
    {
        size_t new_cap = state->rp_cap ? state->rp_cap * 2 : 64;
        struct vkd3d_rp_entry *new_entries = vkd3d_calloc(new_cap, sizeof(*new_entries));
        if (!new_entries)
        {
            VK_CALL(vkDestroyRenderPass(device->vk_device, render_pass, NULL));
            return VK_NULL_HANDLE;
        }
        if (state->rp_entries && state->rp_count)
            memcpy(new_entries, state->rp_entries, state->rp_count * sizeof(*new_entries));
        vkd3d_free(state->rp_entries);
        state->rp_entries = new_entries;
        state->rp_cap = new_cap;
    }

    state->rp_entries[state->rp_count].key = *key;
    state->rp_entries[state->rp_count].render_pass = render_pass;
    state->rp_count++;

    if (!key->is_template)
    {
        state->non_template_rp_count++;
        if (state->non_template_rp_count > 64 && !state->warned_rp_cap)
        {
            WARN("Non-template VkRenderPass cache exceeded 64 entries (%zu).\n", state->non_template_rp_count);
            state->warned_rp_cap = true;
        }
    }

    return render_pass;
}

static VkFramebuffer vkd3d_fb_cache_lookup_or_create_locked(struct d3d12_device *device,
        struct vkd3d_rp_compat_state *state, const struct vkd3d_fb_key *key)
{
    const struct vkd3d_vk_device_procs *vk_procs = &device->vk_procs;
    VkFramebufferCreateInfo fb_info;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    size_t i, evict_idx = 0;
    uint64_t oldest_tick = UINT64_MAX;
    VkResult vr;

    uint64_t key_hash = 14695981039346656037ULL;
    const uint8_t *key_bytes = (const uint8_t *)key;
    size_t b;
    for (b = 0; b < sizeof(*key); b++)
    {
        key_hash ^= key_bytes[b];
        key_hash *= 1099511628211ULL;
    }

    state->fb_clock++;

    for (i = 0; i < state->fb_count; i++)
    {
        if (state->fb_entries[i].hash == key_hash &&
                !memcmp(&state->fb_entries[i].key, key, sizeof(*key)))
        {
            state->fb_entries[i].last_used = state->fb_clock;
            state->fb_hits++;
            if (VKD3D_CONFIG_FLAG_IS_SET(LOG_MEMORY_BUDGET) && (state->fb_hits & (state->fb_hits - 1)) == 0)
                INFO("FB cache: %zu active, hits=%" PRIu64 ", misses=%" PRIu64 ", evictions=%" PRIu64 ".\n", state->fb_count, state->fb_hits, state->fb_misses, state->fb_evictions);
            return state->fb_entries[i].framebuffer;
        }
        if (state->fb_entries[i].last_used < oldest_tick)
        {
            oldest_tick = state->fb_entries[i].last_used;
            evict_idx = i;
        }
    }

    memset(&fb_info, 0, sizeof(fb_info));
    fb_info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fb_info.renderPass = key->render_pass;
    fb_info.attachmentCount = key->attachment_count;
    fb_info.pAttachments = key->attachment_count ? key->attachments : NULL;
    fb_info.width = key->width ? key->width : 1;
    fb_info.height = key->height ? key->height : 1;
    fb_info.layers = key->layers ? key->layers : 1;

    if ((vr = VK_CALL(vkCreateFramebuffer(device->vk_device, &fb_info, NULL, &framebuffer))) < 0)
    {
        ERR("Failed to create Vulkan 1.2 compatibility framebuffer, vr %d.\n", vr);
        return VK_NULL_HANDLE;
    }

    if (state->fb_count == state->fb_cap)
    {
        size_t nc = state->fb_cap * 2;
        struct vkd3d_fb_entry *ne = vkd3d_calloc(nc, sizeof(*ne));
        if (!ne) { VK_CALL(vkDestroyFramebuffer(device->vk_device, framebuffer, NULL)); return VK_NULL_HANDLE; }
        memcpy(ne, state->fb_entries, state->fb_count * sizeof(*ne));
        vkd3d_free(state->fb_entries);
        state->fb_entries = ne;
        state->fb_cap = nc;
    }
    evict_idx = state->fb_count++;

    state->fb_misses++;
    if (VKD3D_CONFIG_FLAG_IS_SET(LOG_MEMORY_BUDGET) && (state->fb_misses & (state->fb_misses - 1)) == 0)
    {
        INFO("FB cache: %zu active, hits=%" PRIu64 ", misses=%" PRIu64 ", evictions=%" PRIu64 ".\n",
                state->fb_count, state->fb_hits, state->fb_misses, state->fb_evictions);
    }
    state->fb_entries[evict_idx].hash = key_hash;
    state->fb_entries[evict_idx].key = *key;
    state->fb_entries[evict_idx].framebuffer = framebuffer;
    state->fb_entries[evict_idx].last_used = state->fb_clock;
    return framebuffer;
}

VkResult vkd3d_create_graphics_pipelines(struct d3d12_device *device, VkPipelineCache pipeline_cache,
        uint32_t create_info_count, const VkGraphicsPipelineCreateInfo *create_infos, VkPipeline *pipelines)
{
    const struct vkd3d_vk_device_procs *vk_procs = &device->vk_procs;
    struct vkd3d_rp_compat_state *state = device->rp_compat_state;
    VkGraphicsPipelineCreateInfo local_info;
    VkBaseOutStructure *prev_node = NULL;
    VkBaseOutStructure *removed_node = NULL;
    VkBaseOutStructure *saved_next = NULL;
    VkResult vr;
    uint32_t i;

    if (vk_procs->vkCmdBeginRendering || !state)
        return VK_CALL(vkCreateGraphicsPipelines(device->vk_device, pipeline_cache, create_info_count, create_infos, NULL, pipelines));

    if (create_info_count != 1)
    {
        ERR("Expected single pipeline creation in Vulkan 1.2 compat wrapper, got %u.\n", create_info_count);
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    local_info = create_infos[0];

    if (!local_info.renderPass)
    {
        const VkPipelineRenderingCreateInfo *rendering_info = NULL;
        {
            const VkBaseInStructure *scan = local_info.pNext;
            while (scan)
            {
                if (scan->sType == VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR)
                {
                    rendering_info = (const VkPipelineRenderingCreateInfo *)scan;
                    break;
                }
                scan = scan->pNext;
            }
        }

        if (rendering_info)
        {
            struct vkd3d_rp_key key;
            VkSampleCountFlagBits samples = local_info.pMultisampleState ?
                    local_info.pMultisampleState->rasterizationSamples : VK_SAMPLE_COUNT_1_BIT;
            uint32_t count = min(rendering_info->colorAttachmentCount, D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT);

            memset(&key, 0, sizeof(key));
            key.is_template = true;
            key.color_count = count;
            for (i = 0; i < count; i++)
            {
                key.color_formats[i] = rendering_info->pColorAttachmentFormats[i];
                key.color_samples[i] = samples;
            }
            if (rendering_info->depthAttachmentFormat != VK_FORMAT_UNDEFINED)
            {
                key.has_depth = true;
                key.ds_format = rendering_info->depthAttachmentFormat;
                key.ds_samples = samples;
            }
            if (rendering_info->stencilAttachmentFormat != VK_FORMAT_UNDEFINED)
            {
                key.has_stencil = true;
                key.ds_format = rendering_info->stencilAttachmentFormat;
                key.ds_samples = samples;
            }

            pthread_mutex_lock(&state->lock);
            local_info.renderPass = vkd3d_rp_cache_lookup_or_create_locked(device, state, &key);
            pthread_mutex_unlock(&state->lock);

            if (local_info.renderPass == VK_NULL_HANDLE)
            {
                ERR("Failed to obtain template render pass for graphics pipeline creation.\n");
                return VK_ERROR_INITIALIZATION_FAILED;
            }

            /* Temporarily unlink VkPipelineRenderingCreateInfo and restore right after the call */
            {
                VkBaseOutStructure *curr = (VkBaseOutStructure *)local_info.pNext;
                VkBaseOutStructure *prev = NULL;
                while (curr)
                {
                    if (curr->sType == VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR)
                    {
                        removed_node = curr;
                        saved_next = curr->pNext;
                        if (prev)
                        {
                            prev_node = prev;
                            prev->pNext = saved_next;
                        }
                        else
                        {
                            local_info.pNext = saved_next;
                        }
                        break;
                    }
                    prev = curr;
                    curr = curr->pNext;
                }
            }
        }
    }

    vr = VK_CALL(vkCreateGraphicsPipelines(device->vk_device, pipeline_cache, 1, &local_info, NULL, pipelines));

    if (removed_node && prev_node)
        prev_node->pNext = removed_node;

    return vr;
}

void vkd3d_cmd_begin_rendering(struct d3d12_device *device, VkCommandBuffer cmd_buffer, const VkRenderingInfo *rendering_info)
{
    const struct vkd3d_vk_device_procs *vk_procs = &device->vk_procs;
    struct vkd3d_rp_compat_state *state = device->rp_compat_state;
    VkClearValue clear_values[VKD3D_MAX_RP_ATTACHMENTS];
    VkRenderPassBeginInfo begin_info;
    struct vkd3d_rp_key rp_key;
    struct vkd3d_fb_key fb_key;
    VkRenderPass render_pass;
    VkFramebuffer framebuffer;
    uint32_t color_count, i;
    bool resuming;

    if (vk_procs->vkCmdBeginRendering)
    {
        VK_CALL(vkCmdBeginRendering(cmd_buffer, rendering_info));
        return;
    }

    if (!state || !rendering_info)
        return;

    if (rendering_info->flags & VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT)
    {
        ERR("VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT is unsupported in Vulkan 1.2 compatibility layer.\n");
        return;
    }

    if (rendering_info->viewMask != 0)
    {
        ERR("VK_KHR_dynamic_rendering with multiview (viewMask=0x%x) unsupported in Vulkan 1.2 compat layer.\n",
                rendering_info->viewMask);
        return;
    }

    color_count = min(rendering_info->colorAttachmentCount, D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT);
    for (i = 0; i < color_count; i++)
    {
        if (rendering_info->pColorAttachments[i].resolveMode != VK_RESOLVE_MODE_NONE)
        {
            ERR("VK_KHR_dynamic_rendering with color MSAA resolve unsupported in Vulkan 1.2 compat layer.\n");
            return;
        }
    }
    if (rendering_info->pDepthAttachment &&
            rendering_info->pDepthAttachment->resolveMode != VK_RESOLVE_MODE_NONE)
    {
        ERR("VK_KHR_dynamic_rendering with depth MSAA resolve unsupported in Vulkan 1.2 compat layer.\n");
        return;
    }

    resuming = !!(rendering_info->flags & VK_RENDERING_RESUMING_BIT);

    memset(&rp_key, 0, sizeof(rp_key));
    memset(&fb_key, 0, sizeof(fb_key));
    memset(clear_values, 0, sizeof(clear_values));

    rp_key.is_template = false;
    rp_key.color_count = color_count;

    pthread_mutex_lock(&state->lock);

    for (i = 0; i < color_count; i++)
    {
        const VkRenderingAttachmentInfo *att = &rendering_info->pColorAttachments[i];
        VkFormat fmt = VK_FORMAT_UNDEFINED;
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;

        if (att->imageView == VK_NULL_HANDLE)
        {
            rp_key.color_formats[i] = VK_FORMAT_UNDEFINED;
            continue;
        }

        if (!vkd3d_view_meta_lookup_locked(state, att->imageView, &fmt, &samples))
        {
            WARN("Unknown color VkImageView %p in vkd3d_cmd_begin_rendering; defaulting to B8G8R8A8_UNORM.\n", att->imageView);
            fmt = VK_FORMAT_B8G8R8A8_UNORM;
        }

        rp_key.color_formats[i] = fmt;
        rp_key.color_samples[i] = samples;
        rp_key.color_load_ops[i] = resuming ? VK_ATTACHMENT_LOAD_OP_LOAD : att->loadOp;
        rp_key.color_store_ops[i] = (rendering_info->flags & VK_RENDERING_SUSPENDING_BIT) ?
                VK_ATTACHMENT_STORE_OP_STORE : att->storeOp;
        rp_key.color_layouts[i] = att->imageLayout;

        clear_values[fb_key.attachment_count] = att->clearValue;
        fb_key.attachments[fb_key.attachment_count++] = att->imageView;
    }

    if (rendering_info->pDepthAttachment && rendering_info->pDepthAttachment->imageView != VK_NULL_HANDLE)
    {
        const VkRenderingAttachmentInfo *att = rendering_info->pDepthAttachment;
        VkFormat fmt = VK_FORMAT_UNDEFINED;
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;

        if (!vkd3d_view_meta_lookup_locked(state, att->imageView, &fmt, &samples))
        {
            WARN("Unknown depth VkImageView %p in vkd3d_cmd_begin_rendering; defaulting to D32_SFLOAT.\n", att->imageView);
            fmt = VK_FORMAT_D32_SFLOAT;
        }

        rp_key.has_depth = true;
        rp_key.ds_format = fmt;
        rp_key.ds_samples = samples;
        rp_key.depth_load_op = resuming ? VK_ATTACHMENT_LOAD_OP_LOAD : att->loadOp;
        rp_key.depth_store_op = (rendering_info->flags & VK_RENDERING_SUSPENDING_BIT) ?
                VK_ATTACHMENT_STORE_OP_STORE : att->storeOp;
        rp_key.ds_layout = att->imageLayout;

        clear_values[fb_key.attachment_count].depthStencil.depth = att->clearValue.depthStencil.depth;
        fb_key.attachments[fb_key.attachment_count++] = att->imageView;
    }

    if (rendering_info->pStencilAttachment && rendering_info->pStencilAttachment->imageView != VK_NULL_HANDLE)
    {
        const VkRenderingAttachmentInfo *att = rendering_info->pStencilAttachment;
        VkFormat fmt = VK_FORMAT_UNDEFINED;
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;

        vkd3d_view_meta_lookup_locked(state, att->imageView, &fmt, &samples);

        rp_key.has_stencil = true;
        if (rp_key.ds_format == VK_FORMAT_UNDEFINED)
        {
            rp_key.ds_format = fmt != VK_FORMAT_UNDEFINED ? fmt : VK_FORMAT_D24_UNORM_S8_UINT;
            rp_key.ds_samples = samples;
            rp_key.ds_layout = att->imageLayout;
            fb_key.attachments[fb_key.attachment_count++] = att->imageView;
        }
        rp_key.stencil_load_op = resuming ? VK_ATTACHMENT_LOAD_OP_LOAD : att->loadOp;
        rp_key.stencil_store_op = (rendering_info->flags & VK_RENDERING_SUSPENDING_BIT) ?
                VK_ATTACHMENT_STORE_OP_STORE : att->storeOp;
        clear_values[fb_key.attachment_count - 1].depthStencil.stencil = att->clearValue.depthStencil.stencil;
    }

    render_pass = vkd3d_rp_cache_lookup_or_create_locked(device, state, &rp_key);
    if (!render_pass)
    {
        pthread_mutex_unlock(&state->lock);
        return;
    }

    fb_key.render_pass = render_pass;
    fb_key.width = (uint32_t)max(0, rendering_info->renderArea.offset.x) + rendering_info->renderArea.extent.width;
    fb_key.height = (uint32_t)max(0, rendering_info->renderArea.offset.y) + rendering_info->renderArea.extent.height;
    fb_key.layers = rendering_info->layerCount ? rendering_info->layerCount : 1;

    framebuffer = vkd3d_fb_cache_lookup_or_create_locked(device, state, &fb_key);
    pthread_mutex_unlock(&state->lock);

    if (!framebuffer)
        return;

    memset(&begin_info, 0, sizeof(begin_info));
    begin_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    begin_info.renderPass = render_pass;
    begin_info.framebuffer = framebuffer;
    begin_info.renderArea = rendering_info->renderArea;
    begin_info.clearValueCount = fb_key.attachment_count;
    begin_info.pClearValues = fb_key.attachment_count ? clear_values : NULL;

    VK_CALL(vkCmdBeginRenderPass(cmd_buffer, &begin_info, VK_SUBPASS_CONTENTS_INLINE));
}

void vkd3d_cmd_end_rendering(struct d3d12_device *device, VkCommandBuffer cmd_buffer)
{
    const struct vkd3d_vk_device_procs *vk_procs = &device->vk_procs;

    if (vk_procs->vkCmdEndRendering)
    {
        VK_CALL(vkCmdEndRendering(cmd_buffer));
        return;
    }

    VK_CALL(vkCmdEndRenderPass(cmd_buffer));
}
