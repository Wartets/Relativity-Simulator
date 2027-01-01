#pragma once

#include "relativistic/render/vulkan/vulkan_context.hpp"
#include "relativistic/render/gpu_types.hpp"
#include "relativistic/render/accretion_disk/accretion_disk_model.hpp"
#include "relativistic/optics/textures/sky_panorama_image.hpp"
#include "relativistic/render/skybox/skybox_cache.hpp"
#include "relativistic/optics/textures/earth_texture_image.hpp"
#include "relativistic/render/bodies/earth_texture_requirements.hpp"
#include "relativistic/render/vulkan/vulkan_pipeline_cache.hpp"
#include <thread>
#include "relativistic/core/engine_log.hpp"
#include "relativistic/core/diagnostics/crash_reporter.hpp"
#include "relativistic/core/diagnostics/diagnostics_registry.hpp"
#include <vulkan/vulkan.h>

#include "relativistic/render/embedded_shaders.hpp"
#include <memory>
#include <vector>
#include <array>
#include <string>
#include <optional>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <filesystem>
#include <algorithm>
#include <span>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <unordered_map>

namespace Relativistic::Render {

class VulkanComputeExecutor {
public:
	enum class SpecializationState : uint8_t {
		Disabled = 0,
		GenericFallback = 1,
		Compiling = 2,
		SpecializedCached = 3,
		Failed = 4
	};

private:
	struct SpecializationKey {
		uint32_t metric_type{1};
		uint32_t has_dark_matter{0};
		uint32_t has_jet{0};
		uint32_t hydro_disk_model{0};
		uint32_t has_primary_disk{0};
		uint32_t has_bodies{0};
		uint32_t has_complex_bodies{0};

		[[nodiscard]] bool operator==(const SpecializationKey&) const noexcept = default;

		[[nodiscard]] uint64_t hash_key() const noexcept {
			uint64_t h = static_cast<uint64_t>(metric_type & 0xFFU);
			h |= static_cast<uint64_t>(has_dark_matter ? 1ULL : 0ULL) << 8U;
			h |= static_cast<uint64_t>(has_jet ? 1ULL : 0ULL) << 9U;
			h |= static_cast<uint64_t>(hydro_disk_model & 0x3U) << 10U;
			h |= static_cast<uint64_t>(has_primary_disk ? 1ULL : 0ULL) << 12U;
			h |= static_cast<uint64_t>(has_bodies ? 1ULL : 0ULL) << 13U;
			h |= static_cast<uint64_t>(has_complex_bodies ? 1ULL : 0ULL) << 14U;
			return h;
		}
	};

	struct SpecializationData {
		uint32_t specialized{1};
		uint32_t metric_type{1};
		uint32_t has_dark_matter{0};
		uint32_t has_jet{0};
		uint32_t hydro_disk_model{0};
		uint32_t has_primary_disk{0};
		uint32_t has_bodies{0};
		uint32_t has_complex_bodies{0};
	};

	struct SpecializedPipelineEntry {
		VkPipeline pipeline{VK_NULL_HANDLE};
		bool compiling{false};
		bool failed{false};
	};
	VkDevice device_{VK_NULL_HANDLE};
	VkPhysicalDevice physical_device_{VK_NULL_HANDLE};
	VkQueue compute_queue_{VK_NULL_HANDLE};
	VkCommandPool command_pool_{VK_NULL_HANDLE};

	VkShaderModule shader_module_{VK_NULL_HANDLE};
	VkShaderModule tile_prepass_shader_module_{VK_NULL_HANDLE};
	VkDescriptorSetLayout descriptor_set_layout_{VK_NULL_HANDLE};
	VkPipelineLayout pipeline_layout_{VK_NULL_HANDLE};
	VkPipeline compute_pipeline_{VK_NULL_HANDLE};
	VkPipeline tile_prepass_pipeline_{VK_NULL_HANDLE};
	VulkanPipelineCache pipeline_cache_{};
	struct SpecSharedState {
		std::mutex mutex{};
		std::mutex cache_store_mutex{};
		std::condition_variable cv{};
		std::condition_variable done_cv{};
		std::unordered_map<uint64_t, SpecializedPipelineEntry> pipelines{};
		std::deque<SpecializationKey> queue{};
		bool stop{false};
		bool running{false};
		bool abandoned_ownership{false};
		VkDevice device{VK_NULL_HANDLE};
		VkShaderModule shader_module{VK_NULL_HANDLE};
		VkPipelineLayout pipeline_layout{VK_NULL_HANDLE};
		VkDescriptorSetLayout descriptor_set_layout{VK_NULL_HANDLE};
		VkPipelineCache pipeline_cache{VK_NULL_HANDLE};
		std::string shader_name{};
		ShaderOptimizationLevel opt_level{ShaderOptimizationLevel::MaxPerformance};
		VulkanPipelineCache* cache_ptr{nullptr};
		std::atomic<uint32_t>* specialized_count_ptr{nullptr};
		std::shared_ptr<VulkanPipelineCache::CompileTask> abandoned_task{};
	};

	std::string selected_shader_name_{};
	ShaderOptimizationLevel selected_opt_level_{ShaderOptimizationLevel::MaxPerformance};
	std::string device_name_{};
	std::shared_ptr<SpecSharedState> spec_state_{};
	std::thread spec_worker_{};
	std::atomic<SpecializationState> last_spec_state_{SpecializationState::GenericFallback};
	std::atomic<uint32_t> specialized_pipeline_count_{0};
	double last_completed_band_ms_{0.0};
	uint32_t adaptive_rows_{0U};
	uint32_t adaptive_screen_width_{0U};
	uint32_t adaptive_metric_type_{0xFFFFFFFFU};
	static constexpr uint32_t kMinBandPipelineDepth = 1;
	static constexpr uint32_t kMaxBandPipelineDepth = 3;

	struct BandSlot {
		VkDescriptorSet descriptor_set{VK_NULL_HANDLE};
		VkBuffer uniform_buffer{VK_NULL_HANDLE};
		VkDeviceMemory uniform_memory{VK_NULL_HANDLE};
		void* uniform_mapped{nullptr};
		VkBuffer storage_buffer{VK_NULL_HANDLE};
		VkDeviceMemory storage_memory{VK_NULL_HANDLE};
		VkDeviceSize storage_capacity_bytes{0};
		VkBuffer staging_buffer{VK_NULL_HANDLE};
		VkDeviceMemory staging_memory{VK_NULL_HANDLE};
		void* staging_mapped{nullptr};
		bool staging_is_coherent{false};
		VkBuffer tile_mask_buffer{VK_NULL_HANDLE};
		VkDeviceMemory tile_mask_memory{VK_NULL_HANDLE};
		VkDeviceSize tile_mask_capacity_bytes{0};
		VkBuffer persistent_counter_buffer{VK_NULL_HANDLE};
		VkDeviceMemory persistent_counter_memory{VK_NULL_HANDLE};
		void* persistent_counter_mapped{nullptr};
		VkCommandBuffer command_buffer{VK_NULL_HANDLE};
		VkFence fence{VK_NULL_HANDLE};
		bool in_flight{false};
		uint32_t row_offset{0};
		uint32_t row_count{0};
		size_t pixel_count{0};
		std::chrono::steady_clock::time_point submit_time{};
	};

	VkDescriptorPool descriptor_pool_{VK_NULL_HANDLE};
	std::array<BandSlot, kMaxBandPipelineDepth> slots_{};
	uint32_t persistent_workgroup_count_{128};

	VkBuffer body_buffer_{VK_NULL_HANDLE};
	VkDeviceMemory body_memory_{VK_NULL_HANDLE};
	void* body_mapped_{nullptr};
	VkDeviceSize body_capacity_bytes_{0};

	VkBuffer bvh_buffer_{VK_NULL_HANDLE};
	VkDeviceMemory bvh_memory_{VK_NULL_HANDLE};
	void* bvh_mapped_{nullptr};
	VkDeviceSize bvh_capacity_bytes_{0};

	VkBuffer complex_shape_buffer_{VK_NULL_HANDLE};
	VkDeviceMemory complex_shape_memory_{VK_NULL_HANDLE};
	void* complex_shape_mapped_{nullptr};
	VkDeviceSize complex_shape_capacity_bytes_{0};

	VkBuffer mesh_triangle_buffer_{VK_NULL_HANDLE};
	VkDeviceMemory mesh_triangle_memory_{VK_NULL_HANDLE};
	void* mesh_triangle_mapped_{nullptr};
	VkDeviceSize mesh_triangle_capacity_bytes_{0};

	VkBuffer mesh_bvh_buffer_{VK_NULL_HANDLE};
	VkDeviceMemory mesh_bvh_memory_{VK_NULL_HANDLE};
	void* mesh_bvh_mapped_{nullptr};
	VkDeviceSize mesh_bvh_capacity_bytes_{0};

	VkImage panorama_texture_image_{VK_NULL_HANDLE};
	VkDeviceMemory panorama_texture_memory_{VK_NULL_HANDLE};
	VkImageView panorama_texture_view_{VK_NULL_HANDLE};
	VkSampler panorama_sampler_{VK_NULL_HANDLE};
	VkDeviceSize panorama_image_capacity_bytes_{0};
	bool panorama_supported_{false};
	Optics::SkyPanoramaLoader::ImageHandle panorama_image_{};
	ProceduralSkyCache::ImageHandle baked_sky_image_{};
	uint32_t panorama_width_{0};
	uint32_t panorama_height_{0};
	uint32_t last_panorama_key_{0xFFFFFFFFU};

	VkCommandBuffer upload_command_buffer_{VK_NULL_HANDLE};
	VkFence upload_fence_{VK_NULL_HANDLE};
	bool upload_in_flight_{false};
	VkPhysicalDeviceMemoryProperties memory_properties_{};

	struct EarthTextureSlot {
		VkImage image{VK_NULL_HANDLE};
		VkDeviceMemory memory{VK_NULL_HANDLE};
		VkImageView view{VK_NULL_HANDLE};
		uint32_t width{0};
		uint32_t height{0};
		Optics::BodyTextureQuality quality{Optics::BodyTextureQuality::Q1K};
		bool resident{false};
		bool rejected{false};
	};

	static constexpr uint32_t kEarthDescriptorBinding = 5;
	static constexpr uint32_t kBodyTextureDescriptorCount = Optics::kBodyTextureIdCount + 1U;

	VkSampler earth_sampler_{VK_NULL_HANDLE};
	EarthTextureSlot earth_placeholder_{};
	std::array<EarthTextureSlot, kBodyTextureDescriptorCount> earth_slots_{};
	Optics::EarthTextureIdleGate earth_idle_gate_{};
	bool earth_supported_{false};

	VkSampler spectral_lut_sampler_{VK_NULL_HANDLE};
	VkImage spectral_lut_image_{VK_NULL_HANDLE};
	VkDeviceMemory spectral_lut_memory_{VK_NULL_HANDLE};
	VkImageView spectral_lut_view_{VK_NULL_HANDLE};
	uint32_t spectral_lut_resident_size_{0};
	bool spectral_lut_supported_{false};

	bool ready_{false};
	bool tile_dispatch_{false};
	bool device_lost_{false};
	bool hard_device_lost_{false};
	bool timed_out_{false};
	bool supports_device_fault_{false};
	uint32_t slow_band_warnings_{0};
	VkResult last_vk_result_{VK_SUCCESS};
	std::string last_error_message_{};
	std::recursive_mutex* queue_mutex_{nullptr};

	[[nodiscard]] static const char* vk_result_name(VkResult res) noexcept {
		switch (res) {
			case VK_SUCCESS: return "VK_SUCCESS";
			case VK_TIMEOUT: return "VK_TIMEOUT";
			case VK_ERROR_OUT_OF_HOST_MEMORY: return "VK_ERROR_OUT_OF_HOST_MEMORY";
			case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
			case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
			case VK_ERROR_DEVICE_LOST: return "VK_ERROR_DEVICE_LOST";
			case VK_ERROR_MEMORY_MAP_FAILED: return "VK_ERROR_MEMORY_MAP_FAILED";
			default: return "VK_ERROR_UNKNOWN";
		}
	}

	[[nodiscard]] static const char* spec_state_name(SpecializationState state) noexcept {
		switch (state) {
			case SpecializationState::Disabled: return "disabled";
			case SpecializationState::GenericFallback: return "generic";
			case SpecializationState::Compiling: return "generic (compiling specialized)";
			case SpecializationState::SpecializedCached: return "specialized";
			case SpecializationState::Failed: return "generic (specialization failed)";
		}
		return "unknown";
	}

	[[nodiscard]] std::string format_dispatch_context(const GpuCameraPushConstants& params, bool has_complex_bodies) const {
		return "device=" + (device_name_.empty() ? std::string("unknown") : device_name_)
			+ ", pipeline=" + std::string(spec_state_name(last_spec_state_.load(std::memory_order_relaxed)))
			+ " (cached=" + std::to_string(specialized_pipeline_count_.load(std::memory_order_relaxed)) + ")"
			+ ", metric=" + std::to_string(params.metric_type)
			+ ", steps=" + std::to_string(params.max_integration_steps)
			+ ", bodies=" + std::to_string(params.body_count)
			+ ", complex=" + std::string(has_complex_bodies ? "yes" : "no")
			+ ", disk=" + std::string(params.primary_disk.enabled > 0.5f ? "on" : "off")
			+ ", persistent_q=" + std::string(params.gpu_persistent_queue_enabled != 0U ? "on" : "off")
			+ " (" + std::to_string(params.gpu_persistent_tile_size) + "px)"
			+ ", sky_cache=" + std::string(params.sky_cache_enabled != 0U ? "on" : "off");
	}

	[[nodiscard]] std::string query_device_fault_details() const noexcept {
#if defined(VK_EXT_device_fault)
		if (!supports_device_fault_ || device_ == VK_NULL_HANDLE) {
			return {};
		}
		auto pfn = reinterpret_cast<PFN_vkGetDeviceFaultInfoEXT>(
			reinterpret_cast<void*>(vkGetDeviceProcAddr(device_, "vkGetDeviceFaultInfoEXT"))
		);
		if (pfn == nullptr) {
			return {};
		}
		VkDeviceFaultCountsEXT counts{};
		counts.sType = VK_STRUCTURE_TYPE_DEVICE_FAULT_COUNTS_EXT;
		if (pfn(device_, &counts, nullptr) != VK_SUCCESS) {
			return {};
		}
		std::vector<VkDeviceFaultAddressInfoEXT> addrs(counts.addressInfoCount);
		std::vector<VkDeviceFaultVendorInfoEXT> vendors(counts.vendorInfoCount);
		std::vector<uint8_t> vendor_bin(counts.vendorBinarySize);
		VkDeviceFaultInfoEXT info{};
		info.sType = VK_STRUCTURE_TYPE_DEVICE_FAULT_INFO_EXT;
		info.pAddressInfos = addrs.empty() ? nullptr : addrs.data();
		info.pVendorInfos = vendors.empty() ? nullptr : vendors.data();
		info.pVendorBinaryData = vendor_bin.empty() ? nullptr : vendor_bin.data();
		const VkResult r = pfn(device_, &counts, &info);
		if (r != VK_SUCCESS && r != VK_INCOMPLETE) {
			return {};
		}
		std::string out = " | fault_desc=\"";
		out += info.description;
		out += "\"";
		for (size_t i = 0; i < addrs.size() && i < 4U; ++i) {
			char buf[96];
			std::snprintf(buf, sizeof(buf), " addr[%zu]={type=%d,va=0x%llx,align=%llu}", i, static_cast<int>(addrs[i].addressType), static_cast<unsigned long long>(addrs[i].reportedAddress), static_cast<unsigned long long>(addrs[i].addressPrecision));
			out += buf;
		}
		for (size_t i = 0; i < vendors.size() && i < 4U; ++i) {
			char buf[192];
			std::snprintf(buf, sizeof(buf), " vendor[%zu]={code=0x%llx,data=0x%llx,\"%.96s\"}", i, static_cast<unsigned long long>(vendors[i].vendorFaultCode), static_cast<unsigned long long>(vendors[i].vendorFaultData), vendors[i].description);
			out += buf;
		}
		return out;
#else
		return {};
#endif
	}

	void record_gpu_failure(VkResult res, const std::string& message, bool capture_crash_snapshot) noexcept {
		std::string full_message = message;
		if (res == VK_ERROR_DEVICE_LOST) {
			full_message += query_device_fault_details();
		}
		last_vk_result_ = res;
		last_error_message_ = full_message;
		Core::log_error(full_message);
		Core::Diagnostics::set_environment("gpu.last.error", full_message);
		Core::Diagnostics::record_milestone("gpu failure: " + full_message);
		if (capture_crash_snapshot) {
			static_cast<void>(Core::Diagnostics::CrashReporter::capture_snapshot(full_message.c_str()));
		}
	}

	[[nodiscard]] std::optional<uint32_t> find_memory_type(uint32_t type_filter, VkMemoryPropertyFlags properties) const noexcept {
		for (uint32_t i = 0; i < memory_properties_.memoryTypeCount; ++i) {
			if ((type_filter & (1U << i)) && (memory_properties_.memoryTypes[i].propertyFlags & properties) == properties) {
				return i;
			}
		}
		return std::nullopt;
	}

