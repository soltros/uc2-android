#pragma once
#include <vulkan/vulkan.h>
#include <shaderc/shaderc.h>
#include <string>

namespace uc2rt::gpu::render {
// Called on the render thread, sharing its compiler and per-driver cache.
VkShaderModule effect_module(const std::string &source, shaderc_shader_kind kind, const char *name);
VkPipelineCache effect_cache();
}

namespace uc2rt::display { struct VkContext; }
namespace uc2rt::gpu::scaler { void warmup(const display::VkContext &); }
namespace uc2rt::gpu::ssao { void warmup(const display::VkContext &); }
namespace uc2rt::gpu::bloom { void warmup(const display::VkContext &); }
