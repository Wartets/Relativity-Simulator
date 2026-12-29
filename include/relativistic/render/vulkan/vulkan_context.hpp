#pragma once

#include "relativistic/core/engine_log.hpp"
#include "relativistic/core/diagnostics/diagnostics_registry.hpp"
#include <cstdio>
#include "relativistic/startup/startup_progress.hpp"
#include "relativistic/render/vulkan/vulkan_device_report.hpp"
#include "relativistic/render/vulkan/vulkan_pipeline_cache.hpp"
#include <vulkan/vulkan.h>
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <optional>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#if defined(__APPLE__)
#include <unistd.h>
#include <mach-o/dyld.h>
#endif

namespace Relativistic::Render {

struct VulkanDeviceInfo {
	std::string device_name{"SoftwareComputeEmulator"};
	uint32_t api_version{0x00403000};
	uint32_t driver_version{1};
	uint32_t vendor_id{0x10DE};
	uint32_t device_id{0x2204};
	bool has_shader_float64{true};
	bool has_shader_int64{true};
	bool has_raytracing_pipeline{false};
	bool has_device_fault{false};
	size_t max_workgroup_size_x{1024};
	size_t max_workgroup_size_y{1024};
	size_t max_workgroup_size_z{64};
	size_t max_compute_shared_memory_bytes{49152};
};

class VulkanContext {
private:
	bool initialized_{false};
	bool headless_{true};
	VulkanDeviceInfo device_info_{};

	VkInstance instance_{VK_NULL_HANDLE};
	VkPhysicalDevice physical_device_{VK_NULL_HANDLE};
	VkDevice device_{VK_NULL_HANDLE};
	VkQueue compute_queue_{VK_NULL_HANDLE};
	VkCommandPool command_pool_{VK_NULL_HANDLE};
	uint32_t compute_queue_family_index_{0};
	int preferred_device_index_{-1};
	int excluded_device_index_{-1};
	int selected_device_index_{-1};
	uint32_t enumerated_device_count_{0};
	std::string probe_details_{};

