#include <rats/addon.hpp>

extern "C" {
__declspec(dllexport) extern const char* const NAME = rats::addon::name;
__declspec(dllexport) extern const char* const DESCRIPTION = rats::addon::description;
__declspec(dllexport) extern const char* const AUTHOR = rats::addon::author;
__declspec(dllexport) extern const char* const VERSION = rats::addon::version;
}
