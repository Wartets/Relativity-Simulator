cmake_minimum_required(VERSION 3.25)

if (WIN32)
	set(CMAKE_C_USE_RESPONSE_FILE_FOR_OBJECTS 1)
	set(CMAKE_CXX_USE_RESPONSE_FILE_FOR_OBJECTS 1)
endif()

project(RelativisticEngine
	VERSION 0.5.4.036
	DESCRIPTION "Relativistic Physics and Raytracing Engine"
	LANGUAGES C CXX
)

set(ENGINE_VERSION_STRING "${PROJECT_VERSION}")
string(REPLACE "." ";" ENGINE_VERSION_COMPONENTS "${PROJECT_VERSION}")

set(ENGINE_VERSION_COMMA "")
foreach(VERSION_COMPONENT IN LISTS ENGINE_VERSION_COMPONENTS)
	string(REGEX REPLACE "^0+" "" VERSION_COMPONENT_DECIMAL "${VERSION_COMPONENT}")
	if (VERSION_COMPONENT_DECIMAL STREQUAL "")
		set(VERSION_COMPONENT_DECIMAL 0)
	endif()

	if (ENGINE_VERSION_COMMA STREQUAL "")
		set(ENGINE_VERSION_COMMA "${VERSION_COMPONENT_DECIMAL}")
	else()
		string(APPEND ENGINE_VERSION_COMMA ",${VERSION_COMPONENT_DECIMAL}")
	endif()
endforeach()

file(MAKE_DIRECTORY
	"${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/startup"
)

configure_file(
	"${CMAKE_CURRENT_SOURCE_DIR}/include/relativistic/startup/application_info.hpp.in"
	"${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/startup/application_info.hpp"
	@ONLY
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (APPLE)
	add_compile_definitions(_LIBCPP_DISABLE_AVAILABILITY GL_SILENCE_DEPRECATION)
	set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
	set(CMAKE_INSTALL_RPATH
		"@executable_path"
		"@executable_path/../Frameworks"
		"@executable_path/../lib"
		"@loader_path"
		"/opt/homebrew/lib"
		"/opt/homebrew/opt/llvm/lib/c++"
		"/opt/homebrew/opt/molten-vk/lib"
		"/usr/local/lib"
		"/usr/local/opt/llvm/lib/c++"
		"/usr/local/opt/molten-vk/lib"
	)
elseif (UNIX AND NOT WIN32)
	set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
	set(CMAKE_INSTALL_RPATH "$ORIGIN" "$ORIGIN/../lib")
endif()

if (WIN32)
	enable_language(RC)
endif()

option(ENGINE_PORTABLE_EXE "Build engine_cli as a self-contained Windows executable" OFF)

if (WIN32 AND MINGW AND ENGINE_PORTABLE_EXE)
	set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -static -static-libgcc -static-libstdc++")
endif()

if (APPLE)
	if (NOT CMAKE_OSX_DEPLOYMENT_TARGET)
		if (CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64")
			set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
		else()
			set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version")
		endif()
	endif()
	option(ENGINE_UNIVERSAL_MACOS "Build Universal Binary (arm64 and x86_64) for macOS" OFF)
	if (ENGINE_UNIVERSAL_MACOS AND NOT CMAKE_OSX_ARCHITECTURES)
		set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS target architectures")
	endif()
	list(APPEND CMAKE_PREFIX_PATH
		"/opt/homebrew"
		"/opt/homebrew/opt/molten-vk"
		"/opt/homebrew/opt/vulkan-headers"
		"/opt/homebrew/opt/glslang"
		"/usr/local"
		"/usr/local/opt/molten-vk"
		"/usr/local/opt/vulkan-headers"
		"/usr/local/opt/glslang"
		"$ENV{VULKAN_SDK}"
		"$ENV{VULKAN_SDK}/macOS"
		"/Library/Frameworks"
	)
	list(APPEND CMAKE_PROGRAM_PATH
		"/opt/homebrew/bin"
		"/opt/homebrew/opt/glslang/bin"
		"/usr/local/bin"
		"/usr/local/opt/glslang/bin"
		"$ENV{VULKAN_SDK}/bin"
		"$ENV{VULKAN_SDK}/macOS/bin"
	)
	if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
		if (EXISTS "/opt/homebrew/opt/llvm/include/c++/v1")
			include_directories(SYSTEM "/opt/homebrew/opt/llvm/include/c++/v1")
		endif()
		if (EXISTS "/usr/local/opt/llvm/include/c++/v1")
			include_directories(SYSTEM "/usr/local/opt/llvm/include/c++/v1")
		endif()
		if (EXISTS "/opt/homebrew/opt/llvm/lib/c++")
			link_directories("/opt/homebrew/opt/llvm/lib/c++")
			add_link_options("-Wl,-rpath,/opt/homebrew/opt/llvm/lib/c++")
		endif()
		if (EXISTS "/opt/homebrew/opt/llvm/lib")
			link_directories("/opt/homebrew/opt/llvm/lib")
			add_link_options("-Wl,-rpath,/opt/homebrew/opt/llvm/lib")
		endif()
		if (EXISTS "/usr/local/opt/llvm/lib/c++")
			link_directories("/usr/local/opt/llvm/lib/c++")
			add_link_options("-Wl,-rpath,/usr/local/opt/llvm/lib/c++")
		endif()
		if (EXISTS "/usr/local/opt/llvm/lib")
			link_directories("/usr/local/opt/llvm/lib")
			add_link_options("-Wl,-rpath,/usr/local/opt/llvm/lib")
		endif()
	endif()
endif()

if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
	set(STRICT_CXX_FLAGS
		-Wall
		-Wextra
		-Wpedantic
		-Wconversion
		-Wshadow
		-Wnon-virtual-dtor
		-Wold-style-cast
		-Wcast-align
		-Woverloaded-virtual
		-Wdouble-promotion
		-Wformat=2
		-fno-math-errno
	)
	if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
		list(APPEND STRICT_CXX_FLAGS -frounding-math)
	endif()
	if (WIN32)
		list(APPEND STRICT_CXX_FLAGS -Wa,-mbig-obj)
		if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND (CMAKE_BUILD_TYPE STREQUAL "Debug" OR NOT CMAKE_BUILD_TYPE))
			set(CMAKE_CXX_FLAGS_DEBUG "-Og -g1" CACHE STRING "" FORCE)
			set(CMAKE_C_FLAGS_DEBUG "-Og -g1" CACHE STRING "" FORCE)
		endif()
	endif()
	option(ENGINE_NATIVE_OPTIMIZATION "Enable CPU architecture native tuning (-march=native)" OFF)
	if (NOT MSVC AND NOT APPLE AND ENGINE_NATIVE_OPTIMIZATION)
		list(APPEND STRICT_CXX_FLAGS -march=native)
	endif()
	if (APPLE)
		list(APPEND STRICT_CXX_FLAGS -D_LIBCPP_DISABLE_AVAILABILITY)
	endif()
elseif (MSVC)
	set(STRICT_CXX_FLAGS
		/W4
		/permissive-
		/fp:strict
		/Zc:__cplusplus
		/utf-8
		/bigobj
	)
endif()

option(ENABLE_LTO "Enable Link-Time Optimization (LTO / IPO)" OFF)
option(ENABLE_PGO_GENERATE "Enable Profile-Guided Optimization instrument generation" OFF)
option(ENABLE_PGO_USE "Enable Profile-Guided Optimization profile utilization" OFF)

if (NOT CMAKE_BUILD_TYPE OR CMAKE_BUILD_TYPE STREQUAL "Debug")
	set(ENABLE_LTO OFF CACHE BOOL "Enable Link-Time Optimization (LTO / IPO)" FORCE)
endif()

if (ENABLE_LTO)
	include(CheckIPOSupported)
	check_ipo_supported(RESULT ipo_supported OUTPUT ipo_error)
	if (ipo_supported)
		set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
		if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
			set(CMAKE_CXX_COMPILE_OPTIONS_IPO "-flto=auto")
			set(CMAKE_CXX_LINK_OPTIONS_IPO "-flto=auto")
			set(CMAKE_C_COMPILE_OPTIONS_IPO "-flto=auto")
			set(CMAKE_C_LINK_OPTIONS_IPO "-flto=auto")
		endif()
	endif()
endif()

if (ENABLE_PGO_GENERATE)
	if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
		add_compile_options(-fprofile-generate)
		add_link_options(-fprofile-generate)
	elseif (MSVC)
		add_compile_options(/GL)
		add_link_options(/LTCG:PGINSTRUMENT)
	endif()
elseif (ENABLE_PGO_USE)
	if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
		add_compile_options(-fprofile-use -fprofile-correction)
		add_link_options(-fprofile-use)
	elseif (MSVC)
		add_compile_options(/GL)
		add_link_options(/LTCG:PGOPTIMIZE)
	endif()
endif()

include(FetchContent)

FetchContent_Declare(
	glfw
	GIT_REPOSITORY https://github.com/glfw/glfw.git
	GIT_TAG 3.5.1
)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw)
if (TARGET glfw)
	set_target_properties(glfw PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)
	if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
		target_compile_options(glfw PRIVATE -fno-lto)
	endif()
endif()

FetchContent_Declare(
	imgui
	GIT_REPOSITORY https://github.com/ocornut/imgui.git
	GIT_TAG docking
)
FetchContent_MakeAvailable(imgui)

FetchContent_Declare(
	implot
	GIT_REPOSITORY https://github.com/epezent/implot.git
	GIT_TAG master
)
FetchContent_MakeAvailable(implot)