	[[nodiscard]] bool bring_up_vulkan_device(bool prefer_fp64, bool publish_diagnostics = true) noexcept {
#if defined(__APPLE__)
		if (std::getenv("VK_ICD_FILENAMES") == nullptr && std::getenv("VK_DRIVER_FILES") == nullptr) {
			const char* sdk_env = std::getenv("VULKAN_SDK");
			std::string sdk_candidate;
			if (sdk_env != nullptr) {
				sdk_candidate = std::string(sdk_env) + "/share/vulkan/icd.d/MoltenVK_icd.json";
				if (access(sdk_candidate.c_str(), R_OK) != 0) {
					sdk_candidate = std::string(sdk_env) + "/macOS/share/vulkan/icd.d/MoltenVK_icd.json";
				}
			}
			char exec_buf[1024];
			uint32_t exec_buf_size = sizeof(exec_buf);
			std::string bundle_icd_candidate;
			if (_NSGetExecutablePath(exec_buf, &exec_buf_size) == 0) {
				std::error_code ec;
				const auto exe_dir = std::filesystem::path(exec_buf).parent_path();
				const auto cand1 = exe_dir / "MoltenVK_icd.json";
				const auto cand2 = exe_dir / "../Resources/MoltenVK_icd.json";
				const auto cand3 = exe_dir / "../Resources/vulkan/icd.d/MoltenVK_icd.json";
				const auto cand4 = exe_dir / "../Frameworks/MoltenVK_icd.json";
				if (std::filesystem::exists(cand1, ec)) bundle_icd_candidate = cand1.string();
				else if (std::filesystem::exists(cand2, ec)) bundle_icd_candidate = cand2.string();
				else if (std::filesystem::exists(cand3, ec)) bundle_icd_candidate = cand3.string();
				else if (std::filesystem::exists(cand4, ec)) bundle_icd_candidate = cand4.string();
			}
			static constexpr const char* kMoltenVkIcdCandidates[] = {
				"/opt/homebrew/share/vulkan/icd.d/MoltenVK_icd.json",
				"/opt/homebrew/etc/vulkan/icd.d/MoltenVK_icd.json",
				"/opt/homebrew/opt/molten-vk/share/vulkan/icd.d/MoltenVK_icd.json",
				"/opt/homebrew/opt/molten-vk/etc/vulkan/icd.d/MoltenVK_icd.json",
				"/usr/local/share/vulkan/icd.d/MoltenVK_icd.json",
				"/usr/local/etc/vulkan/icd.d/MoltenVK_icd.json",
				"/usr/local/opt/molten-vk/share/vulkan/icd.d/MoltenVK_icd.json",
				"/usr/local/opt/molten-vk/etc/vulkan/icd.d/MoltenVK_icd.json",
				"/opt/local/share/vulkan/icd.d/MoltenVK_icd.json",
				"/Library/Frameworks/MoltenVK.framework/Resources/MoltenVK_icd.json"
			};
			if (!bundle_icd_candidate.empty() && access(bundle_icd_candidate.c_str(), R_OK) == 0) {
				setenv("VK_ICD_FILENAMES", bundle_icd_candidate.c_str(), 0);
				setenv("VK_DRIVER_FILES", bundle_icd_candidate.c_str(), 0);
			} else if (!sdk_candidate.empty() && access(sdk_candidate.c_str(), R_OK) == 0) {
				setenv("VK_ICD_FILENAMES", sdk_candidate.c_str(), 0);
				setenv("VK_DRIVER_FILES", sdk_candidate.c_str(), 0);
			} else {
				for (const char* icd_path : kMoltenVkIcdCandidates) {
					if (access(icd_path, R_OK) == 0) {
						setenv("VK_ICD_FILENAMES", icd_path, 0);
						setenv("VK_DRIVER_FILES", icd_path, 0);
						break;
					}
				}
			}
		}
#endif
		Startup::note("Creating the Vulkan instance...");
		uint32_t loader_version = VK_API_VERSION_1_0;
		using PFN_vkEnumerateInstanceVersion_t = VkResult (*)(uint32_t*);
		auto pfn_enum_ver = reinterpret_cast<PFN_vkEnumerateInstanceVersion_t>(reinterpret_cast<void*>(vkGetInstanceProcAddr(nullptr, "vkEnumerateInstanceVersion")));
		if (pfn_enum_ver != nullptr) {
			static_cast<void>(pfn_enum_ver(&loader_version));
		}

		VkApplicationInfo app_info{};
		app_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
		app_info.pApplicationName = "RelativisticEngine";
		app_info.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
		app_info.pEngineName = "RelativisticEngineCompute";
		app_info.engineVersion = VK_MAKE_VERSION(1, 0, 0);
		app_info.apiVersion = (loader_version >= VK_API_VERSION_1_2) ? VK_API_VERSION_1_2 : ((loader_version >= VK_API_VERSION_1_1) ? VK_API_VERSION_1_1 : VK_API_VERSION_1_0);

		uint32_t instance_extension_count = 0;
		vkEnumerateInstanceExtensionProperties(nullptr, &instance_extension_count, nullptr);
		std::vector<VkExtensionProperties> available_instance_extensions(instance_extension_count);
		if (instance_extension_count > 0U) {
			vkEnumerateInstanceExtensionProperties(nullptr, &instance_extension_count, available_instance_extensions.data());
		}

		std::vector<const char*> enabled_instance_extensions;
		bool has_portability_enumeration = false;
		for (const auto& ext : available_instance_extensions) {
			if (std::strcmp(ext.extensionName, "VK_KHR_portability_enumeration") == 0) {
				has_portability_enumeration = true;
				enabled_instance_extensions.push_back("VK_KHR_portability_enumeration");
			} else if (std::strcmp(ext.extensionName, "VK_KHR_get_physical_device_properties2") == 0) {
				enabled_instance_extensions.push_back("VK_KHR_get_physical_device_properties2");
			}
		}

		VkInstanceCreateInfo instance_info{};
		instance_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
		instance_info.pApplicationInfo = &app_info;
		if (has_portability_enumeration) {
			instance_info.flags |= 0x00000001;
		}
		if (!enabled_instance_extensions.empty()) {
			instance_info.enabledExtensionCount = static_cast<uint32_t>(enabled_instance_extensions.size());
			instance_info.ppEnabledExtensionNames = enabled_instance_extensions.data();
		}

		probe_details_.clear();
		const VkResult instance_result = vkCreateInstance(&instance_info, nullptr, &instance_);
		if (instance_result != VK_SUCCESS) {
			probe_details_ = "Vulkan instance creation failed (VkResult " + std::to_string(static_cast<int>(instance_result)) + ").";
			Core::log_warning("Vulkan instance creation failed (VkResult " + std::to_string(static_cast<int>(instance_result)) + "); no GPU compute path will be available.");
			Core::Diagnostics::set_environment("gpu.instance.error", std::to_string(static_cast<int>(instance_result)));
			Core::Diagnostics::publish_vulkan_snapshot("  Vulkan instance creation failed with VkResult " + std::to_string(static_cast<int>(instance_result)) + ". The loader or driver may be missing or incompatible.\n");
			instance_ = VK_NULL_HANDLE;
			return false;
		}

		Startup::note("Enumerating Vulkan physical devices...");
		uint32_t device_count = 0;
		vkEnumeratePhysicalDevices(instance_, &device_count, nullptr);
		enumerated_device_count_ = device_count;
		if (device_count == 0) {
			probe_details_ = "Vulkan reported 0 physical devices.";
			Core::log_warning("Vulkan reported no physical devices.");
			return false;
		}

		std::vector<VkPhysicalDevice> devices(device_count);
		vkEnumeratePhysicalDevices(instance_, &device_count, devices.data());

		int best_score = -1;
		int best_candidate_index = -1;
		for (size_t candidate_index = 0; candidate_index < devices.size(); ++candidate_index) {
			const VkPhysicalDevice candidate = devices[candidate_index];
			VkPhysicalDeviceProperties properties{};
			vkGetPhysicalDeviceProperties(candidate, &properties);
			if (preferred_device_index_ >= 0 && candidate_index != static_cast<size_t>(preferred_device_index_)) {
				probe_details_ += "[" + std::to_string(candidate_index) + "] " + properties.deviceName + ": skipped (not requested index)\n";
				continue;
			}
			if (excluded_device_index_ >= 0 && candidate_index == static_cast<size_t>(excluded_device_index_)) {
				probe_details_ += "[" + std::to_string(candidate_index) + "] " + properties.deviceName + ": reserved as primary\n";
				continue;
			}
			VkPhysicalDeviceVulkan12Features supported_12{};
			supported_12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;

			VkPhysicalDeviceFeatures2 supported_features{};
			supported_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
			if (properties.apiVersion >= VK_API_VERSION_1_2) {
				supported_features.pNext = &supported_12;
			}

			using PFN_vkGetPhysicalDeviceFeatures2_t = void (*)(VkPhysicalDevice, VkPhysicalDeviceFeatures2*);
			auto pfn_get_features2 = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2_t>(
				reinterpret_cast<void*>(vkGetInstanceProcAddr(instance_, "vkGetPhysicalDeviceFeatures2"))
			);
			if (pfn_get_features2 == nullptr) {
				pfn_get_features2 = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2_t>(
					reinterpret_cast<void*>(vkGetInstanceProcAddr(instance_, "vkGetPhysicalDeviceFeatures2KHR"))
				);
			}

			if (pfn_get_features2 != nullptr) {
				pfn_get_features2(candidate, &supported_features);
			} else {
				vkGetPhysicalDeviceFeatures(candidate, &supported_features.features);
			}

			uint32_t cand_ext_count = 0;
			vkEnumerateDeviceExtensionProperties(candidate, nullptr, &cand_ext_count, nullptr);
			std::vector<VkExtensionProperties> cand_exts(cand_ext_count);
			if (cand_ext_count > 0U) {
				vkEnumerateDeviceExtensionProperties(candidate, nullptr, &cand_ext_count, cand_exts.data());
			}

			bool cand_has_scalar_ext = false;
			for (const auto& ext : cand_exts) {
				if (std::strcmp(ext.extensionName, "VK_EXT_scalar_block_layout") == 0) {
					cand_has_scalar_ext = true;
					break;
				}
			}

			const bool has_scalar_layout = (supported_12.scalarBlockLayout != VK_FALSE) || cand_has_scalar_ext;
			const bool has_fp64 = (supported_features.features.shaderFloat64 != VK_FALSE);
			Core::log_trace(std::string("Vulkan device candidate: ") + properties.deviceName + " | type " + std::to_string(static_cast<int>(properties.deviceType)) + " | fp64 " + (has_fp64 ? "yes" : "no") + " | scalar block layout " + (has_scalar_layout ? "yes" : "no"));

			if (!has_scalar_layout) {
				probe_details_ += "[" + std::to_string(candidate_index) + "] " + properties.deviceName + ": rejected (missing scalarBlockLayout)\n";
				continue;
			}

			uint32_t queue_family_count = 0;
			vkGetPhysicalDeviceQueueFamilyProperties(candidate, &queue_family_count, nullptr);
			std::vector<VkQueueFamilyProperties> queue_families(queue_family_count);
			vkGetPhysicalDeviceQueueFamilyProperties(candidate, &queue_family_count, queue_families.data());

			std::optional<uint32_t> compute_family;
			for (uint32_t i = 0; i < queue_family_count; ++i) {
				if ((queue_families[i].queueFlags & VK_QUEUE_COMPUTE_BIT) != 0U) {
					compute_family = i;
					break;
				}
			}
			if (!compute_family.has_value()) {
				probe_details_ += "[" + std::to_string(candidate_index) + "] " + properties.deviceName + ": rejected (no compute queue family)\n";
				continue;
			}
			probe_details_ += "[" + std::to_string(candidate_index) + "] " + properties.deviceName + ": eligible (FP64: " + (has_fp64 ? "yes" : "no") + ")\n";

			int score = 0;
			if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
				score += 50000;
			} else if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
				score += 10000;
			}
			if (properties.vendorID == 0x10DE) {
				score += 20000;
			} else if (properties.vendorID == 0x106B) {
				score += 25000;
			} else if (properties.vendorID == 0x1002) {
				score += 18000;
			}
			if (supported_features.features.shaderFloat64 == VK_TRUE) {
				score += (prefer_fp64 ? 40000 : 5000);
			}
			if (supported_12.scalarBlockLayout == VK_TRUE) {
				score += 15000;
			}

