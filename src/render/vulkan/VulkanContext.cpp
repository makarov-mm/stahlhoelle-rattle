#include "render/vulkan/VulkanContext.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <format>
#include <fstream>
#include <optional>
#include <print>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {

constexpr const char *kValidationLayer = "VK_LAYER_KHRONOS_validation";
#ifdef NDEBUG
constexpr bool kWantValidation = false;
#else
constexpr bool kWantValidation = true;
#endif

constexpr std::array kRtDeviceExtensions{
    VK_KHR_SWAPCHAIN_EXTENSION_NAME,
    VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME,
    VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME,
    VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME,
};

// A level with the full characters takes about 3 GB by estimate: 20 million triangles in compacted structures, their
// vertices and the skins. It wants a card of 8 GB, which reports a little less than that, and hardware ray tracing: the
// structures of the compute tracer are larger and take the processor a while to build.
constexpr VkDeviceSize kAmpleVideoMemory = VkDeviceSize{7168} << 20;

constexpr std::array kComputeDeviceExtensions{
    VK_KHR_SWAPCHAIN_EXTENSION_NAME,
};

// Called from inside the Vulkan loader: must not throw, hence fprintf.
VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT,
                                             const VkDebugUtilsMessengerCallbackDataEXT *data, void *) {
    std::fprintf(stderr, "[Vulkan] %s\n", data->pMessage);
    return VK_FALSE;
}

bool hasInstanceLayer(std::string_view name) {
    std::uint32_t count = 0;
    vkEnumerateInstanceLayerProperties(&count, nullptr);
    std::vector<VkLayerProperties> layers(count);
    vkEnumerateInstanceLayerProperties(&count, layers.data());
    return std::ranges::any_of(layers, [&](const VkLayerProperties &layer) { return name == layer.layerName; });
}

bool hasExtensions(VkPhysicalDevice device, std::span<const char *const> requiredList) {
    std::uint32_t count = 0;
    vkEnumerateDeviceExtensionProperties(device, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> available(count);
    vkEnumerateDeviceExtensionProperties(device, nullptr, &count, available.data());
    return std::ranges::all_of(requiredList, [&](std::string_view required) {
        return std::ranges::any_of(available,
                                   [&](const VkExtensionProperties &e) { return required == e.extensionName; });
    });
}

bool supportsHardwareRt(VkPhysicalDevice device, const VkPhysicalDeviceProperties &properties) {
    if (properties.apiVersion < VK_API_VERSION_1_2 || !hasExtensions(device, kRtDeviceExtensions))
        return false;

    VkPhysicalDeviceRayTracingPipelineFeaturesKHR rayTracing{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR};
    VkPhysicalDeviceAccelerationStructureFeaturesKHR accelerationStructure{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR, .pNext = &rayTracing};
    VkPhysicalDeviceBufferDeviceAddressFeatures bufferAddress{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES, .pNext = &accelerationStructure};
    VkPhysicalDeviceFeatures2 features{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &bufferAddress};
    vkGetPhysicalDeviceFeatures2(device, &features);
    if (!bufferAddress.bufferDeviceAddress || !accelerationStructure.accelerationStructure ||
        !rayTracing.rayTracingPipeline)
        return false;

    VkPhysicalDeviceRayTracingPipelinePropertiesKHR rtProps{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_PROPERTIES_KHR};
    VkPhysicalDeviceProperties2 props2{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &rtProps};
    vkGetPhysicalDeviceProperties2(device, &props2);
    return rtProps.maxRayRecursionDepth >= 1;
}

// The passes of a frame share one layout with ten storage buffers, six storage images and two samplers.
bool supportsComputeTracer(const VkPhysicalDeviceProperties &properties) {
    const VkPhysicalDeviceLimits &limits = properties.limits;
    return limits.maxPerStageDescriptorStorageBuffers >= 10 && limits.maxPerStageDescriptorStorageImages >= 6 &&
           limits.maxPerStageDescriptorSamplers >= 2 && limits.maxComputeWorkGroupInvocations >= 64 &&
           limits.maxPushConstantsSize >= 128 && limits.maxStorageBufferRange >= (1u << 26);
}

// A queue family that can blit (graphics), run compute and present to the surface.
std::optional<std::uint32_t> findQueueFamily(VkPhysicalDevice device, VkSurfaceKHR surface) {
    std::uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data());
    for (std::uint32_t i = 0; i < count; ++i) {
        VkBool32 present = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &present);
        constexpr VkQueueFlags required = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
        if ((families[i].queueFlags & required) == required && present)
            return i;
    }
    return std::nullopt;
}

