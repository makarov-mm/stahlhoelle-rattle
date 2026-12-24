#pragma once
// Hardware ray tracer with automatic fallback to a software BVH compute ray tracer, temporal AA and upscaling.

#include "shaders/shared.h"
#include "render/Bvh.h"
#include "core/Camera.h"
#include "render/Hud.h"
#include "render/RenderScene.h"
#include "render/vulkan/Swapchain.h"
#include "render/vulkan/Vulkan.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class VulkanContext;
struct VulkanPipelines;

class Renderer {
  public:
    // `progress`, if given, is called now and then with the share of the setup that is done, 0 .. 1.
    Renderer(VulkanContext &context, const Scene &scene, const std::filesystem::path &shaderDirectory,
             std::function<void(float)> progress = {});
    ~Renderer();
    Renderer(const Renderer &) = delete;
    Renderer &operator=(const Renderer &) = delete;

    // Waits until the next frame can be drawn. To be called before the input is read: the frame then answers to what
    // the player does now, and not to what he did before the wait.
    void await();
    // Traces one frame, resolves temporal AA / upscaling and presents it.
    bool render(const CameraView &view, VkExtent2D windowSize, const FrameState &state);
    void captureBmp(const std::filesystem::path &path, Thumbnail *preview = nullptr) const;

    void resetAccumulation() { accumulatedFrames_ = 0; }
    void resetHistory() { hasPreviousView_ = false; }
    void setVsync(bool on) {
        if (vsync_ != on) {
            vsync_ = on;
            swapchainValid_ = false;
        }
    }
    [[nodiscard]] bool hardwareRtAvailable() const { return hardwareRtAvailable_; }
    [[nodiscard]] bool consumeFallbackNotice() { return std::exchange(fellBackToCompute_, false); }
    [[nodiscard]] std::uint32_t samplesPerPixel() const { return accumulatedFrames_; }

  private:
    static constexpr std::uint32_t kFramesInFlight = 2;

    struct Frame {
        VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
        UniqueSemaphore imageAcquired;
        UniqueFence done;
        Buffer bvhStaging;
    };

    void createPipeline(const std::filesystem::path &shaderDirectory);
    void createSceneResources(const Scene &scene);
    // The buffers of the compute tracer take from half a gigabyte to a gigabyte and a half: where hardware ray tracing
    // works they are placeholders until the compute tracer is first chosen.
    void uploadSoftwareBvh();
    void bindSoftwareBvh() const;
    [[nodiscard]] std::vector<VkDeviceAddress> buildMeshStructures(const std::vector<MeshRange> &meshes);
    void createHardwareAccelerationStructures(const RenderGeometry &geometry, const Scene &scene);
    void releaseHardwareRt() noexcept;
    void createDescriptorSet();
    void createFrames();
    bool rebuildSwapchain(VkExtent2D windowSize, std::uint32_t renderScale);
    void giveBackImage() noexcept;
    void createDisplayImages(VkExtent2D extent);
    void createTraceImages(VkExtent2D extent);
    void updateImageDescriptors();
    void updateScene(VkCommandBuffer cmd, const FrameState &state, bool rebuild) const;
    [[nodiscard]] std::uint32_t updateSoftwareTlas(VkCommandBuffer cmd, const Frame &frame,
                                                   std::span<const InstancePose> poses) const;
    [[nodiscard]] std::vector<VkAccelerationStructureInstanceKHR> visibleInstances(const FrameState &state) const;
    void record(const Frame &frame, std::uint32_t imageIndex, const CameraView &view, const FrameState &state);

    const VulkanContext &context_;
    Buffer waves_, lamps_, hudBuffer_; // hudBuffer_: gpu::HudPacket
    const Scene &level_;
    RenderScene renderScene_;
    BvhScene bvh_;
    std::function<void(float)> progress_; // only while the constructor runs
    std::uint32_t waveTick_{};

    // Scene: shared vertex/index buffers, software BVH buffers, and optional hardware BLAS/TLAS.
    Buffer vertices_, skins_; // skins_: the texels of all models
    Buffer indices_;
    Buffer instances_;
    Buffer bvhNodes_, bvhTris_, bvhInstances_;
    VkDeviceSize staticBvhNodesBytes_ = 0;
    TlasCapacity capacity_{};

    std::vector<Buffer> blasStorage_;
    std::vector<UniqueAccelerationStructure> blas_;
    Buffer tlasStorage_;
    UniqueAccelerationStructure tlas_;
    Buffer tlasInstances_, refitScratch_;
    std::vector<VkAccelerationStructureInstanceKHR> templates_; // one per scene instance, at rest
    FrameState previous_{};                                     // state of the last frame presented
    std::optional<RenderScene::PoseInputs> rtInputs_;
    CameraView previousView_{};
    bool hasPreviousView_ = false;
    bool rtTlasValid_ = false;
    bool softwareBvhReady_ = false;
    std::uint32_t softwareTlasRoot_ = gpu::kInvalidBvhIndex;
    bool hardwareRtAvailable_ = false;
    bool fellBackToCompute_ = false;

    // Pipelines, sampler and ping-pong descriptor sets.
    std::shared_ptr<VulkanPipelines> programs_;
    Buffer shaderBindingTable_;
    VkStridedDeviceAddressRegionKHR raygenRegion_{};
    VkStridedDeviceAddressRegionKHR missRegion_{};
    VkStridedDeviceAddressRegionKHR hitRegion_{};
    VkStridedDeviceAddressRegionKHR callableRegion_{};
    UniqueDescriptorPool descriptorPool_;
    std::array<VkDescriptorSet, 2> descriptorSets_{};

    // Presentation (native displayExtent_) and internal ray-tracing targets (traceExtent_).
    Swapchain swapchain_;
    bool swapchainValid_ = false;
    std::optional<std::uint32_t> acquired_; // image of the swapchain that waits for the next frame
    bool vsync_ = true;
    VkExtent2D windowSize_{};
    Image output_;                 // rgba8, native displayExtent_; blitted to the swapchain
    std::array<Image, 2> history_; // rgba16f ping-pong temporal history, native displayExtent_
    Image guide_;                  // rgba32f first-hit data, scaled traceExtent_
    Image light_;                  // rgba16f layers of light.comp: bounced light and haze, scaled traceExtent_
    Image glow_;                   // rgba16f levels of glow.comp side by side
    bool wantsLight_ = false, lightReady_ = false; // indirect light has been asked for; light_ has its full size
    bool lightGathered_ = false;                   // light_ holds what the last frame has gathered
    Image accumulation_;           // rgba32f ray-traced HDR, scaled traceExtent_
    VkExtent2D displayExtent_{};
    VkExtent2D traceExtent_{};

    UniqueCommandPool commandPool_;
    std::array<Frame, kFramesInFlight> frames_;
    std::uint64_t frameIndex_ = 0;
    std::uint32_t accumulatedFrames_ = 0;
};
