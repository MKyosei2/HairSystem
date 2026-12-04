#include "hairgpu/HairNoveltyTelemetry.h"
#include <type_traits>

// Frame evidence is copied by value by the telemetry recorder. Keep it
// copyable so changes to runtime resource ownership cannot leak into evidence.
static_assert(std::is_copy_constructible_v<hairgpu::HairNoveltyFrameTelemetry>);
static_assert(std::is_copy_assignable_v<hairgpu::HairNoveltyFrameTelemetry>);
