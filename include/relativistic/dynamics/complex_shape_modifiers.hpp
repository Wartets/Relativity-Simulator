#pragma once

#include "relativistic/render/gpu_types.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <unordered_map>

namespace Relativistic::Dynamics {

enum class ExtendedComplexFormula : uint32_t {
	AsteroidIrregular = 0,
	CrateredPlanetesimal = 1,
	ContactBinary = 2,
	ToroidalRing = 3,
	Supershape3D = 4,
	HarmonicMultipole = 5,
	CrystallineFacet = 6,
	TwistedMonolith = 7,
	DumbbellBilobed = 8,
	PorousSponge = 9,
	OctahedralGem = 10,
	HelicalSpiral = 11,
	RingedDiscoid = 12,
	TriLobeTriplet = 13,
	HollowGeode = 14,
	SteppedMesa = 15,
	SpikyCorona = 16,
	DendriticCoral = 17,
	GyroidMinimal = 18,
	SchwarzPLattice = 19,
	RibbedShell = 20,
	FlutedColumn = 21,
	FracturedCluster = 22,
	OrganicBlob = 23
};

inline constexpr uint32_t kExtendedComplexFormulaCount = 24;

inline constexpr std::array<const char*, kExtendedComplexFormulaCount> kExtendedComplexFormulaNames{
	"Irregular Asteroid (FBM + Craters)",
	"Cratered Planetesimal",
	"Contact Binary (Dual Lobe)",
	"Toroidal Ring / Donut",
	"3D Supershape (Gielis)",
	"Harmonic Multipole (Ylm)",
	"Crystalline Faceted (Voronoi)",
	"Twisted Monolith (Box)",
	"Dumbbell Bilobed",
	"Porous Sponge (Cavernous)",
	"Octahedral Gem",
	"Helical Spiral Shell",
	"Ringed Discoid",
	"Tri-Lobe Triplet",
	"Hollow Geode Cavity",
	"Stepped Mesa Plateau",
	"Spiky Corona Star",
	"Dendritic Coral",
	"Gyroid Minimal Surface",
	"Schwarz-P Minimal Lattice",
	"Ribbed Ammonite Shell",
	"Fluted Column",
	"Fractured Shard Cluster",
	"Organic Metablobs"
};

namespace ComplexDeformFlags {
	inline constexpr uint32_t TWIST = 1U << 0;
	inline constexpr uint32_t BEND = 1U << 1;
	inline constexpr uint32_t TAPER = 1U << 2;
	inline constexpr uint32_t SHEAR = 1U << 3;
	inline constexpr uint32_t RIPPLE = 1U << 4;
	inline constexpr uint32_t TERRACE = 1U << 5;
	inline constexpr uint32_t ASYMMETRY = 1U << 6;
	inline constexpr uint32_t HOLLOW = 1U << 7;
	inline constexpr uint32_t FRACTURE = 1U << 8;
	inline constexpr uint32_t DOMAIN_WARP = 1U << 9;
	inline constexpr uint32_t SYMMETRY_FOLD = 1U << 10;
}

struct ComplexShapeModifiers {
	bool use_extended_formula{false};
	ExtendedComplexFormula extended_formula{ExtendedComplexFormula::AsteroidIrregular};
	uint32_t deform_flags{0};
	float twist{0.0f};
	float bend{0.0f};
	float taper{0.0f};
	float shear_xy{0.0f};
	float shear_xz{0.0f};
	float ripple_amp{0.0f};
	float ripple_freq{6.0f};
	float terrace_steps{0.0f};
	float hollow_thickness{0.0f};
	float fracture_scale{3.0f};
	float fracture_depth{0.0f};
	float warp_amp{0.0f};
	float warp_freq{2.0f};
	float quaternary_param{0.5f};
	float asym_x{0.0f};
	float asym_y{0.0f};
	float asym_z{0.0f};
	float lobe_blend{0.25f};