			if (score > best_score) {
				best_score = score;
				best_candidate_index = static_cast<int>(candidate_index);
				physical_device_ = candidate;
				compute_queue_family_index_ = *compute_family;
			}
		}

		if (physical_device_ == VK_NULL_HANDLE) {
			if (publish_diagnostics) {
				Core::log_warning("No Vulkan device satisfies the compute requirements (compute queue, scalar block layout and optional FP64).");
				Core::Diagnostics::set_environment("gpu.device", "none selected");
				VulkanDeviceReport::publish(instance_, VK_NULL_HANDLE);
			}
			return false;
		}
		selected_device_index_ = best_candidate_index;

		VkPhysicalDeviceProperties selected_properties{};
		vkGetPhysicalDeviceProperties(physical_device_, &selected_properties);
		if (publish_diagnostics) {
			Startup::note(std::string("Selected compute device: ") + selected_properties.deviceName);
		}
		VkPhysicalDeviceFeatures supported_device_features{};
		vkGetPhysicalDeviceFeatures(physical_device_, &supported_device_features);
		{
			const uint32_t api = selected_properties.apiVersion;
			const bool fp64_enabled = prefer_fp64 && (supported_device_features.shaderFloat64 == VK_TRUE);
			char summary[512];
			std::snprintf(summary, sizeof(summary), "Vulkan compute device selected: %s | type %d | vendor 0x%04X device 0x%04X | API %u.%u.%u | driver 0x%08X | fp64 %s (enabled: %s) | int64 %s", selected_properties.deviceName, static_cast<int>(selected_properties.deviceType), selected_properties.vendorID, selected_properties.deviceID, api >> 22U, (api >> 12U) & 0x3FFU, api & 0xFFFU, selected_properties.driverVersion, (supported_device_features.shaderFloat64 == VK_TRUE) ? "yes" : "no", fp64_enabled ? "yes" : "no", (supported_device_features.shaderInt64 == VK_TRUE) ? "yes" : "no");
			Core::log_info(summary);
			if (publish_diagnostics) {
				Core::Diagnostics::set_environment("gpu.device", selected_properties.deviceName);
				Core::Diagnostics::set_environment("gpu.fp64.enabled", fp64_enabled ? "yes" : "no");
				std::snprintf(summary, sizeof(summary), "vendor 0x%04X device 0x%04X driver 0x%08X API %u.%u.%u", selected_properties.vendorID, selected_properties.deviceID, selected_properties.driverVersion, api >> 22U, (api >> 12U) & 0x3FFU, api & 0xFFFU);
				Core::Diagnostics::set_environment("gpu.identity", summary);
				Core::Diagnostics::set_environment("gpu.max.image.dimension", std::to_string(selected_properties.limits.maxImageDimension2D));
			}
		}

