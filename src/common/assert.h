#pragma once

#include "common/panic.h"
#include "lib/macros.h"

#ifdef __BUILD_RELEASE
#define ASSERT(EXPR)
#define ASSERT_UNREACHABLE() __builtin_unreachable()
#else
#define ASSERT(EXPR)                                                                                     \
    ({                                                                                                   \
        if(!(EXPR)) panic("Assertion \"%s\" failed in " __FILE__ ":" MACROS_STRINGIFY(__LINE__), #EXPR); \
    })
#define ASSERT_UNREACHABLE()  \
    ({                        \
        panic("Unreachable"); \
    })
#endif
