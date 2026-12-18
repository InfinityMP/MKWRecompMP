// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// mkwmp voice: the engine's one dependency on its host (in ForzaInfinity, the overlay's overlay.h): a log line.
// mkwmp_voice.cpp routes it to the probe's mkwmp.log through the host callback.
#pragma once

namespace fi {
void Log(const char *format, ...);
} // namespace fi