	[[nodiscard]] bool create_buffer(
		VkDeviceSize size,
		VkBufferUsageFlags usage,
		VkMemoryPropertyFlags properties,
		VkBuffer& out_buffer,
		VkDeviceMemory& out_memory
	) const noexcept {
		VkBufferCreateInfo buffer_info{};
		buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
		buffer_info.size = size;
		buffer_info.usage = usage;
		buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

		if (vkCreateBuffer(device_, &buffer_info, nullptr, &out_buffer) != VK_SUCCESS) {
			return false;
		}

		VkMemoryRequirements mem_reqs{};
		vkGetBufferMemoryRequirements(device_, out_buffer, &mem_reqs);

		const auto type_index = find_memory_type(mem_reqs.memoryTypeBits, properties);
		if (!type_index.has_value()) {
			vkDestroyBuffer(device_, out_buffer, nullptr);
			out_buffer = VK_NULL_HANDLE;
			return false;
		}

		VkMemoryAllocateInfo alloc_info{};
		alloc_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		alloc_info.allocationSize = mem_reqs.size;
		alloc_info.memoryTypeIndex = *type_index;

		if (vkAllocateMemory(device_, &alloc_info, nullptr, &out_memory) != VK_SUCCESS) {
			vkDestroyBuffer(device_, out_buffer, nullptr);
			out_buffer = VK_NULL_HANDLE;
			return false;
		}

		vkBindBufferMemory(device_, out_buffer, out_memory, 0);
		return true;
	}

	void destroy_buffer(VkBuffer& buffer, VkDeviceMemory& memory, void** mapped = nullptr) noexcept {
		if (mapped != nullptr && *mapped != nullptr && memory != VK_NULL_HANDLE) {
			vkUnmapMemory(device_, memory);
			*mapped = nullptr;
		}
		if (buffer != VK_NULL_HANDLE) {
			vkDestroyBuffer(device_, buffer, nullptr);
			buffer = VK_NULL_HANDLE;
		}
		if (memory != VK_NULL_HANDLE) {
			vkFreeMemory(device_, memory, nullptr);
			memory = VK_NULL_HANDLE;
		}
	}

	[[nodiscard]] bool ensure_tile_mask_capacity(BandSlot& slot, size_t tile_count) {
		const VkDeviceSize required_bytes = static_cast<VkDeviceSize>(std::max<size_t>(tile_count, 1)) * sizeof(uint32_t);
		if (required_bytes <= slot.tile_mask_capacity_bytes && slot.tile_mask_buffer != VK_NULL_HANDLE) {
			return true;
		}
		destroy_buffer(slot.tile_mask_buffer, slot.tile_mask_memory);
		slot.tile_mask_capacity_bytes = 0;
		if (!create_buffer(
			required_bytes,
			VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
			VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
			slot.tile_mask_buffer,
			slot.tile_mask_memory
		)) {
			return false;
		}
		slot.tile_mask_capacity_bytes = required_bytes;

		VkDescriptorBufferInfo mask_info{};
		mask_info.buffer = slot.tile_mask_buffer;
		mask_info.offset = 0;
		mask_info.range = VK_WHOLE_SIZE;

		VkWriteDescriptorSet write{};
		write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		write.dstSet = slot.descriptor_set;
		write.dstBinding = 7;
		write.descriptorCount = 1;
		write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		write.pBufferInfo = &mask_info;

		vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
		return true;
	}

