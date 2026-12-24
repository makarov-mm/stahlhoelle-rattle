#include "render/vulkan/Renderer.h"
#include "storage/SaveSlots.h"

#include "world/Scene.h"
#include "render/vulkan/VulkanContext.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <format>
#include <fstream>
#include <iterator>
#include <print>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

static_assert(sizeof(gpu::FrameConstants) == 128, "push constants must match shaders/shared.h");
static_assert(sizeof(gpu::InstanceData) == 48, "instance data must match the std430 layout");
static_assert(sizeof(gpu::HudPacket) <= 65536, "HudPacket must fit in vkCmdUpdateBuffer");

constexpr VkFormat kOutputFormat = VK_FORMAT_R8G8B8A8_UNORM;            // rgba8 in display.comp
constexpr VkFormat kHistoryFormat = VK_FORMAT_R16G16B16A16_SFLOAT;      // rgba16f temporal history
constexpr VkFormat kAccumulationFormat = VK_FORMAT_R32G32B32A32_SFLOAT; // rgba32f in trace shaders

// Shader groups, in pipeline order: ray generation, two miss shaders, one hit group.
enum ShaderGroup : std::uint32_t { kRaygen, kMiss, kShadowMiss, kHitGroup, kGroupCount };

constexpr VkTransformMatrixKHR kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};

VkExtent2D scaledTraceExtent(VkExtent2D display, std::uint32_t scalePercent) {
    const std::uint32_t clamped = std::clamp(scalePercent, 50u, 100u);
    if (clamped >= 100u)
        return display;
    const auto scaleDim = [&](std::uint32_t dim) { return std::max(1u, (dim * clamped + 50u) / 100u); };
    return {scaleDim(display.width), scaleDim(display.height)};
}

float halton(std::uint32_t index, std::uint32_t base) {
    float f = 1.f, result = 0.f;
    for (std::uint32_t i = index; i > 0; i /= base) {
        f /= static_cast<float>(base);
        result += f * static_cast<float>(i % base);
    }
    return result;
}

template <typename T> std::span<const std::byte> bytesOf(const std::vector<T> &values) {
    return std::as_bytes(std::span{values});
}

// UTF-8 for messages; path::string() would use the ANSI code page on Windows.
std::string displayPath(const std::filesystem::path &path) {
    const std::u8string utf8 = path.u8string();
    return {utf8.begin(), utf8.end()};
}

std::vector<std::uint32_t> readSpirv(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
        throw std::runtime_error(std::format("Cannot open shader {}", displayPath(path)));
    const auto size = static_cast<std::size_t>(file.tellg());
    if (size == 0 || size % sizeof(std::uint32_t) != 0) {
        throw std::runtime_error(std::format("{} is not SPIR-V", displayPath(path)));
    }
    std::vector<std::uint32_t> code(size / sizeof(std::uint32_t));
    file.seekg(0);
    file.read(reinterpret_cast<char *>(code.data()), static_cast<std::streamsize>(size));
    return code;
}

UniqueShaderModule loadShader(VkDevice device, const std::filesystem::path &path) {
    const std::vector<std::uint32_t> code = readSpirv(path);
    const VkShaderModuleCreateInfo info{.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
                                        .codeSize = code.size() * sizeof(std::uint32_t),
                                        .pCode = code.data()};
    VkShaderModule module = VK_NULL_HANDLE;
    check(vkCreateShaderModule(device, &info, nullptr, &module));
    return {device, module};
}

VkImageMemoryBarrier imageBarrier(VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
                                  VkAccessFlags srcAccess, VkAccessFlags dstAccess) {
    return {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .srcAccessMask = srcAccess,
            .dstAccessMask = dstAccess,
            .oldLayout = oldLayout,
            .newLayout = newLayout,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .image = image,
            .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS}};
}

void pipelineImageBarriers(VkCommandBuffer commandBuffer, VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage,
                           std::span<const VkImageMemoryBarrier> barriers) {
    vkCmdPipelineBarrier(commandBuffer, srcStage, dstStage, 0, 0, nullptr, 0, nullptr,
                         static_cast<std::uint32_t>(barriers.size()), barriers.data());
}

void memoryBarrier(VkCommandBuffer commandBuffer, VkPipelineStageFlags srcStage, VkAccessFlags srcAccess,
                   VkPipelineStageFlags dstStage, VkAccessFlags dstAccess) {
    const VkMemoryBarrier barrier{
        .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .srcAccessMask = srcAccess,
        .dstAccessMask = dstAccess,
    };
    vkCmdPipelineBarrier(commandBuffer, srcStage, dstStage, 0, 1, &barrier, 0, nullptr, 0, nullptr);
}

// Fills device-local buffers through staging buffers, all with the commands of one batch.
class UploadBatch {
  public:
    explicit UploadBatch(const VulkanContext &context) : context_{context} {}

    Buffer add(std::span<const std::byte> data, VkBufferUsageFlags usage, VkDeviceSize alignment = 1,
               VkDeviceSize extraCapacity = 0) {
        const VkDeviceSize payloadSize = std::max<VkDeviceSize>(data.size(), 16);
        Buffer buffer = context_.createBuffer(payloadSize + extraCapacity + alignment - 1,
                                              usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                              VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (!data.empty()) {
            Buffer staging =
                context_.createBuffer(data.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            std::memcpy(staging.mapped, data.data(), data.size());
            const VkDeviceSize offset = alignment > 1 ? dataAddress(buffer, alignment) - buffer.address : 0;
            copies_.push_back({std::move(staging), buffer.buffer, {.dstOffset = offset, .size = data.size()}});
        }
        return buffer;
    }

    static VkDeviceAddress dataAddress(const Buffer &buffer, VkDeviceSize alignment) {
        return alignUp<VkDeviceAddress>(buffer.address, alignment);
    }

    void record(VkCommandBuffer commandBuffer) const {
        for (const auto &[staging, target, region] : copies_)
            vkCmdCopyBuffer(commandBuffer, staging.buffer, target, 1, &region);
    }

  private:
    struct Copy {
        Buffer staging;
        VkBuffer target;
        VkBufferCopy region;
    };
    const VulkanContext &context_;
    std::vector<Copy> copies_;
};

UniqueAccelerationStructure createStructure(VkDevice device, VkAccelerationStructureTypeKHR type, VkDeviceSize size,
                                            const Buffer &storage, VkDeviceSize offset = 0) {
    const VkAccelerationStructureCreateInfoKHR info{.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR,
                                                    .buffer = storage.buffer,
                                                    .offset = offset,
                                                    .size = size,
                                                    .type = type};
    VkAccelerationStructureKHR handle = VK_NULL_HANDLE;
    check(vkrt.createAccelerationStructure(device, &info, nullptr, &handle));
    return {device, handle};
}

VkDeviceAddress addressOf(VkDevice device, VkAccelerationStructureKHR structure) {
    const VkAccelerationStructureDeviceAddressInfoKHR info{
        .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR, .accelerationStructure = structure};
    return vkrt.getAccelerationStructureDeviceAddress(device, &info);
}

} // namespace

// Descriptor sets, binding tables and scene buffers remain local to each renderer.
struct VulkanPipelines {
    std::filesystem::path directory;
    VkPipelineCache cache{};
    UniqueSampler historySampler;
    UniqueDescriptorSetLayout setLayout;
    UniquePipelineLayout layout;
    UniquePipeline rayTracing, bvh, wave, light, glow, display;

    UniquePipeline compute(VkDevice device, const char *file) const {
        auto shader = loadShader(device, directory / file);
        VkComputePipelineCreateInfo ci{.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
                                       .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                 .stage = VK_SHADER_STAGE_COMPUTE_BIT,
                                                 .module = shader,
                                                 .pName = "main"},
                                       .layout = layout};
        VkPipeline result{};
        check(vkCreateComputePipelines(device, cache, 1, &ci, nullptr, &result));
        return UniquePipeline{device, result};
    }
};