		if (publish_diagnostics) {
			VulkanDeviceReport::publish(instance_, physical_device_);
		}

		VkPhysicalDeviceVulkan12Features selected_supported_12{};
		selected_supported_12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
		VkPhysicalDeviceFeatures2 selected_supported_features2{};
		selected_supported_features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
		if (selected_properties.apiVersion >= VK_API_VERSION_1_2) {
			selected_supported_features2.pNext = &selected_supported_12;
		}

		using PFN_vkGetPhysicalDeviceFeatures2_t = void (*)(VkPhysicalDevice, VkPhysicalDeviceFeatures2*);
		auto pfn_get_features2_sel = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2_t>(
			reinterpret_cast<void*>(vkGetInstanceProcAddr(instance_, "vkGetPhysicalDeviceFeatures2"))
		);
		if (pfn_get_features2_sel == nullptr) {
			pfn_get_features2_sel = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2_t>(
				reinterpret_cast<void*>(vkGetInstanceProcAddr(instance_, "vkGetPhysicalDeviceFeatures2KHR"))
			);
		}

		if (pfn_get_features2_sel != nullptr) {
			pfn_get_features2_sel(physical_device_, &selected_supported_features2);
		} else {
			vkGetPhysicalDeviceFeatures(physical_device_, &selected_supported_features2.features);
		}