	[[nodiscard]] bool ensure_output_capacity(BandSlot& slot, size_t pixel_count) {
		const VkDeviceSize required_bytes = static_cast<VkDeviceSize>(pixel_count) * sizeof(GpuPixelOutput);
		if (required_bytes <= slot.storage_capacity_bytes && slot.storage_buffer != VK_NULL_HANDLE) {
			return true;
		}

		destroy_buffer(slot.storage_buffer, slot.storage_memory);
		destroy_buffer(slot.staging_buffer, slot.staging_memory, &slot.staging_mapped);
		slot.storage_capacity_bytes = 0;

		if (!create_buffer(
			required_bytes,
			VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
			VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
			slot.storage_buffer,
			slot.storage_memory
		)) {
			return false;
		}

		VkBufferCreateInfo staging_buffer_info{};
		staging_buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
		staging_buffer_info.size = required_bytes;
		staging_buffer_info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
		staging_buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		if (vkCreateBuffer(device_, &staging_buffer_info, nullptr, &slot.staging_buffer) != VK_SUCCESS) {
			destroy_buffer(slot.storage_buffer, slot.storage_memory);
			return false;
		}

		VkMemoryRequirements staging_mem_reqs{};
		vkGetBufferMemoryRequirements(device_, slot.staging_buffer, &staging_mem_reqs);

		auto staging_type_index = find_memory_type(
			staging_mem_reqs.memoryTypeBits,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT
		);
		slot.staging_is_coherent = false;
		if (!staging_type_index.has_value()) {
			staging_type_index = find_memory_type(
				staging_mem_reqs.memoryTypeBits,
				VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
			);
			slot.staging_is_coherent = true;
		} else {
			const auto flags = memory_properties_.memoryTypes[*staging_type_index].propertyFlags;
			slot.staging_is_coherent = (flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0;
		}

		if (!staging_type_index.has_value()) {
			destroy_buffer(slot.storage_buffer, slot.storage_memory);
			vkDestroyBuffer(device_, slot.staging_buffer, nullptr);
			slot.staging_buffer = VK_NULL_HANDLE;
			return false;
		}

		VkMemoryAllocateInfo staging_alloc_info{};
		staging_alloc_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		staging_alloc_info.allocationSize = staging_mem_reqs.size;
		staging_alloc_info.memoryTypeIndex = *staging_type_index;

		if (vkAllocateMemory(device_, &staging_alloc_info, nullptr, &slot.staging_memory) != VK_SUCCESS) {
			destroy_buffer(slot.storage_buffer, slot.storage_memory);
			vkDestroyBuffer(device_, slot.staging_buffer, nullptr);
			slot.staging_buffer = VK_NULL_HANDLE;
			return false;
		}

		vkBindBufferMemory(device_, slot.staging_buffer, slot.staging_memory, 0);

		if (vkMapMemory(device_, slot.staging_memory, 0, required_bytes, 0, &slot.staging_mapped) != VK_SUCCESS) {
			destroy_buffer(slot.storage_buffer, slot.storage_memory);
			destroy_buffer(slot.staging_buffer, slot.staging_memory);
			return false;
		}

		slot.storage_capacity_bytes = required_bytes;

		VkDescriptorBufferInfo storage_info{};
		storage_info.buffer = slot.storage_buffer;
		storage_info.offset = 0;
		storage_info.range = VK_WHOLE_SIZE;

		VkWriteDescriptorSet write{};
		write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		write.dstSet = slot.descriptor_set;
		write.dstBinding = 1;
		write.descriptorCount = 1;
		write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		write.pBufferInfo = &storage_info;

		vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
		return true;
	}

	[[nodiscard]] bool create_panorama_image(uint32_t width, uint32_t height, VkImage& out_image, VkDeviceMemory& out_memory, uint32_t mip_levels = 1U, VkFormat format = VK_FORMAT_R8G8B8A8_SRGB) const noexcept {
		VkImageCreateInfo image_info{};
		image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
		image_info.imageType = VK_IMAGE_TYPE_2D;
		image_info.format = format;
		image_info.extent = VkExtent3D{width, height, 1};
		image_info.mipLevels = mip_levels;
		image_info.arrayLayers = 1;
		image_info.samples = VK_SAMPLE_COUNT_1_BIT;
		image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
		image_info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
		image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

		if (vkCreateImage(device_, &image_info, nullptr, &out_image) != VK_SUCCESS) {
			return false;
		}

		VkMemoryRequirements mem_reqs{};
		vkGetImageMemoryRequirements(device_, out_image, &mem_reqs);

		const auto type_index = find_memory_type(mem_reqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
		if (!type_index.has_value()) {
			vkDestroyImage(device_, out_image, nullptr);
			out_image = VK_NULL_HANDLE;
			return false;
		}

		VkMemoryAllocateInfo alloc_info{};
		alloc_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		alloc_info.allocationSize = mem_reqs.size;
		alloc_info.memoryTypeIndex = *type_index;

		if (vkAllocateMemory(device_, &alloc_info, nullptr, &out_memory) != VK_SUCCESS) {
			vkDestroyImage(device_, out_image, nullptr);
			out_image = VK_NULL_HANDLE;
			return false;
		}

		vkBindImageMemory(device_, out_image, out_memory, 0);
		return true;
	}

	void destroy_panorama_texture() noexcept {
		if (panorama_texture_view_ != VK_NULL_HANDLE) {
			vkDestroyImageView(device_, panorama_texture_view_, nullptr);
			panorama_texture_view_ = VK_NULL_HANDLE;
		}
		if (panorama_texture_image_ != VK_NULL_HANDLE) {
			vkDestroyImage(device_, panorama_texture_image_, nullptr);
			panorama_texture_image_ = VK_NULL_HANDLE;
		}
		if (panorama_texture_memory_ != VK_NULL_HANDLE) {
			vkFreeMemory(device_, panorama_texture_memory_, nullptr);
			panorama_texture_memory_ = VK_NULL_HANDLE;
		}
		panorama_image_capacity_bytes_ = 0;
	}

	void write_panorama_descriptor() noexcept {
		VkDescriptorImageInfo image_info{};
		image_info.sampler = panorama_sampler_;
		image_info.imageView = panorama_texture_view_;
		image_info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

		std::array<VkWriteDescriptorSet, kMaxBandPipelineDepth> writes{};
		for (uint32_t i = 0; i < kMaxBandPipelineDepth; ++i) {
			writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[i].dstSet = slots_[i].descriptor_set;
			writes[i].dstBinding = 3;
			writes[i].descriptorCount = 1;
			writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			writes[i].pImageInfo = &image_info;
		}

		vkUpdateDescriptorSets(device_, kMaxBandPipelineDepth, writes.data(), 0, nullptr);
	}

	[[nodiscard]] bool submit_texture_upload(VkBuffer source, VkImage destination, std::span<const VkBufferImageCopy> regions, uint32_t mip_levels) noexcept {
		std::unique_lock<std::recursive_mutex> queue_lock;
		if (queue_mutex_ != nullptr) {
			queue_lock = std::unique_lock<std::recursive_mutex>(*queue_mutex_);
		}
		if (vkResetCommandBuffer(upload_command_buffer_, 0) != VK_SUCCESS) {
			return false;
		}

		VkCommandBufferBeginInfo begin_info{};
		begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
		begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
		if (vkBeginCommandBuffer(upload_command_buffer_, &begin_info) != VK_SUCCESS) {
			return false;
		}

		VkImageMemoryBarrier to_transfer{};
		to_transfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
		to_transfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		to_transfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
		to_transfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		to_transfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		to_transfer.image = destination;
		to_transfer.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		to_transfer.subresourceRange.levelCount = mip_levels;
		to_transfer.subresourceRange.layerCount = 1;
		to_transfer.srcAccessMask = 0;
		to_transfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
		vkCmdPipelineBarrier(
			upload_command_buffer_,
			VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
			VK_PIPELINE_STAGE_TRANSFER_BIT,
			0, 0, nullptr, 0, nullptr, 1, &to_transfer
		);

		vkCmdCopyBufferToImage(upload_command_buffer_, source, destination, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(regions.size()), regions.data());

		VkImageMemoryBarrier to_shader_read{};
		to_shader_read.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
		to_shader_read.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
		to_shader_read.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		to_shader_read.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		to_shader_read.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		to_shader_read.image = destination;
		to_shader_read.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		to_shader_read.subresourceRange.levelCount = mip_levels;
		to_shader_read.subresourceRange.layerCount = 1;
		to_shader_read.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
		to_shader_read.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
		vkCmdPipelineBarrier(
			upload_command_buffer_,
			VK_PIPELINE_STAGE_TRANSFER_BIT,
			VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
			0, 0, nullptr, 0, nullptr, 1, &to_shader_read
		);

		if (vkEndCommandBuffer(upload_command_buffer_) != VK_SUCCESS) {
			return false;
		}
		if (vkResetFences(device_, 1, &upload_fence_) != VK_SUCCESS) {
			return false;
		}

		VkSubmitInfo submit_info{};
		submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
		submit_info.commandBufferCount = 1;
		submit_info.pCommandBuffers = &upload_command_buffer_;
		upload_in_flight_ = true;
		const VkResult submit_result = vkQueueSubmit(compute_queue_, 1, &submit_info, upload_fence_);
		if (submit_result != VK_SUCCESS) {
			upload_in_flight_ = false;
			hard_device_lost_ = (submit_result == VK_ERROR_DEVICE_LOST);
			device_lost_ = true;
			ready_ = false;
			record_gpu_failure(
				submit_result,
				std::string("GPU texture upload submission failed (") + vk_result_name(submit_result) + " = " + std::to_string(static_cast<int>(submit_result)) + ", shader " + selected_shader_name_ + ").",
				hard_device_lost_
			);
			return false;
		}
		constexpr uint64_t kPanoramaUploadTimeoutNs = 3000000000ULL;
		const VkResult panorama_fence_result = vkWaitForFences(device_, 1, &upload_fence_, VK_TRUE, kPanoramaUploadTimeoutNs);
		upload_in_flight_ = false;
		if (panorama_fence_result != VK_SUCCESS) {
			if (panorama_fence_result == VK_ERROR_DEVICE_LOST) {
				hard_device_lost_ = true;
			} else if (panorama_fence_result == VK_TIMEOUT) {
				timed_out_ = true;
			}
			device_lost_ = true;
			ready_ = false;
			record_gpu_failure(
				panorama_fence_result,
				std::string("GPU texture upload failed (") + vk_result_name(panorama_fence_result) + " = " + std::to_string(static_cast<int>(panorama_fence_result)) + ", shader " + selected_shader_name_ + ").",
				hard_device_lost_ || timed_out_
			);
			return false;
		}
		return true;
	}

	[[nodiscard]] bool upload_panorama_pixels_format(uint32_t width, uint32_t height, VkFormat format, VkDeviceSize bytes_per_pixel, const void* pixels) {
		const VkDeviceSize required_bytes = static_cast<VkDeviceSize>(width) * static_cast<VkDeviceSize>(height) * bytes_per_pixel;

		VkImage new_image{VK_NULL_HANDLE};
		VkDeviceMemory new_memory{VK_NULL_HANDLE};
		if (!create_panorama_image(width, height, new_image, new_memory, 1U, format)) {
			return false;
		}

		VkImageViewCreateInfo view_info{};
		view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		view_info.image = new_image;
		view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
		view_info.format = format;
		view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		view_info.subresourceRange.levelCount = 1;
		view_info.subresourceRange.layerCount = 1;

		VkImageView new_view{VK_NULL_HANDLE};
		if (vkCreateImageView(device_, &view_info, nullptr, &new_view) != VK_SUCCESS) {
			vkDestroyImage(device_, new_image, nullptr);
			vkFreeMemory(device_, new_memory, nullptr);
			return false;
		}

		VkBuffer upload_buffer{VK_NULL_HANDLE};
		VkDeviceMemory upload_memory{VK_NULL_HANDLE};
		if (!create_buffer(
			required_bytes,
			VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
			upload_buffer,
			upload_memory
		)) {
			vkDestroyImageView(device_, new_view, nullptr);
			vkDestroyImage(device_, new_image, nullptr);
			vkFreeMemory(device_, new_memory, nullptr);
			return false;
		}

		void* mapped = nullptr;
		if (vkMapMemory(device_, upload_memory, 0, required_bytes, 0, &mapped) != VK_SUCCESS) {
			destroy_buffer(upload_buffer, upload_memory);
			vkDestroyImageView(device_, new_view, nullptr);
			vkDestroyImage(device_, new_image, nullptr);
			vkFreeMemory(device_, new_memory, nullptr);
			return false;
		}
		std::memcpy(mapped, pixels, static_cast<size_t>(required_bytes));
		vkUnmapMemory(device_, upload_memory);

		VkBufferImageCopy copy_region{};
		copy_region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		copy_region.imageSubresource.layerCount = 1;
		copy_region.imageExtent = VkExtent3D{width, height, 1};
		const bool copied = submit_texture_upload(upload_buffer, new_image, std::span<const VkBufferImageCopy>(&copy_region, 1), 1U);
		destroy_buffer(upload_buffer, upload_memory);

		if (!copied) {
			vkDestroyImageView(device_, new_view, nullptr);
			vkDestroyImage(device_, new_image, nullptr);
			vkFreeMemory(device_, new_memory, nullptr);
			return false;
		}

		destroy_panorama_texture();
		panorama_texture_image_ = new_image;
		panorama_texture_memory_ = new_memory;
		panorama_texture_view_ = new_view;
		panorama_image_capacity_bytes_ = required_bytes;

		write_panorama_descriptor();
		return true;
	}

	[[nodiscard]] bool upload_panorama_pixels(uint32_t width, uint32_t height, const uint32_t* pixels) {
		return upload_panorama_pixels_format(width, height, VK_FORMAT_R8G8B8A8_SRGB, sizeof(uint32_t), pixels);
	}

	[[nodiscard]] bool ensure_panorama_placeholder() {
		const std::array<uint32_t, 1> placeholder_pixel{0xFF000000U};
		return upload_panorama_pixels(1, 1, placeholder_pixel.data());
	}

	[[nodiscard]] bool upload_panorama(const Optics::SkyPanoramaLoader::ImageHandle& image) {
		if (image == panorama_image_) {
			return true;
		}

		VkPhysicalDeviceProperties device_properties{};
		vkGetPhysicalDeviceProperties(physical_device_, &device_properties);
		if (image->width > device_properties.limits.maxImageDimension2D || image->height > device_properties.limits.maxImageDimension2D) {
			return false;
		}

		if (!upload_panorama_pixels(image->width, image->height, image->texels.data())) {
			return false;
		}

		baked_sky_image_.reset();
		panorama_image_ = image;
		panorama_width_ = image->width;
		panorama_height_ = image->height;
		return true;
	}

	[[nodiscard]] bool upload_baked_sky(const ProceduralSkyCache::ImageHandle& image) {
		if (image == nullptr || !image->is_valid()) {
			return false;
		}
		if (image == baked_sky_image_) {
			return true;
		}

		VkPhysicalDeviceProperties device_properties{};
		vkGetPhysicalDeviceProperties(physical_device_, &device_properties);
		if (image->width > device_properties.limits.maxImageDimension2D || image->height > device_properties.limits.maxImageDimension2D) {
			return false;
		}

		if (!upload_panorama_pixels_format(image->width, image->height, VK_FORMAT_R16G16B16A16_SFLOAT, sizeof(uint16_t) * 4U, image->texels.data())) {
			return false;
		}

		panorama_image_.reset();
		baked_sky_image_ = image;
		panorama_width_ = image->width;
		panorama_height_ = image->height;
		return true;
	}

	void destroy_earth_texture(EarthTextureSlot& slot) noexcept {
		if (slot.view != VK_NULL_HANDLE) {
			vkDestroyImageView(device_, slot.view, nullptr);
			slot.view = VK_NULL_HANDLE;
		}
		if (slot.image != VK_NULL_HANDLE) {
			vkDestroyImage(device_, slot.image, nullptr);
			slot.image = VK_NULL_HANDLE;
		}
		if (slot.memory != VK_NULL_HANDLE) {
			vkFreeMemory(device_, slot.memory, nullptr);
			slot.memory = VK_NULL_HANDLE;
		}
		slot.width = 0;
		slot.height = 0;
		slot.resident = false;
	}

	void write_earth_descriptor(size_t slot_index, VkImageView view) noexcept {
		VkDescriptorImageInfo image_info{};
		image_info.sampler = earth_sampler_;
		image_info.imageView = view;
		image_info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

		std::array<VkWriteDescriptorSet, kMaxBandPipelineDepth> writes{};
		for (uint32_t i = 0; i < kMaxBandPipelineDepth; ++i) {
			writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[i].dstSet = slots_[i].descriptor_set;
			writes[i].dstBinding = kEarthDescriptorBinding;
			writes[i].dstArrayElement = static_cast<uint32_t>(slot_index);
			writes[i].descriptorCount = 1;
			writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			writes[i].pImageInfo = &image_info;
		}

		vkUpdateDescriptorSets(device_, kMaxBandPipelineDepth, writes.data(), 0, nullptr);
	}

	[[nodiscard]] bool upload_earth_texture(const Optics::EarthTextureImage& image, EarthTextureSlot& destination) {
		if (!image.is_valid()) {
			return false;
		}

		const auto& base = image.levels.front();
		VkPhysicalDeviceProperties device_properties{};
		vkGetPhysicalDeviceProperties(physical_device_, &device_properties);
		if (base.width > device_properties.limits.maxImageDimension2D || base.height > device_properties.limits.maxImageDimension2D) {
			return false;
		}

		const uint32_t level_count = static_cast<uint32_t>(image.levels.size());
		std::vector<VkBufferImageCopy> regions;
		regions.reserve(level_count);
		VkDeviceSize total_bytes = 0;
		for (uint32_t level = 0; level < level_count; ++level) {
			const auto& mip = image.levels[level];
			if (!mip.is_valid()) {
				return false;
			}
			VkBufferImageCopy region{};
			region.bufferOffset = total_bytes;
			region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			region.imageSubresource.mipLevel = level;
			region.imageSubresource.layerCount = 1;
			region.imageExtent = VkExtent3D{mip.width, mip.height, 1};
			regions.push_back(region);
			total_bytes += static_cast<VkDeviceSize>(mip.texels.size()) * sizeof(uint32_t);
		}

		VkImage new_image{VK_NULL_HANDLE};
		VkDeviceMemory new_memory{VK_NULL_HANDLE};
		if (!create_panorama_image(base.width, base.height, new_image, new_memory, level_count)) {
			return false;
		}

		VkImageViewCreateInfo view_info{};
		view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		view_info.image = new_image;
		view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
		view_info.format = VK_FORMAT_R8G8B8A8_SRGB;
		view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		view_info.subresourceRange.levelCount = level_count;
		view_info.subresourceRange.layerCount = 1;

		VkImageView new_view{VK_NULL_HANDLE};
		if (vkCreateImageView(device_, &view_info, nullptr, &new_view) != VK_SUCCESS) {
			vkDestroyImage(device_, new_image, nullptr);
			vkFreeMemory(device_, new_memory, nullptr);
			return false;
		}

		const auto discard_new_resources = [&]() noexcept {
			vkDestroyImageView(device_, new_view, nullptr);
			vkDestroyImage(device_, new_image, nullptr);
			vkFreeMemory(device_, new_memory, nullptr);
		};

		VkBuffer upload_buffer{VK_NULL_HANDLE};
		VkDeviceMemory upload_memory{VK_NULL_HANDLE};
		if (!create_buffer(
			total_bytes,
			VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
			upload_buffer,
			upload_memory
		)) {
			discard_new_resources();
			return false;
		}

		void* mapped = nullptr;
		if (vkMapMemory(device_, upload_memory, 0, total_bytes, 0, &mapped) != VK_SUCCESS) {
			destroy_buffer(upload_buffer, upload_memory);
			discard_new_resources();
			return false;
		}
		for (uint32_t level = 0; level < level_count; ++level) {
			const auto& mip = image.levels[level];
			std::memcpy(static_cast<uint8_t*>(mapped) + regions[level].bufferOffset, mip.texels.data(), mip.texels.size() * sizeof(uint32_t));
		}
		vkUnmapMemory(device_, upload_memory);

		const bool copied = submit_texture_upload(upload_buffer, new_image, regions, level_count);
		destroy_buffer(upload_buffer, upload_memory);
		if (!copied) {
			discard_new_resources();
			return false;
		}

		destroy_earth_texture(destination);
		destination.image = new_image;
		destination.memory = new_memory;
		destination.view = new_view;
		destination.width = base.width;
		destination.height = base.height;
		destination.resident = true;
		return true;
	}

	void release_earth_slot(size_t index) noexcept {
		EarthTextureSlot& slot = earth_slots_[index];
		slot.rejected = false;
		if (!slot.resident) {
			return;
		}
		write_earth_descriptor(index, earth_placeholder_.view);
		destroy_earth_texture(slot);
	}

	[[nodiscard]] bool synchronize_earth_textures(const EarthTextureRequirements& requirements) {
		if (!earth_supported_ || !is_ready()) {
			return false;
		}

		auto& loader = Optics::EarthTextureLoader::instance();
		if (earth_idle_gate_.should_release(requirements.any())) {
			for (size_t index = 0; index < earth_slots_.size(); ++index) {
				release_earth_slot(index);
			}
			loader.release_all();
			return false;
		}

		bool pending = false;
		for (size_t index = 0; index < Optics::kBodyTextureIdCount; ++index) {
			const auto id = static_cast<Optics::BodyTextureId>(index);
			EarthTextureSlot& slot = earth_slots_[index];
			const bool is_demanded = requirements.textures[index];

			if (!is_demanded) {
				if (requirements.any() && slot.resident) {
					release_earth_slot(index);
					loader.release_texture(id, slot.quality);
				}
				continue;
			}
			if (slot.resident && slot.quality == requirements.quality) continue;
			if (slot.rejected && slot.quality == requirements.quality) continue;

			const auto image = loader.try_acquire_texture(id, requirements.quality);
			if (image == nullptr) {
				pending = pending || loader.is_decoding_texture(id, requirements.quality);
				continue;
			}
			if (upload_earth_texture(*image, slot)) {
				slot.quality = requirements.quality;
				slot.rejected = false;
				write_earth_descriptor(index, slot.view);
				Core::log_info("Celestial texture uploaded to GPU: " + std::string(Optics::kBodyTextureDescriptors[index].identifier) + " (" + std::to_string(slot.width) + "x" + std::to_string(slot.height) + ")");
			} else {
				slot.quality = requirements.quality;
				slot.rejected = true;
				Core::log_error("Failed to upload texture: " + std::string(Optics::kBodyTextureDescriptors[index].identifier));
			}
		}

		const size_t night_index = Optics::kBodyTextureIdCount;
		EarthTextureSlot& night_slot = earth_slots_[night_index];
		if (!requirements.night) {
			if (requirements.any() && night_slot.resident) {
				release_earth_slot(night_index);
				loader.release(Optics::EarthMapKind::Night, night_slot.quality);
			}
		} else if (!night_slot.resident || night_slot.quality != requirements.quality) {
			const auto image = loader.try_acquire_earth_night(requirements.quality);
			if (image == nullptr) {
				pending = pending || loader.is_decoding(Optics::EarthMapKind::Night, requirements.quality);
			} else if (upload_earth_texture(*image, night_slot)) {
				night_slot.quality = requirements.quality;
				night_slot.rejected = false;
				write_earth_descriptor(night_index, night_slot.view);
			}
		}

		return pending;
	}

void destroy_spectral_lut() noexcept {
		if (spectral_lut_view_ != VK_NULL_HANDLE) {
			vkDestroyImageView(device_, spectral_lut_view_, nullptr);
			spectral_lut_view_ = VK_NULL_HANDLE;
		}
		if (spectral_lut_image_ != VK_NULL_HANDLE) {
			vkDestroyImage(device_, spectral_lut_image_, nullptr);
			spectral_lut_image_ = VK_NULL_HANDLE;
		}
		if (spectral_lut_memory_ != VK_NULL_HANDLE) {
			vkFreeMemory(device_, spectral_lut_memory_, nullptr);
			spectral_lut_memory_ = VK_NULL_HANDLE;
		}
		spectral_lut_resident_size_ = 0;
	}

	void write_spectral_lut_descriptor() noexcept {
		VkDescriptorImageInfo image_info{};
		image_info.sampler = spectral_lut_sampler_;
		image_info.imageView = spectral_lut_view_;
		image_info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

		std::array<VkWriteDescriptorSet, kMaxBandPipelineDepth> writes{};
		for (uint32_t i = 0; i < kMaxBandPipelineDepth; ++i) {
			writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[i].dstSet = slots_[i].descriptor_set;
			writes[i].dstBinding = 6;
			writes[i].descriptorCount = 1;
			writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			writes[i].pImageInfo = &image_info;
		}

		vkUpdateDescriptorSets(device_, kMaxBandPipelineDepth, writes.data(), 0, nullptr);
	}

	[[nodiscard]] bool ensure_spectral_lut(uint32_t requested_size) {
		if (!spectral_lut_supported_) {
			return false;
		}
		const uint32_t target_size = AccretionDiskModel::sanitize_lut_size(requested_size);
		if (target_size == spectral_lut_resident_size_ && spectral_lut_view_ != VK_NULL_HANDLE) {
			return true;
		}
		const auto& table = AccretionDiskModel::spectral_lut_table(target_size);
		std::vector<float> texels(static_cast<size_t>(target_size) * 4U, 1.0f);
		for (uint32_t i = 0; i < target_size; ++i) {
			texels[static_cast<size_t>(i) * 4U] = table[i][0];
			texels[static_cast<size_t>(i) * 4U + 1U] = table[i][1];
			texels[static_cast<size_t>(i) * 4U + 2U] = table[i][2];
		}

		VkImage new_image{VK_NULL_HANDLE};
		VkDeviceMemory new_memory{VK_NULL_HANDLE};
		if (!create_panorama_image(target_size, 1U, new_image, new_memory, 1U, VK_FORMAT_R32G32B32A32_SFLOAT)) {
			return false;
		}

		VkImageViewCreateInfo view_info{};
		view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		view_info.image = new_image;
		view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
		view_info.format = VK_FORMAT_R32G32B32A32_SFLOAT;
		view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		view_info.subresourceRange.levelCount = 1;
		view_info.subresourceRange.layerCount = 1;

		VkImageView new_view{VK_NULL_HANDLE};
		if (vkCreateImageView(device_, &view_info, nullptr, &new_view) != VK_SUCCESS) {
			vkDestroyImage(device_, new_image, nullptr);
			vkFreeMemory(device_, new_memory, nullptr);
			return false;
		}

		const VkDeviceSize required_bytes = static_cast<VkDeviceSize>(texels.size()) * sizeof(float);
		VkBuffer upload_buffer{VK_NULL_HANDLE};
		VkDeviceMemory upload_memory{VK_NULL_HANDLE};
		if (!create_buffer(
			required_bytes,
			VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
			upload_buffer,
			upload_memory
		)) {
			vkDestroyImageView(device_, new_view, nullptr);
			vkDestroyImage(device_, new_image, nullptr);
			vkFreeMemory(device_, new_memory, nullptr);
			return false;
		}

		void* mapped = nullptr;
		if (vkMapMemory(device_, upload_memory, 0, required_bytes, 0, &mapped) != VK_SUCCESS) {
			destroy_buffer(upload_buffer, upload_memory);
			vkDestroyImageView(device_, new_view, nullptr);
			vkDestroyImage(device_, new_image, nullptr);
			vkFreeMemory(device_, new_memory, nullptr);
			return false;
		}
		std::memcpy(mapped, texels.data(), static_cast<size_t>(required_bytes));
		vkUnmapMemory(device_, upload_memory);

		VkBufferImageCopy copy_region{};
		copy_region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		copy_region.imageSubresource.layerCount = 1;
		copy_region.imageExtent = VkExtent3D{target_size, 1U, 1U};
		const bool copied = submit_texture_upload(upload_buffer, new_image, std::span<const VkBufferImageCopy>(&copy_region, 1), 1U);
		destroy_buffer(upload_buffer, upload_memory);
		if (!copied) {
			vkDestroyImageView(device_, new_view, nullptr);
			vkDestroyImage(device_, new_image, nullptr);
			vkFreeMemory(device_, new_memory, nullptr);
			return false;
		}

		destroy_spectral_lut();
		spectral_lut_image_ = new_image;
		spectral_lut_memory_ = new_memory;
		spectral_lut_view_ = new_view;
		spectral_lut_resident_size_ = target_size;
		write_spectral_lut_descriptor();
		return true;
	}

public:
	struct ShaderSource {
		std::string_view file_name{"geodesic_tracer_fp64.comp.spv"};
		std::span<const uint32_t> embedded{};
		bool tile_dispatch{false};
		bool report_startup_progress{true};
		ShaderOptimizationLevel opt_level{ShaderOptimizationLevel::MaxPerformance};
		std::filesystem::path spirv_override_path{};
		std::function<void(const VulkanPipelineCache::CompileProgress&)> progress_callback{};
		const std::atomic<bool>* abort_flag{nullptr};
	};

	VulkanComputeExecutor() = default;

	~VulkanComputeExecutor() noexcept {
		shutdown();
	}

	VulkanComputeExecutor(const VulkanComputeExecutor&) = delete;
	VulkanComputeExecutor& operator=(const VulkanComputeExecutor&) = delete;

	private:
	[[nodiscard]] static bool resolve_shader_selection(
		const VulkanContext& context,
		const ShaderSource& source,
		std::string& out_shader_name,
		std::optional<std::vector<uint32_t>>& out_embedded_bytecode,
		std::string& out_error
	) {
		out_shader_name.assign(source.file_name);
		out_embedded_bytecode.reset();
		if (!context.supports_fp64() && (out_shader_name == "geodesic_tracer_fp64.comp.spv"
			|| out_shader_name == "geodesic_core_fp64.comp.spv"
			|| out_shader_name == "geodesic_extended_fp64.comp.spv"
			|| out_shader_name == "geodesic_complex_fp64.comp.spv")) {
			std::span<const uint32_t> ds_spv{};
			std::string ds_name = "geodesic_tracer_ds.comp.spv";
			if (out_shader_name == "geodesic_core_fp64.comp.spv") {
				ds_spv = embedded_geodesic_core_ds();
				ds_name = "geodesic_core_ds.comp.spv";
			} else if (out_shader_name == "geodesic_extended_fp64.comp.spv") {
				ds_spv = embedded_geodesic_extended_ds();
				ds_name = "geodesic_extended_ds.comp.spv";
			} else if (out_shader_name == "geodesic_complex_fp64.comp.spv") {
				ds_spv = embedded_geodesic_complex_ds();
				ds_name = "geodesic_complex_ds.comp.spv";
			} else {
				ds_spv = embedded_geodesic_tracer_ds();
			}
			if (!ds_spv.empty()) {
				out_shader_name = ds_name;
				out_embedded_bytecode = std::vector<uint32_t>(ds_spv.begin(), ds_spv.end());
			} else {
				out_shader_name = "geodesic_tracer_fp32.comp.spv";
				const auto fp32_spv = embedded_geodesic_tracer_fp32();
				if (!fp32_spv.empty()) {
					out_embedded_bytecode = std::vector<uint32_t>(fp32_spv.begin(), fp32_spv.end());
				}
			}
		} else if (!context.supports_fp64() && out_shader_name == "cluster_tile_tracer_fp64.comp.spv") {
			const auto tile_ds_spv = embedded_cluster_tile_tracer_ds();
			if (!tile_ds_spv.empty()) {
				out_shader_name = "cluster_tile_tracer_ds.comp.spv";
				out_embedded_bytecode = std::vector<uint32_t>(tile_ds_spv.begin(), tile_ds_spv.end());
			} else {
				out_shader_name = "cluster_tile_tracer_fp32.comp.spv";
				const auto tile_fp32_spv = embedded_cluster_tile_tracer_fp32();
				if (!tile_fp32_spv.empty()) {
					out_embedded_bytecode = std::vector<uint32_t>(tile_fp32_spv.begin(), tile_fp32_spv.end());
				}
			}
		} else if (!source.embedded.empty()) {
			out_embedded_bytecode = std::vector<uint32_t>(source.embedded.begin(), source.embedded.end());
		} else if (out_shader_name == "geodesic_tracer_ds.comp.spv") {
			const auto ds_spv = embedded_geodesic_tracer_ds();
			if (!ds_spv.empty()) {
				out_embedded_bytecode = std::vector<uint32_t>(ds_spv.begin(), ds_spv.end());
			}
		} else if (out_shader_name == "geodesic_core_ds.comp.spv") {
			const auto core_ds_spv = embedded_geodesic_core_ds();
			if (!core_ds_spv.empty()) {
				out_embedded_bytecode = std::vector<uint32_t>(core_ds_spv.begin(), core_ds_spv.end());
			}
		} else if (out_shader_name == "geodesic_extended_ds.comp.spv") {
			const auto ext_ds_spv = embedded_geodesic_extended_ds();
			if (!ext_ds_spv.empty()) {
				out_embedded_bytecode = std::vector<uint32_t>(ext_ds_spv.begin(), ext_ds_spv.end());
			}
		} else if (out_shader_name == "geodesic_complex_ds.comp.spv") {
			const auto cmp_ds_spv = embedded_geodesic_complex_ds();
			if (!cmp_ds_spv.empty()) {
				out_embedded_bytecode = std::vector<uint32_t>(cmp_ds_spv.begin(), cmp_ds_spv.end());
			}
		} else if (out_shader_name == "geodesic_tracer_fp32.comp.spv") {
			const auto fp32_spv = embedded_geodesic_tracer_fp32();
			if (!fp32_spv.empty()) {
				out_embedded_bytecode = std::vector<uint32_t>(fp32_spv.begin(), fp32_spv.end());
			}
		} else if (out_shader_name == "geodesic_core_fp32.comp.spv") {
			const auto core_fp32_spv = embedded_geodesic_core_fp32();
			if (!core_fp32_spv.empty()) {
				out_embedded_bytecode = std::vector<uint32_t>(core_fp32_spv.begin(), core_fp32_spv.end());
			}
		} else if (out_shader_name == "geodesic_extended_fp32.comp.spv") {
			const auto ext_fp32_spv = embedded_geodesic_extended_fp32();
			if (!ext_fp32_spv.empty()) {
				out_embedded_bytecode = std::vector<uint32_t>(ext_fp32_spv.begin(), ext_fp32_spv.end());
			}
		} else if (out_shader_name == "geodesic_complex_fp32.comp.spv") {
			const auto cmp_fp32_spv = embedded_geodesic_complex_fp32();
			if (!cmp_fp32_spv.empty()) {
				out_embedded_bytecode = std::vector<uint32_t>(cmp_fp32_spv.begin(), cmp_fp32_spv.end());
			}
		} else if (out_shader_name == "geodesic_tracer_fp64.comp.spv") {
			const auto fp64_spv = embedded_geodesic_tracer_fp64();
			if (!fp64_spv.empty()) {
				out_embedded_bytecode = std::vector<uint32_t>(fp64_spv.begin(), fp64_spv.end());
			}
		} else if (out_shader_name == "cluster_tile_tracer_fp32.comp.spv") {
			const auto fp32_tile_spv = embedded_cluster_tile_tracer_fp32();
			if (!fp32_tile_spv.empty()) {
				out_embedded_bytecode = std::vector<uint32_t>(fp32_tile_spv.begin(), fp32_tile_spv.end());
			}
		} else if (out_shader_name == "cluster_tile_tracer_ds.comp.spv") {
			const auto ds_tile_spv = embedded_cluster_tile_tracer_ds();
			if (!ds_tile_spv.empty()) {
				out_embedded_bytecode = std::vector<uint32_t>(ds_tile_spv.begin(), ds_tile_spv.end());
			}
		} else if (out_shader_name == "cluster_tile_tracer_fp64.comp.spv") {
			const auto fp64_tile_spv = embedded_cluster_tile_tracer_fp64();
			if (!fp64_tile_spv.empty()) {
				out_embedded_bytecode = std::vector<uint32_t>(fp64_tile_spv.begin(), fp64_tile_spv.end());
			}
		}
		if (!context.supports_fp64() && out_shader_name.find("fp64") != std::string::npos) {
			out_error = "Active Vulkan device does not support shaderFloat64 for " + out_shader_name + ".";
			return false;
		}
		return true;
	}

	[[nodiscard]] static std::optional<std::vector<uint32_t>> load_resolved_bytecode(
		const ShaderSource& source,
		std::string_view selected_shader_name,
		const std::optional<std::vector<uint32_t>>& embedded_bytecode
	) {
		std::optional<std::vector<uint32_t>> bytecode;
		if (!source.spirv_override_path.empty()) {
			bytecode = VulkanPipelineCache::load_spirv_bytecode(source.spirv_override_path);
		}
		if (!bytecode.has_value()) {
			const auto spirv_path = VulkanPipelineCache::find_named_spirv_path(selected_shader_name);
			if (spirv_path.has_value()) {
				bytecode = VulkanPipelineCache::load_spirv_bytecode(*spirv_path);
			}
		}
		if (!bytecode.has_value() && embedded_bytecode.has_value() && embedded_bytecode->size() >= 64U && embedded_bytecode->front() == 0x07230203U) {
			bytecode = embedded_bytecode;
		}
		return bytecode;
	}

	[[nodiscard]] static bool create_compute_layouts(
		VkDevice device,
		VkDescriptorSetLayout& out_descriptor_layout,
		VkPipelineLayout& out_pipeline_layout
	) noexcept {
		std::array<VkDescriptorSetLayoutBinding, 12> bindings{};
		bindings[0].binding = 0;
		bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		bindings[0].descriptorCount = 1;
		bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

		bindings[1].binding = 1;
		bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[1].descriptorCount = 1;
		bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

		bindings[2].binding = 2;
		bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[2].descriptorCount = 1;
		bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

		bindings[3].binding = 3;
		bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		bindings[3].descriptorCount = 1;
		bindings[3].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

		bindings[4].binding = 4;
		bindings[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[4].descriptorCount = 1;
		bindings[4].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

		bindings[5].binding = 5;
		bindings[5].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		bindings[5].descriptorCount = kBodyTextureDescriptorCount;
		bindings[5].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

		bindings[6].binding = 6;
		bindings[6].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		bindings[6].descriptorCount = 1;
		bindings[6].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

		bindings[7].binding = 7;
		bindings[7].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[7].descriptorCount = 1;
		bindings[7].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

		bindings[8].binding = 8;
		bindings[8].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[8].descriptorCount = 1;
		bindings[8].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

		bindings[9].binding = 9;
		bindings[9].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[9].descriptorCount = 1;
		bindings[9].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

		bindings[10].binding = 10;
		bindings[10].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[10].descriptorCount = 1;
		bindings[10].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

		bindings[11].binding = 11;
		bindings[11].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[11].descriptorCount = 1;
		bindings[11].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

		VkDescriptorSetLayoutCreateInfo layout_info{};
		layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
		layout_info.bindingCount = static_cast<uint32_t>(bindings.size());
		layout_info.pBindings = bindings.data();
		if (vkCreateDescriptorSetLayout(device, &layout_info, nullptr, &out_descriptor_layout) != VK_SUCCESS) {
			return false;
		}

		VkPipelineLayoutCreateInfo pipeline_layout_info{};
		pipeline_layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
		pipeline_layout_info.setLayoutCount = 1;
		pipeline_layout_info.pSetLayouts = &out_descriptor_layout;
		if (vkCreatePipelineLayout(device, &pipeline_layout_info, nullptr, &out_pipeline_layout) != VK_SUCCESS) {
			vkDestroyDescriptorSetLayout(device, out_descriptor_layout, nullptr);
			out_descriptor_layout = VK_NULL_HANDLE;
			return false;
		}
		return true;
	}

public:
	[[nodiscard]] bool initialize(VulkanContext& context) {
		return initialize(context, ShaderSource{});
	}

	[[nodiscard]] bool initialize(VulkanContext& context, const ShaderSource& source, std::recursive_mutex* queue_mutex = nullptr) {
		if (!context.has_compute_device()) {
			return false;
		}

		device_ = context.device();
		physical_device_ = context.physical_device();
		compute_queue_ = context.compute_queue();
		command_pool_ = context.command_pool();
		queue_mutex_ = queue_mutex;
		vkGetPhysicalDeviceMemoryProperties(physical_device_, &memory_properties_);
		const bool report_progress = source.report_startup_progress;

		last_error_message_.clear();
		std::string selected_shader_name;
		std::optional<std::vector<uint32_t>> embedded_bytecode;
		if (!resolve_shader_selection(context, source, selected_shader_name, embedded_bytecode, last_error_message_)) {
			return false;
		}
		if (report_progress) {
			Startup::begin_subtask("shader.spirv", "SPIR-V modules & descriptor layouts", "Locating " + selected_shader_name, 3);
			Startup::note("Locating the compute shader bytecode (" + selected_shader_name + ")...");
		}
		const auto bytecode = load_resolved_bytecode(source, selected_shader_name, embedded_bytecode);
		if (!bytecode.has_value()) {
			last_error_message_ = "SPIR-V bytecode not found or invalid for " + selected_shader_name + ".";
			if (report_progress) {
				Startup::fail_subtask("shader.spirv", "SPIR-V bytecode not found");
			}
			return false;
		}

		if (report_progress) {
			Startup::update_subtask("shader.spirv", 0.33f, "Creating VkShaderModule (" + std::to_string(bytecode->size() * sizeof(uint32_t) / 1024U) + " KiB)", 1, 3);
			Startup::note("Validating and loading the SPIR-V module (" + std::to_string(bytecode->size() * sizeof(uint32_t) / 1024U) + " KiB)...");
		}
		VkShaderModuleCreateInfo shader_info{};
		shader_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
		shader_info.codeSize = bytecode->size() * sizeof(uint32_t);
		shader_info.pCode = bytecode->data();
		if (const VkResult mod_res = vkCreateShaderModule(device_, &shader_info, nullptr, &shader_module_); mod_res != VK_SUCCESS) {
			last_error_message_ = "vkCreateShaderModule failed for " + selected_shader_name + " (" + vk_result_name(mod_res) + " = " + std::to_string(static_cast<int>(mod_res)) + ").";
			if (report_progress) {
				Startup::fail_subtask("shader.spirv", "Failed to create VkShaderModule");
			}
			return false;
		}

		if (report_progress) {
			Startup::update_subtask("shader.spirv", 0.66f, "Creating descriptor and pipeline layouts", 2, 3);
			Startup::note("Declaring descriptor bindings: camera uniform, pixel output, bodies, work counter and texture samplers...");
		}
		if (!create_compute_layouts(device_, descriptor_set_layout_, pipeline_layout_)) {
			if (report_progress) {
				Startup::fail_subtask("shader.spirv", "Failed to create descriptor or pipeline layout");
			}
			return false;
		}
		if (report_progress) {
			Startup::complete_subtask("shader.spirv", "SPIR-V module and descriptor layout ready");
		}

		VkPipelineShaderStageCreateInfo stage_info{};
		stage_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stage_info.stage = VK_SHADER_STAGE_COMPUTE_BIT;
		stage_info.module = shader_module_;
		stage_info.pName = "main";

		selected_opt_level_ = source.opt_level;
		pipeline_cache_.set_shader_metadata(selected_shader_name, bytecode->size() * sizeof(uint32_t), source.opt_level);
		pipeline_cache_.create(device_, physical_device_, selected_shader_name, report_progress, source.opt_level);

		if (report_progress) {
			Startup::begin_subtask("shader.pipeline", "Vulkan compute pipeline compiler", "Preparing compute pipeline", 4);
			Startup::note("Describing the compute stage (entry point main, workgroup 16x16)...");
		}
		VkComputePipelineCreateInfo pipeline_info{};
		pipeline_info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
		pipeline_info.stage = stage_info;
		pipeline_info.layout = pipeline_layout_;

		if (const VkResult build_res = pipeline_cache_.build_compute_pipeline(device_, pipeline_info, compute_pipeline_, report_progress, source.progress_callback, source.abort_flag); build_res != VK_SUCCESS) {
			last_error_message_ = "Compute pipeline compilation failed for " + selected_shader_name + " (" + vk_result_name(build_res) + " = " + std::to_string(static_cast<int>(build_res)) + ").";
			if (report_progress) {
				Startup::fail_subtask("shader.pipeline", last_error_message_);
			}
			if (auto abandoned = pipeline_cache_.take_abandoned_task()) {
				std::lock_guard<std::mutex> task_lock(abandoned->mutex);
				if (!abandoned->finished) {
					abandoned->shader_module = shader_module_;
					abandoned->pipeline_layout = pipeline_layout_;
					abandoned->descriptor_set_layout = descriptor_set_layout_;
					abandoned->pipeline_cache = pipeline_cache_.release_handle();
					shader_module_ = VK_NULL_HANDLE;
					pipeline_layout_ = VK_NULL_HANDLE;
					descriptor_set_layout_ = VK_NULL_HANDLE;
				}
			}
			return false;
		}
		if (report_progress) {
			Startup::complete_subtask("shader.pipeline", "Compute pipeline compiled");
			Startup::begin_subtask("shader.cache", "Driver PSO cache & specialization", "Saving pipeline cache to disk", 1);
		}
		pipeline_cache_.store(device_, selected_shader_name, report_progress, source.opt_level);
		if (report_progress) {
			Startup::complete_subtask("shader.cache", "Pipeline cache synchronized");
		}

		if (!source.tile_dispatch) {
			const auto prepass_spirv_path = VulkanPipelineCache::find_named_spirv_path("tile_prepass.comp.spv");
			if (prepass_spirv_path.has_value()) {
				const auto prepass_bytecode = VulkanPipelineCache::load_spirv_bytecode(*prepass_spirv_path);
				if (prepass_bytecode.has_value()) {
					VkShaderModuleCreateInfo prepass_shader_info{};
					prepass_shader_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
					prepass_shader_info.codeSize = prepass_bytecode->size() * sizeof(uint32_t);
					prepass_shader_info.pCode = prepass_bytecode->data();
					if (vkCreateShaderModule(device_, &prepass_shader_info, nullptr, &tile_prepass_shader_module_) == VK_SUCCESS) {
						VkPipelineShaderStageCreateInfo prepass_stage{};
						prepass_stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
						prepass_stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
						prepass_stage.module = tile_prepass_shader_module_;
						prepass_stage.pName = "main";
						VkComputePipelineCreateInfo prepass_ci{};
						prepass_ci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
						prepass_ci.stage = prepass_stage;
						prepass_ci.layout = pipeline_layout_;
						if (vkCreateComputePipelines(device_, pipeline_cache_.handle(), 1, &prepass_ci, nullptr, &tile_prepass_pipeline_) != VK_SUCCESS) {
							tile_prepass_pipeline_ = VK_NULL_HANDLE;
						} else {
							pipeline_cache_.store(device_, selected_shader_name, false, source.opt_level);
						}
					}
				}
			}
		}

		if (report_progress) {
			Startup::note("Creating the descriptor pool (" + std::to_string(kMaxBandPipelineDepth) + " pipelined slots)...");
		}
		std::array<VkDescriptorPoolSize, 3> pool_sizes{};
		pool_sizes[0] = VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kMaxBandPipelineDepth};
		pool_sizes[1] = VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 8U * kMaxBandPipelineDepth};
		pool_sizes[2] = VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, static_cast<uint32_t>(kBodyTextureDescriptorCount + 2U) * kMaxBandPipelineDepth};

		VkDescriptorPoolCreateInfo pool_info{};
		pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
		pool_info.maxSets = kMaxBandPipelineDepth;
		pool_info.poolSizeCount = static_cast<uint32_t>(pool_sizes.size());
		pool_info.pPoolSizes = pool_sizes.data();

		if (vkCreateDescriptorPool(device_, &pool_info, nullptr, &descriptor_pool_) != VK_SUCCESS) {
			return false;
		}

		if (report_progress) {
			Startup::note("Allocating descriptor sets for band pipeline slots...");
		}
		std::array<VkDescriptorSetLayout, kMaxBandPipelineDepth> slot_layouts{};
		slot_layouts.fill(descriptor_set_layout_);
		std::array<VkDescriptorSet, kMaxBandPipelineDepth> allocated_sets{};
		VkDescriptorSetAllocateInfo set_alloc_info{};
		set_alloc_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
		set_alloc_info.descriptorPool = descriptor_pool_;
		set_alloc_info.descriptorSetCount = kMaxBandPipelineDepth;
		set_alloc_info.pSetLayouts = slot_layouts.data();

		if (vkAllocateDescriptorSets(device_, &set_alloc_info, allocated_sets.data()) != VK_SUCCESS) {
			return false;
		}
		for (uint32_t i = 0; i < kMaxBandPipelineDepth; ++i) {
			slots_[i].descriptor_set = allocated_sets[i];
		}

		if (report_progress) {
			Startup::note("Allocating the camera uniform buffers (" + std::to_string(sizeof(GpuCameraPushConstants) / 1024U) + " KiB per slot, host visible)...");
		}
		for (uint32_t i = 0; i < kMaxBandPipelineDepth; ++i) {
			if (!create_buffer(
				sizeof(GpuCameraPushConstants),
				VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
				VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
				slots_[i].uniform_buffer,
				slots_[i].uniform_memory
			)) {
				return false;
			}
			if (vkMapMemory(device_, slots_[i].uniform_memory, 0, sizeof(GpuCameraPushConstants), 0, &slots_[i].uniform_mapped) != VK_SUCCESS) {
				return false;
			}
			VkDescriptorBufferInfo uniform_info{};
			uniform_info.buffer = slots_[i].uniform_buffer;
			uniform_info.offset = 0;
			uniform_info.range = sizeof(GpuCameraPushConstants);

			VkWriteDescriptorSet uniform_write{};
			uniform_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			uniform_write.dstSet = slots_[i].descriptor_set;
			uniform_write.dstBinding = 0;
			uniform_write.descriptorCount = 1;
			uniform_write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
			uniform_write.pBufferInfo = &uniform_info;
			vkUpdateDescriptorSets(device_, 1, &uniform_write, 0, nullptr);
		}

		if (report_progress) {
			Startup::note("Creating the persistent work queue counters...");
		}
		{
			VkPhysicalDeviceProperties queue_dev_props{};
			vkGetPhysicalDeviceProperties(physical_device_, &queue_dev_props);
			if (queue_dev_props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
				if (selected_shader_name.find("fp64") != std::string::npos) {
					persistent_workgroup_count_ = 32U;
				} else if (selected_shader_name.find("_ds") != std::string::npos) {
					persistent_workgroup_count_ = 64U;
				} else {
					persistent_workgroup_count_ = 128U;
				}
			} else if (queue_dev_props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
				persistent_workgroup_count_ = 48U;
			} else {
				persistent_workgroup_count_ = 32U;
			}
		}
		for (uint32_t i = 0; i < kMaxBandPipelineDepth; ++i) {
			if (!create_buffer(
				sizeof(uint32_t),
				VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
				VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
				slots_[i].persistent_counter_buffer,
				slots_[i].persistent_counter_memory
			)) {
				return false;
			}
			if (vkMapMemory(device_, slots_[i].persistent_counter_memory, 0, sizeof(uint32_t), 0, &slots_[i].persistent_counter_mapped) != VK_SUCCESS) {
				return false;
			}
			*static_cast<uint32_t*>(slots_[i].persistent_counter_mapped) = 0U;

			VkDescriptorBufferInfo persistent_counter_info{};
			persistent_counter_info.buffer = slots_[i].persistent_counter_buffer;
			persistent_counter_info.offset = 0;
			persistent_counter_info.range = sizeof(uint32_t);

			VkWriteDescriptorSet counter_write{};
			counter_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			counter_write.dstSet = slots_[i].descriptor_set;
			counter_write.dstBinding = 4;
			counter_write.descriptorCount = 1;
			counter_write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
			counter_write.pBufferInfo = &persistent_counter_info;
			vkUpdateDescriptorSets(device_, 1, &counter_write, 0, nullptr);
		}

		if (report_progress) {
			Startup::note("Allocating output and staging buffers...");
		}
		for (uint32_t i = 0; i < kMaxBandPipelineDepth; ++i) {
			if (!ensure_output_capacity(slots_[i], 64 * 64)) {
				return false;
			}
			if (!ensure_tile_mask_capacity(slots_[i], 64)) {
				return false;
			}
		}

		if (report_progress) {
			Startup::note("Allocating the celestial body storage buffer...");
		}
		if (!ensure_body_capacity(1)) {
			return false;
		}
		if (!ensure_bvh_capacity(1)) {
			return false;
		}
		if (!ensure_complex_shape_capacity(1)) {
			return false;
		}
		if (!ensure_mesh_triangle_capacity(1)) {
			return false;
		}
		if (!ensure_mesh_bvh_capacity(1)) {
			return false;
		}

		if (report_progress) {
			Startup::note("Recording command buffers and synchronization objects...");
		}
		std::array<VkCommandBuffer, kMaxBandPipelineDepth + 1U> cmd_buffers{};
		VkCommandBufferAllocateInfo cmd_alloc_info{};
		cmd_alloc_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
		cmd_alloc_info.commandPool = command_pool_;
		cmd_alloc_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
		cmd_alloc_info.commandBufferCount = kMaxBandPipelineDepth + 1U;

		{
			std::unique_lock<std::recursive_mutex> pool_lock;
			if (queue_mutex_ != nullptr) {
				pool_lock = std::unique_lock<std::recursive_mutex>(*queue_mutex_);
			}
			if (vkAllocateCommandBuffers(device_, &cmd_alloc_info, cmd_buffers.data()) != VK_SUCCESS) {
				return false;
			}
		}
		for (uint32_t i = 0; i < kMaxBandPipelineDepth; ++i) {
			slots_[i].command_buffer = cmd_buffers[i];
		}
		upload_command_buffer_ = cmd_buffers[kMaxBandPipelineDepth];

		VkFenceCreateInfo fence_info{};
		fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
		for (uint32_t i = 0; i < kMaxBandPipelineDepth; ++i) {
			if (vkCreateFence(device_, &fence_info, nullptr, &slots_[i].fence) != VK_SUCCESS) {
				return false;
			}
		}
		if (vkCreateFence(device_, &fence_info, nullptr, &upload_fence_) != VK_SUCCESS) {
			return false;
		}

		if (report_progress) {
			Startup::note("Creating samplers and the placeholder sky panorama...");
		}
		VkSamplerCreateInfo panorama_sampler_info{};
		panorama_sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
		panorama_sampler_info.magFilter = VK_FILTER_LINEAR;
		panorama_sampler_info.minFilter = VK_FILTER_LINEAR;
		panorama_sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
		panorama_sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
		panorama_sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		panorama_sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		panorama_sampler_info.maxLod = 0.0f;
		panorama_sampler_info.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
		panorama_supported_ = (vkCreateSampler(device_, &panorama_sampler_info, nullptr, &panorama_sampler_) == VK_SUCCESS);

		if (panorama_supported_) {
			(void)ensure_panorama_placeholder();
		}

		if (report_progress) {
			Startup::note("Uploading the Earth texture placeholders to the GPU...");
		}
		VkSamplerCreateInfo earth_sampler_info{};
		earth_sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
		earth_sampler_info.magFilter = VK_FILTER_LINEAR;
		earth_sampler_info.minFilter = VK_FILTER_LINEAR;
		earth_sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
		earth_sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
		earth_sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		earth_sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		earth_sampler_info.minLod = 0.0f;
		earth_sampler_info.maxLod = VK_LOD_CLAMP_NONE;
		earth_sampler_info.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
		earth_supported_ = (vkCreateSampler(device_, &earth_sampler_info, nullptr, &earth_sampler_) == VK_SUCCESS);
		if (earth_supported_) {
			earth_supported_ = upload_earth_texture(Optics::EarthTextureImage::make_placeholder(), earth_placeholder_);
		}
		if (!earth_supported_) {
			return false;
		}
		for (size_t index = 0; index < earth_slots_.size(); ++index) {
			write_earth_descriptor(index, earth_placeholder_.view);
		}

		VkSamplerCreateInfo lut_sampler_info{};
		lut_sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
		lut_sampler_info.magFilter = VK_FILTER_NEAREST;
		lut_sampler_info.minFilter = VK_FILTER_NEAREST;
		lut_sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
		lut_sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		lut_sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		lut_sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		lut_sampler_info.maxLod = 0.0f;
		lut_sampler_info.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
		spectral_lut_supported_ = (vkCreateSampler(device_, &lut_sampler_info, nullptr, &spectral_lut_sampler_) == VK_SUCCESS);
		if (spectral_lut_supported_) {
			spectral_lut_supported_ = ensure_spectral_lut(1024U);
		}

		VkPhysicalDeviceProperties selected_dev_props{};
		vkGetPhysicalDeviceProperties(physical_device_, &selected_dev_props);
		device_name_ = selected_dev_props.deviceName;
		supports_device_fault_ = context.supports_device_fault();
		selected_shader_name_ = selected_shader_name;
		tile_dispatch_ = source.tile_dispatch;
		device_lost_ = false;
		hard_device_lost_ = false;
		timed_out_ = false;
		ready_ = true;
		spec_state_ = std::make_shared<SpecSharedState>();
		spec_state_->device = device_;
		spec_state_->shader_module = shader_module_;
		spec_state_->pipeline_layout = pipeline_layout_;
		spec_state_->descriptor_set_layout = descriptor_set_layout_;
		spec_state_->pipeline_cache = pipeline_cache_.handle();
		spec_state_->shader_name = selected_shader_name_;
		spec_state_->opt_level = selected_opt_level_;
		spec_state_->cache_ptr = &pipeline_cache_;
		spec_state_->specialized_count_ptr = &specialized_pipeline_count_;
		spec_state_->running = true;
		spec_worker_ = std::thread(&VulkanComputeExecutor::spec_worker_loop, spec_state_);
		return true;
	}

