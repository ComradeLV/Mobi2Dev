// SPDX-License-Identifier: GPL-2.0-or-later
// Mobi2Dev contributors, 2026-12-13. The Qt parent supplies the launch options.
#include "desktop_frontend.hpp"

namespace mobigo::desktop {
LaunchRequest run_launcher(const Options &, const char *) {
    return {}; // No arguments means no firmware was selected. Quit.
}
}
