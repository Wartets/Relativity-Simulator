#pragma once

#include "relativistic/startup/startup_progress.hpp"
#include <string_view>

namespace Relativistic::Startup::StartupSequence {

struct StageStep {
	StartupRange range;
	float local_fraction;
	std::string_view detail;
};

inline constexpr StageStep kRuntimeSteps[] = {
	{StartupStage::Runtime, 0.0f, "Initializing process environment, DPI awareness, and working directory"},
	{StartupStage::Runtime, 0.3f, "Configuring diagnostics registry, crash guards, and high-resolution clock"},
	{StartupStage::Runtime, 0.65f, "Detecting hardware concurrency and CPU capabilities"},
	{StartupStage::Runtime, 0.9f, "Verifying shader, texture, and scenario asset search paths"}
};

inline constexpr StageStep kSettingsSteps[] = {
	{StartupStage::Settings, 0.0f, "Reading user preferences from config/preferences"},
	{StartupStage::Settings, 0.4f, "Validated user settings schema"},
	{StartupStage::Settings, 0.7f, "Applying startup preferences"},
	{StartupStage::Settings, 0.9f, "Marking active session lock and synchronizing diagnostic environment"}
};

inline constexpr StageStep kSimulationSteps[] = {
	{StartupStage::Simulation, 0.0f, "Allocating lock-free SPSC command queues and deterministic scheduler"},
	{StartupStage::Simulation, 0.25f, "Initialized physical constants engine and Post-Newtonian N-body host"},
	{StartupStage::Simulation, 0.45f, "Restoring hardware performance profiler history from disk"},
	{StartupStage::Simulation, 0.85f, "Launching deterministic simulation thread and terminal REPL processor"},
	{StartupStage::Simulation, 1.0f, "Constructing user interface modules and GPU compute bridge"}
};

inline constexpr StageStep kWindowSystemSteps[] = {
	{StartupStage::WindowSystem, 0.0f, "Initializing GLFW..."},
	{StartupStage::WindowSystem, 0.4f, "GLFW display backend ready"},
	{StartupStage::WindowSystem, 0.7f, "Creating the main window (hidden until startup completes)..."}
};

inline constexpr StageStep kGraphicsContextSteps[] = {
	{StartupStage::GraphicsContext, 0.0f, "OpenGL 3.3 core context ready"},
	{StartupStage::GraphicsContext, 0.3f, "Creating the Dear ImGui and ImPlot contexts..."},
	{StartupStage::GraphicsContext, 0.7f, "Initializing the GLFW and OpenGL 3.3 platform backends..."},
	{StartupStage::GraphicsContext, 1.0f, "Graphics context ready"}
};

inline constexpr StageStep kInterfaceSteps[] = {
	{StartupStage::Interface, 0.05f, "Initializing cluster compute bridge and N-body evaluator..."},
	{StartupStage::Interface, 0.15f, "Creating the capture studio and video encoder..."},
	{StartupStage::Interface, 0.30f, "Creating the scenario manager and preset library..."},
	{StartupStage::Interface, 0.45f, "Restoring window layout and panel visibility..."},
	{StartupStage::Interface, 0.60f, "Applying unit system and coordinate preferences..."},
	{StartupStage::Interface, 0.70f, "Configuring the physical constants engine..."},
	{StartupStage::Interface, 0.80f, "Applying camera, keybind and HUD configuration..."},
	{StartupStage::Interface, 0.90f, "Configuring electromagnetic, collision, thermodynamic and fragmentation models..."}
};

inline constexpr StageStep kContentSteps[] = {
	{StartupStage::Content, 0.0f, "Resolving the startup scenario or saved session..."},
	{StartupStage::Content, 0.3f, "Queueing session state restoration..."},
	{StartupStage::Content, 0.6f, "Applying the startup scenario and restoring the session state..."},
	{StartupStage::Content, 0.85f, "Verifying N-body accelerations and camera basis..."},
	{StartupStage::Content, 1.0f, "Simulation state synchronized"}
};

inline constexpr StageStep kFinalizeSteps[] = {
	{StartupStage::Finalize, 0.0f, "Verifying simulation state, active metric, and N-body synchronization"},
	{StartupStage::Finalize, 0.4f, "Preparing diagnostic system console and command journal"},
	{StartupStage::Finalize, 0.8f, "Synchronizing swapchain and revealing main simulation workspace"}
};

}