template <typename Function> void load(VkDevice device, Function &function, const char *name) {
    function = reinterpret_cast<Function>(vkGetDeviceProcAddr(device, name));
    if (!function)
        throw std::runtime_error(std::format("{} is not available", name));
}

bool forceComputeEnv() {
    wchar_t value[8]{};
    const DWORD len = GetEnvironmentVariableW(L"STAHLHOELLE_FORCE_COMPUTE", value, 8);
    return len > 0 && (value[0] == L'1' || value[0] == L'y' || value[0] == L'Y' || value[0] == L't' || value[0] == L'T');
}

} // namespace

VulkanContext::VulkanContext(HINSTANCE instance, HWND window, bool allowHardwareRt) {
    if (forceComputeEnv())
        allowHardwareRt = false;

    createInstance();

    const VkWin32SurfaceCreateInfoKHR surfaceInfo{
        .sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR, .hinstance = instance, .hwnd = window};
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    check(vkCreateWin32SurfaceKHR(instance_.get(), &surfaceInfo, nullptr, &surface));
    surface_ = {instance_.get(), surface};

    pickPhysicalDevice(allowHardwareRt);
    createDevice();

    const VkCommandPoolCreateInfo poolInfo{.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                           .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
                                           .queueFamilyIndex = queueFamily_};
    VkCommandPool pool = VK_NULL_HANDLE;
    check(vkCreateCommandPool(device(), &poolInfo, nullptr, &pool));
    commandPool_ = {device(), pool};

    const VkCommandBufferAllocateInfo allocateInfo{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                                                   .commandPool = pool,
                                                   .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                                                   .commandBufferCount = 1};
    check(vkAllocateCommandBuffers(device(), &allocateInfo, &commandBuffer_));
}

namespace {
constexpr std::size_t kMaxCacheBytes = 128u << 20;

// Reject interrupted writes, stale driver data and files from another GPU.
std::uint64_t cacheHash(std::span<const char> bytes) {
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : bytes)
        hash = (hash ^ c) * 1099511628211ull;
    return hash;
}

std::vector<char> readPipelineCache(const std::filesystem::path &file, VkPhysicalDevice gpu) {
    std::ifstream in(file, std::ios::binary);
    std::uint32_t driver{};
    std::uint64_t size{}, hash{};
    if (!in.read(reinterpret_cast<char *>(&driver), sizeof driver) ||
        !in.read(reinterpret_cast<char *>(&size), sizeof size) ||
        !in.read(reinterpret_cast<char *>(&hash), sizeof hash) || size < sizeof(VkPipelineCacheHeaderVersionOne) ||
        size > kMaxCacheBytes)
        return {};
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(gpu, &props);
    if (driver != props.driverVersion)
        return {};
    std::vector<char> bytes(size);
    if (!in.read(bytes.data(), bytes.size()) || cacheHash(bytes) != hash)
        return {};
    VkPipelineCacheHeaderVersionOne header{};
    std::memcpy(&header, bytes.data(), sizeof header);
    if (header.headerSize != sizeof header || header.headerVersion != VK_PIPELINE_CACHE_HEADER_VERSION_ONE ||
        header.vendorID != props.vendorID || header.deviceID != props.deviceID ||
        std::memcmp(header.pipelineCacheUUID, props.pipelineCacheUUID, VK_UUID_SIZE) != 0)
        return {};
    return bytes;
}
} // namespace

void VulkanContext::openPipelineCache(const std::filesystem::path &file) {
    if (file.empty())
        return;
    cacheFile_ = file;
    const auto bytes = readPipelineCache(file, physicalDevice_);
    VkPipelineCacheCreateInfo info{.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO,
                                   .initialDataSize = bytes.size(),
                                   .pInitialData = bytes.empty() ? nullptr : bytes.data()};
    VkPipelineCache cache{};
    if (vkCreatePipelineCache(device(), &info, nullptr, &cache) != VK_SUCCESS) {
        info.initialDataSize = 0;
        info.pInitialData = nullptr;
        if (vkCreatePipelineCache(device(), &info, nullptr, &cache) != VK_SUCCESS)
            return;
    }
    pipelineCache_ = {device(), cache};
}

