#pragma once

#include "base/sysv.h"

// HLE stub framework (Phase 2 fills this with real Orbis libraries).
//
// A stub is a SysV-ABI function answering one imported Orbis function.
// Game code calls it directly, so FL_SYSV_ABI is mandatory (ADR-003).
// Registration is explicit per library — each library file exposes
// registerXxx(Registry&) called from a central table; no static-init magic.
//
// ADR-006: a stub may never return fabricated success for work it does not
// do. Unimplemented imports stay unregistered and land in the worklist.

#define FL_STUB(name) static void FL_SYSV_ABI name()
