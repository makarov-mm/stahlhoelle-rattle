#pragma once
// Instance, surface, GPU selection, logical device and resource helpers.

#include "render/vulkan/Vulkan.h"

#include <concepts>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>

struct VulkanPipelines;

class VulkanContext {
  public:
    VulkanContext(HINSTANCE instance, HWND window, bool allowHardwareRt = true);
    VulkanContext(const VulkanContext &) = delete;
    VulkanContext &operator=(const VulkanContext &) = delete;

    [[nodiscard]] VkPhysicalDevice physicalDevice() const { return physicalDevice_; }
    [[nodiscard]] VkDevice device() const { return device_.get(); }
    [[nodiscard]] VkSurfaceKHR surface() const { return surface_; }
    [[nodiscard]] VkQueue queue() const { return queue_; }
    [[nodiscard]] std::uint32_t queueFamily() const { return queueFamily_; }
    [[nodiscard]] const std::string &deviceName() const { return deviceName_; }
    // Identifies the GPU and its driver version; a driver update yields a new key.
    [[nodiscard]] const std::string &deviceKey() const { return deviceKey_; }
    [[nodiscard]] bool hasHardwareRayTracing() const { return hardwareRayTracing_; }
    [[nodiscard]] bool fellBackToCompute() const { return fellBackToCompute_; }
    // A discrete GPU with room for the full characters, which bring a level to about 3 GB.
    [[nodiscard]] bool ampleVideoMemory() const { return ampleVideoMemory_; }
    [[nodiscard]] const VkPhysicalDeviceRayTracingPipelinePropertiesKHR &rayTracingProperties() const {
        return rayTracingProperties_;
    }
    [[nodiscard]] const VkPhysicalDeviceAccelerationStructurePropertiesKHR &accelerationStructureProperties() const {
        return accelerationStructureProperties_;
    }

    void openPipelineCache(const std::filesystem::path &file);
    [[nodiscard]] VkPipelineCache pipelineCache() const { return pipelineCache_.get(); }
    void savePipelineCache() const;

    // Device addresses are requested only when hardware ray tracing is active.
    [[nodiscard]] Buffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                                      VkMemoryPropertyFlags properties) const;
    // A device-local 2D image with a colour view; one of several layers is seen as an array.
    [[nodiscard]] Image createImage(VkExtent2D extent, VkFormat format, VkImageUsageFlags usage,
                                    std::uint32_t layers = 1) const;

    // Records commands with `record`, submits them and waits until they finish.
    template <std::invocable<VkCommandBuffer> Record> void submitAndWait(Record &&record) const {
        beginCommands();
        std::invoke(std::forward<Record>(record), commandBuffer_);
        submitCommandsAndWait();
    }

  private:
    void createInstance();
    void pickPhysicalDevice(bool allowHardwareRt);
    void createDevice();
    void beginCommands() const;
    void submitCommandsAndWait() const;
    [[nodiscard]] UniqueMemory allocate(const VkMemoryRequirements &requirements, VkMemoryPropertyFlags properties,
                                        bool deviceAddress) const;

    UniqueInstance instance_;
    UniqueDebugMessenger debugMessenger_;
    UniqueSurface surface_;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    std::string deviceName_;
    std::string deviceKey_;
    bool hardwareRayTracing_ = false;
    bool fellBackToCompute_ = false;
    bool ampleVideoMemory_ = false;
    VkPhysicalDeviceMemoryProperties memoryProperties_{};
    VkPhysicalDeviceRayTracingPipelinePropertiesKHR rayTracingProperties_{};
    VkPhysicalDeviceAccelerationStructurePropertiesKHR accelerationStructureProperties_{};
    std::uint32_t queueFamily_ = 0;
    UniqueDevice device_;
    UniquePipelineCache pipelineCache_;
    std::filesystem::path cacheFile_;
    // Compiled once per device. Destroy the pipelines before their Vulkan device.
    friend class Renderer;
    std::shared_ptr<VulkanPipelines> programs_;
    VkQueue queue_ = VK_NULL_HANDLE;
    UniqueCommandPool commandPool_;
    VkCommandBuffer commandBuffer_ = VK_NULL_HANDLE; // for submitAndWait()
};