	void sanitize() noexcept {
		if (static_cast<uint32_t>(extended_formula) >= kExtendedComplexFormulaCount) {
			extended_formula = ExtendedComplexFormula::AsteroidIrregular;
		}
		twist = std::clamp(twist, -12.0f, 12.0f);
		bend = std::clamp(bend, -4.0f, 4.0f);
		taper = std::clamp(taper, -0.95f, 2.0f);
		shear_xy = std::clamp(shear_xy, -2.0f, 2.0f);
		shear_xz = std::clamp(shear_xz, -2.0f, 2.0f);
		ripple_amp = std::clamp(ripple_amp, 0.0f, 0.5f);
		ripple_freq = std::clamp(ripple_freq, 0.5f, 40.0f);
		terrace_steps = std::clamp(terrace_steps, 0.0f, 32.0f);
		hollow_thickness = std::clamp(hollow_thickness, 0.0f, 0.9f);
		fracture_scale = std::clamp(fracture_scale, 0.5f, 24.0f);
		fracture_depth = std::clamp(fracture_depth, 0.0f, 0.6f);
		warp_amp = std::clamp(warp_amp, 0.0f, 1.5f);
		warp_freq = std::clamp(warp_freq, 0.25f, 16.0f);
		quaternary_param = std::clamp(quaternary_param, 0.01f, 8.0f);
		asym_x = std::clamp(asym_x, -0.75f, 0.75f);
		asym_y = std::clamp(asym_y, -0.75f, 0.75f);
		asym_z = std::clamp(asym_z, -0.75f, 0.75f);
		lobe_blend = std::clamp(lobe_blend, 0.01f, 0.8f);
	}

	[[nodiscard]] float bounding_expansion() const noexcept {
		float mult = 1.0f;
		if ((deform_flags & ComplexDeformFlags::RIPPLE) != 0U) mult += std::abs(ripple_amp);
		if ((deform_flags & ComplexDeformFlags::TAPER) != 0U && taper < 0.0f) mult += std::abs(taper) * 0.5f;
		if ((deform_flags & ComplexDeformFlags::BEND) != 0U) mult += std::abs(bend) * 0.25f;
		if ((deform_flags & ComplexDeformFlags::SHEAR) != 0U) mult += (std::abs(shear_xy) + std::abs(shear_xz)) * 0.4f;
		if ((deform_flags & ComplexDeformFlags::ASYMMETRY) != 0U) mult += std::max({std::abs(asym_x), std::abs(asym_y), std::abs(asym_z)});
		if ((deform_flags & ComplexDeformFlags::DOMAIN_WARP) != 0U) mult += warp_amp * 0.5f;
		return std::clamp(mult, 1.0f, 3.5f);
	}
};

class ComplexShapeModifiersRegistry {
private:
	mutable std::mutex mutex_{};
	std::unordered_map<uint32_t, ComplexShapeModifiers> entries_{};

public:
	[[nodiscard]] ComplexShapeModifiers get(uint32_t body_id) const {
		std::lock_guard<std::mutex> lock(mutex_);
		const auto it = entries_.find(body_id);
		return (it != entries_.end()) ? it->second : ComplexShapeModifiers{};
	}

	void set(uint32_t body_id, ComplexShapeModifiers mods) {
		mods.sanitize();
		std::lock_guard<std::mutex> lock(mutex_);
		entries_[body_id] = mods;
	}

	void erase(uint32_t body_id) {
		std::lock_guard<std::mutex> lock(mutex_);
		entries_.erase(body_id);
	}

	void clear() {
		std::lock_guard<std::mutex> lock(mutex_);
		entries_.clear();
	}

	void apply_to(uint32_t body_id, Render::GpuComplexShape& shape) const {
		const ComplexShapeModifiers mods = get(body_id);
		shape.extended_formula = mods.use_extended_formula
			? static_cast<uint32_t>(mods.extended_formula)
			: shape.formula;
		shape.deform_flags = mods.deform_flags;
		shape.deform_twist = mods.twist;
		shape.deform_bend = mods.bend;
		shape.deform_taper = mods.taper;
		shape.deform_shear_xy = mods.shear_xy;
		shape.deform_shear_xz = mods.shear_xz;
		shape.deform_ripple_amp = mods.ripple_amp;
		shape.deform_ripple_freq = mods.ripple_freq;
		shape.deform_terrace_steps = mods.terrace_steps;
		shape.deform_hollow_thickness = mods.hollow_thickness;
		shape.deform_fracture_scale = mods.fracture_scale;
		shape.deform_fracture_depth = mods.fracture_depth;
		shape.deform_warp_amp = mods.warp_amp;
		shape.deform_warp_freq = mods.warp_freq;
		shape.quaternary_param = mods.quaternary_param;
		shape.deform_asym_x = mods.asym_x;
		shape.deform_asym_y = mods.asym_y;
		shape.deform_asym_z = mods.asym_z;
		shape.deform_lobe_blend = mods.lobe_blend;
		shape.bound_radius *= mods.bounding_expansion();
	}
};

}
