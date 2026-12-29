#pragma once
#include <clap/clap.h>

// The editor as an instrument plugin. The CLAP version is the original, and
// clap-wrapper turns it into VST3 and AU.
namespace p6plugin {
bool init(const char* path);
void deinit();
const void* factory(const char* id);
} // namespace p6plugin