Renderer::Renderer(VulkanContext &context, const Scene &scene, const std::filesystem::path &shaderDirectory,
                   std::function<void(float)> progress)
    : context_{context}, level_{scene}, renderScene_{scene}, progress_{progress ? std::move(progress) : [](float) {}},
      hardwareRtAvailable_{context.hasHardwareRayTracing()}, fellBackToCompute_{context.fellBackToCompute()},
      swapchain_{context} {
    progress_(0);
    if (context.programs_ && context.programs_->directory == shaderDirectory) {
        programs_ = context.programs_;
        if (hardwareRtAvailable_ && !programs_->rayTracing.get()) {
            hardwareRtAvailable_ = false;
            fellBackToCompute_ = true;
        }
    } else {
        programs_ = std::make_shared<VulkanPipelines>();
        programs_->directory = shaderDirectory;
        programs_->cache = context.pipelineCache();
        createPipeline(shaderDirectory);
        context.savePipelineCache();
        context.programs_ = programs_;
    }
    progress_(.15f);
    createSceneResources(scene);
    if (!hardwareRtAvailable_)
        uploadSoftwareBvh();
    progress_(.95f);
    createDescriptorSet();
    createFrames();
    progress_(1);
    progress_ = {};
}

Renderer::~Renderer() {
    giveBackImage();
    vkDeviceWaitIdle(context_.device());
}

void Renderer::releaseHardwareRt() noexcept {
    shaderBindingTable_ = {};
    tlas_.reset();
    tlasStorage_ = {};
    tlasInstances_ = {};
    refitScratch_ = {};
    blas_.clear();
    blasStorage_.clear();
    templates_.clear();
    rtTlasValid_ = false;
}

// ---- Setup -------------------------------------------------------------------

void Renderer::createPipeline(const std::filesystem::path &shaderDirectory) {
    const VkDevice device = context_.device();

    const VkSamplerCreateInfo samplerInfo{
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = VK_FILTER_LINEAR,
        .minFilter = VK_FILTER_LINEAR,
        .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .maxLod = 0.f,
    };
    VkSampler sampler = VK_NULL_HANDLE;
    check(vkCreateSampler(device, &samplerInfo, nullptr, &sampler));
    programs_->historySampler = {device, sampler};

    const bool deviceHasRt = context_.hasHardwareRayTracing();
    const VkShaderStageFlags traceStages =
        VK_SHADER_STAGE_COMPUTE_BIT | (deviceHasRt ? VK_SHADER_STAGE_RAYGEN_BIT_KHR : 0u);
    const VkShaderStageFlags hitStages =
        VK_SHADER_STAGE_COMPUTE_BIT | (deviceHasRt ? VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR : 0u);

    using Binding = VkDescriptorSetLayoutBinding;
    std::vector<Binding> bindings{
        Binding{gpu::kBindingHud, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, traceStages},
        Binding{gpu::kBindingOutput, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT},
        Binding{gpu::kBindingAccumulation, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, traceStages},
        Binding{gpu::kBindingGuide, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, traceStages},
        Binding{gpu::kBindingWaves, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, traceStages},
        Binding{gpu::kBindingLamps, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, traceStages},
        Binding{gpu::kBindingVertices, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, hitStages},
        Binding{gpu::kBindingIndices, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, hitStages},
        Binding{gpu::kBindingInstances, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, hitStages},
        Binding{gpu::kBindingSkins, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, hitStages | traceStages},
        Binding{gpu::kBindingBvhNodes, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT},
        Binding{gpu::kBindingBvhTris, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT},
        Binding{gpu::kBindingBvhInstances, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT},
        Binding{gpu::kBindingHistoryIn, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT},
        Binding{gpu::kBindingHistoryOut, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT},
        Binding{gpu::kBindingLight, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, traceStages},
        Binding{gpu::kBindingGlowIn, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT},
        Binding{gpu::kBindingGlowOut, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT},
    };
    if (deviceHasRt) {
        bindings.push_back(Binding{gpu::kBindingScene, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1,
                                   VK_SHADER_STAGE_RAYGEN_BIT_KHR});
    }

    const VkDescriptorSetLayoutCreateInfo setLayoutInfo{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                                                        .bindingCount = static_cast<std::uint32_t>(bindings.size()),
                                                        .pBindings = bindings.data()};
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    check(vkCreateDescriptorSetLayout(device, &setLayoutInfo, nullptr, &setLayout));
    programs_->setLayout = {device, setLayout};

    const VkPushConstantRange pushConstants{traceStages, 0, sizeof(gpu::FrameConstants)};
    const VkPipelineLayoutCreateInfo layoutInfo{.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
                                                .setLayoutCount = 1,
                                                .pSetLayouts = &setLayout,
                                                .pushConstantRangeCount = 1,
                                                .pPushConstantRanges = &pushConstants};
    VkPipelineLayout layout = VK_NULL_HANDLE;
    check(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &layout));
    programs_->layout = {device, layout};

    programs_->wave = programs_->compute(device, "water.comp.spv");
    programs_->light = programs_->compute(device, "light.comp.spv");
    programs_->glow = programs_->compute(device, "glow.comp.spv");
    programs_->display = programs_->compute(device, "display.comp.spv");

    if (!hardwareRtAvailable_)
        return;

    try {
        const std::array modules{
            loadShader(device, shaderDirectory / "raygen.rgen.spv"),
            loadShader(device, shaderDirectory / "miss.rmiss.spv"),
            loadShader(device, shaderDirectory / "shadow.rmiss.spv"),
            loadShader(device, shaderDirectory / "closesthit.rchit.spv"),
        };
        const auto stage = [&](VkShaderStageFlagBits kind, std::size_t module) {
            return VkPipelineShaderStageCreateInfo{.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                   .stage = kind,
                                                   .module = modules[module],
                                                   .pName = "main"};
        };
        const std::array stages{
            stage(VK_SHADER_STAGE_RAYGEN_BIT_KHR, 0),
            stage(VK_SHADER_STAGE_MISS_BIT_KHR, 1),
            stage(VK_SHADER_STAGE_MISS_BIT_KHR, 2),
            stage(VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR, 3),
        };

        const auto group = [](VkRayTracingShaderGroupTypeKHR type, std::uint32_t general, std::uint32_t closestHit) {
            return VkRayTracingShaderGroupCreateInfoKHR{
                .sType = VK_STRUCTURE_TYPE_RAY_TRACING_SHADER_GROUP_CREATE_INFO_KHR,
                .type = type,
                .generalShader = general,
                .closestHitShader = closestHit,
                .anyHitShader = VK_SHADER_UNUSED_KHR,
                .intersectionShader = VK_SHADER_UNUSED_KHR};
        };
        const std::array groups{
            group(VK_RAY_TRACING_SHADER_GROUP_TYPE_GENERAL_KHR, 0, VK_SHADER_UNUSED_KHR),             // kRaygen
            group(VK_RAY_TRACING_SHADER_GROUP_TYPE_GENERAL_KHR, 1, VK_SHADER_UNUSED_KHR),             // kMiss
            group(VK_RAY_TRACING_SHADER_GROUP_TYPE_GENERAL_KHR, 2, VK_SHADER_UNUSED_KHR),             // kShadowMiss
            group(VK_RAY_TRACING_SHADER_GROUP_TYPE_TRIANGLES_HIT_GROUP_KHR, VK_SHADER_UNUSED_KHR, 3), // kHitGroup
        };
        static_assert(groups.size() == kGroupCount);

        const VkRayTracingPipelineCreateInfoKHR pipelineInfo{
            .sType = VK_STRUCTURE_TYPE_RAY_TRACING_PIPELINE_CREATE_INFO_KHR,
            .stageCount = static_cast<std::uint32_t>(stages.size()),
            .pStages = stages.data(),
            .groupCount = static_cast<std::uint32_t>(groups.size()),
            .pGroups = groups.data(),
            .maxPipelineRayRecursionDepth = 1,
            .layout = layout,
        };
        VkPipeline pipeline = VK_NULL_HANDLE;
        check(vkrt.createRayTracingPipelines(device, VK_NULL_HANDLE, programs_->cache, 1, &pipelineInfo, nullptr,
                                             &pipeline));
        programs_->rayTracing = {device, pipeline};
    } catch (const std::exception &e) {
        std::println(stderr, "[Vulkan] Hardware RT pipeline failed ({}); falling back to compute BVH.", e.what());
        programs_->rayTracing.reset();
        hardwareRtAvailable_ = false;
        fellBackToCompute_ = true;
    }
}