void VulkanContext::savePipelineCache() const {
    if (!pipelineCache_.get())
        return;
    std::size_t size{};
    if (vkGetPipelineCacheData(device(), pipelineCache_, &size, nullptr) != VK_SUCCESS ||
        size <= sizeof(VkPipelineCacheHeaderVersionOne) || size > kMaxCacheBytes)
        return;
    std::vector<char> bytes(size);
    if (vkGetPipelineCacheData(device(), pipelineCache_, &size, bytes.data()) != VK_SUCCESS)
        return;
    bytes.resize(size);
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(physicalDevice_, &props);
    const auto hash = cacheHash(bytes);
    const std::uint64_t count = bytes.size();
    std::error_code ec;
    std::filesystem::create_directories(cacheFile_.parent_path(), ec);
    auto temp = cacheFile_;
    temp += std::format(".{}.tmp", GetCurrentProcessId());
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out)
        return;
    out.write(reinterpret_cast<const char *>(&props.driverVersion), sizeof props.driverVersion);
    out.write(reinterpret_cast<const char *>(&count), sizeof count);
    out.write(reinterpret_cast<const char *>(&hash), sizeof hash);
    out.write(bytes.data(), bytes.size());
    out.close();
    if (out)
        std::filesystem::rename(temp, cacheFile_, ec);
    if (!out || ec)
        std::filesystem::remove(temp, ec);
}

void VulkanContext::createInstance() {
    // Debug builds validate; a release build does if STAHLHOELLE_VALIDATE is set to anything.
    const bool requested = kWantValidation || GetEnvironmentVariableW(L"STAHLHOELLE_VALIDATE", nullptr, 0) > 0;
    const bool validation = requested && hasInstanceLayer(kValidationLayer);
    if (requested && !validation) {
        std::println(stderr, "{} is not installed; running without validation.", kValidationLayer);
    }

    std::vector<const char *> extensions{VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
    if (validation)
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);

    const VkDebugUtilsMessengerCreateInfoEXT messengerInfo{
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
        .messageSeverity =
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
        .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
        .pfnUserCallback = debugCallback,
    };
    const VkApplicationInfo appInfo{
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "Stahlhölle", .apiVersion = VK_API_VERSION_1_3};
    const VkInstanceCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pNext = validation ? &messengerInfo : nullptr,
        .pApplicationInfo = &appInfo,
        .enabledLayerCount = validation ? 1u : 0u,
        .ppEnabledLayerNames = &kValidationLayer,
        .enabledExtensionCount = static_cast<std::uint32_t>(extensions.size()),
        .ppEnabledExtensionNames = extensions.data(),
    };
    VkInstance instance = VK_NULL_HANDLE;
    check(vkCreateInstance(&info, nullptr, &instance));
    instance_.reset(instance);

    if (validation) {
        const auto create = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT"));
        if (!create)
            throw std::runtime_error("vkCreateDebugUtilsMessengerEXT is not available");
        VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
        check(create(instance, &messengerInfo, nullptr, &messenger));
        debugMessenger_ = {instance, messenger};
    }
}

void VulkanContext::pickPhysicalDevice(bool allowHardwareRt) {
    std::uint32_t count = 0;
    vkEnumeratePhysicalDevices(instance_.get(), &count, nullptr);
    std::vector<VkPhysicalDevice> devices(count);
    vkEnumeratePhysicalDevices(instance_.get(), &count, devices.data());

    // Prefer a discrete GPU, and prefer hardware ray tracing when allowed and supported.
    int bestScore = -1;
    bool discrete = false;
    for (VkPhysicalDevice device : devices) {
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(device, &properties);
        const auto family = findQueueFamily(device, surface_);
        if (properties.apiVersion < VK_API_VERSION_1_1 || !family || !hasExtensions(device, kComputeDeviceExtensions) ||
            !supportsComputeTracer(properties))
            continue;

        const bool rt = allowHardwareRt && supportsHardwareRt(device, properties);
        const int typeRank = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? 4
                             : properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2
                                                                                               : 1;
        const int score = typeRank * 10 + (rt ? 5 : 0);
        if (score > bestScore) {
            bestScore = score;
            physicalDevice_ = device;
            queueFamily_ = *family;
            hardwareRayTracing_ = rt;
            discrete = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
            deviceName_ = properties.deviceName;
            deviceKey_ = std::format("{:04x}:{:04x}:{:08x}", properties.vendorID, properties.deviceID,
                                     properties.driverVersion);
        }
    }
    if (physicalDevice_ == VK_NULL_HANDLE) {
        throw std::runtime_error(
            "Stahlhölle needs a graphics card with Vulkan 1.1 or newer, and none was found.\n\n"
            "Please install the latest graphics driver for your GPU.");
    }

    if (hardwareRayTracing_) {
        accelerationStructureProperties_ = {.sType =
                                                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR};
        rayTracingProperties_ = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_PROPERTIES_KHR,
                                 .pNext = &accelerationStructureProperties_};
        VkPhysicalDeviceProperties2 properties{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
                                               .pNext = &rayTracingProperties_};
        vkGetPhysicalDeviceProperties2(physicalDevice_, &properties);
        rayTracingProperties_.pNext = nullptr;
    }
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memoryProperties_);
    // The largest device-local heap is the video memory; an integrated GPU reports shared system memory there.
    VkDeviceSize videoMemory = 0;
    for (std::uint32_t i = 0; i < memoryProperties_.memoryHeapCount; ++i) {
        const VkMemoryHeap &heap = memoryProperties_.memoryHeaps[i];
        if (heap.flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
            videoMemory = std::max(videoMemory, heap.size);
    }
    ampleVideoMemory_ = discrete && hardwareRayTracing_ && videoMemory >= kAmpleVideoMemory;
    std::println("GPU: {} ({}, {} MB)", deviceName_, hardwareRayTracing_ ? "hardware RT" : "compute BVH",
                 videoMemory >> 20);
}