	[[nodiscard]] SpecializationState specialization_state() const noexcept {
		return last_spec_state_.load(std::memory_order_relaxed);
	}

	[[nodiscard]] uint32_t specialized_pipeline_count() const noexcept {
		return specialized_pipeline_count_.load(std::memory_order_relaxed);
	}

	[[nodiscard]] bool is_ready() const noexcept {
		return ready_ && !device_lost_;
	}

	[[nodiscard]] bool is_hard_device_lost() const noexcept {
		return hard_device_lost_;
	}

	[[nodiscard]] const std::string& last_error_message() const noexcept {
		return last_error_message_;
	}

	[[nodiscard]] bool await_earth_textures(const EarthTextureRequirements& requirements, std::chrono::milliseconds timeout) {
		const auto deadline = std::chrono::steady_clock::now() + timeout;
		while (synchronize_earth_textures(requirements)) {
			if (!is_ready() || std::chrono::steady_clock::now() >= deadline) {
				return false;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}
		return true;
	}

	void shutdown() noexcept {
		if (spec_state_ != nullptr) {
			bool joined = false;
			std::shared_ptr<VulkanPipelineCache::CompileTask> abandoned_spec_task;
			{
				std::unique_lock<std::mutex> spec_lock(spec_state_->mutex);
				spec_state_->stop = true;
				spec_state_->queue.clear();
				spec_state_->cache_ptr = nullptr;
				spec_state_->specialized_count_ptr = nullptr;
				spec_state_->cv.notify_all();
				if (spec_state_->done_cv.wait_for(spec_lock, std::chrono::milliseconds(50), [&]() { return !spec_state_->running; })) {
					joined = true;
				} else {
					spec_state_->abandoned_ownership = true;
					spec_state_->shader_module = shader_module_;
					spec_state_->pipeline_layout = pipeline_layout_;
					spec_state_->descriptor_set_layout = descriptor_set_layout_;
					spec_state_->pipeline_cache = pipeline_cache_.release_handle();
					shader_module_ = VK_NULL_HANDLE;
					pipeline_layout_ = VK_NULL_HANDLE;
					descriptor_set_layout_ = VK_NULL_HANDLE;
					abandoned_spec_task = std::make_shared<VulkanPipelineCache::CompileTask>();
					abandoned_spec_task->device = device_;
					spec_state_->abandoned_task = abandoned_spec_task;
				}
			}
			if (abandoned_spec_task != nullptr) {
				VulkanPipelineCache::register_abandoned_task(abandoned_spec_task);
			}
			if (joined) {
				if (spec_worker_.joinable()) {
					spec_worker_.join();
				}
				std::lock_guard<std::mutex> cache_lock(spec_state_->cache_store_mutex);
				for (auto& [k, entry] : spec_state_->pipelines) {
					if (entry.pipeline != VK_NULL_HANDLE) {
						vkDestroyPipeline(device_, entry.pipeline, nullptr);
						entry.pipeline = VK_NULL_HANDLE;
					}
				}
				spec_state_->pipelines.clear();
			} else if (spec_worker_.joinable()) {
				spec_worker_.detach();
			}
			spec_state_.reset();
			specialized_pipeline_count_.store(0U, std::memory_order_relaxed);
		}
		if (device_ == VK_NULL_HANDLE) {
			ready_ = false;
			return;
		}
		if (!hard_device_lost_) {
			if (timed_out_) {
				std::array<VkFence, kMaxBandPipelineDepth + 1U> active_fences{};
				uint32_t active_count = 0;
				for (const auto& slot : slots_) {
					if (slot.fence != VK_NULL_HANDLE && slot.in_flight) {
						active_fences[active_count++] = slot.fence;
					}
				}
				if (upload_fence_ != VK_NULL_HANDLE && upload_in_flight_) {
					active_fences[active_count++] = upload_fence_;
				}
				if (active_count == 0U || vkWaitForFences(device_, active_count, active_fences.data(), VK_TRUE, 2000000000ULL) == VK_SUCCESS) {
					vkDeviceWaitIdle(device_);
				}
			} else {
				vkDeviceWaitIdle(device_);
			}
		}

		for (auto& slot : slots_) {
			if (slot.fence != VK_NULL_HANDLE) { vkDestroyFence(device_, slot.fence, nullptr); slot.fence = VK_NULL_HANDLE; }
			if (slot.command_buffer != VK_NULL_HANDLE && command_pool_ != VK_NULL_HANDLE) {
				vkFreeCommandBuffers(device_, command_pool_, 1, &slot.command_buffer);
				slot.command_buffer = VK_NULL_HANDLE;
			}
			destroy_buffer(slot.uniform_buffer, slot.uniform_memory, &slot.uniform_mapped);
			destroy_buffer(slot.storage_buffer, slot.storage_memory);
			destroy_buffer(slot.staging_buffer, slot.staging_memory, &slot.staging_mapped);
			destroy_buffer(slot.tile_mask_buffer, slot.tile_mask_memory);
			destroy_buffer(slot.persistent_counter_buffer, slot.persistent_counter_memory, &slot.persistent_counter_mapped);
			slot.storage_capacity_bytes = 0;
			slot.tile_mask_capacity_bytes = 0;
			slot.descriptor_set = VK_NULL_HANDLE;
			slot.in_flight = false;
		}
		upload_in_flight_ = false;
		if (upload_fence_ != VK_NULL_HANDLE) { vkDestroyFence(device_, upload_fence_, nullptr); upload_fence_ = VK_NULL_HANDLE; }
		if (upload_command_buffer_ != VK_NULL_HANDLE && command_pool_ != VK_NULL_HANDLE) {
			vkFreeCommandBuffers(device_, command_pool_, 1, &upload_command_buffer_);
			upload_command_buffer_ = VK_NULL_HANDLE;
		}

		destroy_buffer(body_buffer_, body_memory_, &body_mapped_);
		destroy_buffer(bvh_buffer_, bvh_memory_, &bvh_mapped_);
		bvh_capacity_bytes_ = 0;
		destroy_buffer(complex_shape_buffer_, complex_shape_memory_, &complex_shape_mapped_);
		complex_shape_capacity_bytes_ = 0;
		destroy_buffer(mesh_triangle_buffer_, mesh_triangle_memory_, &mesh_triangle_mapped_);
		mesh_triangle_capacity_bytes_ = 0;
		destroy_buffer(mesh_bvh_buffer_, mesh_bvh_memory_, &mesh_bvh_mapped_);
		mesh_bvh_capacity_bytes_ = 0;
		destroy_panorama_texture();
		for (auto& earth_slot : earth_slots_) {
			destroy_earth_texture(earth_slot);
		}
		destroy_earth_texture(earth_placeholder_);
		if (earth_sampler_ != VK_NULL_HANDLE) {
			vkDestroySampler(device_, earth_sampler_, nullptr);
			earth_sampler_ = VK_NULL_HANDLE;
		}
		earth_supported_ = false;
		destroy_spectral_lut();
		if (spectral_lut_sampler_ != VK_NULL_HANDLE) {
			vkDestroySampler(device_, spectral_lut_sampler_, nullptr);
			spectral_lut_sampler_ = VK_NULL_HANDLE;
		}
		spectral_lut_supported_ = false;
		if (panorama_sampler_ != VK_NULL_HANDLE) {
			vkDestroySampler(device_, panorama_sampler_, nullptr);
			panorama_sampler_ = VK_NULL_HANDLE;
		}
		panorama_image_.reset();
		baked_sky_image_.reset();
		panorama_width_ = 0;
		panorama_height_ = 0;
		last_panorama_key_ = 0xFFFFFFFFU;
		panorama_supported_ = false;
		body_capacity_bytes_ = 0;

		if (descriptor_pool_ != VK_NULL_HANDLE) { vkDestroyDescriptorPool(device_, descriptor_pool_, nullptr); descriptor_pool_ = VK_NULL_HANDLE; }
		if (tile_prepass_pipeline_ != VK_NULL_HANDLE) { vkDestroyPipeline(device_, tile_prepass_pipeline_, nullptr); tile_prepass_pipeline_ = VK_NULL_HANDLE; }
		if (compute_pipeline_ != VK_NULL_HANDLE) { vkDestroyPipeline(device_, compute_pipeline_, nullptr); compute_pipeline_ = VK_NULL_HANDLE; }
		pipeline_cache_.destroy(device_);
		if (pipeline_layout_ != VK_NULL_HANDLE) { vkDestroyPipelineLayout(device_, pipeline_layout_, nullptr); pipeline_layout_ = VK_NULL_HANDLE; }
		if (descriptor_set_layout_ != VK_NULL_HANDLE) { vkDestroyDescriptorSetLayout(device_, descriptor_set_layout_, nullptr); descriptor_set_layout_ = VK_NULL_HANDLE; }
		if (tile_prepass_shader_module_ != VK_NULL_HANDLE) { vkDestroyShaderModule(device_, tile_prepass_shader_module_, nullptr); tile_prepass_shader_module_ = VK_NULL_HANDLE; }
		if (shader_module_ != VK_NULL_HANDLE) { vkDestroyShaderModule(device_, shader_module_, nullptr); shader_module_ = VK_NULL_HANDLE; }

		device_ = VK_NULL_HANDLE;
		physical_device_ = VK_NULL_HANDLE;
		compute_queue_ = VK_NULL_HANDLE;
		command_pool_ = VK_NULL_HANDLE;
		ready_ = false;
	}

	[[nodiscard]] bool ensure_body_capacity(size_t body_count) {
		const VkDeviceSize required_bytes = static_cast<VkDeviceSize>(std::max<size_t>(body_count, 1)) * sizeof(GpuBodyGpuLayout);
		if (required_bytes <= body_capacity_bytes_ && body_buffer_ != VK_NULL_HANDLE) {
			return true;
		}

		destroy_buffer(body_buffer_, body_memory_, &body_mapped_);
		body_capacity_bytes_ = 0;

		if (!create_buffer(
			required_bytes,
			VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
			body_buffer_,
			body_memory_
		)) {
			return false;
		}

		if (vkMapMemory(device_, body_memory_, 0, required_bytes, 0, &body_mapped_) != VK_SUCCESS) {
			destroy_buffer(body_buffer_, body_memory_);
			return false;
		}

		body_capacity_bytes_ = required_bytes;

		VkDescriptorBufferInfo body_info{};
		body_info.buffer = body_buffer_;
		body_info.offset = 0;
		body_info.range = VK_WHOLE_SIZE;

		std::array<VkWriteDescriptorSet, kMaxBandPipelineDepth> writes{};
		for (uint32_t i = 0; i < kMaxBandPipelineDepth; ++i) {
			writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[i].dstSet = slots_[i].descriptor_set;
			writes[i].dstBinding = 2;
			writes[i].descriptorCount = 1;
			writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
			writes[i].pBufferInfo = &body_info;
		}

		vkUpdateDescriptorSets(device_, kMaxBandPipelineDepth, writes.data(), 0, nullptr);
		return true;
	}

	[[nodiscard]] bool ensure_bvh_capacity(size_t node_count) {
		const VkDeviceSize required_bytes = static_cast<VkDeviceSize>(std::max<size_t>(node_count, 1)) * sizeof(GpuBodyBvhNode);
		if (required_bytes <= bvh_capacity_bytes_ && bvh_buffer_ != VK_NULL_HANDLE) {
			return true;
		}

		destroy_buffer(bvh_buffer_, bvh_memory_, &bvh_mapped_);
		bvh_capacity_bytes_ = 0;

		if (!create_buffer(
			required_bytes,
			VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
			bvh_buffer_,
			bvh_memory_
		)) {
			return false;
		}

		if (vkMapMemory(device_, bvh_memory_, 0, required_bytes, 0, &bvh_mapped_) != VK_SUCCESS) {
			destroy_buffer(bvh_buffer_, bvh_memory_);
			return false;
		}

		bvh_capacity_bytes_ = required_bytes;

		VkDescriptorBufferInfo bvh_info{};
		bvh_info.buffer = bvh_buffer_;
		bvh_info.offset = 0;
		bvh_info.range = VK_WHOLE_SIZE;

		std::array<VkWriteDescriptorSet, kMaxBandPipelineDepth> writes{};
		for (uint32_t i = 0; i < kMaxBandPipelineDepth; ++i) {
			writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[i].dstSet = slots_[i].descriptor_set;
			writes[i].dstBinding = 8;
			writes[i].descriptorCount = 1;
			writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
			writes[i].pBufferInfo = &bvh_info;
		}

		vkUpdateDescriptorSets(device_, kMaxBandPipelineDepth, writes.data(), 0, nullptr);
		return true;
	}

	[[nodiscard]] bool ensure_complex_shape_capacity(size_t shape_count) {
		const VkDeviceSize required_bytes = static_cast<VkDeviceSize>(std::max<size_t>(shape_count, 1)) * sizeof(GpuComplexShape);
		if (required_bytes <= complex_shape_capacity_bytes_ && complex_shape_buffer_ != VK_NULL_HANDLE) {
			return true;
		}
		destroy_buffer(complex_shape_buffer_, complex_shape_memory_, &complex_shape_mapped_);
		complex_shape_capacity_bytes_ = 0;
		if (!create_buffer(required_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, complex_shape_buffer_, complex_shape_memory_)) {
			return false;
		}
		if (vkMapMemory(device_, complex_shape_memory_, 0, required_bytes, 0, &complex_shape_mapped_) != VK_SUCCESS) {
			destroy_buffer(complex_shape_buffer_, complex_shape_memory_);
			return false;
		}
		complex_shape_capacity_bytes_ = required_bytes;
		VkDescriptorBufferInfo info{complex_shape_buffer_, 0, VK_WHOLE_SIZE};
		std::array<VkWriteDescriptorSet, kMaxBandPipelineDepth> writes{};
		for (uint32_t i = 0; i < kMaxBandPipelineDepth; ++i) {
			writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[i].dstSet = slots_[i].descriptor_set;
			writes[i].dstBinding = 9;
			writes[i].descriptorCount = 1;
			writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
			writes[i].pBufferInfo = &info;
		}
		vkUpdateDescriptorSets(device_, kMaxBandPipelineDepth, writes.data(), 0, nullptr);
		return true;
	}

	[[nodiscard]] bool ensure_mesh_triangle_capacity(size_t tri_count) {
		const VkDeviceSize required_bytes = static_cast<VkDeviceSize>(std::max<size_t>(tri_count, 1)) * sizeof(GpuMeshTriangle);
		if (required_bytes <= mesh_triangle_capacity_bytes_ && mesh_triangle_buffer_ != VK_NULL_HANDLE) {
			return true;
		}
		destroy_buffer(mesh_triangle_buffer_, mesh_triangle_memory_, &mesh_triangle_mapped_);
		mesh_triangle_capacity_bytes_ = 0;
		if (!create_buffer(required_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, mesh_triangle_buffer_, mesh_triangle_memory_)) {
			return false;
		}
		if (vkMapMemory(device_, mesh_triangle_memory_, 0, required_bytes, 0, &mesh_triangle_mapped_) != VK_SUCCESS) {
			destroy_buffer(mesh_triangle_buffer_, mesh_triangle_memory_);
			return false;
		}
		mesh_triangle_capacity_bytes_ = required_bytes;
		VkDescriptorBufferInfo info{mesh_triangle_buffer_, 0, VK_WHOLE_SIZE};
		std::array<VkWriteDescriptorSet, kMaxBandPipelineDepth> writes{};
		for (uint32_t i = 0; i < kMaxBandPipelineDepth; ++i) {
			writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[i].dstSet = slots_[i].descriptor_set;
			writes[i].dstBinding = 10;
			writes[i].descriptorCount = 1;
			writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
			writes[i].pBufferInfo = &info;
		}
		vkUpdateDescriptorSets(device_, kMaxBandPipelineDepth, writes.data(), 0, nullptr);
		return true;
	}

	[[nodiscard]] bool ensure_mesh_bvh_capacity(size_t node_count) {
		const VkDeviceSize required_bytes = static_cast<VkDeviceSize>(std::max<size_t>(node_count, 1)) * sizeof(GpuBodyBvhNode);
		if (required_bytes <= mesh_bvh_capacity_bytes_ && mesh_bvh_buffer_ != VK_NULL_HANDLE) {
			return true;
		}
		destroy_buffer(mesh_bvh_buffer_, mesh_bvh_memory_, &mesh_bvh_mapped_);
		mesh_bvh_capacity_bytes_ = 0;
		if (!create_buffer(required_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, mesh_bvh_buffer_, mesh_bvh_memory_)) {
			return false;
		}
		if (vkMapMemory(device_, mesh_bvh_memory_, 0, required_bytes, 0, &mesh_bvh_mapped_) != VK_SUCCESS) {
			destroy_buffer(mesh_bvh_buffer_, mesh_bvh_memory_);
			return false;
		}
		mesh_bvh_capacity_bytes_ = required_bytes;
		VkDescriptorBufferInfo info{mesh_bvh_buffer_, 0, VK_WHOLE_SIZE};
		std::array<VkWriteDescriptorSet, kMaxBandPipelineDepth> writes{};
		for (uint32_t i = 0; i < kMaxBandPipelineDepth; ++i) {
			writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[i].dstSet = slots_[i].descriptor_set;
			writes[i].dstBinding = 11;
			writes[i].descriptorCount = 1;
			writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
			writes[i].pBufferInfo = &info;
		}
		vkUpdateDescriptorSets(device_, kMaxBandPipelineDepth, writes.data(), 0, nullptr);
		return true;
	}

	[[nodiscard]] bool dispatch_tile_and_readback(
		const GpuCameraPushConstants& params,
		std::vector<GpuPixelOutput>& output,
		std::span<const GpuBodyGpuLayout> bodies,
		std::span<const GpuBodyBvhNode> bvh_nodes = {},
		const ComplexSceneGpuData* complex_scene = nullptr
	) {
		if (!tile_dispatch_ || !is_ready()) {
			return false;
		}
		if (params.tile_extent_x == 0U || params.tile_extent_y == 0U) {
			return false;
		}
		if (params.tile_origin_x >= params.screen_width || params.tile_origin_y >= params.screen_height) {
			return false;
		}
		const size_t tile_pixels = static_cast<size_t>(params.tile_extent_x) * static_cast<size_t>(params.tile_extent_y);
		if (output.size() != tile_pixels) {
			output.resize(tile_pixels);
		}
		GpuCameraPushConstants prepared_params{};
		if (!prepare_frame_resources(params, bodies, bvh_nodes, prepared_params, complex_scene)) {
			return false;
		}
		if (slots_[0].in_flight) {
			double drain_ms = 0.0;
			if (!complete_band(slots_[0], output, 0U, params.screen_width, true, false, drain_ms)) {
				return false;
			}
		}
		const bool has_complex_bodies = (complex_scene != nullptr && !complex_scene->empty());
		if (!submit_band(slots_[0], prepared_params, 0U, 0U, true, has_complex_bodies)) {
			return false;
		}
		double unused_ms = 0.0;
		return complete_band(slots_[0], output, 0U, params.screen_width, true, true, unused_ms);
	}

	static constexpr VkDeviceSize kMaxBandBytes = 64ULL * 1024ULL * 1024ULL;
	static constexpr uint32_t kBandRowAlignment = 2U;
	static constexpr double kBandTargetMs = 80.0;
	static constexpr double kSlowBandWarningMs = 1500.0;
	static constexpr uint32_t kMaxSlowBandWarnings = 24;

	[[nodiscard]] bool dispatch_and_readback(
		const GpuCameraPushConstants& params,
		std::vector<GpuPixelOutput>& output,
		std::span<const GpuBodyGpuLayout> bodies = {},
		const std::atomic<bool>* cancel_flag = nullptr,
		std::span<const GpuBodyBvhNode> bvh_nodes = {},
		const ComplexSceneGpuData* complex_scene = nullptr
	) {
		if (!is_ready()) {
			return false;
		}

		const uint32_t width = params.screen_width;
		const uint32_t height = params.screen_height;
		if (width == 0U || height == 0U) {
			return false;
		}

		const uint32_t window_first = std::min(params.dispatch_row_offset, height);
		const uint32_t window_rows = (params.dispatch_row_count == 0U)
			? (height - window_first)
			: std::min(params.dispatch_row_count, height - window_first);
		if (window_rows == 0U) {
			return false;
		}
		const uint32_t window_end = window_first + window_rows;
		const size_t window_pixels = static_cast<size_t>(width) * static_cast<size_t>(window_rows);
		if (output.size() != window_pixels) {
			output.resize(window_pixels);
		}

		GpuCameraPushConstants prepared_params{};
		if (!prepare_frame_resources(params, bodies, bvh_nodes, prepared_params, complex_scene)) {
			return false;
		}

		const uint32_t requested_depth = std::clamp(params.gpu_band_pipeline_depth, kMinBandPipelineDepth, kMaxBandPipelineDepth);
		const bool has_complex_bodies = (complex_scene != nullptr && !complex_scene->empty());
		const bool is_fp64_shader = (selected_shader_name_.find("fp64") != std::string::npos);
		const bool is_ds_shader = (selected_shader_name_.find("_ds") != std::string::npos);
		const uint64_t rows_by_memory = std::max<uint64_t>(
			kBandRowAlignment,
			(kMaxBandBytes / sizeof(GpuPixelOutput) / width) / kBandRowAlignment * kBandRowAlignment
		);
		const uint32_t max_rows = static_cast<uint32_t>(std::min<uint64_t>(rows_by_memory, window_rows));
		const uint32_t base_min_rows = is_fp64_shader ? 1U : (is_ds_shader ? 2U : 4U);
		const uint32_t min_rows = std::min(base_min_rows, max_rows);

		const bool same_stream_shape = (adaptive_rows_ > 0U) && (adaptive_screen_width_ == width) && (adaptive_metric_type_ == params.metric_type);
		uint32_t rows = same_stream_shape
			? std::clamp(adaptive_rows_, min_rows, max_rows)
			: (is_fp64_shader ? std::min(4U, max_rows) : (is_ds_shader ? std::min(16U, max_rows) : std::min(32U, max_rows)));
		uint32_t row = window_first;
		uint32_t slot_index = 0U;
		uint32_t active_depth = (same_stream_shape && last_completed_band_ms_ < 200.0) ? requested_depth : 1U;
		bool cancelled = false;
		bool ok = true;

		const auto adapt_band_params = [&](double band_ms) noexcept {
			last_completed_band_ms_ = band_ms;
			active_depth = (band_ms >= 200.0) ? 1U : requested_depth;
			const double min_scale = (band_ms > 500.0) ? 0.25 : 0.5;
			const double scale = std::clamp(kBandTargetMs / std::max(band_ms, 1.0), min_scale, 2.0);
			const uint32_t scaled = static_cast<uint32_t>(std::max(1.0, std::round(static_cast<double>(rows) * scale)));
			const uint32_t aligned = ((scaled + kBandRowAlignment - 1U) / kBandRowAlignment) * kBandRowAlignment;
			rows = std::clamp(aligned, min_rows, max_rows);
		};

		const auto check_slow_band = [&](const BandSlot& completed_slot, double band_ms) {
			if (band_ms > kSlowBandWarningMs && slow_band_warnings_ < kMaxSlowBandWarnings) {
				++slow_band_warnings_;
				Core::log_warning("Slow GPU band: rows " + std::to_string(completed_slot.row_offset) + "+" + std::to_string(completed_slot.row_count) + " of " + std::to_string(width) + "x" + std::to_string(height) + " took " + std::to_string(static_cast<int>(band_ms)) + " ms (" + selected_shader_name_ + ", " + format_dispatch_context(prepared_params, has_complex_bodies) + ")");
			}
		};

		while (row < window_end) {
			if (cancel_flag != nullptr && cancel_flag->load(std::memory_order_relaxed)) {
				cancelled = true;
				break;
			}

			BandSlot& slot = slots_[slot_index];
			if (slot.in_flight) {
				double band_ms = 0.0;
				if (!complete_band(slot, output, window_first, width, false, true, band_ms)) {
					ok = false;
					break;
				}
				check_slow_band(slot, band_ms);
				adapt_band_params(band_ms);
			}

			if (cancel_flag != nullptr && cancel_flag->load(std::memory_order_relaxed)) {
				cancelled = true;
				break;
			}

			const uint32_t band_rows = std::min(rows, window_end - row);
			if (!submit_band(slot, prepared_params, row, band_rows, false, has_complex_bodies)) {
				ok = false;
				break;
			}

			if (active_depth == 1U) {
				double band_ms = 0.0;
				if (!complete_band(slot, output, window_first, width, false, true, band_ms)) {
					ok = false;
					break;
				}
				check_slow_band(slot, band_ms);
				adapt_band_params(band_ms);
			}

			row += band_rows;
			slot_index = (slot_index + 1U) % active_depth;
		}

		for (uint32_t i = 0; i < requested_depth; ++i) {
			BandSlot& slot = slots_[(slot_index + i) % requested_depth];
			if (!slot.in_flight) {
				continue;
			}
			const bool should_copy = ok && !cancelled && !(cancel_flag != nullptr && cancel_flag->load(std::memory_order_relaxed));
			double band_ms = 0.0;
			if (!complete_band(slot, output, window_first, width, false, should_copy, band_ms)) {
				ok = false;
			} else if (should_copy) {
				check_slow_band(slot, band_ms);
			}
		}

		const bool finished_ok = ok && !cancelled && !(cancel_flag != nullptr && cancel_flag->load(std::memory_order_relaxed));
		if (finished_ok) {
			adaptive_rows_ = rows;
			adaptive_screen_width_ = width;
			adaptive_metric_type_ = params.metric_type;
		}
		return finished_ok;
	}

private:
	[[nodiscard]] bool prepare_frame_resources(
		const GpuCameraPushConstants& params,
		std::span<const GpuBodyGpuLayout> bodies,
		std::span<const GpuBodyBvhNode> bvh_nodes,
		GpuCameraPushConstants& out_params,
		const ComplexSceneGpuData* complex_scene = nullptr
	) {
		if (!is_ready()) {
			return false;
		}
		if (tile_dispatch_ != (params.tile_extent_x != 0U)) {
			return false;
		}
		if (!ensure_body_capacity(bodies.size())) {
			return false;
		}
		if (!ensure_bvh_capacity(bvh_nodes.size())) {
			return false;
		}
		if (complex_scene != nullptr && !complex_scene->empty()) {
			if (!ensure_complex_shape_capacity(complex_scene->shapes.size())) return false;
			if (!ensure_mesh_triangle_capacity(complex_scene->triangles.size())) return false;
			if (!ensure_mesh_bvh_capacity(complex_scene->bvh_nodes.size())) return false;
		}

		out_params = params;
		if (tile_dispatch_ || out_params.tile_extent_x != 0U) {
			out_params.gpu_persistent_queue_enabled = 0U;
		}
		out_params.gpu_persistent_tile_size = (out_params.gpu_persistent_tile_size == 8U) ? 8U : 16U;
		out_params.body_bvh_node_count = static_cast<uint32_t>(bvh_nodes.size());
		if ((out_params.render_flags & RenderFlags::CHECKERBOARD_2X) != 0U) {
			out_params.interlace_phase = ((out_params.render_flags & RenderFlags::CHECKERBOARD_PHASE) != 0U) ? 1U : 0U;
		}
		out_params.body_count = static_cast<uint32_t>(bodies.size());
		out_params.sky_panorama_width = 0U;
		out_params.sky_panorama_height = 0U;
		if (params.sky.enabled == 0U) {
			out_params.sky_star_brightness = 0.0;
			out_params.sky_nebula_intensity = 0.0;
			out_params.sky_galaxy_brightness = 0.0;
			out_params.sky_dust_intensity = 0.0;
			out_params.sky_cluster_brightness = 0.0;
			out_params.sky_grid_opacity = 0.0;
			out_params.sky_background_r = 0.0;
			out_params.sky_background_g = 0.0;
			out_params.sky_background_b = 0.0;
			out_params.sky.master_intensity = 0.0;
		}
		if (params.sky_background_source != 0U && panorama_supported_) {
			const uint32_t requested_panorama_key = (static_cast<uint32_t>(params.sky_panorama_id) << 4) | static_cast<uint32_t>(params.sky_panorama_quality);
			if (requested_panorama_key == last_panorama_key_ && panorama_image_ != nullptr && panorama_width_ > 0U && panorama_height_ > 0U) {
				out_params.sky_panorama_width = panorama_width_;
				out_params.sky_panorama_height = panorama_height_;
			} else {
				const auto panorama = Optics::SkyPanoramaLoader::instance().try_acquire(
					static_cast<Optics::SkyPanoramaId>(params.sky_panorama_id),
					static_cast<Optics::SkyPanoramaQuality>(params.sky_panorama_quality)
				);
				if (panorama != nullptr && upload_panorama(panorama)) {
					last_panorama_key_ = requested_panorama_key;
					out_params.sky_panorama_width = panorama_width_;
					out_params.sky_panorama_height = panorama_height_;
				}
			}
		} else if (params.sky.enabled != 0U && params.sky_cache_enabled != 0U && params.sky.dynamic_motion == 0U && panorama_supported_) {
			const auto baked = ProceduralSkyCache::instance().try_acquire(params.sky.to_settings(), params.sky_cache_resolution);
			if (baked != nullptr && upload_baked_sky(baked)) {
				last_panorama_key_ = 0xFFFFFFFEU;
				out_params.sky_panorama_width = panorama_width_;
				out_params.sky_panorama_height = panorama_height_;
			} else {
				last_panorama_key_ = 0xFFFFFFFFU;
			}
		} else {
			last_panorama_key_ = 0xFFFFFFFFU;
		}
		if (out_params.spectral_lut_enabled != 0U) {
			if (ensure_spectral_lut(out_params.spectral_lut_size)) {
				out_params.spectral_lut_size = spectral_lut_resident_size_;
			} else {
				out_params.spectral_lut_enabled = 0U;
			}
		}
		static_cast<void>(synchronize_earth_textures(EarthTextureRequirements::gather(bodies)));
		const size_t night_index = Optics::kBodyTextureIdCount;
		out_params.earth_day_width = earth_slots_[0].resident ? earth_slots_[0].width : 0U;
		out_params.earth_night_width = earth_slots_[night_index].resident ? earth_slots_[night_index].width : 0U;
		for (size_t i = 0; i < Optics::kBodyTextureIdCount; ++i) {
			out_params.body_texture_widths[i] = earth_slots_[i].resident ? earth_slots_[i].width : 0U;
		}
		if (!is_ready()) {
			return false;
		}
		if (!bodies.empty() && (body_mapped_ == nullptr || bodies.size() * sizeof(GpuBodyGpuLayout) > static_cast<size_t>(body_capacity_bytes_))) {
			return false;
		}
		if (!bodies.empty()) {
			std::memcpy(body_mapped_, bodies.data(), bodies.size() * sizeof(GpuBodyGpuLayout));
		}
		if (!bvh_nodes.empty() && bvh_mapped_ != nullptr && bvh_nodes.size() * sizeof(GpuBodyBvhNode) <= static_cast<size_t>(bvh_capacity_bytes_)) {
			std::memcpy(bvh_mapped_, bvh_nodes.data(), bvh_nodes.size() * sizeof(GpuBodyBvhNode));
		}
		if (complex_scene != nullptr) {
			if (!complex_scene->shapes.empty() && complex_shape_mapped_ != nullptr && complex_scene->shapes.size() * sizeof(GpuComplexShape) <= static_cast<size_t>(complex_shape_capacity_bytes_)) {
				std::memcpy(complex_shape_mapped_, complex_scene->shapes.data(), complex_scene->shapes.size() * sizeof(GpuComplexShape));
			}
			if (!complex_scene->triangles.empty() && mesh_triangle_mapped_ != nullptr && complex_scene->triangles.size() * sizeof(GpuMeshTriangle) <= static_cast<size_t>(mesh_triangle_capacity_bytes_)) {
				std::memcpy(mesh_triangle_mapped_, complex_scene->triangles.data(), complex_scene->triangles.size() * sizeof(GpuMeshTriangle));
			}
			if (!complex_scene->bvh_nodes.empty() && mesh_bvh_mapped_ != nullptr && complex_scene->bvh_nodes.size() * sizeof(GpuBodyBvhNode) <= static_cast<size_t>(mesh_bvh_capacity_bytes_)) {
				std::memcpy(mesh_bvh_mapped_, complex_scene->bvh_nodes.data(), complex_scene->bvh_nodes.size() * sizeof(GpuBodyBvhNode));
			}
		}
		return true;
	}

	[[nodiscard]] bool submit_band(
		BandSlot& slot,
		const GpuCameraPushConstants& prepared_params,
		uint32_t row_offset,
		uint32_t row_count,
		bool is_tile,
		bool has_complex_bodies = false
	) {
		if (!is_ready()) {
			return false;
		}

		GpuCameraPushConstants band_params = prepared_params;
		if (!is_tile) {
			band_params.dispatch_row_offset = row_offset;
			band_params.dispatch_row_count = row_count;
		}

		const size_t pixel_count = is_tile
			? static_cast<size_t>(band_params.tile_extent_x) * static_cast<size_t>(band_params.tile_extent_y)
			: static_cast<size_t>(band_params.screen_width) * static_cast<size_t>(band_params.dispatch_row_count);
		if (pixel_count == 0U) {
			return false;
		}

		if (!ensure_output_capacity(slot, pixel_count)) {
			Core::log_error("GPU output buffer allocation failed for " + std::to_string(pixel_count * sizeof(GpuPixelOutput)) + " bytes.");
			return false;
		}

		const uint32_t prepass_tiles_x = (band_params.screen_width + 31U) / 32U;
		const uint32_t prepass_tiles_y = (band_params.screen_height + 31U) / 32U;
		if (!is_tile) {
			if (!ensure_tile_mask_capacity(slot, static_cast<size_t>(prepass_tiles_x) * static_cast<size_t>(prepass_tiles_y))) {
				return false;
			}
		}

		const bool run_prepass = !is_tile
			&& (tile_prepass_pipeline_ != VK_NULL_HANDLE)
			&& ((band_params.render_flags & RenderFlags::ADAPTIVE_TILE_PREPASS) != 0U)
			&& (band_params.primary_disk.enabled <= 0.5f || band_params.metric_type == 0U);
		if (!run_prepass) {
			band_params.render_flags &= ~RenderFlags::ADAPTIVE_TILE_PREPASS;
		}

		const uint32_t tile_dim = (band_params.gpu_persistent_tile_size == 8U) ? 8U : 16U;
		const bool use_persistent = !is_tile && (band_params.gpu_persistent_queue_enabled != 0U) && (band_params.dispatch_row_count >= tile_dim);
		band_params.gpu_persistent_queue_enabled = use_persistent ? 1U : 0U;

		if (slot.uniform_mapped == nullptr || slot.staging_mapped == nullptr) {
			return false;
		}
		std::memcpy(slot.uniform_mapped, &band_params, sizeof(GpuCameraPushConstants));

		if (vkResetCommandBuffer(slot.command_buffer, 0) != VK_SUCCESS) {
			return false;
		}

		VkCommandBufferBeginInfo begin_info{};
		begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
		begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

		if (vkBeginCommandBuffer(slot.command_buffer, &begin_info) != VK_SUCCESS) {
			return false;
		}

		if (run_prepass) {
			const uint32_t ty_first = band_params.dispatch_row_offset / 32U;
			const uint32_t ty_last = (band_params.dispatch_row_offset + band_params.dispatch_row_count - 1U) / 32U;
			const uint32_t band_tiles_y = ty_last - ty_first + 1U;
			vkCmdBindPipeline(slot.command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, tile_prepass_pipeline_);
			vkCmdBindDescriptorSets(slot.command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_layout_, 0, 1, &slot.descriptor_set, 0, nullptr);
			vkCmdDispatch(slot.command_buffer, (prepass_tiles_x + 7U) / 8U, (band_tiles_y + 7U) / 8U, 1);

			VkBufferMemoryBarrier prepass_barrier{};
			prepass_barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
			prepass_barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
			prepass_barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
			prepass_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			prepass_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			prepass_barrier.buffer = slot.tile_mask_buffer;
			prepass_barrier.offset = 0;
			prepass_barrier.size = VK_WHOLE_SIZE;

			vkCmdPipelineBarrier(
				slot.command_buffer,
				VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
				VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
				0, 0, nullptr, 1, &prepass_barrier, 0, nullptr
			);
		}

		const VkPipeline selected_pipeline = select_compute_pipeline(band_params, has_complex_bodies);
		vkCmdBindPipeline(slot.command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, selected_pipeline);
		vkCmdBindDescriptorSets(slot.command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_layout_, 0, 1, &slot.descriptor_set, 0, nullptr);

		uint32_t tiles_x = 0U;
		uint32_t tiles_y = 0U;
		if (use_persistent) {
			const uint32_t chunks_x = std::max(1U, (band_params.screen_width + tile_dim - 1U) / tile_dim);
			const uint32_t chunks_y = std::max(1U, (band_params.dispatch_row_count + tile_dim - 1U) / tile_dim);
			const uint32_t total_chunks = chunks_x * chunks_y;
			const uint32_t stride = (tile_dim == 8U) ? 4U : 1U;
			const uint32_t max_groups = std::max(1U, (total_chunks + stride - 1U) / stride);
			tiles_x = std::min(persistent_workgroup_count_, max_groups);
			tiles_y = 1U;
			if (slot.persistent_counter_mapped != nullptr) {
				*static_cast<uint32_t*>(slot.persistent_counter_mapped) = 0U;
			}
		} else {
			tiles_x = ((is_tile ? band_params.tile_extent_x : band_params.screen_width) + 15U) / 16U;
			tiles_y = ((is_tile ? band_params.tile_extent_y : band_params.dispatch_row_count) + 15U) / 16U;
		}
		vkCmdDispatch(slot.command_buffer, tiles_x, tiles_y, 1);

		VkBufferMemoryBarrier barrier{};
		barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
		barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
		barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
		barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		barrier.buffer = slot.storage_buffer;
		barrier.offset = 0;
		barrier.size = VK_WHOLE_SIZE;

		vkCmdPipelineBarrier(
			slot.command_buffer,
			VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
			VK_PIPELINE_STAGE_TRANSFER_BIT,
			0, 0, nullptr, 1, &barrier, 0, nullptr
		);

		VkBufferCopy copy_region{};
		copy_region.srcOffset = 0;
		copy_region.dstOffset = 0;
		copy_region.size = static_cast<VkDeviceSize>(pixel_count) * sizeof(GpuPixelOutput);
		vkCmdCopyBuffer(slot.command_buffer, slot.storage_buffer, slot.staging_buffer, 1, &copy_region);

		if (vkEndCommandBuffer(slot.command_buffer) != VK_SUCCESS) {
			return false;
		}

		if (vkResetFences(device_, 1, &slot.fence) != VK_SUCCESS) {
			return false;
		}

		VkSubmitInfo submit_info{};
		submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
		submit_info.commandBufferCount = 1;
		submit_info.pCommandBuffers = &slot.command_buffer;

		const VkResult submit_result = vkQueueSubmit(compute_queue_, 1, &submit_info, slot.fence);
		if (submit_result != VK_SUCCESS) {
			hard_device_lost_ = (submit_result == VK_ERROR_DEVICE_LOST);
			device_lost_ = true;
			ready_ = false;
			record_gpu_failure(
				submit_result,
				std::string("GPU compute queue submission failed (") + vk_result_name(submit_result) + " = " + std::to_string(static_cast<int>(submit_result)) + ") for rows " + std::to_string(band_params.dispatch_row_offset) + "+" + std::to_string(band_params.dispatch_row_count) + " of " + std::to_string(band_params.screen_width) + "x" + std::to_string(band_params.screen_height) + " (" + selected_shader_name_ + ", " + format_dispatch_context(band_params, has_complex_bodies) + ", prev_band_ms=" + std::to_string(static_cast<int>(last_completed_band_ms_)) + "); possible GPU driver timeout (TDR) or device reset.",
				hard_device_lost_
			);
			return false;
		}

		slot.in_flight = true;
		slot.row_offset = band_params.dispatch_row_offset;
		slot.row_count = band_params.dispatch_row_count;
		slot.pixel_count = pixel_count;
		slot.submit_time = std::chrono::steady_clock::now();
		return true;
	}

	[[nodiscard]] bool complete_band(
		BandSlot& slot,
		std::vector<GpuPixelOutput>& output,
		uint32_t row_origin,
		uint32_t screen_width,
		bool is_tile,
		bool copy_output,
		double& out_band_ms
	) {
		if (!slot.in_flight) {
			return true;
		}

		char band_label[Core::Diagnostics::kActivityLabelCapacity];
		std::snprintf(band_label, sizeof(band_label), "vulkan band rows %u+%u", slot.row_offset, slot.row_count);
		Core::Diagnostics::ActivityScope band_activity(band_label);

		constexpr uint64_t kComputeDispatchTimeoutNs = 10000000000ULL;
		const VkResult fence_wait_result = vkWaitForFences(device_, 1, &slot.fence, VK_TRUE, kComputeDispatchTimeoutNs);
		slot.in_flight = false;
		out_band_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - slot.submit_time).count();

		if (fence_wait_result != VK_SUCCESS) {
			if (fence_wait_result == VK_ERROR_DEVICE_LOST) {
				hard_device_lost_ = true;
			} else if (fence_wait_result == VK_TIMEOUT) {
				timed_out_ = true;
			}
			device_lost_ = true;
			ready_ = false;
			record_gpu_failure(
				fence_wait_result,
				std::string("GPU compute dispatch failed (") + vk_result_name(fence_wait_result) + " = " + std::to_string(static_cast<int>(fence_wait_result)) + ") for rows " + std::to_string(slot.row_offset) + "+" + std::to_string(slot.row_count) + " after " + std::to_string(static_cast<int>(out_band_ms)) + " ms (" + selected_shader_name_ + ", device=" + (device_name_.empty() ? std::string("unknown") : device_name_) + ", pipeline=" + spec_state_name(last_spec_state_.load(std::memory_order_relaxed)) + "); falling back to CPU renderer.",
				hard_device_lost_ || timed_out_
			);
			return false;
		}

		if (!copy_output) {
			return true;
		}

		if (!slot.staging_is_coherent) {
			VkMappedMemoryRange range{};
			range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
			range.memory = slot.staging_memory;
			range.offset = 0;
			range.size = VK_WHOLE_SIZE;
			vkInvalidateMappedMemoryRanges(device_, 1, &range);
		}

		const size_t first_pixel = is_tile ? size_t{0} : static_cast<size_t>(slot.row_offset - row_origin) * static_cast<size_t>(screen_width);
		if (output.size() < first_pixel + slot.pixel_count) {
			return false;
		}
		std::memcpy(output.data() + first_pixel, slot.staging_mapped, slot.pixel_count * sizeof(GpuPixelOutput));
		return true;
	}