		const float queue_priority = 1.0f;
		VkDeviceQueueCreateInfo queue_info{};
		queue_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
		queue_info.queueFamilyIndex = compute_queue_family_index_;
		queue_info.queueCount = 1;
		queue_info.pQueuePriorities = &queue_priority;

		uint32_t device_extension_count = 0;
		vkEnumerateDeviceExtensionProperties(physical_device_, nullptr, &device_extension_count, nullptr);
		std::vector<VkExtensionProperties> available_device_extensions(device_extension_count);
		if (device_extension_count > 0U) {
			vkEnumerateDeviceExtensionProperties(physical_device_, nullptr, &device_extension_count, available_device_extensions.data());
		}

		std::vector<const char*> enabled_device_extensions;
		bool has_ext_scalar = false;
		bool has_ext_device_fault = false;
		for (const auto& ext : available_device_extensions) {
			if (std::strcmp(ext.extensionName, "VK_KHR_portability_subset") == 0) {
				enabled_device_extensions.push_back("VK_KHR_portability_subset");
			} else if (std::strcmp(ext.extensionName, "VK_EXT_scalar_block_layout") == 0) {
				enabled_device_extensions.push_back("VK_EXT_scalar_block_layout");
				has_ext_scalar = true;
			} else if (std::strcmp(ext.extensionName, "VK_EXT_device_fault") == 0) {
				enabled_device_extensions.push_back("VK_EXT_device_fault");
				has_ext_device_fault = true;
			}
		}