void VulkanContext::createDevice() {
    const float priority = 1.0f;
    const VkDeviceQueueCreateInfo queueInfo{.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                                            .queueFamilyIndex = queueFamily_,
                                            .queueCount = 1,
                                            .pQueuePriorities = &priority};

    if (hardwareRayTracing_) {
        try {
            VkPhysicalDeviceRayTracingPipelineFeaturesKHR rayTracing{
                .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR,
                .rayTracingPipeline = VK_TRUE};
            VkPhysicalDeviceAccelerationStructureFeaturesKHR accelerationStructure{
                .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR,
                .pNext = &rayTracing,
                .accelerationStructure = VK_TRUE};
            VkPhysicalDeviceBufferDeviceAddressFeatures bufferAddress{
                .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES,
                .pNext = &accelerationStructure,
                .bufferDeviceAddress = VK_TRUE};

            const VkDeviceCreateInfo info{
                .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
                .pNext = &bufferAddress,
                .queueCreateInfoCount = 1,
                .pQueueCreateInfos = &queueInfo,
                .enabledExtensionCount = static_cast<std::uint32_t>(kRtDeviceExtensions.size()),
                .ppEnabledExtensionNames = kRtDeviceExtensions.data(),
            };
            VkDevice device = VK_NULL_HANDLE;
            check(vkCreateDevice(physicalDevice_, &info, nullptr, &device));
            device_.reset(device);
            vkGetDeviceQueue(device, queueFamily_, 0, &queue_);

            load(device, vkrt.createAccelerationStructure, "vkCreateAccelerationStructureKHR");
            load(device, vkrt.destroyAccelerationStructure, "vkDestroyAccelerationStructureKHR");
            load(device, vkrt.getAccelerationStructureBuildSizes, "vkGetAccelerationStructureBuildSizesKHR");
            load(device, vkrt.getAccelerationStructureDeviceAddress, "vkGetAccelerationStructureDeviceAddressKHR");
            load(device, vkrt.cmdBuildAccelerationStructures, "vkCmdBuildAccelerationStructuresKHR");
            load(device, vkrt.cmdWriteAccelerationStructuresProperties,
                 "vkCmdWriteAccelerationStructuresPropertiesKHR");
            load(device, vkrt.cmdCopyAccelerationStructure, "vkCmdCopyAccelerationStructureKHR");
            load(device, vkrt.createRayTracingPipelines, "vkCreateRayTracingPipelinesKHR");
            load(device, vkrt.getRayTracingShaderGroupHandles, "vkGetRayTracingShaderGroupHandlesKHR");
            load(device, vkrt.cmdTraceRays, "vkCmdTraceRaysKHR");
            return;
        } catch (const std::exception &e) {
            std::println(stderr, "[Vulkan] Hardware RT device setup failed ({}); falling back to compute BVH.",
                         e.what());
            device_.reset();
            queue_ = VK_NULL_HANDLE;
            vkrt = {};
            hardwareRayTracing_ = false;
            fellBackToCompute_ = true;
        }
    }

    const VkDeviceCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos = &queueInfo,
        .enabledExtensionCount = static_cast<std::uint32_t>(kComputeDeviceExtensions.size()),
        .ppEnabledExtensionNames = kComputeDeviceExtensions.data(),
    };
    VkDevice device = VK_NULL_HANDLE;
    check(vkCreateDevice(physicalDevice_, &info, nullptr, &device));
    device_.reset(device);
    vkGetDeviceQueue(device, queueFamily_, 0, &queue_);
}