void Renderer::createSceneResources(const Scene &scene) {
    UploadBatch upload{context_};
    lamps_ = upload.add(bytesOf(renderScene_.lamps), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    hudBuffer_ = context_.createBuffer(sizeof(gpu::HudPacket),
                                       VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    std::vector<float> stillWater(gpu::kWaveX * gpu::kWaveZ * 4, 0.f);
    waves_ = upload.add(bytesOf(stillWater), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);

    const RenderGeometry geometry(scene);
    progress_(.40f);

    const auto &[vertices, indices, meshes, instanceData] = geometry;
    const VkBufferUsageFlags geometryUsage =
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
        (hardwareRtAvailable_ ? VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR : 0u);
    vertices_ = upload.add(bytesOf(vertices), geometryUsage);
    indices_ = upload.add(bytesOf(indices), geometryUsage);
    instances_ = upload.add(bytesOf(instanceData), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    skins_ = upload.add(bytesOf(scene.texels.empty() ? std::vector<std::uint32_t>{0} : scene.texels),
                        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);

    // Software BVH buffers: static BLAS nodes + space for per-frame TLAS nodes at the tail. Here they are only
    // placeholders that the descriptor sets can bind; uploadSoftwareBvh() replaces them with the real ones.
    capacity_ = tlasCapacity(scene.instances.size());
    bvhNodes_ = upload.add(bytesOf(std::vector<gpu::BvhNode>(1)), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    bvhTris_ = upload.add(bytesOf(std::vector<gpu::BvhTri>(1)), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    bvhInstances_ = context_.createBuffer(sizeof(gpu::BvhInstance),
                                          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    const VkPipelineStageFlags dstStages =
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
        (hardwareRtAvailable_ ? VK_PIPELINE_STAGE_RAY_TRACING_SHADER_BIT_KHR |
                                    VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR
                              : 0u);
    context_.submitAndWait([&](VkCommandBuffer commandBuffer) {
        upload.record(commandBuffer);
        memoryBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, dstStages,
                      VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_MEMORY_READ_BIT);
    });
    progress_(.55f);

    if (hardwareRtAvailable_) {
        try {
            createHardwareAccelerationStructures(geometry, scene);
        } catch (const std::exception &e) {
            std::println(stderr,
                         "[Vulkan] Hardware acceleration-structure build failed ({}); falling back to compute BVH.",
                         e.what());
            vkDeviceWaitIdle(context_.device());
            releaseHardwareRt();
            hardwareRtAvailable_ = false;
            fellBackToCompute_ = true;
        }
    }

    std::size_t triangles = 0;
    for (const MeshRange &mesh : meshes)
        triangles += mesh.indexCount / 3;
    std::println("Scene: {} meshes, {} instances, {} triangles ({})", meshes.size(), scene.instances.size(), triangles,
                 hardwareRtAvailable_ ? "hardware RT, compute BVH on demand" : "compute BVH");
}

// The device must be idle: the placeholders that this replaces may be bound by a frame in flight.
void Renderer::uploadSoftwareBvh() {
    // The fallback shader is expensive to compile. It is not used by hardware tracing.
    if (!programs_->bvh.get()) {
        programs_->bvh = programs_->compute(context_.device(), "bvh.comp.spv");
        context_.savePipelineCache();
    }
    bvh_ = BvhScene{level_.meshes};
    UploadBatch upload{context_};
    const auto &blasNodes = bvh_.blasNodes();
    staticBvhNodesBytes_ = blasNodes.size() * sizeof(gpu::BvhNode);
    const std::vector<gpu::BvhNode> dummyNodes(1);
    bvhNodes_ = upload.add(bytesOf(blasNodes.empty() ? dummyNodes : blasNodes), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, 1,
                           capacity_.nodes * sizeof(gpu::BvhNode));
    const auto &bvhTris = bvh_.triangles();
    const std::vector<gpu::BvhTri> dummyTris(1);
    bvhTris_ = upload.add(bytesOf(bvhTris.empty() ? dummyTris : bvhTris), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    bvhInstances_ = context_.createBuffer(capacity_.instances * sizeof(gpu::BvhInstance),
                                          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    context_.submitAndWait([&](VkCommandBuffer commandBuffer) {
        upload.record(commandBuffer);
        memoryBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
    });
    const VkDeviceSize stagingBytes =
        capacity_.nodes * sizeof(gpu::BvhNode) + capacity_.instances * sizeof(gpu::BvhInstance);
    for (auto &frame : frames_)
        frame.bvhStaging = context_.createBuffer(stagingBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    softwareBvhReady_ = true;
}

// Points both descriptor sets at the current buffers of the compute tracer; the device must be idle.
void Renderer::bindSoftwareBvh() const {
    const VkDescriptorBufferInfo nodes{bvhNodes_.buffer, 0, VK_WHOLE_SIZE}, tris{bvhTris_.buffer, 0, VK_WHOLE_SIZE},
        instances{bvhInstances_.buffer, 0, VK_WHOLE_SIZE};
    std::vector<VkWriteDescriptorSet> writes;
    for (VkDescriptorSet set : descriptorSets_)
        for (const auto &[binding, info] : {std::pair{gpu::kBindingBvhNodes, &nodes},
                                            std::pair{gpu::kBindingBvhTris, &tris},
                                            std::pair{gpu::kBindingBvhInstances, &instances}})
            writes.push_back({.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                              .dstSet = set,
                              .dstBinding = binding,
                              .descriptorCount = 1,
                              .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                              .pBufferInfo = info});
    vkUpdateDescriptorSets(context_.device(), static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
}

// One structure for every mesh; the poses of characters are meshes of their own. They are built in groups that share
// the room to work in, and every group then moves into storage of the size that it turned out to need, which is about
// half of what a build asks for. Returns the address of each.
std::vector<VkDeviceAddress> Renderer::buildMeshStructures(const std::vector<MeshRange> &meshes) {
    const VkDevice device = context_.device();
    constexpr auto kBottomLevel = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    constexpr VkDeviceSize kAlignment = 256, kGroupBytes = 128 * 1024 * 1024, kBlockBytes = 32 * 1024 * 1024;
    const VkDeviceSize scratchAlignment = std::max<VkDeviceSize>(
        1, context_.accelerationStructureProperties().minAccelerationStructureScratchOffsetAlignment);

    struct Group {
        std::size_t first{}, count{};
        VkDeviceSize storage{}, scratch{};
    };
    struct Room {
        VkDeviceSize storage, bytes, scratch; // offsets within the group, and the size asked for
    };
    std::vector<Group> groups;
    std::vector<Room> rooms;
    std::vector<VkAccelerationStructureGeometryKHR> geometries(meshes.size());
    std::vector<VkAccelerationStructureBuildGeometryInfoKHR> builds(meshes.size());
    std::vector<VkAccelerationStructureBuildRangeInfoKHR> ranges(meshes.size());
    std::vector<const VkAccelerationStructureBuildRangeInfoKHR *> rangePointers(meshes.size());
    for (std::size_t i = 0; i < meshes.size(); ++i) {
        const MeshRange &mesh = meshes[i];
        geometries[i] = {
            .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR,
            .geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR,
            .geometry = {.triangles = {.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR,
                                       .vertexFormat = VK_FORMAT_R32G32B32_SFLOAT,
                                       .vertexData = {.deviceAddress =
                                                          vertices_.address + mesh.firstVertex * sizeof(Vertex)},
                                       .vertexStride = sizeof(Vertex),
                                       .maxVertex = mesh.vertexCount - 1,
                                       .indexType = VK_INDEX_TYPE_UINT32,
                                       .indexData = {.deviceAddress =
                                                         indices_.address + mesh.firstIndex * sizeof(std::uint32_t)}}},
            .flags = VK_GEOMETRY_OPAQUE_BIT_KHR,
        };
        builds[i] = {.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR,
                     .type = kBottomLevel,
                     .flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR |
                              VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_COMPACTION_BIT_KHR,
                     .mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR,
                     .geometryCount = 1,
                     .pGeometries = &geometries[i]};
        ranges[i] = {.primitiveCount = mesh.indexCount / 3};
        rangePointers[i] = &ranges[i];

        VkAccelerationStructureBuildSizesInfoKHR sizes{
            .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        vkrt.getAccelerationStructureBuildSizes(device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &builds[i],
                                                &ranges[i].primitiveCount, &sizes);
        const VkDeviceSize storage = alignUp(sizes.accelerationStructureSize, kAlignment);
        const VkDeviceSize scratch = alignUp(sizes.buildScratchSize, scratchAlignment);
        if (groups.empty() || std::max(groups.back().storage + storage, groups.back().scratch + scratch) > kGroupBytes)
            groups.push_back({.first = i});
        Group &group = groups.back();
        rooms.push_back({group.storage, sizes.accelerationStructureSize, group.scratch});
        ++group.count, group.storage += storage, group.scratch += scratch;
    }

    std::vector<VkDeviceAddress> addresses;
    if (groups.empty())
        return addresses;
    const auto most = [&](auto member) { return std::ranges::max(groups, {}, member).*member; };
    const Buffer storage =
        context_.createBuffer(most(&Group::storage), VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,
                              VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    const Buffer scratch =
        context_.createBuffer(most(&Group::scratch) + scratchAlignment, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                              VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    const VkQueryPoolCreateInfo queryInfo{.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
                                          .queryType = VK_QUERY_TYPE_ACCELERATION_STRUCTURE_COMPACTED_SIZE_KHR,
                                          .queryCount = static_cast<std::uint32_t>(most(&Group::count))};
    VkQueryPool pool = VK_NULL_HANDLE;
    check(vkCreateQueryPool(device, &queryInfo, nullptr, &pool));
    const UniqueQueryPool queries{device, pool};
    const auto finishStep = [](VkCommandBuffer commandBuffer) {
        constexpr VkAccessFlags kBoth =
            VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
        memoryBarrier(commandBuffer, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, kBoth,
                      VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, kBoth);
    };

    VkDeviceSize offset = 0;
    blas_.reserve(meshes.size());
    for (const Group &group : groups) {
        progress_(.55f + .35f * float(group.first) / float(meshes.size()));
        const auto count = static_cast<std::uint32_t>(group.count);
        std::vector<UniqueAccelerationStructure> built;
        std::vector<VkAccelerationStructureKHR> handles;
        for (std::size_t i = group.first; i < group.first + group.count; ++i) {
            built.push_back(createStructure(device, kBottomLevel, rooms[i].bytes, storage, rooms[i].storage));
            handles.push_back(built.back());
            builds[i].dstAccelerationStructure = built.back();
            builds[i].scratchData.deviceAddress = alignUp(scratch.address, scratchAlignment) + rooms[i].scratch;
        }
        context_.submitAndWait([&](VkCommandBuffer commandBuffer) {
            vkCmdResetQueryPool(commandBuffer, queries, 0, count);
            vkrt.cmdBuildAccelerationStructures(commandBuffer, count, &builds[group.first],
                                                &rangePointers[group.first]);
            finishStep(commandBuffer);
            vkrt.cmdWriteAccelerationStructuresProperties(commandBuffer, count, handles.data(),
                                                          VK_QUERY_TYPE_ACCELERATION_STRUCTURE_COMPACTED_SIZE_KHR,
                                                          queries, 0);
        });
        std::vector<VkDeviceSize> compact(group.count);
        check(vkGetQueryPoolResults(device, queries, 0, count, compact.size() * sizeof(VkDeviceSize), compact.data(),
                                    sizeof(VkDeviceSize), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT));
        context_.submitAndWait([&](VkCommandBuffer commandBuffer) {
            for (std::size_t i = 0; i < group.count; ++i) {
                // Thousands of small structures share blocks of memory.
                if (blasStorage_.empty() || offset + compact[i] > blasStorage_.back().size) {
                    blasStorage_.push_back(context_.createBuffer(std::max(kBlockBytes, compact[i]),
                                                                 VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,
                                                                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT));
                    offset = 0;
                }
                blas_.push_back(createStructure(device, kBottomLevel, compact[i], blasStorage_.back(), offset));
                addresses.push_back(addressOf(device, blas_.back()));
                offset = alignUp(offset + compact[i], kAlignment);
                const VkCopyAccelerationStructureInfoKHR copy{
                    .sType = VK_STRUCTURE_TYPE_COPY_ACCELERATION_STRUCTURE_INFO_KHR,
                    .src = handles[i],
                    .dst = blas_.back(),
                    .mode = VK_COPY_ACCELERATION_STRUCTURE_MODE_COMPACT_KHR};
                vkrt.cmdCopyAccelerationStructure(commandBuffer, &copy);
            }
            finishStep(commandBuffer);
        });
    }
    return addresses;
}

void Renderer::createHardwareAccelerationStructures(const RenderGeometry &geometry, const Scene &scene) {
    const VkDevice device = context_.device();
    const std::vector<VkDeviceAddress> blasAddresses = buildMeshStructures(geometry.meshes);
    UploadBatch rtUpload{context_};

    std::vector<VkAccelerationStructureInstanceKHR> tlasInstances;
    for (std::uint32_t i = 0; const Instance &instance : scene.instances) {
        VkAccelerationStructureInstanceKHR &entry = tlasInstances.emplace_back();
        entry.transform = kIdentity;
        entry.instanceCustomIndex = i++;
        entry.mask = static_cast<std::uint8_t>(instance.mask);
        entry.instanceShaderBindingTableRecordOffset = 0;
        entry.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
        entry.accelerationStructureReference = blasAddresses.at(instance.mesh);
    }
    templates_ = tlasInstances;
    const auto initial = visibleInstances(FrameState{});
    std::ranges::copy(initial, tlasInstances.begin());
    tlasInstances_ =
        rtUpload.add(bytesOf(tlasInstances), VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR);

    const VkAccelerationStructureGeometryKHR tlasGeometry{
        .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR,
        .geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR,
        .geometry = {.instances = {.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR,
                                   .data = {.deviceAddress = tlasInstances_.address}}},
    };
    VkAccelerationStructureBuildGeometryInfoKHR tlasBuild{
        .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR,
        .type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR,
        .flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR |
                 VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR,
        .mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR,
        .geometryCount = 1,
        .pGeometries = &tlasGeometry};
    VkAccelerationStructureBuildRangeInfoKHR tlasRange{.primitiveCount =
                                                           static_cast<std::uint32_t>(tlasInstances.size())};
    VkAccelerationStructureBuildSizesInfoKHR tlasSizes{
        .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
    vkrt.getAccelerationStructureBuildSizes(device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &tlasBuild,
                                            &tlasRange.primitiveCount, &tlasSizes);
    tlasStorage_ = context_.createBuffer(tlasSizes.accelerationStructureSize,
                                         VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,
                                         VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    tlas_ = createStructure(device, VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR, tlasSizes.accelerationStructureSize,
                            tlasStorage_);
    tlasBuild.dstAccelerationStructure = tlas_;
    tlasRange.primitiveCount = static_cast<std::uint32_t>(initial.size());
    const VkDeviceSize scratchAlignment = std::max<VkDeviceSize>(
        1, context_.accelerationStructureProperties().minAccelerationStructureScratchOffsetAlignment);
    refitScratch_ =
        context_.createBuffer(std::max(tlasSizes.buildScratchSize, tlasSizes.updateScratchSize) + scratchAlignment,
                              VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    tlasBuild.scratchData.deviceAddress = alignUp<VkDeviceAddress>(refitScratch_.address, scratchAlignment);

    // ---- Shader binding table: raygen | miss, shadow miss | hit group --------
    const auto &properties = context_.rayTracingProperties();
    const std::uint32_t handleSize = properties.shaderGroupHandleSize;
    const std::uint32_t handleStride = alignUp(handleSize, std::max(1u, properties.shaderGroupHandleAlignment));
    const std::uint32_t baseAlignment = std::max(1u, properties.shaderGroupBaseAlignment);
    std::vector<std::byte> handles(std::size_t{kGroupCount} * handleSize);
    check(vkrt.getRayTracingShaderGroupHandles(device, programs_->rayTracing, 0, kGroupCount, handles.size(),
                                               handles.data()));

    raygenRegion_ = {.stride = alignUp(handleStride, baseAlignment), .size = alignUp(handleStride, baseAlignment)};
    missRegion_ = {.stride = handleStride, .size = alignUp(2 * handleStride, baseAlignment)};
    hitRegion_ = {.stride = handleStride, .size = alignUp(handleStride, baseAlignment)};
    std::vector<std::byte> table(raygenRegion_.size + missRegion_.size + hitRegion_.size);
    const auto place = [&](ShaderGroup group, VkDeviceSize offset) {
        std::ranges::copy_n(handles.begin() + std::ptrdiff_t{group} * handleSize, handleSize,
                            table.begin() + static_cast<std::ptrdiff_t>(offset));
    };
    place(kRaygen, 0);
    place(kMiss, raygenRegion_.size);
    place(kShadowMiss, raygenRegion_.size + handleStride);
    place(kHitGroup, raygenRegion_.size + missRegion_.size);

    shaderBindingTable_ = rtUpload.add(table, VK_BUFFER_USAGE_SHADER_BINDING_TABLE_BIT_KHR, baseAlignment);
    const VkDeviceAddress tableAddress = UploadBatch::dataAddress(shaderBindingTable_, baseAlignment);
    raygenRegion_.deviceAddress = tableAddress;
    missRegion_.deviceAddress = tableAddress + raygenRegion_.size;
    hitRegion_.deviceAddress = tableAddress + raygenRegion_.size + missRegion_.size;

    context_.submitAndWait([&](VkCommandBuffer commandBuffer) {
        rtUpload.record(commandBuffer);
        memoryBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, VK_ACCESS_SHADER_READ_BIT);

        const VkAccelerationStructureBuildRangeInfoKHR *tlasRangePointer = &tlasRange;
        vkrt.cmdBuildAccelerationStructures(commandBuffer, 1, &tlasBuild, &tlasRangePointer);

        memoryBarrier(commandBuffer,
                      VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                      VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR,
                      VK_PIPELINE_STAGE_RAY_TRACING_SHADER_BIT_KHR | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                      VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    });
    rtTlasValid_ = true;
}

void Renderer::createDescriptorSet() {
    const VkDevice device = context_.device();
    std::vector<VkDescriptorPoolSize> sizes{
        VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 12},
        VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4},
        VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 20},
    };
    if (context_.hasHardwareRayTracing())
        sizes.push_back(VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 2});

    const VkDescriptorPoolCreateInfo poolInfo{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
                                              .maxSets = 2,
                                              .poolSizeCount = static_cast<std::uint32_t>(sizes.size()),
                                              .pPoolSizes = sizes.data()};
    VkDescriptorPool pool = VK_NULL_HANDLE;
    check(vkCreateDescriptorPool(device, &poolInfo, nullptr, &pool));
    descriptorPool_ = {device, pool};

    const std::array<VkDescriptorSetLayout, 2> layouts{programs_->setLayout.get(), programs_->setLayout.get()};
    const VkDescriptorSetAllocateInfo allocateInfo{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
                                                   .descriptorPool = pool,
                                                   .descriptorSetCount = 2,
                                                   .pSetLayouts = layouts.data()};
    check(vkAllocateDescriptorSets(device, &allocateInfo, descriptorSets_.data()));

    const VkDescriptorBufferInfo waveInfo{waves_.buffer, 0, VK_WHOLE_SIZE}, lampInfo{lamps_.buffer, 0, VK_WHOLE_SIZE};
    const VkDescriptorBufferInfo vertices{vertices_.buffer, 0, VK_WHOLE_SIZE};
    const VkDescriptorBufferInfo indices{indices_.buffer, 0, VK_WHOLE_SIZE};
    const VkDescriptorBufferInfo instances{instances_.buffer, 0, VK_WHOLE_SIZE};
    const VkDescriptorBufferInfo skins{skins_.buffer, 0, VK_WHOLE_SIZE};
    const VkDescriptorBufferInfo hudInfo{hudBuffer_.buffer, 0, VK_WHOLE_SIZE};
    const VkDescriptorBufferInfo bvhNodesInfo{bvhNodes_.buffer, 0, VK_WHOLE_SIZE};
    const VkDescriptorBufferInfo bvhTrisInfo{bvhTris_.buffer, 0, VK_WHOLE_SIZE};
    const VkDescriptorBufferInfo bvhInstInfo{bvhInstances_.buffer, 0, VK_WHOLE_SIZE};

    const VkWriteDescriptorSetAccelerationStructureKHR sceneAs{
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR,
        .accelerationStructureCount = 1,
        .pAccelerationStructures = tlas_.address()};

    for (VkDescriptorSet set : descriptorSets_) {
        const auto write = [&](std::uint32_t binding, VkDescriptorType type, const VkDescriptorBufferInfo *buffer) {
            return VkWriteDescriptorSet{.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                                        .dstSet = set,
                                        .dstBinding = binding,
                                        .descriptorCount = 1,
                                        .descriptorType = type,
                                        .pBufferInfo = buffer};
        };
        std::vector<VkWriteDescriptorSet> writes{
            write(gpu::kBindingVertices, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &vertices),
            write(gpu::kBindingIndices, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &indices),
            write(gpu::kBindingInstances, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &instances),
            write(gpu::kBindingSkins, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &skins),
            write(gpu::kBindingHud, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &hudInfo),
            write(gpu::kBindingWaves, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &waveInfo),
            write(gpu::kBindingLamps, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &lampInfo),
            write(gpu::kBindingBvhNodes, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &bvhNodesInfo),
            write(gpu::kBindingBvhTris, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &bvhTrisInfo),
            write(gpu::kBindingBvhInstances, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &bvhInstInfo),
        };
        if (hardwareRtAvailable_ && tlas_.get() != VK_NULL_HANDLE) {
            auto asWrite = write(gpu::kBindingScene, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, nullptr);
            asWrite.pNext = &sceneAs;
            writes.push_back(asWrite);
        }
        vkUpdateDescriptorSets(device, static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
    }
}

void Renderer::createFrames() {
    const VkDevice device = context_.device();
    const VkCommandPoolCreateInfo poolInfo{.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                           .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
                                           .queueFamilyIndex = context_.queueFamily()};
    VkCommandPool pool = VK_NULL_HANDLE;
    check(vkCreateCommandPool(device, &poolInfo, nullptr, &pool));
    commandPool_ = {device, pool};

    std::array<VkCommandBuffer, kFramesInFlight> commandBuffers{};
    const VkCommandBufferAllocateInfo allocateInfo{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                                                   .commandPool = pool,
                                                   .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                                                   .commandBufferCount = kFramesInFlight};
    check(vkAllocateCommandBuffers(device, &allocateInfo, commandBuffers.data()));

    const VkSemaphoreCreateInfo semaphoreInfo{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    const VkFenceCreateInfo fenceInfo{.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
                                      .flags = VK_FENCE_CREATE_SIGNALED_BIT};
    for (std::uint32_t i = 0; i < kFramesInFlight; ++i) {
        Frame &frame = frames_[i];
        frame.commandBuffer = commandBuffers[i];
        VkSemaphore semaphore = VK_NULL_HANDLE;
        check(vkCreateSemaphore(device, &semaphoreInfo, nullptr, &semaphore));
        frame.imageAcquired = {device, semaphore};
        VkFence fence = VK_NULL_HANDLE;
        check(vkCreateFence(device, &fenceInfo, nullptr, &fence));
        frame.done = {device, fence};
    }
}

std::vector<VkAccelerationStructureInstanceKHR> Renderer::visibleInstances(const FrameState &state) const {
    const auto poses = renderScene_.visibleInstances(state);
    std::vector<VkAccelerationStructureInstanceKHR> visible;
    visible.reserve(poses.size());
    for (const auto &pose : poses) {
        auto instance = templates_[pose.index];
        std::memcpy(instance.transform.matrix, pose.transform.matrix, sizeof(instance.transform.matrix));
        visible.push_back(instance);
    }
    return visible;
}

void Renderer::updateScene(VkCommandBuffer cmd, const FrameState &state, bool rebuild) const {
    const auto entries = visibleInstances(state);
    constexpr auto build = VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
    constexpr auto asRead = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
    constexpr auto asWrite = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    memoryBarrier(cmd, build | VK_PIPELINE_STAGE_RAY_TRACING_SHADER_BIT_KHR,
                  VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, build | VK_PIPELINE_STAGE_TRANSFER_BIT,
                  asRead | asWrite | VK_ACCESS_TRANSFER_WRITE_BIT);
    constexpr std::size_t entrySize = sizeof(VkAccelerationStructureInstanceKHR);
    constexpr std::size_t perChunk = 65536 / entrySize;
    for (std::size_t i = 0; i < entries.size(); i += perChunk)
        vkCmdUpdateBuffer(cmd, tlasInstances_.buffer, i * entrySize, std::min(perChunk, entries.size() - i) * entrySize,
                          entries.data() + i);
    memoryBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, build, VK_ACCESS_SHADER_READ_BIT);
    VkAccelerationStructureGeometryKHR geo{
        .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR,
        .geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR,
        .geometry = {.instances = {.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR,
                                   .data = {.deviceAddress = tlasInstances_.address}}}};
    const auto alignment = std::max<VkDeviceSize>(
        1, context_.accelerationStructureProperties().minAccelerationStructureScratchOffsetAlignment);
    VkAccelerationStructureBuildGeometryInfoKHR update{
        .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR,
        .type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR,
        .flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR |
                 VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR,
        .mode =
            rebuild ? VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR : VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR,
        .srcAccelerationStructure = rebuild ? VK_NULL_HANDLE : tlas_.get(),
        .dstAccelerationStructure = tlas_,
        .geometryCount = 1,
        .pGeometries = &geo,
        .scratchData = {.deviceAddress = alignUp<VkDeviceAddress>(refitScratch_.address, alignment)}};
    VkAccelerationStructureBuildRangeInfoKHR range{.primitiveCount = static_cast<std::uint32_t>(entries.size())};
    const auto *rangePtr = &range;
    vkrt.cmdBuildAccelerationStructures(cmd, 1, &update, &rangePtr);
    memoryBarrier(cmd, build, asWrite, VK_PIPELINE_STAGE_RAY_TRACING_SHADER_BIT_KHR, asRead);
}

std::uint32_t Renderer::updateSoftwareTlas(VkCommandBuffer cmd, const Frame &frame,
                                           std::span<const InstancePose> poses) const {
    const BvhFrameTlas tlas = bvh_.buildTlas(level_, poses);
    if (tlas.root == gpu::kInvalidBvhIndex)
        return gpu::kInvalidBvhIndex;

    const std::size_t nodeCount = std::min(tlas.nodes.size(), capacity_.nodes);
    const std::size_t instCount = std::min(tlas.instances.size(), capacity_.instances);
    const VkDeviceSize nodeBytes = nodeCount * sizeof(gpu::BvhNode);
    const VkDeviceSize instBytes = instCount * sizeof(gpu::BvhInstance);
    const VkDeviceSize instSrcOffset = capacity_.nodes * sizeof(gpu::BvhNode);

    auto *dst = static_cast<std::byte *>(frame.bvhStaging.mapped);
    if (nodeBytes > 0)
        std::memcpy(dst, tlas.nodes.data(), nodeBytes);
    if (instBytes > 0)
        std::memcpy(dst + instSrcOffset, tlas.instances.data(), instBytes);

    memoryBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_ACCESS_TRANSFER_WRITE_BIT);
    if (nodeBytes > 0) {
        const VkBufferCopy copyNodes{.srcOffset = 0, .dstOffset = staticBvhNodesBytes_, .size = nodeBytes};
        vkCmdCopyBuffer(cmd, frame.bvhStaging.buffer, bvhNodes_.buffer, 1, &copyNodes);
    }
    if (instBytes > 0) {
        const VkBufferCopy copyInst{.srcOffset = instSrcOffset, .dstOffset = 0, .size = instBytes};
        vkCmdCopyBuffer(cmd, frame.bvhStaging.buffer, bvhInstances_.buffer, 1, &copyInst);
    }
    memoryBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                  VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
    return tlas.root;
}

void Renderer::captureBmp(const std::filesystem::path &path, Thumbnail *preview) const {
    const VkDeviceSize bytes = VkDeviceSize{displayExtent_.width} * displayExtent_.height * 4;
    const Buffer staging =
        context_.createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    context_.submitAndWait([&](VkCommandBuffer cmd) {
        auto ready = imageBarrier(output_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_MEMORY_WRITE_BIT,
                                  VK_ACCESS_TRANSFER_READ_BIT);
        pipelineImageBarriers(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, {&ready, 1});
        VkBufferImageCopy copy{.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                               .imageExtent = {displayExtent_.width, displayExtent_.height, 1}};
        vkCmdCopyImageToBuffer(cmd, output_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, staging.buffer, 1, &copy);
        memoryBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                      VK_ACCESS_HOST_READ_BIT);
    });
    if (preview) {
        preview->sample(staging.mapped, displayExtent_.width, displayExtent_.height, displayExtent_.width * 4, false);
        return;
    }
    constexpr DWORD headerBytes = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    const BITMAPFILEHEADER file{.bfType = 0x4d42, // "BM"
                                .bfSize = headerBytes + static_cast<DWORD>(bytes),
                                .bfOffBits = headerBytes};
    const BITMAPINFOHEADER info{.biSize = sizeof(BITMAPINFOHEADER),
                                .biWidth = static_cast<LONG>(displayExtent_.width),
                                .biHeight = -static_cast<LONG>(displayExtent_.height),
                                .biPlanes = 1,
                                .biBitCount = 32};
    const std::span pixels{static_cast<std::uint8_t *>(staging.mapped), static_cast<std::size_t>(bytes)};
    for (std::size_t i = 0; i < pixels.size(); i += 4)
        std::swap(pixels[i], pixels[i + 2]);
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(&file), sizeof(file));
    out.write(reinterpret_cast<const char *>(&info), sizeof(info));
    out.write(reinterpret_cast<const char *>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
    if (!out)
        throw std::runtime_error(std::format("Could not write frame capture {}", displayPath(path)));
}

// ---- Window & render-scale targets -------------------------------------------

bool Renderer::rebuildSwapchain(VkExtent2D windowSize, std::uint32_t renderScale) {
    giveBackImage();
    check(vkDeviceWaitIdle(context_.device()));
    if (!swapchain_.recreate(windowSize, vsync_))
        return false;
    swapchainValid_ = true;
    windowSize_ = windowSize;

    const VkExtent2D display = swapchain_.extent();
    const VkExtent2D trace = scaledTraceExtent(display, renderScale);
    bool changed = false;
    if (display != displayExtent_) {
        createDisplayImages(display);
        changed = true;
    }
    if (trace != traceExtent_) {
        createTraceImages(trace);
        changed = true;
    }
    if (changed) {
        updateImageDescriptors();
        resetAccumulation();
    }
    return true;
}

void Renderer::createDisplayImages(VkExtent2D extent) {
    output_ = context_.createImage(extent, kOutputFormat, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    for (Image &hist : history_)
        hist = context_.createImage(extent, kHistoryFormat, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    displayExtent_ = extent;
    hasPreviousView_ = false;

    context_.submitAndWait([&](VkCommandBuffer commandBuffer) {
        const std::array initialize{
            imageBarrier(history_[0].image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0,
                         VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT),
            imageBarrier(history_[1].image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0,
                         VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT),
        };
        pipelineImageBarriers(commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                              initialize);
    });
}

void Renderer::createTraceImages(VkExtent2D extent) {
    accumulation_ = context_.createImage(extent, kAccumulationFormat, VK_IMAGE_USAGE_STORAGE_BIT);
    guide_ = context_.createImage(extent, kAccumulationFormat, VK_IMAGE_USAGE_STORAGE_BIT);
    // Its layers take 88 bytes a pixel: until indirect light is first asked for, they are a placeholder.
    light_ = context_.createImage(wantsLight_ ? extent : VkExtent2D{1, 1}, kHistoryFormat,
                                  VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, gpu::kLightLayers);
    lightReady_ = wantsLight_;
    // The largest level on the left, the others stacked beside it, and a last pixel for the exposure.
    const auto level = [&](std::uint32_t size, std::uint32_t n) { return gpu::glowSize(size, n); };
    glow_ = context_.createImage(
        {level(extent.width, 0) + level(extent.width, 1) + 4, level(extent.height, 0) + 16}, kHistoryFormat,
        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    lightGathered_ = false;
    traceExtent_ = extent;

    const VkPipelineStageFlags dstStage =
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
        (hardwareRtAvailable_ ? VK_PIPELINE_STAGE_RAY_TRACING_SHADER_BIT_KHR : 0u);
    context_.submitAndWait([&](VkCommandBuffer commandBuffer) {
        constexpr VkAccessFlags kShader = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        const std::array initialize{
            imageBarrier(accumulation_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0, kShader),
            imageBarrier(guide_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0, kShader),
            imageBarrier(light_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0,
                         VK_ACCESS_TRANSFER_WRITE_BIT),
            imageBarrier(glow_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0,
                         VK_ACCESS_TRANSFER_WRITE_BIT),
        };
        pipelineImageBarriers(commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                              dstStage | VK_PIPELINE_STAGE_TRANSFER_BIT, initialize);
        // The gaps between the levels are filtered along with their borders and must not hold anything odd.
        constexpr VkClearColorValue kBlack{};
        constexpr VkImageSubresourceRange kAll{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS};
        for (const VkImage image : {light_.image.get(), glow_.image.get()})
            vkCmdClearColorImage(commandBuffer, image, VK_IMAGE_LAYOUT_GENERAL, &kBlack, 1, &kAll);
        memoryBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, dstStage, kShader);
    });
}

void Renderer::updateImageDescriptors() {
    const VkDescriptorImageInfo output{.imageView = output_.view, .imageLayout = VK_IMAGE_LAYOUT_GENERAL};
    const VkDescriptorImageInfo guide{.imageView = guide_.view, .imageLayout = VK_IMAGE_LAYOUT_GENERAL};
    const VkDescriptorImageInfo accumulation{.imageView = accumulation_.view, .imageLayout = VK_IMAGE_LAYOUT_GENERAL};
    const VkDescriptorImageInfo light{.imageView = light_.view, .imageLayout = VK_IMAGE_LAYOUT_GENERAL};
    const VkDescriptorImageInfo glow{
        .sampler = programs_->historySampler, .imageView = glow_.view, .imageLayout = VK_IMAGE_LAYOUT_GENERAL};

    for (std::uint32_t ping = 0; ping < 2; ++ping) {
        const VkDescriptorSet set = descriptorSets_[ping];
        const VkDescriptorImageInfo histIn{.sampler = programs_->historySampler,
                                           .imageView = history_[ping].view,
                                           .imageLayout = VK_IMAGE_LAYOUT_GENERAL};
        const VkDescriptorImageInfo histOut{.imageView = history_[ping ^ 1u].view,
                                            .imageLayout = VK_IMAGE_LAYOUT_GENERAL};
        const auto write = [&](std::uint32_t binding, VkDescriptorType type, const VkDescriptorImageInfo *image) {
            return VkWriteDescriptorSet{.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                                        .dstSet = set,
                                        .dstBinding = binding,
                                        .descriptorCount = 1,
                                        .descriptorType = type,
                                        .pImageInfo = image};
        };
        const std::array writes{
            write(gpu::kBindingOutput, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &output),
            write(gpu::kBindingAccumulation, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &accumulation),
            write(gpu::kBindingGuide, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &guide),
            write(gpu::kBindingHistoryIn, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &histIn),
            write(gpu::kBindingHistoryOut, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &histOut),
            write(gpu::kBindingLight, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &light),
            write(gpu::kBindingGlowIn, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &glow),
            write(gpu::kBindingGlowOut, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &glow),
        };
        vkUpdateDescriptorSets(context_.device(), static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
    }
}

// ---- Frame -------------------------------------------------------------------

void Renderer::await() {
    constexpr std::uint64_t patience = 100'000'000; // nanoseconds
    // Errors are left to render(), whose caller can fall back to the compute tracer.
    const Frame &frame = frames_[frameIndex_ % kFramesInFlight];
    const VkDevice device = context_.device();
    if (vkWaitForFences(device, 1, frame.done.address(), VK_TRUE, UINT64_MAX) != VK_SUCCESS || !swapchainValid_ ||
        acquired_)
        return;
    std::uint32_t image = 0;
    const VkResult result =
        vkAcquireNextImageKHR(device, swapchain_.handle(), patience, frame.imageAcquired, VK_NULL_HANDLE, &image);
    if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR)
        acquired_ = image;
    else if (result == VK_ERROR_OUT_OF_DATE_KHR)
        swapchainValid_ = false;
}

// An image that is not going to be drawn on after all: nothing but a wait uses up its semaphore.
void Renderer::giveBackImage() noexcept {
    if (!std::exchange(acquired_, std::nullopt))
        return;
    const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    const VkSemaphore semaphore = frames_[frameIndex_ % kFramesInFlight].imageAcquired;
    const VkSubmitInfo submit{.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                              .waitSemaphoreCount = 1,
                              .pWaitSemaphores = &semaphore,
                              .pWaitDstStageMask = &stage};
    vkQueueSubmit(context_.queue(), 1, &submit, VK_NULL_HANDLE);
}

bool Renderer::render(const CameraView &view, VkExtent2D windowSize, const FrameState &state) {
    if (windowSize.width == 0 || windowSize.height == 0)
        return false; // minimised
    wantsLight_ = wantsLight_ || (state.flags & kRayLight) != 0;
    if ((!swapchainValid_ || windowSize != windowSize_) && !rebuildSwapchain(windowSize, state.renderScale))
        return false;
    if (const VkExtent2D desiredTrace = scaledTraceExtent(displayExtent_, state.renderScale);
        desiredTrace != traceExtent_ || lightReady_ != wantsLight_) {
        check(vkDeviceWaitIdle(context_.device()));
        createTraceImages(desiredTrace);
        updateImageDescriptors();
        resetAccumulation();
        hasPreviousView_ = false;
    }

    const VkDevice device = context_.device();
    // The compute tracer was chosen for the first time on a GPU that started with hardware ray tracing.
    if ((state.flags & kComputeBvh) != 0 && !softwareBvhReady_) {
        check(vkDeviceWaitIdle(device));
        uploadSoftwareBvh();
        bindSoftwareBvh();
    }
    const Frame &frame = frames_[frameIndex_ % kFramesInFlight];
    check(vkWaitForFences(device, 1, frame.done.address(), VK_TRUE, UINT64_MAX));

    if (!acquired_) {
        std::uint32_t image = 0;
        const VkResult acquired =
            vkAcquireNextImageKHR(device, swapchain_.handle(), UINT64_MAX, frame.imageAcquired, VK_NULL_HANDLE, &image);
        if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
            swapchainValid_ = false;
            return false;
        }
        if (acquired != VK_SUBOPTIMAL_KHR)
            check(acquired);
        acquired_ = image;
    }
    const std::uint32_t imageIndex = *acquired_;

    check(vkResetFences(device, 1, frame.done.address()));
    check(vkResetCommandBuffer(frame.commandBuffer, 0));
    record(frame, imageIndex, view, state);

    const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    const VkSemaphore waitSemaphore = frame.imageAcquired;
    const VkSemaphore renderFinished = swapchain_.renderFinished(imageIndex);
    const VkSubmitInfo submit{.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                              .waitSemaphoreCount = 1,
                              .pWaitSemaphores = &waitSemaphore,
                              .pWaitDstStageMask = &waitStage,
                              .commandBufferCount = 1,
                              .pCommandBuffers = &frame.commandBuffer,
                              .signalSemaphoreCount = 1,
                              .pSignalSemaphores = &renderFinished};
    check(vkQueueSubmit(context_.queue(), 1, &submit, frame.done));
    acquired_.reset();

    const VkSwapchainKHR swapchain = swapchain_.handle();
    const VkPresentInfoKHR present{.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
                                   .waitSemaphoreCount = 1,
                                   .pWaitSemaphores = &renderFinished,
                                   .swapchainCount = 1,
                                   .pSwapchains = &swapchain,
                                   .pImageIndices = &imageIndex};
    const VkResult presented = vkQueuePresentKHR(context_.queue(), &present);
    if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR) {
        swapchainValid_ = false;
    } else {
        check(presented);
    }

    previous_ = state;
    previousView_ = view;
    hasPreviousView_ = true;
    waveTick_ += state.waveSteps;
    ++frameIndex_;
    ++accumulatedFrames_;
    return true;
}

void Renderer::record(const Frame &frame, std::uint32_t imageIndex, const CameraView &view, const FrameState &state) {
    const VkCommandBuffer commandBuffer = frame.commandBuffer;
    const VkCommandBufferBeginInfo beginInfo{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                             .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    check(vkBeginCommandBuffer(commandBuffer, &beginInfo));

    const std::uint32_t ping = static_cast<std::uint32_t>(frameIndex_ & 1u);
    const VkDescriptorSet activeSet = descriptorSets_[ping];

    const bool useComputeBvh = !hardwareRtAvailable_ || (state.flags & kComputeBvh) != 0;
    std::uint32_t tlasRoot = gpu::kInvalidBvhIndex;
    if (useComputeBvh) {
        rtTlasValid_ = false;
        if (const auto poses = renderScene_.changedSoftwarePoses(state))
            softwareTlasRoot_ = updateSoftwareTlas(commandBuffer, frame, *poses);
        tlasRoot = softwareTlasRoot_;
    } else {
        const auto inputs = renderScene_.poseInputs(state);
        const bool relisted = !rtTlasValid_ || !rtInputs_ || inputs.revision != rtInputs_->revision ||
                              inputs.brokenLights != rtInputs_->brokenLights ||
                              inputs.openPods != rtInputs_->openPods ||
                              RenderScene::sectorsInView(state) != RenderScene::sectorsInView(previous_);
        if (relisted || rtInputs_ != inputs) {
            updateScene(commandBuffer, state, relisted);
            rtInputs_ = inputs;
        }
        rtTlasValid_ = true;
    }

    const VkPipelineStageFlags traceStage =
        useComputeBvh ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_RAY_TRACING_SHADER_BIT_KHR;
    const VkPipelineStageFlags prevTraceStages =
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
        (context_.hasHardwareRayTracing() ? VK_PIPELINE_STAGE_RAY_TRACING_SHADER_BIT_KHR : 0u);

    const std::array beforeTrace{
        imageBarrier(guide_.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_SHADER_READ_BIT,
                     VK_ACCESS_SHADER_WRITE_BIT),
        imageBarrier(output_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0, VK_ACCESS_SHADER_WRITE_BIT),
        imageBarrier(accumulation_.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                     VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT),
        imageBarrier(light_.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                     VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT),
        imageBarrier(history_[ping].image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT),
        imageBarrier(history_[ping ^ 1u].image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT),
    };
    pipelineImageBarriers(commandBuffer, prevTraceStages | VK_PIPELINE_STAGE_TRANSFER_BIT,
                          traceStage | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, beforeTrace);

    gpu::HudPacket packet = hudPacket(view, state, level_);
    const bool pathTraced = (state.flags & kPathTraced) != 0;
    const std::uint32_t effectiveAa =
        pathTraced ? 0u : (traceExtent_ != displayExtent_ ? 2u : state.aaMode);
    const bool cameraCut = !hasPreviousView_ || length(view.eye - previousView_.eye) > 2.5f ||
                           dot(normalize(view.forward), normalize(previousView_.forward)) < .25f ||
                           ((state.flags ^ previous_.flags) & kPathTraced) != 0;
    const CameraView &prevCam = cameraCut ? view : previousView_;
    packet.prevEye = {prevCam.eye.x, prevCam.eye.y, prevCam.eye.z, 0.f};
    packet.prevForward = {prevCam.forward.x, prevCam.forward.y, prevCam.forward.z, 0.f};
    packet.prevRight = {prevCam.right.x, prevCam.right.y, prevCam.right.z, 0.f};
    packet.prevUp = {prevCam.up.x, prevCam.up.y, prevCam.up.z, 0.f};

    float jx = 0.f, jy = 0.f;
    if (effectiveAa == 2u) {
        const std::uint32_t phases = traceExtent_ != displayExtent_ ? 32u : 16u;
        const std::uint32_t phase = 1u + static_cast<std::uint32_t>(frameIndex_ % phases);
        jx = halton(phase, 2u) - .5f;
        jy = halton(phase, 3u) - .5f;
    }
    packet.temporal = {jx, jy, static_cast<float>(effectiveAa), !cameraCut && effectiveAa == 2u ? 1.f : 0.f};
    // Path tracing and stills through a lens gather all of their light in the picture itself.
    const bool smoothLight = !pathTraced && state.dofAperture <= 0.f && (state.flags & kRayLight) != 0;
    constexpr float kAdaptationRate = 1.4f; // of the exposure, 1/s
    packet.lighting = {lightGathered_ && !cameraCut ? 1.f : 0.f,
                       cameraCut ? 1.f : 1.f - std::exp(-kAdaptationRate * state.seconds), 0.f, 0.f};

    memoryBarrier(commandBuffer, prevTraceStages | VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_ACCESS_TRANSFER_WRITE_BIT);
    vkCmdUpdateBuffer(commandBuffer, hudBuffer_.buffer, 0, sizeof(packet), &packet);
    memoryBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, prevTraceStages,
                  VK_ACCESS_SHADER_READ_BIT);

    auto constants =
        renderScene_.constants(view, state, accumulatedFrames_, static_cast<unsigned>(frameIndex_), waveTick_);
    constants.state.w = tlasRoot;
    const VkShaderStageFlags pushStages =
        VK_SHADER_STAGE_COMPUTE_BIT | (context_.hasHardwareRayTracing() ? VK_SHADER_STAGE_RAYGEN_BIT_KHR : 0u);
    const auto push = [&] {
        vkCmdPushConstants(commandBuffer, programs_->layout, pushStages, 0, sizeof(constants), &constants);
    };
    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, programs_->layout, 0, 1, &activeSet, 0,
                            nullptr);
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, programs_->wave);
    for (std::uint32_t i = 0; i < state.waveSteps; ++i) {
        memoryBarrier(commandBuffer, prevTraceStages, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
        constants.counters.z = waveTick_ + i;
        if (i > 0)
            constants.splash.z = 0;
        push();
        vkCmdDispatch(commandBuffer, (gpu::kWaveX + 7) / 8, (gpu::kWaveZ + 7) / 8, 1);
    }
    memoryBarrier(commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, traceStage,
                  VK_ACCESS_SHADER_READ_BIT);
    constants.counters.z = waveTick_ + state.waveSteps;
    push();

    if (useComputeBvh) {
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, programs_->bvh);
        vkCmdDispatch(commandBuffer, (traceExtent_.width + 7) / 8, (traceExtent_.height + 7) / 8, 1);
    } else {
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR, programs_->rayTracing);
        vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR, programs_->layout, 0, 1,
                                &activeSet, 0, nullptr);
        vkrt.cmdTraceRays(commandBuffer, &raygenRegion_, &missRegion_, &hitRegion_, &callableRegion_,
                          traceExtent_.width, traceExtent_.height, 1);
    }

    // The passes over the traced picture. Each of them reads its number from the field of the wave tick and works on
    // what the one before it has written.
    VkPipelineStageFlags writer = traceStage;
    const auto pass = [&](VkPipeline pipeline, std::uint32_t number, std::uint32_t width, std::uint32_t height) {
        constexpr VkAccessFlags kBoth = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        memoryBarrier(commandBuffer, std::exchange(writer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT),
                      VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, kBoth);
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
        constants.counters.z = number;
        push();
        vkCmdDispatch(commandBuffer, (width + 7) / 8, (height + 7) / 8, 1);
    };
    if (smoothLight)
        for (std::uint32_t i = 0; i < gpu::kLightPasses; ++i)
            pass(programs_->light, i, traceExtent_.width, traceExtent_.height);
    lightGathered_ = smoothLight;
    // The glow shrinks the picture level by level, grows it again and ends with the exposure.
    constexpr std::uint32_t kLastLevel = gpu::kGlowLevels - 1;
    for (std::uint32_t i = 0; i <= 2 * kLastLevel; ++i) {
        const std::uint32_t level = i <= kLastLevel ? i : 2 * kLastLevel - i;
        pass(programs_->glow, i, gpu::glowSize(traceExtent_.width, level), gpu::glowSize(traceExtent_.height, level));
    }
    pass(programs_->glow, 2 * kLastLevel + 1, 1, 1);

    memoryBarrier(commandBuffer, writer, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                  VK_ACCESS_SHADER_READ_BIT);
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, programs_->display);
    vkCmdDispatch(commandBuffer, (displayExtent_.width + 7) / 8, (displayExtent_.height + 7) / 8, 1);

    const VkImage target = swapchain_.image(imageIndex);
    const std::array beforeBlit{
        imageBarrier(output_.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT),
        imageBarrier(target, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                     VK_ACCESS_TRANSFER_WRITE_BIT),
    };
    pipelineImageBarriers(commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                          VK_PIPELINE_STAGE_TRANSFER_BIT, beforeBlit);

    const VkOffset3D corner{static_cast<std::int32_t>(displayExtent_.width),
                            static_cast<std::int32_t>(displayExtent_.height), 1};
    const VkImageBlit region{.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                             .srcOffsets = {{0, 0, 0}, corner},
                             .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                             .dstOffsets = {{0, 0, 0}, corner}};
    vkCmdBlitImage(commandBuffer, output_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region, VK_FILTER_NEAREST);

    const auto toPresent = imageBarrier(target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                                        VK_ACCESS_TRANSFER_WRITE_BIT, 0);
    pipelineImageBarriers(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                          {&toPresent, 1});
    check(vkEndCommandBuffer(commandBuffer));
}