		VkPhysicalDeviceFeatures enabled_features{};
		enabled_features.shaderFloat64 = (prefer_fp64 && supported_device_features.shaderFloat64 == VK_TRUE) ? VK_TRUE : VK_FALSE;
		enabled_features.shaderInt64 = supported_device_features.shaderInt64;
		enabled_features.robustBufferAccess = VK_FALSE;

		VkPhysicalDeviceVulkan12Features enabled_12{};
		enabled_12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
		enabled_12.scalarBlockLayout = VK_TRUE;

		struct VkPhysicalDeviceScalarBlockLayoutFeaturesEXTCompat {
			VkStructureType sType;
			void* pNext;
			VkBool32 scalarBlockLayout;
		};

		VkPhysicalDeviceScalarBlockLayoutFeaturesEXTCompat scalar_ext_features{};
		scalar_ext_features.sType = static_cast<VkStructureType>(1000221000);
		scalar_ext_features.pNext = nullptr;
		scalar_ext_features.scalarBlockLayout = VK_TRUE;

		VkDeviceCreateInfo device_ci{};
		device_ci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
		if (selected_properties.apiVersion >= VK_API_VERSION_1_2 && selected_supported_12.scalarBlockLayout != VK_FALSE) {
			device_ci.pNext = &enabled_12;
		} else if (has_ext_scalar) {
			device_ci.pNext = &scalar_ext_features;
		}
#if defined(VK_EXT_device_fault)
		VkPhysicalDeviceFaultFeaturesEXT fault_features{};
		fault_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FAULT_FEATURES_EXT;
		fault_features.deviceFault = VK_TRUE;
		if (has_ext_device_fault) {
			fault_features.pNext = const_cast<void*>(device_ci.pNext);
			device_ci.pNext = &fault_features;
		}
#endif
		device_ci.queueCreateInfoCount = 1;
		device_ci.pQueueCreateInfos = &queue_info;
		device_ci.pEnabledFeatures = &enabled_features;
		if (!enabled_device_extensions.empty()) {
			device_ci.enabledExtensionCount = static_cast<uint32_t>(enabled_device_extensions.size());
			device_ci.ppEnabledExtensionNames = enabled_device_extensions.data();
		}

		const VkResult device_result = vkCreateDevice(physical_device_, &device_ci, nullptr, &device_);
		if (device_result != VK_SUCCESS) {
			Core::log_error("Vulkan logical device creation failed for the selected compute device (VkResult " + std::to_string(static_cast<int>(device_result)) + ").");
			Core::Diagnostics::set_environment("gpu.device.creation.error", std::to_string(static_cast<int>(device_result)));
			return false;
		}

		vkGetDeviceQueue(device_, compute_queue_family_index_, 0, &compute_queue_);

		Startup::note("Creating the logical device, compute queue and command pool...");
		VkCommandPoolCreateInfo pool_info{};
		pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
		pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
		pool_info.queueFamilyIndex = compute_queue_family_index_;

		if (vkCreateCommandPool(device_, &pool_info, nullptr, &command_pool_) != VK_SUCCESS) {
			return false;
		}

		VkPhysicalDeviceProperties props{};
		vkGetPhysicalDeviceProperties(physical_device_, &props);

		device_info_.device_name = props.deviceName;
		device_info_.api_version = props.apiVersion;
		device_info_.driver_version = props.driverVersion;
		device_info_.vendor_id = props.vendorID;
		device_info_.device_id = props.deviceID;
		device_info_.has_shader_float64 = (enabled_features.shaderFloat64 == VK_TRUE);
		device_info_.has_shader_int64 = (supported_device_features.shaderInt64 == VK_TRUE);
		device_info_.has_device_fault = has_ext_device_fault;
		device_info_.max_workgroup_size_x = static_cast<size_t>(props.limits.maxComputeWorkGroupSize[0]);
		device_info_.max_workgroup_size_y = static_cast<size_t>(props.limits.maxComputeWorkGroupSize[1]);
		device_info_.max_workgroup_size_z = static_cast<size_t>(props.limits.maxComputeWorkGroupSize[2]);
		device_info_.max_compute_shared_memory_bytes = static_cast<size_t>(props.limits.maxComputeSharedMemorySize);