UniqueMemory VulkanContext::allocate(const VkMemoryRequirements &requirements, VkMemoryPropertyFlags properties,
                                     bool deviceAddress) const {
    std::optional<std::uint32_t> type;
    for (std::uint32_t i = 0; i < memoryProperties_.memoryTypeCount && !type; ++i) {
        if ((requirements.memoryTypeBits & (1u << i)) &&
            (memoryProperties_.memoryTypes[i].propertyFlags & properties) == properties) {
            type = i;
        }
    }
    if (!type)
        throw std::runtime_error("No suitable memory type");

    const VkMemoryAllocateFlagsInfo flags{.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO,
                                          .flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT};
    const VkMemoryAllocateInfo info{.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
                                    .pNext = deviceAddress ? &flags : nullptr,
                                    .allocationSize = requirements.size,
                                    .memoryTypeIndex = *type};
    VkDeviceMemory memory = VK_NULL_HANDLE;
    check(vkAllocateMemory(device(), &info, nullptr, &memory));
    return {device(), memory};
}

Buffer VulkanContext::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                                   VkMemoryPropertyFlags properties) const {
    Buffer result;
    result.size = size;

    const VkBufferUsageFlags fullUsage =
        usage | (hardwareRayTracing_ ? VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT : 0u);
    const VkBufferCreateInfo info{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                                  .size = size,
                                  .usage = fullUsage,
                                  .sharingMode = VK_SHARING_MODE_EXCLUSIVE};
    VkBuffer buffer = VK_NULL_HANDLE;
    check(vkCreateBuffer(device(), &info, nullptr, &buffer));
    result.buffer = {device(), buffer};

    VkMemoryRequirements requirements;
    vkGetBufferMemoryRequirements(device(), buffer, &requirements);
    result.memory = allocate(requirements, properties, hardwareRayTracing_);
    check(vkBindBufferMemory(device(), buffer, result.memory, 0));

    if (hardwareRayTracing_) {
        const VkBufferDeviceAddressInfo addressInfo{.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
                                                    .buffer = buffer};
        result.address = vkGetBufferDeviceAddress(device(), &addressInfo);
    }
    if (properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
        check(vkMapMemory(device(), result.memory, 0, VK_WHOLE_SIZE, 0, &result.mapped));
    }
    return result;
}

Image VulkanContext::createImage(VkExtent2D extent, VkFormat format, VkImageUsageFlags usage,
                                 std::uint32_t layers) const {
    Image result;
    const VkImageCreateInfo info{.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                                 .imageType = VK_IMAGE_TYPE_2D,
                                 .format = format,
                                 .extent = {extent.width, extent.height, 1},
                                 .mipLevels = 1,
                                 .arrayLayers = layers,
                                 .samples = VK_SAMPLE_COUNT_1_BIT,
                                 .tiling = VK_IMAGE_TILING_OPTIMAL,
                                 .usage = usage,
                                 .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
                                 .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED};
    VkImage image = VK_NULL_HANDLE;
    check(vkCreateImage(device(), &info, nullptr, &image));
    result.image = {device(), image};

    VkMemoryRequirements requirements;
    vkGetImageMemoryRequirements(device(), image, &requirements);
    result.memory = allocate(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    check(vkBindImageMemory(device(), image, result.memory, 0));

    const VkImageViewCreateInfo viewInfo{.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                                         .image = image,
                                         .viewType = layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D,
                                         .format = format,
                                         .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, layers}};
    VkImageView view = VK_NULL_HANDLE;
    check(vkCreateImageView(device(), &viewInfo, nullptr, &view));
    result.view = {device(), view};
    return result;
}

void VulkanContext::beginCommands() const {
    check(vkResetCommandBuffer(commandBuffer_, 0));
    const VkCommandBufferBeginInfo beginInfo{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                             .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    check(vkBeginCommandBuffer(commandBuffer_, &beginInfo));
}

void VulkanContext::submitCommandsAndWait() const {
    check(vkEndCommandBuffer(commandBuffer_));

    const VkSubmitInfo submit{
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers = &commandBuffer_,
    };
    check(vkQueueSubmit(queue_, 1, &submit, VK_NULL_HANDLE));
    check(vkQueueWaitIdle(queue_));
}
