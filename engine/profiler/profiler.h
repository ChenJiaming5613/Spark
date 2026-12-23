#pragma once

#if defined(SPARK_ENABLE_TRACY) && SPARK_ENABLE_TRACY
#include <common/TracySystem.hpp>
#include <tracy/Tracy.hpp>

#define SPARK_PROFILE_FRAME() FrameMark
#define SPARK_PROFILE_FUNCTION() ZoneScoped
#define SPARK_PROFILE_SCOPE(name) ZoneScopedN(name)
#define SPARK_PROFILE_SCOPE_DYN(name) ZoneTransientN(___spark_tracy_zone, (name), true)
#define SPARK_PROFILE_THREAD(name) tracy::SetThreadName(name)
#else
#define SPARK_PROFILE_FRAME() ((void)0)
#define SPARK_PROFILE_FUNCTION() ((void)0)
#define SPARK_PROFILE_SCOPE(name) ((void)0)
#define SPARK_PROFILE_SCOPE_DYN(name) ((void)0)
#define SPARK_PROFILE_THREAD(name) ((void)0)
#endif
