#pragma once

#include <pxr/base/arch/export.h>

// The symbols are hidden by default. ED_BASE_API exports a symbol of
// usdeed_base. CMake defines usdeed_base_EXPORTS when it builds the library.
// Not ARCH_IMPORT outside Windows: it is empty there, so the other libraries
// would hide their copy of the type information of an exported class. A C++
// library that compares the addresses of type information would then see two
// types in a dynamic_cast. libstdc++ compares the names when they differ.
#if defined(ARCH_OS_WINDOWS) && !defined(usdeed_base_EXPORTS)
#define ED_BASE_API ARCH_IMPORT
#else
#define ED_BASE_API ARCH_EXPORT
#endif
