#pragma once

#include "relativistic/core/math/tensor.hpp"
#include <algorithm>
#include <cstddef>

namespace Relativistic::Integrators {

template <typename Scalar = double>
struct alignas(std::max<std::size_t>(32, alignof(Core::FourVector<Scalar>))) GeodesicState {
	Core::FourVector<Scalar> x;
	Core::FourVector<Scalar> u;
};

}
