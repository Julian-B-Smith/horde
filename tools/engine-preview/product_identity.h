#pragma once
// WHO this build is, to a host and on the user's disk (ADR-439 ruling 3). One source tree, two identities: the engine
// preview, unchanged so the projects saved with it keep opening, and horde, the product, which installs beside it and
// beside the legacy plug-in. CMake's HORDE_PRODUCT chooses; the values CMake itself consumes (bundle identifier, file
// name, AU codes) sit beside that option. tools/product_identity_check.py holds both files to each other, and all of it
// apart from the legacy plug-in's (src/plugin_identity.h).
//
// The VST3 class id is derived from clapId by the wrapper, so an id once shipped never changes.
#include <cstdlib>
#include <string>

namespace preview::identity {

struct Identity {
  const char* clapId;
  const char* displayName;    // the host's browser, and the window's own heading
  const char* description;    // the build label follows it
  const char* logFolder;      // under ~/Library/Logs
  const char* presetFolder;   // under ~/Library/Application Support
};

inline constexpr Identity kPreview = {"com.mindlathe.horde-engine-preview", "horde ENGINE PREVIEW", "A throwaway test build of horde's new engine: sound and CPU only. ", "horde-engine-preview", "Mindlathe/horde-engine-preview"};
// com.mindlathe.horde: ADR-235 item 5. "(new)" tells it from the legacy plug-in in a host's list until that one is gone
// (the human, 2026-12-29); only the shown name changes then, never the id.
inline constexpr Identity kHorde = {"com.mindlathe.horde", "horde (new)", "horde, a synthesizer by Mindlathe. ", "horde", "Mindlathe/horde"};

inline constexpr const Identity& kIdentity =
#ifdef HORDE_PRODUCT
    kHorde;
#else
    kPreview;
#endif

// Empty where there is no HOME (nothing is written then). Neither makes the folder.
inline std::string under_library(const char* part, const char* folder) {
  const char* home = std::getenv("HOME");
  return home ? std::string(home) + "/Library/" + part + "/" + folder : std::string();
}
inline std::string log_dir() { return under_library("Logs", kIdentity.logFolder); }
inline std::string preset_dir() { return under_library("Application Support", kIdentity.presetFolder); }

}  // namespace preview::identity