add_library(imgui_lib STATIC
	${imgui_SOURCE_DIR}/imgui.cpp
	${imgui_SOURCE_DIR}/imgui_draw.cpp
	${imgui_SOURCE_DIR}/imgui_tables.cpp
	${imgui_SOURCE_DIR}/imgui_widgets.cpp
	${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
	${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
	${implot_SOURCE_DIR}/implot.cpp
	${implot_SOURCE_DIR}/implot_items.cpp
)
set_target_properties(imgui_lib PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)
if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
	target_compile_options(imgui_lib PRIVATE -fno-lto)
	if (WIN32)
		target_compile_options(imgui_lib PRIVATE -Wa,-mbig-obj)
	endif()
elseif (MSVC)
	target_compile_options(imgui_lib PRIVATE /bigobj)
endif()
target_include_directories(imgui_lib SYSTEM PUBLIC 
	${imgui_SOURCE_DIR} 
	${imgui_SOURCE_DIR}/backends 
	${implot_SOURCE_DIR}
)
find_package(OpenGL REQUIRED)
target_link_libraries(imgui_lib PUBLIC glfw OpenGL::GL)
if (WIN32)
	target_link_libraries(imgui_lib PUBLIC opengl32)
elseif (APPLE)
	target_link_libraries(imgui_lib PUBLIC "-framework OpenGL" "-framework Cocoa" "-framework IOKit" "-framework CoreVideo")
	target_compile_definitions(imgui_lib PRIVATE _LIBCPP_DISABLE_AVAILABILITY)
	target_compile_definitions(imgui_lib PUBLIC GLFW_INCLUDE_GLCOREARB)
endif()

include_directories(
	${CMAKE_CURRENT_BINARY_DIR}/include
	${CMAKE_CURRENT_SOURCE_DIR}
	${CMAKE_CURRENT_SOURCE_DIR}/include
	${CMAKE_CURRENT_SOURCE_DIR}/tests
)

find_package(Vulkan REQUIRED)
if (NOT Vulkan_GLSLANG_VALIDATOR_EXECUTABLE)
	find_program(Vulkan_GLSLANG_VALIDATOR_EXECUTABLE
		NAMES glslangValidator glslang
		HINTS
			"$ENV{VULKAN_SDK}/Bin"
			"$ENV{VULKAN_SDK}/bin"
			"$ENV{VULKAN_SDK}/macOS/bin"
			"/opt/homebrew/bin"
			"/opt/homebrew/opt/glslang/bin"
			"/usr/local/bin"
			"/usr/local/opt/glslang/bin"
			"/usr/bin"
			"C:/VulkanSDK/*/Bin"
			"C:/msys64/mingw64/bin"
			"C:/msys64/ucrt64/bin"
	)
endif()

add_library(relativistic_core STATIC
	src/render/embedded_shaders.cpp
	src/render/embedded_ds_shaders.cpp
)
target_include_directories(relativistic_core PUBLIC
	$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>
	$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
	$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
	$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/tests>
	$<INSTALL_INTERFACE:include>
)
target_compile_features(relativistic_core PUBLIC cxx_std_23)
target_compile_options(relativistic_core PUBLIC $<$<COMPILE_LANGUAGE:CXX>:${STRICT_CXX_FLAGS}>)
target_compile_definitions(relativistic_core PUBLIC RELATIVISTIC_EMBEDDED_SHADERS=1)
if (APPLE)
	target_compile_definitions(relativistic_core PUBLIC _LIBCPP_DISABLE_AVAILABILITY _XOPEN_SOURCE=700 _DARWIN_C_SOURCE)
endif()
target_link_libraries(relativistic_core PUBLIC Vulkan::Vulkan)
if (WIN32)
	target_link_libraries(relativistic_core PUBLIC ws2_32 winmm)
elseif (UNIX AND NOT APPLE)
	target_link_libraries(relativistic_core PUBLIC pthread dl m)
elseif (APPLE)
	target_link_libraries(relativistic_core PUBLIC "-framework Foundation")
endif()

option(ENGINE_ENABLE_DISTRIBUTED "Build Relativistic Engine with distributed cluster compute support" ON)

if (ENGINE_ENABLE_DISTRIBUTED)
	set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

	FetchContent_Declare(
		lz4
		GIT_REPOSITORY https://github.com/lz4/lz4.git
		GIT_TAG v1.12.0
		SOURCE_SUBDIR build/cmake
		GIT_SHALLOW TRUE
	)
	set(LZ4_BUILD_CLI OFF CACHE BOOL "" FORCE)
	set(LZ4_BUILD_LEGACY_LZ4C OFF CACHE BOOL "" FORCE)
	set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
	set(BUILD_STATIC_LIBS ON CACHE BOOL "" FORCE)
	FetchContent_MakeAvailable(lz4)

	if (TARGET lz4_static)
		set_target_properties(lz4_static PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)
		target_compile_definitions(lz4_static PUBLIC LZ4_VISIBILITY_ATTRIBUTE=0)
		if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
			target_compile_options(lz4_static PRIVATE -Wno-attributes -fno-lto)
		endif()
	endif()

	FetchContent_Declare(
		enet
		GIT_REPOSITORY https://github.com/lsalzman/enet.git
		GIT_TAG v1.3.18
		GIT_SHALLOW TRUE
	)
	FetchContent_MakeAvailable(enet)
	if (TARGET enet)
		set_target_properties(enet PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)
		if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
			target_compile_options(enet PRIVATE -fno-lto)
		endif()
	endif()

	add_library(relativistic_distributed STATIC
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/packet_protocol.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/crypto_channel.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/compression_codecs.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/task_payloads.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/network_transport.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/cluster_node.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/discovery_service.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/distribution_scheduler.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/body_catalog.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/cluster_orchestrator.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/cluster_master_service.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/compute_kernels.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/gpu_nbody_executor.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/network_utils.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/slurm_interface.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/tile_renderer.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/worker_options.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/worker_service.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/distributed/worker_window.cpp
	)
	target_include_directories(relativistic_distributed PUBLIC
		$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>
		$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
		$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
		$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/tests>
		${lz4_SOURCE_DIR}/lib
		${enet_SOURCE_DIR}/include
	)
	target_compile_features(relativistic_distributed PUBLIC cxx_std_23)
	target_compile_options(relativistic_distributed PRIVATE $<$<COMPILE_LANGUAGE:CXX>:${STRICT_CXX_FLAGS}>)
	target_compile_definitions(relativistic_distributed PUBLIC
		RELATIVISTIC_DISTRIBUTED_COMPUTE=1
		LZ4_VISIBILITY_ATTRIBUTE=0
		RELATIVISTIC_EMBEDDED_TILE_SPIRV=1
		RELATIVISTIC_EMBEDDED_TILE_FP32_SPIRV=1
		RELATIVISTIC_EMBEDDED_TILE_DS_SPIRV=1
		RELATIVISTIC_EMBEDDED_NBODY_SPIRV=1
	)
	target_link_libraries(relativistic_distributed PUBLIC lz4_static enet Vulkan::Vulkan relativistic_core imgui_lib)
	if (WIN32)
		target_link_libraries(relativistic_distributed PUBLIC ws2_32 winmm)
	endif()

	if (UNIX AND NOT APPLE)
		target_link_libraries(relativistic_distributed PUBLIC pthread dl)
	endif()
endif()

find_program(Vulkan_SPIRV_OPT_EXECUTABLE
	NAMES spirv-opt
	HINTS
		"$ENV{VULKAN_SDK}/Bin"
		"$ENV{VULKAN_SDK}/bin"
		"$ENV{VULKAN_SDK}/macOS/bin"
		"/opt/homebrew/bin"
		"/usr/local/bin"
		"/usr/bin"
		"C:/VulkanSDK/*/Bin"
		"C:/msys64/mingw64/bin"
		"C:/msys64/ucrt64/bin"
)

file(MAKE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/shaders/compiled/current")

if (Vulkan_GLSLANG_VALIDATOR_EXECUTABLE)
	set(RELATIVISTIC_GEODESIC_SHADER_DEPS
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/geodesic_tracer_main.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/common_bindings.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/double_single_math.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/procedural_noise.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/color_spectral.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/skybox_procedural.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/body_shading_common.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/camera_projection.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/accretion_jet_radiative.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/dark_matter_lensing.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/body_complex_geometry.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/body_intersection_pipeline.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/multi_source_tracer.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/spacetime_extended_tracer.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/spacetime_teves_metric.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/spacetime_spherical_tracer.glsl
		${CMAKE_CURRENT_SOURCE_DIR}/shaders/spacetime_quantum_tracer.glsl
	)
	set(RELATIVISTIC_SPIRV_OPT_CMD "")
	if (Vulkan_SPIRV_OPT_EXECUTABLE)
		set(RELATIVISTIC_SPIRV_OPT_CMD ${Vulkan_SPIRV_OPT_EXECUTABLE})
	endif()

	set(RELATIVISTIC_COMPUTE_SHADER_SRC ${CMAKE_CURRENT_SOURCE_DIR}/shaders/geodesic_tracer_fp64.comp)
	set(RELATIVISTIC_COMPUTE_SHADER_RAW_SPV ${CMAKE_CURRENT_BINARY_DIR}/geodesic_tracer_fp64.raw.spv)
	set(RELATIVISTIC_COMPUTE_SHADER_SPV ${CMAKE_CURRENT_SOURCE_DIR}/shaders/compiled/current/geodesic_tracer_fp64.comp.spv)
	set(RELATIVISTIC_COMPUTE_SHADER_HPP ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders/geodesic_tracer_fp64.spv.hpp)
	add_custom_command(
		OUTPUT ${RELATIVISTIC_COMPUTE_SHADER_SPV} ${RELATIVISTIC_COMPUTE_SHADER_HPP}
		COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders
		COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 ${RELATIVISTIC_COMPUTE_SHADER_SRC} -o ${RELATIVISTIC_COMPUTE_SHADER_RAW_SPV}
		COMMAND $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:${RELATIVISTIC_SPIRV_OPT_CMD}> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--merge-return> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--eliminate-dead-branches> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--eliminate-dead-code-aggressive> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--eliminate-dead-functions> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--simplify-instructions> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--compact-ids> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:${RELATIVISTIC_COMPUTE_SHADER_RAW_SPV}> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:-o> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:${RELATIVISTIC_COMPUTE_SHADER_SPV}>
		COMMAND $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:${CMAKE_COMMAND}> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:-E> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:copy> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:${RELATIVISTIC_COMPUTE_SHADER_RAW_SPV}> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:${RELATIVISTIC_COMPUTE_SHADER_SPV}>
		COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 --vn geodesic_tracer_fp64_spv ${RELATIVISTIC_COMPUTE_SHADER_SRC} -o ${RELATIVISTIC_COMPUTE_SHADER_HPP}
		DEPENDS ${RELATIVISTIC_COMPUTE_SHADER_SRC} ${RELATIVISTIC_GEODESIC_SHADER_DEPS}
		COMMENT "Compiling geodesic_tracer_fp64.comp to SPIR-V and embedded C++ header"
		COMMAND_EXPAND_LISTS
		VERBATIM
	)
	set(RELATIVISTIC_COMPUTE_FP32_SHADER_SRC ${CMAKE_CURRENT_SOURCE_DIR}/shaders/geodesic_tracer_fp32.comp)
	set(RELATIVISTIC_COMPUTE_FP32_SHADER_RAW_SPV ${CMAKE_CURRENT_BINARY_DIR}/geodesic_tracer_fp32.raw.spv)
	set(RELATIVISTIC_COMPUTE_FP32_SHADER_SPV ${CMAKE_CURRENT_SOURCE_DIR}/shaders/compiled/current/geodesic_tracer_fp32.comp.spv)
	set(RELATIVISTIC_COMPUTE_FP32_SHADER_HPP ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders/geodesic_tracer_fp32.spv.hpp)
	add_custom_command(
		OUTPUT ${RELATIVISTIC_COMPUTE_FP32_SHADER_SPV} ${RELATIVISTIC_COMPUTE_FP32_SHADER_HPP}
		COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders
		COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 ${RELATIVISTIC_COMPUTE_FP32_SHADER_SRC} -o ${RELATIVISTIC_COMPUTE_FP32_SHADER_RAW_SPV}
		COMMAND $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:${RELATIVISTIC_SPIRV_OPT_CMD}> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--merge-return> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--eliminate-dead-branches> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--eliminate-dead-code-aggressive> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--eliminate-dead-functions> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--simplify-instructions> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--compact-ids> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:${RELATIVISTIC_COMPUTE_FP32_SHADER_RAW_SPV}> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:-o> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:${RELATIVISTIC_COMPUTE_FP32_SHADER_SPV}>
		COMMAND $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:${CMAKE_COMMAND}> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:-E> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:copy> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:${RELATIVISTIC_COMPUTE_FP32_SHADER_RAW_SPV}> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:${RELATIVISTIC_COMPUTE_FP32_SHADER_SPV}>
		COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 --vn geodesic_tracer_fp32_spv ${RELATIVISTIC_COMPUTE_FP32_SHADER_SRC} -o ${RELATIVISTIC_COMPUTE_FP32_SHADER_HPP}
		DEPENDS ${RELATIVISTIC_COMPUTE_FP32_SHADER_SRC} ${RELATIVISTIC_GEODESIC_SHADER_DEPS}
		COMMENT "Compiling geodesic_tracer_fp32.comp to SPIR-V and embedded C++ header"
		COMMAND_EXPAND_LISTS
		VERBATIM
	)
	set(RELATIVISTIC_COMPUTE_DS_SHADER_SRC ${CMAKE_CURRENT_SOURCE_DIR}/shaders/geodesic_tracer_ds.comp)
	set(RELATIVISTIC_COMPUTE_DS_SHADER_RAW_SPV ${CMAKE_CURRENT_BINARY_DIR}/geodesic_tracer_ds.raw.spv)
	set(RELATIVISTIC_COMPUTE_DS_SHADER_SPV ${CMAKE_CURRENT_SOURCE_DIR}/shaders/compiled/current/geodesic_tracer_ds.comp.spv)
	set(RELATIVISTIC_COMPUTE_DS_SHADER_HPP ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders/geodesic_tracer_ds.spv.hpp)
	add_custom_command(
		OUTPUT ${RELATIVISTIC_COMPUTE_DS_SHADER_SPV} ${RELATIVISTIC_COMPUTE_DS_SHADER_HPP}
		COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders
		COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 ${RELATIVISTIC_COMPUTE_DS_SHADER_SRC} -o ${RELATIVISTIC_COMPUTE_DS_SHADER_RAW_SPV}
		COMMAND $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:${RELATIVISTIC_SPIRV_OPT_CMD}> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--merge-return> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--eliminate-dead-branches> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--eliminate-dead-code-aggressive> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--eliminate-dead-functions> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--simplify-instructions> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--compact-ids> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:${RELATIVISTIC_COMPUTE_DS_SHADER_RAW_SPV}> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:-o> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:${RELATIVISTIC_COMPUTE_DS_SHADER_SPV}>
		COMMAND $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:${CMAKE_COMMAND}> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:-E> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:copy> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:${RELATIVISTIC_COMPUTE_DS_SHADER_RAW_SPV}> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:${RELATIVISTIC_COMPUTE_DS_SHADER_SPV}>
		COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 --vn geodesic_tracer_ds_spv ${RELATIVISTIC_COMPUTE_DS_SHADER_SRC} -o ${RELATIVISTIC_COMPUTE_DS_SHADER_HPP}
		DEPENDS ${RELATIVISTIC_COMPUTE_DS_SHADER_SRC} ${RELATIVISTIC_GEODESIC_SHADER_DEPS}
		COMMENT "Compiling geodesic_tracer_ds.comp to SPIR-V and embedded C++ header"
		COMMAND_EXPAND_LISTS
		VERBATIM
	)
	set(RELATIVISTIC_TILE_PREPASS_SHADER_SRC ${CMAKE_CURRENT_SOURCE_DIR}/shaders/tile_prepass.comp)
	set(RELATIVISTIC_TILE_PREPASS_SHADER_RAW_SPV ${CMAKE_CURRENT_BINARY_DIR}/tile_prepass.raw.spv)
	set(RELATIVISTIC_TILE_PREPASS_SHADER_SPV ${CMAKE_CURRENT_SOURCE_DIR}/shaders/compiled/current/tile_prepass.comp.spv)
	add_custom_command(
		OUTPUT ${RELATIVISTIC_TILE_PREPASS_SHADER_SPV}
		COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 ${RELATIVISTIC_TILE_PREPASS_SHADER_SRC} -o ${RELATIVISTIC_TILE_PREPASS_SHADER_RAW_SPV}
		COMMAND $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:${RELATIVISTIC_SPIRV_OPT_CMD}> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:-O> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--compact-ids> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:${RELATIVISTIC_TILE_PREPASS_SHADER_RAW_SPV}> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:-o> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:${RELATIVISTIC_TILE_PREPASS_SHADER_SPV}>
		COMMAND $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:${CMAKE_COMMAND}> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:-E> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:copy> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:${RELATIVISTIC_TILE_PREPASS_SHADER_RAW_SPV}> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:${RELATIVISTIC_TILE_PREPASS_SHADER_SPV}>
		DEPENDS ${RELATIVISTIC_TILE_PREPASS_SHADER_SRC} ${CMAKE_CURRENT_SOURCE_DIR}/shaders/common_bindings.glsl ${CMAKE_CURRENT_SOURCE_DIR}/shaders/camera_projection.glsl
		COMMENT "Compiling tile_prepass.comp to SPIR-V"
		COMMAND_EXPAND_LISTS
		VERBATIM
	)
	set(RELATIVISTIC_MC_SHADOW_SHADER_SRC ${CMAKE_CURRENT_SOURCE_DIR}/shaders/monte_carlo_shadow.comp)
	set(RELATIVISTIC_MC_SHADOW_SHADER_SPV ${CMAKE_CURRENT_SOURCE_DIR}/shaders/compiled/current/monte_carlo_shadow.comp.spv)
	set(RELATIVISTIC_MC_SHADOW_SHADER_HPP ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders/monte_carlo_shadow.spv.hpp)
	add_custom_command(
		OUTPUT ${RELATIVISTIC_MC_SHADOW_SHADER_SPV} ${RELATIVISTIC_MC_SHADOW_SHADER_HPP}
		COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders
		COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 ${RELATIVISTIC_MC_SHADOW_SHADER_SRC} -o ${RELATIVISTIC_MC_SHADOW_SHADER_SPV}
		COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 --vn monte_carlo_shadow_spv ${RELATIVISTIC_MC_SHADOW_SHADER_SRC} -o ${RELATIVISTIC_MC_SHADOW_SHADER_HPP}
		DEPENDS ${RELATIVISTIC_MC_SHADOW_SHADER_SRC}
		COMMENT "Compiling monte_carlo_shadow.comp to SPIR-V and embedded C++ header"
		VERBATIM
	)
	set(RELATIVISTIC_SPLIT_SPV_OUTPUTS "")
	foreach(SPLIT_PREC IN ITEMS fp64 fp32 ds)
		set(SPLIT_SRC "${CMAKE_CURRENT_SOURCE_DIR}/shaders/geodesic_tracer_${SPLIT_PREC}.comp")
		foreach(SPLIT_KIND IN ITEMS core extended complex)
			set(SPLIT_EXT_DEF "-DENABLE_EXTENDED_METRICS=0")
			set(SPLIT_CMP_DEF "-DENABLE_COMPLEX_GEOMETRY=0")
			if (SPLIT_KIND STREQUAL "extended")
				set(SPLIT_EXT_DEF "-DENABLE_EXTENDED_METRICS=1")
			elseif (SPLIT_KIND STREQUAL "complex")
				set(SPLIT_EXT_DEF "-DENABLE_EXTENDED_METRICS=1")
				set(SPLIT_CMP_DEF "-DENABLE_COMPLEX_GEOMETRY=1")
			endif()
			set(SPLIT_NAME "geodesic_${SPLIT_KIND}_${SPLIT_PREC}")
			set(SPLIT_RAW "${CMAKE_CURRENT_BINARY_DIR}/${SPLIT_NAME}.raw.spv")
			set(SPLIT_SPV "${CMAKE_CURRENT_SOURCE_DIR}/shaders/compiled/current/${SPLIT_NAME}.comp.spv")
			set(SPLIT_HPP "${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders/${SPLIT_NAME}.spv.hpp")
			add_custom_command(
				OUTPUT ${SPLIT_SPV} ${SPLIT_HPP}
				COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders
				COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 ${SPLIT_EXT_DEF} ${SPLIT_CMP_DEF} ${SPLIT_SRC} -o ${SPLIT_RAW}
				COMMAND $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:${RELATIVISTIC_SPIRV_OPT_CMD}> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--merge-return> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--eliminate-dead-branches> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--eliminate-dead-code-aggressive> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--eliminate-dead-functions> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--simplify-instructions> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:--compact-ids> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:${SPLIT_RAW}> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:-o> $<$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>:${SPLIT_SPV}>
				COMMAND $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:${CMAKE_COMMAND}> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:-E> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:copy> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:${SPLIT_RAW}> $<$<NOT:$<BOOL:${RELATIVISTIC_SPIRV_OPT_CMD}>>:${SPLIT_SPV}>
				COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 ${SPLIT_EXT_DEF} ${SPLIT_CMP_DEF} --vn ${SPLIT_NAME}_spv ${SPLIT_SRC} -o ${SPLIT_HPP}
				DEPENDS ${SPLIT_SRC} ${RELATIVISTIC_GEODESIC_SHADER_DEPS}
				COMMENT "Compiling ${SPLIT_NAME}.comp to SPIR-V and embedded C++ header"
				COMMAND_EXPAND_LISTS
				VERBATIM
			)
			list(APPEND RELATIVISTIC_SPLIT_SPV_OUTPUTS ${SPLIT_SPV} ${SPLIT_HPP})
		endforeach()
	endforeach()

	add_custom_target(relativistic_compute_shaders ALL DEPENDS
		${RELATIVISTIC_COMPUTE_SHADER_SPV} ${RELATIVISTIC_COMPUTE_SHADER_HPP}
		${RELATIVISTIC_COMPUTE_FP32_SHADER_SPV} ${RELATIVISTIC_COMPUTE_FP32_SHADER_HPP}
		${RELATIVISTIC_COMPUTE_DS_SHADER_SPV} ${RELATIVISTIC_COMPUTE_DS_SHADER_HPP}
		${RELATIVISTIC_TILE_PREPASS_SHADER_SPV}
		${RELATIVISTIC_MC_SHADOW_SHADER_SPV} ${RELATIVISTIC_MC_SHADOW_SHADER_HPP}
		${RELATIVISTIC_SPLIT_SPV_OUTPUTS}
	)
	add_dependencies(relativistic_core relativistic_compute_shaders)

	if (ENGINE_ENABLE_DISTRIBUTED)
		set(RELATIVISTIC_TILE_SHADER_SRC ${CMAKE_CURRENT_SOURCE_DIR}/shaders/geodesic_tracer_fp64.comp)
		set(RELATIVISTIC_TILE_SHADER_SPV ${CMAKE_CURRENT_SOURCE_DIR}/shaders/compiled/current/cluster_tile_tracer_fp64.comp.spv)
		set(RELATIVISTIC_TILE_SHADER_HPP ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders/cluster_tile_tracer_fp64.spv.hpp)
		add_custom_command(
			OUTPUT ${RELATIVISTIC_TILE_SHADER_SPV} ${RELATIVISTIC_TILE_SHADER_HPP}
			COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders
			COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 -DRELATIVISTIC_CLUSTER_TILE ${RELATIVISTIC_TILE_SHADER_SRC} -o ${RELATIVISTIC_TILE_SHADER_SPV}
			COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 -DRELATIVISTIC_CLUSTER_TILE --vn cluster_tile_tracer_fp64_spv ${RELATIVISTIC_TILE_SHADER_SRC} -o ${RELATIVISTIC_TILE_SHADER_HPP}
			DEPENDS ${RELATIVISTIC_TILE_SHADER_SRC} ${RELATIVISTIC_GEODESIC_SHADER_DEPS}
			COMMENT "Compiling cluster_tile_tracer_fp64.comp to SPIR-V and embedded C++ header"
			VERBATIM
		)
		add_custom_target(relativistic_cluster_tile_shaders ALL DEPENDS ${RELATIVISTIC_TILE_SHADER_SPV} ${RELATIVISTIC_TILE_SHADER_HPP})

		set(RELATIVISTIC_TILE_FP32_SHADER_SRC ${CMAKE_CURRENT_SOURCE_DIR}/shaders/geodesic_tracer_fp32.comp)
		set(RELATIVISTIC_TILE_FP32_SHADER_SPV ${CMAKE_CURRENT_SOURCE_DIR}/shaders/compiled/current/cluster_tile_tracer_fp32.comp.spv)
		set(RELATIVISTIC_TILE_FP32_SHADER_HPP ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders/cluster_tile_tracer_fp32.spv.hpp)
		add_custom_command(
			OUTPUT ${RELATIVISTIC_TILE_FP32_SHADER_SPV} ${RELATIVISTIC_TILE_FP32_SHADER_HPP}
			COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders
			COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 -DRELATIVISTIC_CLUSTER_TILE ${RELATIVISTIC_TILE_FP32_SHADER_SRC} -o ${RELATIVISTIC_TILE_FP32_SHADER_SPV}
			COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 -DRELATIVISTIC_CLUSTER_TILE --vn cluster_tile_tracer_fp32_spv ${RELATIVISTIC_TILE_FP32_SHADER_SRC} -o ${RELATIVISTIC_TILE_FP32_SHADER_HPP}
			DEPENDS ${RELATIVISTIC_TILE_FP32_SHADER_SRC} ${RELATIVISTIC_GEODESIC_SHADER_DEPS}
			COMMENT "Compiling cluster_tile_tracer_fp32.comp to SPIR-V and embedded C++ header"
			VERBATIM
		)
		add_custom_target(relativistic_cluster_tile_fp32_shaders ALL DEPENDS ${RELATIVISTIC_TILE_FP32_SHADER_SPV} ${RELATIVISTIC_TILE_FP32_SHADER_HPP})

		set(RELATIVISTIC_TILE_DS_SHADER_SRC ${CMAKE_CURRENT_SOURCE_DIR}/shaders/geodesic_tracer_ds.comp)
		set(RELATIVISTIC_TILE_DS_SHADER_SPV ${CMAKE_CURRENT_SOURCE_DIR}/shaders/compiled/current/cluster_tile_tracer_ds.comp.spv)
		set(RELATIVISTIC_TILE_DS_SHADER_HPP ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders/cluster_tile_tracer_ds.spv.hpp)
		add_custom_command(
			OUTPUT ${RELATIVISTIC_TILE_DS_SHADER_SPV} ${RELATIVISTIC_TILE_DS_SHADER_HPP}
			COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders
			COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 -DRELATIVISTIC_CLUSTER_TILE ${RELATIVISTIC_TILE_DS_SHADER_SRC} -o ${RELATIVISTIC_TILE_DS_SHADER_SPV}
			COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 -DRELATIVISTIC_CLUSTER_TILE --vn cluster_tile_tracer_ds_spv ${RELATIVISTIC_TILE_DS_SHADER_SRC} -o ${RELATIVISTIC_TILE_DS_SHADER_HPP}
			DEPENDS ${RELATIVISTIC_TILE_DS_SHADER_SRC} ${RELATIVISTIC_GEODESIC_SHADER_DEPS}
			COMMENT "Compiling cluster_tile_tracer_ds.comp to SPIR-V and embedded C++ header"
			VERBATIM
		)
		add_custom_target(relativistic_cluster_tile_ds_shaders ALL DEPENDS ${RELATIVISTIC_TILE_DS_SHADER_SPV} ${RELATIVISTIC_TILE_DS_SHADER_HPP})

		set(RELATIVISTIC_NBODY_SHADER_SRC ${CMAKE_CURRENT_SOURCE_DIR}/shaders/nbody_accel_fp64.comp)
		set(RELATIVISTIC_NBODY_SHADER_SPV ${CMAKE_CURRENT_SOURCE_DIR}/shaders/compiled/current/nbody_accel_fp64.comp.spv)
		set(RELATIVISTIC_NBODY_SHADER_HPP ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders/nbody_accel_fp64.spv.hpp)
		add_custom_command(
			OUTPUT ${RELATIVISTIC_NBODY_SHADER_SPV} ${RELATIVISTIC_NBODY_SHADER_HPP}
			COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/shaders
			COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 ${RELATIVISTIC_NBODY_SHADER_SRC} -o ${RELATIVISTIC_NBODY_SHADER_SPV}
			COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.2 --vn nbody_accel_fp64_spv ${RELATIVISTIC_NBODY_SHADER_SRC} -o ${RELATIVISTIC_NBODY_SHADER_HPP}
			DEPENDS ${RELATIVISTIC_NBODY_SHADER_SRC}
			COMMENT "Compiling nbody_accel_fp64.comp to SPIR-V and embedded C++ header"
			VERBATIM
		)
		add_custom_target(relativistic_nbody_shaders ALL DEPENDS ${RELATIVISTIC_NBODY_SHADER_SPV} ${RELATIVISTIC_NBODY_SHADER_HPP})
		add_dependencies(relativistic_distributed relativistic_cluster_tile_shaders relativistic_cluster_tile_fp32_shaders relativistic_cluster_tile_ds_shaders relativistic_nbody_shaders)
		add_dependencies(relativistic_core
			relativistic_cluster_tile_shaders
			relativistic_cluster_tile_fp32_shaders
			relativistic_cluster_tile_ds_shaders
			relativistic_nbody_shaders
		)
	endif()
endif()

include(CTest)
enable_testing()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/CTestCustom.cmake"
	"set(CTEST_CUSTOM_MAXIMUM_PASSED_TEST_OUTPUT_SIZE 10485760)\n"
	"set(CTEST_CUSTOM_MAXIMUM_FAILED_TEST_OUTPUT_SIZE 10485760)\n"
)

add_executable(test_memory_arena tests/test_memory_arena.cpp)
target_link_libraries(test_memory_arena PRIVATE relativistic_core)
add_test(NAME test_memory_arena COMMAND test_memory_arena)

add_executable(test_pcg64 tests/test_pcg64.cpp)
target_link_libraries(test_pcg64 PRIVATE relativistic_core)
add_test(NAME test_pcg64 COMMAND test_pcg64)

add_executable(test_tensor_algebra tests/test_tensor_algebra.cpp)
target_link_libraries(test_tensor_algebra PRIVATE relativistic_core)
add_test(NAME test_tensor_algebra COMMAND test_tensor_algebra)

add_executable(test_simd_vec tests/test_simd_vec.cpp)
target_link_libraries(test_simd_vec PRIVATE relativistic_core)
add_test(NAME test_simd_vec COMMAND test_simd_vec)

add_executable(test_geodesic_bundle tests/test_geodesic_bundle.cpp)
target_link_libraries(test_geodesic_bundle PRIVATE relativistic_core)
add_test(NAME test_geodesic_bundle COMMAND test_geodesic_bundle)

add_executable(benchmark_simd_bundle tests/benchmark_simd_bundle.cpp)
target_link_libraries(benchmark_simd_bundle PRIVATE relativistic_core)
add_test(NAME benchmark_simd_bundle COMMAND benchmark_simd_bundle)

add_executable(test_christoffel_solver tests/test_christoffel_solver.cpp)
target_link_libraries(test_christoffel_solver PRIVATE relativistic_core)
add_test(NAME test_christoffel_solver COMMAND test_christoffel_solver)

add_executable(test_replay_loop tests/test_replay_loop.cpp)
target_link_libraries(test_replay_loop PRIVATE relativistic_core)
add_test(NAME test_replay_loop COMMAND test_replay_loop)

add_executable(test_solar_deflection tests/test_solar_deflection.cpp)
target_link_libraries(test_solar_deflection PRIVATE relativistic_core)
add_test(NAME test_solar_deflection COMMAND test_solar_deflection)

add_executable(test_static_metrics tests/test_static_metrics.cpp)
target_link_libraries(test_static_metrics PRIVATE relativistic_core)
add_test(NAME test_static_metrics COMMAND test_static_metrics)

add_executable(test_invariant_preservation tests/test_invariant_preservation.cpp)
target_link_libraries(test_invariant_preservation PRIVATE relativistic_core)
add_test(NAME test_invariant_preservation COMMAND test_invariant_preservation)

add_executable(test_horizon_crossing tests/test_horizon_crossing.cpp)
target_link_libraries(test_horizon_crossing PRIVATE relativistic_core)
add_test(NAME test_horizon_crossing COMMAND test_horizon_crossing)

add_executable(test_horizon_regime tests/test_horizon_regime.cpp)
target_link_libraries(test_horizon_regime PRIVATE relativistic_core)
add_test(NAME test_horizon_regime COMMAND test_horizon_regime)

add_executable(test_kerr_metrics tests/test_kerr_metrics.cpp)
target_link_libraries(test_kerr_metrics PRIVATE relativistic_core)
add_test(NAME test_kerr_metrics COMMAND test_kerr_metrics)

add_executable(test_carter_constant tests/test_carter_constant.cpp)
target_link_libraries(test_carter_constant PRIVATE relativistic_core)
add_test(NAME test_carter_constant COMMAND test_carter_constant)

add_executable(test_kerr_schild_geodesics tests/test_kerr_schild_geodesics.cpp)
target_link_libraries(test_kerr_schild_geodesics PRIVATE relativistic_core)
add_test(NAME test_kerr_schild_geodesics COMMAND test_kerr_schild_geodesics)

add_executable(test_vacuum_cosmo_metrics tests/test_vacuum_cosmo_metrics.cpp)
target_link_libraries(test_vacuum_cosmo_metrics PRIVATE relativistic_core)
add_test(NAME test_vacuum_cosmo_metrics COMMAND test_vacuum_cosmo_metrics)

add_executable(test_exotic_metrics tests/test_exotic_metrics.cpp)
target_link_libraries(test_exotic_metrics PRIVATE relativistic_core)
add_test(NAME test_exotic_metrics COMMAND test_exotic_metrics)

add_executable(test_symplectic_gauss_legendre tests/test_symplectic_gauss_legendre.cpp)
target_link_libraries(test_symplectic_gauss_legendre PRIVATE relativistic_core)
add_test(NAME test_symplectic_gauss_legendre COMMAND test_symplectic_gauss_legendre)

add_executable(test_high_order_integrators tests/test_high_order_integrators.cpp)
target_link_libraries(test_high_order_integrators PRIVATE relativistic_core)
add_test(NAME test_high_order_integrators COMMAND test_high_order_integrators)

add_executable(test_hermite4_aarseth tests/test_hermite4_aarseth.cpp)
target_link_libraries(test_hermite4_aarseth PRIVATE relativistic_core)
add_test(NAME test_hermite4_aarseth COMMAND test_hermite4_aarseth)

add_executable(test_mercury_precession tests/test_mercury_precession.cpp)
target_link_libraries(test_mercury_precession PRIVATE relativistic_core)
add_test(NAME test_mercury_precession COMMAND test_mercury_precession)

add_executable(test_shapiro_delay tests/test_shapiro_delay.cpp)
target_link_libraries(test_shapiro_delay PRIVATE relativistic_core)
add_test(NAME test_shapiro_delay COMMAND test_shapiro_delay)

add_executable(test_spsc_queue tests/test_spsc_queue.cpp)
target_link_libraries(test_spsc_queue PRIVATE relativistic_core)
add_test(NAME test_spsc_queue COMMAND test_spsc_queue)

add_executable(test_thread_pool tests/test_thread_pool.cpp)
target_link_libraries(test_thread_pool PRIVATE relativistic_core)
add_test(NAME test_thread_pool COMMAND test_thread_pool)

add_executable(test_repl_parser tests/test_repl_parser.cpp)
target_link_libraries(test_repl_parser PRIVATE relativistic_core)
add_test(NAME test_repl_parser COMMAND test_repl_parser)

add_executable(test_scheduler tests/test_scheduler.cpp)
target_link_libraries(test_scheduler PRIVATE relativistic_core)
add_test(NAME test_scheduler COMMAND test_scheduler)

add_executable(test_concurrent_command_injection tests/test_concurrent_command_injection.cpp)
target_link_libraries(test_concurrent_command_injection PRIVATE relativistic_core)
add_test(NAME test_concurrent_command_injection COMMAND test_concurrent_command_injection)

add_executable(test_ephemeris_kepler tests/test_ephemeris_kepler.cpp)
target_link_libraries(test_ephemeris_kepler PRIVATE relativistic_core)
add_test(NAME test_ephemeris_kepler COMMAND test_ephemeris_kepler)

add_executable(test_spk_reader tests/test_spk_reader.cpp)
target_link_libraries(test_spk_reader PRIVATE relativistic_core)
add_test(NAME test_spk_reader COMMAND test_spk_reader)

add_executable(test_horizons_parser tests/test_horizons_parser.cpp)
target_link_libraries(test_horizons_parser PRIVATE relativistic_core)
add_test(NAME test_horizons_parser COMMAND test_horizons_parser)

add_executable(test_frame_transforms tests/test_frame_transforms.cpp)
target_link_libraries(test_frame_transforms PRIVATE relativistic_core)
add_test(NAME test_frame_transforms COMMAND test_frame_transforms)

add_executable(test_scenario_serializer tests/test_scenario_serializer.cpp)
target_link_libraries(test_scenario_serializer PRIVATE relativistic_core)
add_test(NAME test_scenario_serializer COMMAND test_scenario_serializer)

add_executable(test_fits_exporter tests/test_fits_exporter.cpp)
target_link_libraries(test_fits_exporter PRIVATE relativistic_core)
add_test(NAME test_fits_exporter COMMAND test_fits_exporter)

add_executable(test_hdf5_serializer tests/test_hdf5_serializer.cpp)
target_link_libraries(test_hdf5_serializer PRIVATE relativistic_core)
add_test(NAME test_hdf5_serializer COMMAND test_hdf5_serializer)

add_executable(test_vtk_exporter tests/test_vtk_exporter.cpp)
target_link_libraries(test_vtk_exporter PRIVATE relativistic_core)
add_test(NAME test_vtk_exporter COMMAND test_vtk_exporter)

add_executable(test_double_single tests/test_double_single.cpp)
target_link_libraries(test_double_single PRIVATE relativistic_core)
add_test(NAME test_double_single COMMAND test_double_single)

add_executable(test_observer_tetrad tests/test_observer_tetrad.cpp)
target_link_libraries(test_observer_tetrad PRIVATE relativistic_core)
add_test(NAME test_observer_tetrad COMMAND test_observer_tetrad)

add_executable(test_vulkan_compute_pipeline tests/test_vulkan_compute_pipeline.cpp)
target_link_libraries(test_vulkan_compute_pipeline PRIVATE relativistic_core)
add_test(NAME test_vulkan_compute_pipeline COMMAND test_vulkan_compute_pipeline)

add_executable(test_pipeline_parity tests/test_pipeline_parity.cpp)
target_link_libraries(test_pipeline_parity PRIVATE relativistic_core)
add_test(NAME test_pipeline_parity COMMAND test_pipeline_parity)

add_executable(test_schwarzschild_shadow_render tests/test_schwarzschild_shadow_render.cpp)
target_link_libraries(test_schwarzschild_shadow_render PRIVATE relativistic_core)
add_test(NAME test_schwarzschild_shadow_render COMMAND test_schwarzschild_shadow_render)

add_executable(test_spectral_shift_beaming tests/test_spectral_shift_beaming.cpp)
target_link_libraries(test_spectral_shift_beaming PRIVATE relativistic_core)
add_test(NAME test_spectral_shift_beaming COMMAND test_spectral_shift_beaming)

add_executable(test_terrell_penrose tests/test_terrell_penrose.cpp)
target_link_libraries(test_terrell_penrose PRIVATE relativistic_core)
add_test(NAME test_terrell_penrose COMMAND test_terrell_penrose)

add_executable(test_cie_spectral_pipeline tests/test_cie_spectral_pipeline.cpp)
target_link_libraries(test_cie_spectral_pipeline PRIVATE relativistic_core)
add_test(NAME test_cie_spectral_pipeline COMMAND test_cie_spectral_pipeline)

add_executable(test_kerr_shadow_eht tests/test_kerr_shadow_eht.cpp)
target_link_libraries(test_kerr_shadow_eht PRIVATE relativistic_core)
add_test(NAME test_kerr_shadow_eht COMMAND test_kerr_shadow_eht)

add_executable(test_rocket_dynamics tests/test_rocket_dynamics.cpp)
target_link_libraries(test_rocket_dynamics PRIVATE relativistic_core)
add_test(NAME test_rocket_dynamics COMMAND test_rocket_dynamics)

add_executable(test_camera_projections tests/test_camera_projections.cpp)
target_link_libraries(test_camera_projections PRIVATE relativistic_core)
add_test(NAME test_camera_projections COMMAND test_camera_projections)

add_executable(test_projection_modes tests/test_projection_modes.cpp)
target_link_libraries(test_projection_modes PRIVATE relativistic_core)
add_test(NAME test_projection_modes COMMAND test_projection_modes)

add_executable(test_camera_navigation_modes tests/test_camera_navigation_modes.cpp)
target_link_libraries(test_camera_navigation_modes PRIVATE relativistic_core imgui_lib)
add_test(NAME test_camera_navigation_modes COMMAND test_camera_navigation_modes)

add_executable(benchmark_engine_performance tests/benchmark_engine_performance.cpp)
target_link_libraries(benchmark_engine_performance PRIVATE relativistic_core)
add_test(NAME benchmark_engine_performance_quick COMMAND benchmark_engine_performance --profile quick WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

set(RELATIVISTIC_TEST_RESULTS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/docs/testing/results)
add_custom_target(run_engine_performance_benchmark
	COMMAND ${CMAKE_COMMAND} -E env RELATIVISTIC_TEST_REPORT_DIR=${RELATIVISTIC_TEST_RESULTS_DIR} $<TARGET_FILE:benchmark_engine_performance> --profile full
	WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
	DEPENDS benchmark_engine_performance
	USES_TERMINAL
)
set_tests_properties(
	benchmark_simd_bundle
	test_static_metrics
	test_projection_modes
	test_camera_navigation_modes
	benchmark_engine_performance_quick
	PROPERTIES ENVIRONMENT "RELATIVISTIC_TEST_REPORT_DIR=${RELATIVISTIC_TEST_RESULTS_DIR}"
)

add_executable(test_hyperbolic_motion tests/test_hyperbolic_motion.cpp)
target_link_libraries(test_hyperbolic_motion PRIVATE relativistic_core)
add_test(NAME test_hyperbolic_motion COMMAND test_hyperbolic_motion)

add_executable(test_pn_conservative tests/test_pn_conservative.cpp)
target_link_libraries(test_pn_conservative PRIVATE relativistic_core)
add_test(NAME test_pn_conservative COMMAND test_pn_conservative)

add_executable(test_pn_spin_precession tests/test_pn_spin_precession.cpp)
target_link_libraries(test_pn_spin_precession PRIVATE relativistic_core)
add_test(NAME test_pn_spin_precession COMMAND test_pn_spin_precession)

add_executable(test_pn_radiation_reaction tests/test_pn_radiation_reaction.cpp)
target_link_libraries(test_pn_radiation_reaction PRIVATE relativistic_core)
add_test(NAME test_pn_radiation_reaction COMMAND test_pn_radiation_reaction)

add_executable(test_gravitational_waves tests/test_gravitational_waves.cpp)
target_link_libraries(test_gravitational_waves PRIVATE relativistic_core)
add_test(NAME test_gravitational_waves COMMAND test_gravitational_waves)

add_executable(test_hulse_taylor_orbital_decay tests/test_hulse_taylor_orbital_decay.cpp)
target_link_libraries(test_hulse_taylor_orbital_decay PRIVATE relativistic_core)
add_test(NAME test_hulse_taylor_orbital_decay COMMAND test_hulse_taylor_orbital_decay)

add_executable(test_spherical_harmonics tests/test_spherical_harmonics.cpp)
target_link_libraries(test_spherical_harmonics PRIVATE relativistic_core)
add_test(NAME test_spherical_harmonics COMMAND test_spherical_harmonics)

add_executable(test_nodal_precession_leo tests/test_nodal_precession_leo.cpp)
target_link_libraries(test_nodal_precession_leo PRIVATE relativistic_core)
add_test(NAME test_nodal_precession_leo COMMAND test_nodal_precession_leo)

add_executable(test_tidal_rotational_gravity tests/test_tidal_rotational_gravity.cpp)
target_link_libraries(test_tidal_rotational_gravity PRIVATE relativistic_core)
add_test(NAME test_tidal_rotational_gravity COMMAND test_tidal_rotational_gravity)

add_executable(test_dark_matter_profiles tests/test_dark_matter_profiles.cpp)
target_link_libraries(test_dark_matter_profiles PRIVATE relativistic_core)
add_test(NAME test_dark_matter_profiles COMMAND test_dark_matter_profiles)

add_executable(test_dark_matter_field tests/test_dark_matter_field.cpp)
target_link_libraries(test_dark_matter_field PRIVATE relativistic_core)
add_test(NAME test_dark_matter_field COMMAND test_dark_matter_field)

add_executable(test_barnes_hut_octree tests/test_barnes_hut_octree.cpp)
target_link_libraries(test_barnes_hut_octree PRIVATE relativistic_core)
add_test(NAME test_barnes_hut_octree COMMAND test_barnes_hut_octree)

add_executable(test_mond_rotation_curves tests/test_mond_rotation_curves.cpp)
target_link_libraries(test_mond_rotation_curves PRIVATE relativistic_core)
add_test(NAME test_mond_rotation_curves COMMAND test_mond_rotation_curves)

add_executable(test_teves_metric tests/test_teves_metric.cpp)
target_link_libraries(test_teves_metric PRIVATE relativistic_core)
add_test(NAME test_teves_metric COMMAND test_teves_metric)

add_executable(test_f_r_chameleon tests/test_f_r_chameleon.cpp)
target_link_libraries(test_f_r_chameleon PRIVATE relativistic_core)
add_test(NAME test_f_r_chameleon COMMAND test_f_r_chameleon)

add_executable(test_galaxy_collision_nbody tests/test_galaxy_collision_nbody.cpp)
target_link_libraries(test_galaxy_collision_nbody PRIVATE relativistic_core)
add_test(NAME test_galaxy_collision_nbody COMMAND test_galaxy_collision_nbody)

add_executable(test_relativistic_hydro tests/test_relativistic_hydro.cpp)
target_link_libraries(test_relativistic_hydro PRIVATE relativistic_core)
add_test(NAME test_relativistic_hydro COMMAND test_relativistic_hydro)

add_executable(test_eos_tov tests/test_eos_tov.cpp)
target_link_libraries(test_eos_tov PRIVATE relativistic_core)
add_test(NAME test_eos_tov COMMAND test_eos_tov)

add_executable(test_novikov_thorne_disk tests/test_novikov_thorne_disk.cpp)
target_link_libraries(test_novikov_thorne_disk PRIVATE relativistic_core)
add_test(NAME test_novikov_thorne_disk COMMAND test_novikov_thorne_disk)

add_executable(test_fishbone_moncrief_torus tests/test_fishbone_moncrief_torus.cpp)
target_link_libraries(test_fishbone_moncrief_torus PRIVATE relativistic_core)
add_test(NAME test_fishbone_moncrief_torus COMMAND test_fishbone_moncrief_torus)

add_executable(test_polarized_radiative_transfer tests/test_polarized_radiative_transfer.cpp)
target_link_libraries(test_polarized_radiative_transfer PRIVATE relativistic_core)
add_test(NAME test_polarized_radiative_transfer COMMAND test_polarized_radiative_transfer)

add_executable(test_interval_arithmetic tests/test_interval_arithmetic.cpp)
target_link_libraries(test_interval_arithmetic PRIVATE relativistic_core)
add_test(NAME test_interval_arithmetic COMMAND test_interval_arithmetic)

add_executable(test_zonotope_propagation tests/test_zonotope_propagation.cpp)
target_link_libraries(test_zonotope_propagation PRIVATE relativistic_core)
add_test(NAME test_zonotope_propagation COMMAND test_zonotope_propagation)

add_executable(test_covariance_propagation tests/test_covariance_propagation.cpp)
target_link_libraries(test_covariance_propagation PRIVATE relativistic_core)
add_test(NAME test_covariance_propagation COMMAND test_covariance_propagation)

add_executable(test_polynomial_chaos tests/test_polynomial_chaos.cpp)
target_link_libraries(test_polynomial_chaos PRIVATE relativistic_core)
add_test(NAME test_polynomial_chaos COMMAND test_polynomial_chaos)

add_executable(test_uncertain_quantity tests/test_uncertain_quantity.cpp)
target_link_libraries(test_uncertain_quantity PRIVATE relativistic_core)
add_test(NAME test_uncertain_quantity COMMAND test_uncertain_quantity)

add_executable(test_uncertainty_metrology tests/test_uncertainty_metrology.cpp)
target_link_libraries(test_uncertainty_metrology PRIVATE relativistic_core)
add_test(NAME test_uncertainty_metrology COMMAND test_uncertainty_metrology)

add_executable(test_uncertainty_pce tests/test_uncertainty_pce.cpp)
target_link_libraries(test_uncertainty_pce PRIVATE relativistic_core)
add_test(NAME test_uncertainty_pce COMMAND test_uncertainty_pce)

add_executable(test_bssn_gauge_wave tests/test_bssn_gauge_wave.cpp)
target_link_libraries(test_bssn_gauge_wave PRIVATE relativistic_core)
add_test(NAME test_bssn_gauge_wave COMMAND test_bssn_gauge_wave)

add_executable(test_default_startup_scenario tests/test_default_startup_scenario.cpp)
target_link_libraries(test_default_startup_scenario PRIVATE relativistic_core)
add_test(NAME test_default_startup_scenario COMMAND test_default_startup_scenario WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(test_ui_multi_window tests/test_ui_multi_window.cpp)
target_link_libraries(test_ui_multi_window PRIVATE relativistic_core imgui_lib)
add_test(NAME test_ui_multi_window COMMAND test_ui_multi_window)

if (ENGINE_ENABLE_DISTRIBUTED)
	add_executable(test_cluster_crypto_protocol tests/test_cluster_crypto_protocol.cpp)
	target_link_libraries(test_cluster_crypto_protocol PRIVATE relativistic_distributed relativistic_core)
	add_test(NAME test_cluster_crypto_protocol COMMAND test_cluster_crypto_protocol)

	add_executable(test_cluster_serialization_codecs tests/test_cluster_serialization_codecs.cpp)
	target_link_libraries(test_cluster_serialization_codecs PRIVATE relativistic_distributed relativistic_core)
	add_test(NAME test_cluster_serialization_codecs COMMAND test_cluster_serialization_codecs)

	add_executable(test_cluster_scheduler_stealing tests/test_cluster_scheduler_stealing.cpp)
	target_link_libraries(test_cluster_scheduler_stealing PRIVATE relativistic_distributed relativistic_core)
	add_test(NAME test_cluster_scheduler_stealing COMMAND test_cluster_scheduler_stealing)

	add_executable(test_cluster_worker_execution tests/test_cluster_worker_execution.cpp)
	target_link_libraries(test_cluster_worker_execution PRIVATE relativistic_distributed relativistic_core)
	if (TARGET relativistic_cluster_tile_shaders)
		add_dependencies(test_cluster_worker_execution relativistic_cluster_tile_shaders)
		target_compile_definitions(test_cluster_worker_execution PRIVATE RELATIVISTIC_EMBEDDED_TILE_SPIRV=1)
	endif()
	if (TARGET relativistic_cluster_tile_fp32_shaders)
		add_dependencies(test_cluster_worker_execution relativistic_cluster_tile_fp32_shaders)
		target_compile_definitions(test_cluster_worker_execution PRIVATE RELATIVISTIC_EMBEDDED_TILE_FP32_SPIRV=1)
	endif()
	if (TARGET relativistic_cluster_tile_ds_shaders)
		add_dependencies(test_cluster_worker_execution relativistic_cluster_tile_ds_shaders)
		target_compile_definitions(test_cluster_worker_execution PRIVATE RELATIVISTIC_EMBEDDED_TILE_DS_SPIRV=1)
	endif()
	if (TARGET relativistic_nbody_shaders)
		add_dependencies(test_cluster_worker_execution relativistic_nbody_shaders)
		target_compile_definitions(test_cluster_worker_execution PRIVATE RELATIVISTIC_EMBEDDED_NBODY_SPIRV=1)
	endif()
	add_test(NAME test_cluster_worker_execution COMMAND test_cluster_worker_execution)

	add_executable(test_distributed_geodesic_pipeline tests/test_distributed_geodesic_pipeline.cpp)
	target_link_libraries(test_distributed_geodesic_pipeline PRIVATE relativistic_distributed relativistic_core)
	if (TARGET relativistic_cluster_tile_shaders)
		add_dependencies(test_distributed_geodesic_pipeline relativistic_cluster_tile_shaders)
		target_compile_definitions(test_distributed_geodesic_pipeline PRIVATE RELATIVISTIC_EMBEDDED_TILE_SPIRV=1)
	endif()
	if (TARGET relativistic_cluster_tile_fp32_shaders)
		add_dependencies(test_distributed_geodesic_pipeline relativistic_cluster_tile_fp32_shaders)
		target_compile_definitions(test_distributed_geodesic_pipeline PRIVATE RELATIVISTIC_EMBEDDED_TILE_FP32_SPIRV=1)
	endif()
	if (TARGET relativistic_cluster_tile_ds_shaders)
		add_dependencies(test_distributed_geodesic_pipeline relativistic_cluster_tile_ds_shaders)
		target_compile_definitions(test_distributed_geodesic_pipeline PRIVATE RELATIVISTIC_EMBEDDED_TILE_DS_SPIRV=1)
	endif()
	if (TARGET relativistic_nbody_shaders)
		add_dependencies(test_distributed_geodesic_pipeline relativistic_nbody_shaders)
		target_compile_definitions(test_distributed_geodesic_pipeline PRIVATE RELATIVISTIC_EMBEDDED_NBODY_SPIRV=1)
	endif()
	add_test(NAME test_distributed_geodesic_pipeline COMMAND test_distributed_geodesic_pipeline)

	add_executable(benchmark_cluster_throughput tests/benchmark_cluster_throughput.cpp)
	target_link_libraries(benchmark_cluster_throughput PRIVATE relativistic_distributed relativistic_core)
	if (TARGET relativistic_cluster_tile_shaders)
		add_dependencies(benchmark_cluster_throughput relativistic_cluster_tile_shaders)
		target_compile_definitions(benchmark_cluster_throughput PRIVATE RELATIVISTIC_EMBEDDED_TILE_SPIRV=1)
	endif()
	if (TARGET relativistic_cluster_tile_fp32_shaders)
		add_dependencies(benchmark_cluster_throughput relativistic_cluster_tile_fp32_shaders)
		target_compile_definitions(benchmark_cluster_throughput PRIVATE RELATIVISTIC_EMBEDDED_TILE_FP32_SPIRV=1)
	endif()
	if (TARGET relativistic_cluster_tile_ds_shaders)
		add_dependencies(benchmark_cluster_throughput relativistic_cluster_tile_ds_shaders)
		target_compile_definitions(benchmark_cluster_throughput PRIVATE RELATIVISTIC_EMBEDDED_TILE_DS_SPIRV=1)
	endif()
	if (TARGET relativistic_nbody_shaders)
		add_dependencies(benchmark_cluster_throughput relativistic_nbody_shaders)
		target_compile_definitions(benchmark_cluster_throughput PRIVATE RELATIVISTIC_EMBEDDED_NBODY_SPIRV=1)
	endif()
	add_test(NAME benchmark_cluster_throughput_quick COMMAND benchmark_cluster_throughput --profile quick)

	add_custom_target(run_cluster_throughput_benchmark
		COMMAND ${CMAKE_COMMAND} -E env RELATIVISTIC_TEST_REPORT_DIR=${RELATIVISTIC_TEST_RESULTS_DIR} $<TARGET_FILE:benchmark_cluster_throughput> --profile full
		WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
		DEPENDS benchmark_cluster_throughput
		USES_TERMINAL
	)
endif()

get_directory_property(RELATIVISTIC_REGISTERED_TESTS TESTS)
set_tests_properties(${RELATIVISTIC_REGISTERED_TESTS} PROPERTIES ENVIRONMENT "RELATIVISTIC_TEST_REPORT_DIR=${RELATIVISTIC_TEST_RESULTS_DIR}")

set(ENGINE_CLI_SOURCES apps/engine_cli/main.cpp)
set(ENGINE_HAS_RESOURCES OFF)

if (WIN32)
	set(ENGINE_ICON_FILE "")
	if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.ico")
		set(ENGINE_ICON_FILE "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.ico")
	elseif (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/include/relativistic/resources/icon.ico")
		set(ENGINE_ICON_FILE "${CMAKE_CURRENT_SOURCE_DIR}/include/relativistic/resources/icon.ico")
		file(MAKE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/resources")
		file(COPY "${ENGINE_ICON_FILE}" DESTINATION "${CMAKE_CURRENT_SOURCE_DIR}/resources")
	elseif (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.ico")
		set(ENGINE_ICON_FILE "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.ico")
		file(MAKE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/resources")
		file(COPY "${ENGINE_ICON_FILE}" DESTINATION "${CMAKE_CURRENT_SOURCE_DIR}/resources")
	endif()

	if (ENGINE_ICON_FILE AND EXISTS "${ENGINE_ICON_FILE}")
		set(ENGINE_ICON_RESOURCE_PATH "${ENGINE_ICON_FILE}")
		configure_file(resources/app.manifest ${CMAKE_CURRENT_BINARY_DIR}/app.manifest @ONLY)
		configure_file(resources/app.rc.in ${CMAKE_CURRENT_BINARY_DIR}/app.rc @ONLY)
		list(APPEND ENGINE_CLI_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/app.rc)
		set_source_files_properties(
			${CMAKE_CURRENT_BINARY_DIR}/app.rc
			PROPERTIES OBJECT_DEPENDS "${ENGINE_ICON_FILE};${CMAKE_CURRENT_BINARY_DIR}/app.manifest"
		)
		set(ENGINE_HAS_RESOURCES ON)

		if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/cluster_worker.ico")
			set(CLUSTER_WORKER_ICON_FILE "${CMAKE_CURRENT_SOURCE_DIR}/resources/cluster_worker.ico")
		else()
			set(CLUSTER_WORKER_ICON_FILE "${ENGINE_ICON_FILE}")
		endif()
		if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/headless_exporter.ico")
			set(HEADLESS_EXPORTER_ICON_FILE "${CMAKE_CURRENT_SOURCE_DIR}/resources/headless_exporter.ico")
		else()
			set(HEADLESS_EXPORTER_ICON_FILE "${ENGINE_ICON_FILE}")
		endif()
		if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/startup_preview.ico")
			set(STARTUP_PREVIEW_ICON_FILE "${CMAKE_CURRENT_SOURCE_DIR}/resources/startup_preview.ico")
		else()
			set(STARTUP_PREVIEW_ICON_FILE "${ENGINE_ICON_FILE}")
		endif()
		set(CLUSTER_WORKER_ICON_RESOURCE_PATH "${CLUSTER_WORKER_ICON_FILE}")
		set(HEADLESS_EXPORTER_ICON_RESOURCE_PATH "${HEADLESS_EXPORTER_ICON_FILE}")
		set(STARTUP_PREVIEW_ICON_RESOURCE_PATH "${STARTUP_PREVIEW_ICON_FILE}")
	else()
		message(WARNING "resources/icon.ico was not found; the executable is built without embedded icon, manifest and version resources.")
	endif()
endif()

add_executable(RelativisticEngine ${ENGINE_CLI_SOURCES})
add_custom_target(engine_cli DEPENDS RelativisticEngine)
target_link_libraries(RelativisticEngine PRIVATE relativistic_core imgui_lib)
if (ENGINE_ENABLE_DISTRIBUTED)
	target_link_libraries(RelativisticEngine PRIVATE relativistic_distributed)
endif()
target_compile_definitions(RelativisticEngine PRIVATE "RELATIVISTIC_VERSION_STRING=\"${ENGINE_VERSION_STRING}\"")
set_target_properties(RelativisticEngine PROPERTIES OUTPUT_NAME "RelativisticEngine")

if (APPLE)
	set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
	set(CMAKE_INSTALL_RPATH
		"@executable_path"
		"@executable_path/../Frameworks"
		"@executable_path/../lib"
		"@loader_path"
		"/opt/homebrew/lib"
		"/opt/homebrew/opt/llvm/lib/c++"
		"/opt/homebrew/opt/molten-vk/lib"
		"/usr/local/lib"
		"/usr/local/opt/llvm/lib/c++"
		"/usr/local/opt/molten-vk/lib"
	)
	set_target_properties(RelativisticEngine PROPERTIES
		BUILD_WITH_INSTALL_RPATH TRUE
		INSTALL_RPATH "${CMAKE_INSTALL_RPATH}"
	)
elseif (UNIX AND NOT WIN32)
	set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
	set(CMAKE_INSTALL_RPATH "$ORIGIN" "$ORIGIN/../lib")
	set_target_properties(RelativisticEngine PROPERTIES
		BUILD_WITH_INSTALL_RPATH TRUE
		INSTALL_RPATH "${CMAKE_INSTALL_RPATH}"
	)
endif()

if (WIN32)
	target_compile_definitions(RelativisticEngine PRIVATE UNICODE _UNICODE)
	target_link_libraries(RelativisticEngine PRIVATE dwmapi msimg32 comctl32 shell32 gdi32 user32 ws2_32 winmm)
	if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
		target_compile_options(RelativisticEngine PRIVATE -Wa,-mbig-obj)
	elseif (MSVC)
		target_compile_options(RelativisticEngine PRIVATE /bigobj)
		set_target_properties(RelativisticEngine PROPERTIES WIN32_EXECUTABLE ON)
		target_link_options(RelativisticEngine PRIVATE /ENTRY:mainCRTStartup)
		if (ENGINE_HAS_RESOURCES)
			target_link_options(RelativisticEngine PRIVATE /MANIFEST:NO)
		endif()
	endif()
elseif (APPLE)
	target_link_libraries(RelativisticEngine PRIVATE "-framework Cocoa" "-framework IOKit" "-framework CoreVideo" "-framework QuartzCore" "-framework Metal" "-framework Foundation")
elseif (UNIX AND NOT WIN32)
	target_link_libraries(RelativisticEngine PRIVATE pthread dl)
endif()

if (WIN32 AND MINGW AND ENGINE_PORTABLE_EXE)
	target_link_options(RelativisticEngine PRIVATE -static -static-libgcc -static-libstdc++)
endif()

if (MSVC)
	target_compile_options(RelativisticEngine PRIVATE /Zi)
	target_link_options(RelativisticEngine PRIVATE /DEBUG /OPT:REF /OPT:ICF)
elseif (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
	target_compile_options(RelativisticEngine PRIVATE -g1 -fno-omit-frame-pointer)
	if (NOT WIN32 AND NOT APPLE)
		target_link_options(RelativisticEngine PRIVATE -rdynamic)
	endif()
endif()

set(HEADLESS_EXPORTER_SOURCES apps/headless_exporter/main.cpp)
if (WIN32 AND ENGINE_HAS_RESOURCES)
	configure_file(resources/headless_exporter.manifest ${CMAKE_CURRENT_BINARY_DIR}/headless_exporter.manifest @ONLY)
	configure_file(resources/headless_exporter.rc.in ${CMAKE_CURRENT_BINARY_DIR}/headless_exporter.rc @ONLY)
	list(APPEND HEADLESS_EXPORTER_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/headless_exporter.rc)
	set_source_files_properties(
		${CMAKE_CURRENT_BINARY_DIR}/headless_exporter.rc
		PROPERTIES OBJECT_DEPENDS "${HEADLESS_EXPORTER_ICON_FILE};${CMAKE_CURRENT_BINARY_DIR}/headless_exporter.manifest"
	)
endif()
add_executable(HeadlessExporter ${HEADLESS_EXPORTER_SOURCES})
add_custom_target(headless_exporter DEPENDS HeadlessExporter)
set_target_properties(HeadlessExporter PROPERTIES OUTPUT_NAME "HeadlessExporter")
target_link_libraries(HeadlessExporter PRIVATE relativistic_core)
target_compile_definitions(HeadlessExporter PRIVATE "RELATIVISTIC_VERSION_STRING=\"${ENGINE_VERSION_STRING}\"")
if (ENGINE_ENABLE_DISTRIBUTED)
	target_link_libraries(HeadlessExporter PRIVATE relativistic_distributed)
endif()
if (MSVC)
	target_compile_options(HeadlessExporter PRIVATE /bigobj)
	if (ENGINE_HAS_RESOURCES)
		target_link_options(HeadlessExporter PRIVATE /MANIFEST:NO)
	endif()
elseif (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
	target_compile_options(HeadlessExporter PRIVATE -g1 -fno-omit-frame-pointer)
endif()
if (WIN32)
	target_link_libraries(HeadlessExporter PRIVATE advapi32 shell32 user32 ws2_32 winmm)
	if (MINGW AND ENGINE_PORTABLE_EXE)
		target_link_options(HeadlessExporter PRIVATE -static -static-libgcc -static-libstdc++)
	endif()
endif()
if (APPLE)
	target_link_libraries(HeadlessExporter PRIVATE "-framework Cocoa" "-framework IOKit" "-framework CoreVideo" "-framework QuartzCore" "-framework Metal" "-framework Foundation")
	set_target_properties(HeadlessExporter PROPERTIES
		BUILD_WITH_INSTALL_RPATH TRUE
		INSTALL_RPATH "${CMAKE_INSTALL_RPATH}"
	)
elseif (UNIX AND NOT WIN32)
	target_link_libraries(HeadlessExporter PRIVATE pthread dl)
	target_link_options(HeadlessExporter PRIVATE -rdynamic)
	set_target_properties(HeadlessExporter PROPERTIES
		BUILD_WITH_INSTALL_RPATH TRUE
		INSTALL_RPATH "${CMAKE_INSTALL_RPATH}"
	)
endif()

set(STARTUP_PREVIEW_SOURCES apps/startup_preview/main.cpp)
if (WIN32 AND ENGINE_HAS_RESOURCES)
	configure_file(resources/startup_preview.manifest ${CMAKE_CURRENT_BINARY_DIR}/startup_preview.manifest @ONLY)
	configure_file(resources/startup_preview.rc.in ${CMAKE_CURRENT_BINARY_DIR}/startup_preview.rc @ONLY)
	list(APPEND STARTUP_PREVIEW_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/startup_preview.rc)
	set_source_files_properties(
		${CMAKE_CURRENT_BINARY_DIR}/startup_preview.rc
		PROPERTIES OBJECT_DEPENDS "${STARTUP_PREVIEW_ICON_FILE};${CMAKE_CURRENT_BINARY_DIR}/startup_preview.manifest"
	)
endif()

add_executable(startup_preview ${STARTUP_PREVIEW_SOURCES})
target_link_libraries(startup_preview PRIVATE relativistic_core imgui_lib)
target_compile_definitions(startup_preview PRIVATE "RELATIVISTIC_VERSION_STRING=\"${ENGINE_VERSION_STRING}\"")
if (WIN32)
	target_compile_definitions(startup_preview PRIVATE UNICODE _UNICODE)
	target_link_libraries(startup_preview PRIVATE dwmapi msimg32 comctl32 shell32 gdi32 user32 ws2_32 winmm)
	if (MSVC)
		target_compile_options(startup_preview PRIVATE /bigobj)
		if (ENGINE_HAS_RESOURCES)
			target_link_options(startup_preview PRIVATE /MANIFEST:NO)
		endif()
	elseif (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
		target_compile_options(startup_preview PRIVATE -g1 -fno-omit-frame-pointer)
	endif()
	if (MINGW AND ENGINE_PORTABLE_EXE)
		target_link_options(startup_preview PRIVATE -static -static-libgcc -static-libstdc++)
	endif()
elseif (APPLE)
	target_link_libraries(startup_preview PRIVATE "-framework Cocoa" "-framework IOKit" "-framework CoreVideo" "-framework QuartzCore" "-framework Foundation")
	set_target_properties(startup_preview PROPERTIES
		BUILD_WITH_INSTALL_RPATH TRUE
		INSTALL_RPATH "${CMAKE_INSTALL_RPATH}"
	)
elseif (UNIX AND NOT WIN32)
	target_link_libraries(startup_preview PRIVATE pthread dl)
	set_target_properties(startup_preview PROPERTIES
		BUILD_WITH_INSTALL_RPATH TRUE
		INSTALL_RPATH "${CMAKE_INSTALL_RPATH}"
	)
endif()

if (ENGINE_ENABLE_DISTRIBUTED)
	set(CLUSTER_WORKER_SOURCES apps/cluster_worker/main.cpp)
	if (WIN32 AND ENGINE_HAS_RESOURCES)
		configure_file(resources/cluster_worker.manifest ${CMAKE_CURRENT_BINARY_DIR}/cluster_worker.manifest @ONLY)
		configure_file(resources/cluster_worker.rc.in ${CMAKE_CURRENT_BINARY_DIR}/cluster_worker.rc @ONLY)
		list(APPEND CLUSTER_WORKER_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/cluster_worker.rc)
		set_source_files_properties(
			${CMAKE_CURRENT_BINARY_DIR}/cluster_worker.rc
			PROPERTIES OBJECT_DEPENDS "${CLUSTER_WORKER_ICON_FILE};${CMAKE_CURRENT_BINARY_DIR}/cluster_worker.manifest"
		)
	endif()
	add_executable(ClusterWorker ${CLUSTER_WORKER_SOURCES})
	add_custom_target(cluster_worker DEPENDS ClusterWorker)
	set_target_properties(ClusterWorker PROPERTIES OUTPUT_NAME "ClusterWorker")
	target_link_libraries(ClusterWorker PRIVATE relativistic_distributed relativistic_core imgui_lib)
	target_compile_definitions(ClusterWorker PRIVATE "RELATIVISTIC_VERSION_STRING=\"${ENGINE_VERSION_STRING}\"")
	if (TARGET relativistic_cluster_tile_shaders)
		add_dependencies(ClusterWorker relativistic_cluster_tile_shaders)
		target_compile_definitions(ClusterWorker PRIVATE RELATIVISTIC_EMBEDDED_TILE_SPIRV=1)
	endif()
	if (TARGET relativistic_cluster_tile_fp32_shaders)
		add_dependencies(ClusterWorker relativistic_cluster_tile_fp32_shaders)
		target_compile_definitions(ClusterWorker PRIVATE RELATIVISTIC_EMBEDDED_TILE_FP32_SPIRV=1)
	endif()
	if (TARGET relativistic_cluster_tile_ds_shaders)
		add_dependencies(ClusterWorker relativistic_cluster_tile_ds_shaders)
		target_compile_definitions(ClusterWorker PRIVATE RELATIVISTIC_EMBEDDED_TILE_DS_SPIRV=1)
	endif()
	if (TARGET relativistic_nbody_shaders)
		add_dependencies(ClusterWorker relativistic_nbody_shaders)
		target_compile_definitions(ClusterWorker PRIVATE RELATIVISTIC_EMBEDDED_NBODY_SPIRV=1)
	endif()
	if (WIN32 AND MINGW AND ENGINE_PORTABLE_EXE)
		target_link_options(ClusterWorker PRIVATE -static -static-libgcc -static-libstdc++)
	endif()
	if (APPLE)
		target_link_libraries(ClusterWorker PRIVATE "-framework Cocoa" "-framework IOKit" "-framework CoreVideo" "-framework QuartzCore" "-framework Metal" "-framework Foundation")
		set_target_properties(ClusterWorker PROPERTIES
			BUILD_WITH_INSTALL_RPATH TRUE
			INSTALL_RPATH "${CMAKE_INSTALL_RPATH}"
		)
	elseif (UNIX AND NOT WIN32)
		target_link_libraries(ClusterWorker PRIVATE pthread dl)
		set_target_properties(ClusterWorker PROPERTIES
			BUILD_WITH_INSTALL_RPATH TRUE
			INSTALL_RPATH "${CMAKE_INSTALL_RPATH}"
		)
	endif()
	if (WIN32)
		target_link_libraries(ClusterWorker PRIVATE advapi32 shell32 user32 gdi32 dwmapi)
		if (MSVC AND ENGINE_HAS_RESOURCES)
			target_link_options(ClusterWorker PRIVATE /MANIFEST:NO)
		endif()
	endif()
	if (MSVC)
		target_compile_options(ClusterWorker PRIVATE /bigobj)
	elseif (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
		target_compile_options(ClusterWorker PRIVATE -g1 -fno-omit-frame-pointer)
		if (NOT WIN32 AND NOT APPLE)
			target_link_options(ClusterWorker PRIVATE -rdynamic)
		endif()
	endif()
endif()

if (TARGET relativistic_compute_shaders)
	add_dependencies(RelativisticEngine relativistic_compute_shaders)
	add_dependencies(HeadlessExporter relativistic_compute_shaders)
endif()

if (TARGET relativistic_cluster_tile_shaders)
	add_dependencies(RelativisticEngine relativistic_cluster_tile_shaders)
	add_dependencies(HeadlessExporter relativistic_cluster_tile_shaders)
endif()

if (TARGET relativistic_cluster_tile_fp32_shaders)
	add_dependencies(RelativisticEngine relativistic_cluster_tile_fp32_shaders)
	add_dependencies(HeadlessExporter relativistic_cluster_tile_fp32_shaders)
endif()

if (TARGET relativistic_cluster_tile_ds_shaders)
	add_dependencies(RelativisticEngine relativistic_cluster_tile_ds_shaders)
	add_dependencies(HeadlessExporter relativistic_cluster_tile_ds_shaders)
endif()

if (TARGET relativistic_nbody_shaders)
	add_dependencies(RelativisticEngine relativistic_nbody_shaders)
	add_dependencies(HeadlessExporter relativistic_nbody_shaders)
endif()

include(GNUInstallDirs)

if (TARGET ClusterWorker)
	install(TARGETS ClusterWorker
		RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
		COMPONENT Application
		OPTIONAL
	)
endif()

install(TARGETS RelativisticEngine
	RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
	COMPONENT Application
)

install(TARGETS HeadlessExporter
	RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
	COMPONENT Application
	OPTIONAL
)

install(DIRECTORY include/relativistic
	DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
	COMPONENT Development
	FILES_MATCHING PATTERN "*.hpp"
)

install(
	FILES "${CMAKE_CURRENT_BINARY_DIR}/include/relativistic/startup/application_info.hpp"
	DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/relativistic/startup"
	COMPONENT Development
)

install(DIRECTORY shaders
	DESTINATION ${CMAKE_INSTALL_DATADIR}/relativistic-engine/shaders
	COMPONENT RuntimeData
	FILES_MATCHING PATTERN "*.comp" PATTERN "*.glsl" PATTERN "*.spv"
)

install(DIRECTORY scenarios
	DESTINATION ${CMAKE_INSTALL_DATADIR}/relativistic-engine/scenarios
	COMPONENT Scenarios
	FILES_MATCHING PATTERN "*.yaml"
)

if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets")
	install(DIRECTORY assets
		DESTINATION ${CMAKE_INSTALL_DATADIR}/relativistic-engine
		COMPONENT RuntimeData
		PATTERN "media" EXCLUDE
		PATTERN "media/*" EXCLUDE
	)
endif()

if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/textures")
	install(DIRECTORY textures
		DESTINATION ${CMAKE_INSTALL_DATADIR}/relativistic-engine/textures
		COMPONENT RuntimeData
		FILES_MATCHING PATTERN "*.png" PATTERN "*.txt"
	)
endif()

if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources")
	if (APPLE)
		install(DIRECTORY resources
			DESTINATION ${CMAKE_INSTALL_DATADIR}/relativistic-engine
			COMPONENT RuntimeData
			FILES_MATCHING PATTERN "*.icns" PATTERN "*.png"
		)
	elseif (UNIX)
		install(DIRECTORY resources
			DESTINATION ${CMAKE_INSTALL_DATADIR}/relativistic-engine
			COMPONENT RuntimeData
			FILES_MATCHING PATTERN "*.png"
		)
		install(DIRECTORY resources/
			DESTINATION ${CMAKE_INSTALL_DATADIR}/pixmaps
			COMPONENT RuntimeData
			FILES_MATCHING PATTERN "*.png"
		)
	endif()
endif()

include(InstallRequiredSystemLibraries)

set(CPACK_PACKAGE_NAME "relativistic-engine")
set(CPACK_PACKAGE_VENDOR "Wartets")
set(CPACK_PACKAGE_CONTACT "Wartets <https://github.com/Wartets/Relativity-Simulator>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "High-Precision Relativistic Mechanics and Radiative Transfer Engine")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VERSION_MAJOR "${PROJECT_VERSION_MAJOR}")
set(CPACK_PACKAGE_VERSION_MINOR "${PROJECT_VERSION_MINOR}")
set(CPACK_PACKAGE_VERSION_PATCH "${PROJECT_VERSION_PATCH}")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_SOURCE_DIR}/README.md")
set(CPACK_STRIP_FILES TRUE)

if (WIN32)
	set(CPACK_GENERATOR "ZIP;NSIS")
	set(CPACK_NSIS_DISPLAY_NAME "Relativistic Engine")
	set(CPACK_NSIS_PACKAGE_NAME "RelativisticEngine")
	set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
	set(CPACK_NSIS_MODIFY_PATH ON)
elseif (APPLE)
	set(CPACK_GENERATOR "DragNDrop;TGZ;ZIP")
	set(CPACK_DMG_VOLUME_NAME "Relativistic Engine")
else()
	set(CPACK_GENERATOR "TGZ;DEB;RPM")
	set(CPACK_DEBIAN_PACKAGE_SECTION "science")
	set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
	set(CPACK_RPM_PACKAGE_GROUP "Applications/Engineering")
	set(CPACK_RPM_PACKAGE_LICENSE "MIT")
endif()

include(CPack)