		return true;
	}

	void shutdown_vulkan_handles() noexcept {
		bool all_tasks_finished = true;
		if (device_ != VK_NULL_HANDLE) {
			all_tasks_finished = VulkanPipelineCache::wait_for_abandoned_tasks(device_, std::chrono::milliseconds(100));
			if (all_tasks_finished) {
				vkDeviceWaitIdle(device_);
			}
		}
		if (all_tasks_finished) {
			if (command_pool_ != VK_NULL_HANDLE) {
				vkDestroyCommandPool(device_, command_pool_, nullptr);
			}
			if (device_ != VK_NULL_HANDLE) {
				vkDestroyDevice(device_, nullptr);
			}
			if (instance_ != VK_NULL_HANDLE) {
				vkDestroyInstance(instance_, nullptr);
			}
		}
		command_pool_ = VK_NULL_HANDLE;
		device_ = VK_NULL_HANDLE;
		instance_ = VK_NULL_HANDLE;
		physical_device_ = VK_NULL_HANDLE;
		compute_queue_ = VK_NULL_HANDLE;
		compute_queue_family_index_ = 0;
		selected_device_index_ = -1;
	}

public:
	VulkanContext() = default;

	void set_preferred_device_index(int device_index) noexcept {
		preferred_device_index_ = device_index;
	}

	void set_excluded_device_index(int device_index) noexcept {
		excluded_device_index_ = device_index;
	}

	[[nodiscard]] int selected_device_index() const noexcept {
		return selected_device_index_;
	}

	[[nodiscard]] uint32_t enumerated_device_count() const noexcept {
		return enumerated_device_count_;
	}

	[[nodiscard]] const std::string& probe_details() const noexcept {
		return probe_details_;
	}

	~VulkanContext() noexcept {
		shutdown();
	}

	VulkanContext(const VulkanContext&) = delete;
	VulkanContext& operator=(const VulkanContext&) = delete;
	VulkanContext(VulkanContext&&) = delete;
	VulkanContext& operator=(VulkanContext&&) = delete;

	[[nodiscard]] bool initialize(bool headless = true, bool prefer_fp64 = true, bool publish_diagnostics = true) noexcept {
		headless_ = headless;

		shutdown_vulkan_handles();

		if (!bring_up_vulkan_device(prefer_fp64, publish_diagnostics)) {
			device_info_ = VulkanDeviceInfo{};
			device_info_.has_shader_float64 = false;
		}

		initialized_ = true;
		return true;
	}

	void shutdown() noexcept {
		shutdown_vulkan_handles();
		initialized_ = false;
	}

	[[nodiscard]] bool is_initialized() const noexcept {
		return initialized_;
	}

	[[nodiscard]] bool is_headless() const noexcept {
		return headless_;
	}

	[[nodiscard]] const VulkanDeviceInfo& device_info() const noexcept {
		return device_info_;
	}

	[[nodiscard]] bool supports_fp64() const noexcept {
		return device_info_.has_shader_float64;
	}

	[[nodiscard]] bool supports_device_fault() const noexcept {
		return device_info_.has_device_fault;
	}

	[[nodiscard]] bool has_compute_device() const noexcept {
		return device_ != VK_NULL_HANDLE;
	}

	[[nodiscard]] VkInstance instance() const noexcept {
		return instance_;
	}

	[[nodiscard]] VkPhysicalDevice physical_device() const noexcept {
		return physical_device_;
	}

	[[nodiscard]] VkDevice device() const noexcept {
		return device_;
	}

	[[nodiscard]] VkQueue compute_queue() const noexcept {
		return compute_queue_;
	}

	[[nodiscard]] VkCommandPool command_pool() const noexcept {
		return command_pool_;
	}

	[[nodiscard]] uint32_t compute_queue_family_index() const noexcept {
		return compute_queue_family_index_;
	}
};

}
