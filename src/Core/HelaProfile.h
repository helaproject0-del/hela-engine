#pragma once

#ifdef HELA_ENABLE_TRACY
#include <tracy/Tracy.hpp>
#define HELA_PROFILE_FRAME() FrameMark
#define HELA_PROFILE_ZONE(name) ZoneScopedN(name)
#define HELA_PROFILE_SCOPE() ZoneScoped
#else
#define HELA_PROFILE_FRAME() ((void)0)
#define HELA_PROFILE_ZONE(name) ((void)0)
#define HELA_PROFILE_SCOPE() ((void)0)
#endif