	static void spec_worker_loop(std::shared_ptr<SpecSharedState> state) noexcept {
		Core::Diagnostics::set_thread_name("vk-spec-compile");
		for (;;) {
			SpecializationKey key{};
			VkDevice device{VK_NULL_HANDLE};
			VkShaderModule shader_module{VK_NULL_HANDLE};
			VkPipelineLayout pipeline_layout{VK_NULL_HANDLE};
			VkPipelineCache cache_handle{VK_NULL_HANDLE};
			{
				std::unique_lock<std::mutex> lock(state->mutex);
				state->cv.wait(lock, [&]() {
					return state->stop || !state->queue.empty();
				});
				if (state->stop) {
					break;
				}
				key = state->queue.front();
				state->queue.pop_front();
				device = state->device;
				shader_module = state->shader_module;
				pipeline_layout = state->pipeline_layout;
				cache_handle = state->pipeline_cache;
			}

			if (device == VK_NULL_HANDLE || shader_module == VK_NULL_HANDLE || pipeline_layout == VK_NULL_HANDLE) {
				std::lock_guard<std::mutex> lock(state->mutex);
				auto it = state->pipelines.find(key.hash_key());
				if (it != state->pipelines.end()) {
					it->second.compiling = false;
					it->second.failed = true;
				}
				continue;
			}

			const SpecializationData spec_data{
				1U,
				key.metric_type,
				key.has_dark_matter,
				key.has_jet,
				key.hydro_disk_model,
				key.has_primary_disk,
				key.has_bodies,
				key.has_complex_bodies
			};

			const std::array<VkSpecializationMapEntry, 8> map_entries{{
				{0U, offsetof(SpecializationData, specialized), sizeof(uint32_t)},
				{1U, offsetof(SpecializationData, metric_type), sizeof(uint32_t)},
				{2U, offsetof(SpecializationData, has_dark_matter), sizeof(uint32_t)},
				{3U, offsetof(SpecializationData, has_jet), sizeof(uint32_t)},
				{4U, offsetof(SpecializationData, hydro_disk_model), sizeof(uint32_t)},
				{5U, offsetof(SpecializationData, has_primary_disk), sizeof(uint32_t)},
				{6U, offsetof(SpecializationData, has_bodies), sizeof(uint32_t)},
				{7U, offsetof(SpecializationData, has_complex_bodies), sizeof(uint32_t)}
			}};

			VkSpecializationInfo spec_info{};
			spec_info.mapEntryCount = static_cast<uint32_t>(map_entries.size());
			spec_info.pMapEntries = map_entries.data();
			spec_info.dataSize = sizeof(SpecializationData);
			spec_info.pData = &spec_data;

			VkPipelineShaderStageCreateInfo stage_info{};
			stage_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
			stage_info.stage = VK_SHADER_STAGE_COMPUTE_BIT;
			stage_info.module = shader_module;
			stage_info.pName = "main";
			stage_info.pSpecializationInfo = &spec_info;

			VkComputePipelineCreateInfo ci{};
			ci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
			ci.stage = stage_info;
			ci.layout = pipeline_layout;

			VkPipeline compiled_pipeline{VK_NULL_HANDLE};
			const VkResult res = vkCreateComputePipelines(device, cache_handle, 1, &ci, nullptr, &compiled_pipeline);

			bool stored_new = false;
			VulkanPipelineCache* cache_ptr = nullptr;
			std::string shader_name;
			{
				std::lock_guard<std::mutex> lock(state->mutex);
				if (state->stop) {
					if (res == VK_SUCCESS && compiled_pipeline != VK_NULL_HANDLE) {
						vkDestroyPipeline(device, compiled_pipeline, nullptr);
					}
					break;
				}
				auto it = state->pipelines.find(key.hash_key());
				if (it != state->pipelines.end()) {
					it->second.compiling = false;
					if (res == VK_SUCCESS && compiled_pipeline != VK_NULL_HANDLE) {
						it->second.pipeline = compiled_pipeline;
						it->second.failed = false;
						if (state->specialized_count_ptr != nullptr) {
							state->specialized_count_ptr->fetch_add(1U, std::memory_order_relaxed);
						}
						stored_new = true;
						cache_ptr = state->cache_ptr;
						shader_name = state->shader_name;
					} else {
						if (compiled_pipeline != VK_NULL_HANDLE) {
							vkDestroyPipeline(device, compiled_pipeline, nullptr);
						}
						it->second.failed = true;
					}
				} else if (compiled_pipeline != VK_NULL_HANDLE) {
					vkDestroyPipeline(device, compiled_pipeline, nullptr);
				}
			}

			if (stored_new && cache_ptr != nullptr && !shader_name.empty()) {
				ShaderOptimizationLevel opt_to_store = ShaderOptimizationLevel::MaxPerformance;
				std::lock_guard<std::mutex> cache_lock(state->cache_store_mutex);
				bool still_active = false;
				{
					std::lock_guard<std::mutex> lock(state->mutex);
					still_active = !state->stop && (state->cache_ptr == cache_ptr);
					opt_to_store = state->opt_level;
				}
				if (still_active) {
					cache_ptr->store(device, shader_name, false, opt_to_store);
				}
			}
		}

		std::shared_ptr<VulkanPipelineCache::CompileTask> abandoned_task;
		{
			std::lock_guard<std::mutex> lock(state->mutex);
			if (state->abandoned_ownership) {
				const VkDevice dev = state->device;
				for (auto& [k, entry] : state->pipelines) {
					if (entry.pipeline != VK_NULL_HANDLE) {
						vkDestroyPipeline(dev, entry.pipeline, nullptr);
						entry.pipeline = VK_NULL_HANDLE;
					}
				}
				state->pipelines.clear();
				if (state->pipeline_layout != VK_NULL_HANDLE) {
					vkDestroyPipelineLayout(dev, state->pipeline_layout, nullptr);
					state->pipeline_layout = VK_NULL_HANDLE;
				}
				if (state->descriptor_set_layout != VK_NULL_HANDLE) {
					vkDestroyDescriptorSetLayout(dev, state->descriptor_set_layout, nullptr);
					state->descriptor_set_layout = VK_NULL_HANDLE;
				}
				if (state->shader_module != VK_NULL_HANDLE) {
					vkDestroyShaderModule(dev, state->shader_module, nullptr);
					state->shader_module = VK_NULL_HANDLE;
				}
				if (state->pipeline_cache != VK_NULL_HANDLE) {
					vkDestroyPipelineCache(dev, state->pipeline_cache, nullptr);
					state->pipeline_cache = VK_NULL_HANDLE;
				}
			}
			abandoned_task = state->abandoned_task;
			state->running = false;
			state->done_cv.notify_all();
		}
		if (abandoned_task != nullptr) {
			std::lock_guard<std::mutex> task_lock(abandoned_task->mutex);
			abandoned_task->finished = true;
			abandoned_task->cv.notify_all();
		}
	}

