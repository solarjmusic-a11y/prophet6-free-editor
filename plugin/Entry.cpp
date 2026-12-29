// The only exported symbol. Kept apart from the plugin, so that every format can link the same library.
#include "Plugin.h"

extern "C" {
extern const CLAP_EXPORT clap_plugin_entry clap_entry;
const CLAP_EXPORT clap_plugin_entry clap_entry = {CLAP_VERSION, p6plugin::init, p6plugin::deinit, p6plugin::factory};
}
