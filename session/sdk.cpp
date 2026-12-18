// Compile against the locally supplied Android branch. No SDK source or
// key material is bundled in the source archive. The host intentionally uses
// the same portable crypto backend as the Android target.
#include <rex/platform.h>
#include <cstdlib>
#include <unistd.h>
#if !defined(__ANDROID__)
#undef REX_PLATFORM_ANDROID
#undef REX_PLATFORM_GNU_LINUX
#define REX_PLATFORM_ANDROID 1
#define REX_PLATFORM_GNU_LINUX 0
#ifdef __APPLE__
static ssize_t getrandom(void*,size_t,unsigned){std::abort();}
#endif
#endif
#include "src/system/xam/portable_crypto.cpp"
#include "src/system/xam/private_lan_crypto.cpp"
#include "src/system/xam/gameplay_datagram.cpp"