	[[nodiscard]] VkPipeline select_compute_pipeline(const GpuCameraPushConstants& params, bool has_complex_bodies = false) noexcept {
		if (params.gpu_specialized_pipelines == 0U || selected_opt_level_ == ShaderOptimizationLevel::DevFastCompile || spec_state_ == nullptr || selected_shader_name_.find("fp64") != std::string::npos) {
			last_spec_state_.store(SpecializationState::Disabled, std::memory_order_relaxed);
			return compute_pipeline_;
		}
		const SpecializationKey key{
			params.metric_type,
			(params.dark_matter.halo_count > 0U && params.dark_matter.flags != 0U) ? 1U : 0U,
			(params.jet.enabled > 0.5f) ? 1U : 0U,
			params.hydro_disk.model,
			(params.primary_disk.enabled > 0.5f) ? 1U : 0U,
			(params.body_count > 0U) ? 1U : 0U,
			has_complex_bodies ? 1U : 0U
		};
		const uint64_t hk = key.hash_key();

		std::lock_guard<std::mutex> lock(spec_state_->mutex);
		auto it = spec_state_->pipelines.find(hk);
		if (it != spec_state_->pipelines.end()) {
			if (it->second.pipeline != VK_NULL_HANDLE) {
				last_spec_state_.store(SpecializationState::SpecializedCached, std::memory_order_relaxed);
				return it->second.pipeline;
			}
			if (it->second.compiling) {
				last_spec_state_.store(SpecializationState::Compiling, std::memory_order_relaxed);
				return compute_pipeline_;
			}
			last_spec_state_.store(SpecializationState::Failed, std::memory_order_relaxed);
			return compute_pipeline_;
		}

		if (selected_opt_level_ == ShaderOptimizationLevel::Balanced) {
			last_spec_state_.store(SpecializationState::GenericFallback, std::memory_order_relaxed);
			return compute_pipeline_;
		}

		spec_state_->pipelines.emplace(hk, SpecializedPipelineEntry{VK_NULL_HANDLE, true, false});
		spec_state_->queue.push_back(key);
		spec_state_->cv.notify_one();
		last_spec_state_.store(SpecializationState::Compiling, std::memory_order_relaxed);
		return compute_pipeline_;
	}

public:
	[[nodiscard]] uint32_t precompile_specialization_presets(bool include_extended = false) {
		if (!is_ready() || spec_state_ == nullptr || selected_shader_name_.find("fp64") != std::string::npos) {
			return 0U;
		}
		std::vector<SpecializationKey> keys{
			{1U, 0U, 0U, 0U, 0U, 0U, 0U},
			{1U, 0U, 0U, 0U, 1U, 0U, 0U},
			{1U, 0U, 0U, 0U, 1U, 1U, 0U},
			{2U, 0U, 0U, 0U, 1U, 0U, 0U},
			{2U, 0U, 1U, 0U, 1U, 0U, 0U}
		};
		if (include_extended) {
			keys.push_back({8U, 0U, 0U, 0U, 0U, 0U, 0U});
			keys.push_back({9U, 0U, 0U, 0U, 0U, 0U, 0U});
		}
		uint32_t compiled = 0U;
		for (const auto& key : keys) {
			const SpecializationData spec_data{1U, key.metric_type, key.has_dark_matter, key.has_jet, key.hydro_disk_model, key.has_primary_disk, key.has_bodies, key.has_complex_bodies};
			const std::array<VkSpecializationMapEntry, 8> map_entries{{
				{0U, offsetof(SpecializationData, specialized), sizeof(uint32_t)},
				{1U, offsetof(SpecializationData, metric_type), sizeof(uint32_t)},
				{2U, offsetof(SpecializationData, has_dark_matter), sizeof(uint32_t)},
				{3U, offsetof(SpecializationData, has_jet), sizeof(uint32_t)},
				{4U, offsetof(SpecializationData, hydro_disk_model), sizeof(uint32_t)},
				{5U, offsetof(SpecializationData, has_primary_disk), sizeof(uint32_t)},
				{6U, offsetof(SpecializationData, has_bodies), sizeof(uint32_t)},
				{7U, offsetof(SpecializationData, has_complex_bodies), sizeof(uint32_t)}
			}};
			VkSpecializationInfo spec_info{};
			spec_info.mapEntryCount = static_cast<uint32_t>(map_entries.size());
			spec_info.pMapEntries = map_entries.data();
			spec_info.dataSize = sizeof(SpecializationData);
			spec_info.pData = &spec_data;
			VkPipelineShaderStageCreateInfo stage_info{};
			stage_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
			stage_info.stage = VK_SHADER_STAGE_COMPUTE_BIT;
			stage_info.module = shader_module_;
			stage_info.pName = "main";
			stage_info.pSpecializationInfo = &spec_info;
			VkComputePipelineCreateInfo ci{};
			ci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
			ci.stage = stage_info;
			ci.layout = pipeline_layout_;
			VkPipeline p{VK_NULL_HANDLE};
			if (vkCreateComputePipelines(device_, pipeline_cache_.handle(), 1, &ci, nullptr, &p) == VK_SUCCESS && p != VK_NULL_HANDLE) {
				++compiled;
				std::lock_guard<std::mutex> lock(spec_state_->mutex);
				spec_state_->pipelines[key.hash_key()] = SpecializedPipelineEntry{p, false, false};
			}
		}
		if (compiled > 0U) {
			pipeline_cache_.store(device_, selected_shader_name_, false, selected_opt_level_);
			specialized_pipeline_count_.fetch_add(compiled, std::memory_order_relaxed);
		}
		return compiled;
	}

	public:
	[[nodiscard]] static bool prewarm_shader_cache(
		const VulkanContext& context,
		const ShaderSource& source,
		std::string* out_error = nullptr
	) {
		if (!context.has_compute_device()) {
			if (out_error != nullptr) *out_error = "No Vulkan compute device available.";
			return false;
		}
		std::string selected_shader_name;
		std::optional<std::vector<uint32_t>> embedded_bytecode;
		std::string local_err;
		if (!resolve_shader_selection(context, source, selected_shader_name, embedded_bytecode, local_err)) {
			if (out_error != nullptr) *out_error = std::move(local_err);
			return false;
		}
		if (VulkanPipelineCache::has_valid_cache(context.physical_device(), selected_shader_name, source.opt_level)) {
			return true;
		}
		const auto bytecode = load_resolved_bytecode(source, selected_shader_name, embedded_bytecode);
		if (!bytecode.has_value()) {
			if (out_error != nullptr) *out_error = "SPIR-V bytecode not found or invalid for " + selected_shader_name + ".";
			return false;
		}

		const VkDevice dev = context.device();
		VkShaderModule shader_mod{VK_NULL_HANDLE};
		VkShaderModuleCreateInfo shader_info{};
		shader_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
		shader_info.codeSize = bytecode->size() * sizeof(uint32_t);
		shader_info.pCode = bytecode->data();
		if (const VkResult mr = vkCreateShaderModule(dev, &shader_info, nullptr, &shader_mod); mr != VK_SUCCESS) {
			if (out_error != nullptr) *out_error = "vkCreateShaderModule failed for " + selected_shader_name + " (" + vk_result_name(mr) + ").";
			return false;
		}

		VkDescriptorSetLayout desc_layout{VK_NULL_HANDLE};
		VkPipelineLayout pipe_layout{VK_NULL_HANDLE};
		if (!create_compute_layouts(dev, desc_layout, pipe_layout)) {
			vkDestroyShaderModule(dev, shader_mod, nullptr);
			if (out_error != nullptr) *out_error = "Failed to create compute layouts for " + selected_shader_name + ".";
			return false;
		}

		VulkanPipelineCache cache;
		cache.set_shader_metadata(selected_shader_name, bytecode->size() * sizeof(uint32_t), source.opt_level);
		cache.create(dev, context.physical_device(), selected_shader_name, false, source.opt_level);

		VkPipelineShaderStageCreateInfo stage_info{};
		stage_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stage_info.stage = VK_SHADER_STAGE_COMPUTE_BIT;
		stage_info.module = shader_mod;
		stage_info.pName = "main";

		VkComputePipelineCreateInfo pipe_info{};
		pipe_info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
		pipe_info.stage = stage_info;
		pipe_info.layout = pipe_layout;

		VkPipeline pipe{VK_NULL_HANDLE};
		const VkResult br = cache.build_compute_pipeline(dev, pipe_info, pipe, false, source.progress_callback, source.abort_flag);
		if (br == VK_SUCCESS) {
			cache.store(dev, selected_shader_name, false, source.opt_level);
			if (pipe != VK_NULL_HANDLE) {
				vkDestroyPipeline(dev, pipe, nullptr);
			}
		} else {
			if (out_error != nullptr) *out_error = "Pipeline compilation failed for " + selected_shader_name + " (" + vk_result_name(br) + ").";
			if (auto abandoned = cache.take_abandoned_task()) {
				std::lock_guard<std::mutex> task_lock(abandoned->mutex);
				if (!abandoned->finished) {
					abandoned->shader_module = shader_mod;
					abandoned->pipeline_layout = pipe_layout;
					abandoned->descriptor_set_layout = desc_layout;
					abandoned->pipeline_cache = cache.release_handle();
					shader_mod = VK_NULL_HANDLE;
					pipe_layout = VK_NULL_HANDLE;
					desc_layout = VK_NULL_HANDLE;
				}
			}
		}

		cache.destroy(dev);
		if (pipe_layout != VK_NULL_HANDLE) vkDestroyPipelineLayout(dev, pipe_layout, nullptr);
		if (desc_layout != VK_NULL_HANDLE) vkDestroyDescriptorSetLayout(dev, desc_layout, nullptr);
		if (shader_mod != VK_NULL_HANDLE) vkDestroyShaderModule(dev, shader_mod, nullptr);
		return br == VK_SUCCESS;
	}

	[[nodiscard]] static bool is_platform_supported() {
		static const bool cached = [] {
			VulkanContext probe_context;
			if (!probe_context.initialize(true, true)) {
				return false;
			}
			if (!probe_context.has_compute_device()) {
				probe_context.shutdown();
				return false;
			}
			VulkanComputeExecutor probe_executor;
			const bool result = probe_executor.initialize(probe_context);
			probe_executor.shutdown();
			probe_context.shutdown();
			return result;
		}();
		return cached;
	}
};

}
