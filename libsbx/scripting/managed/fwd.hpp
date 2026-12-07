// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jonas Kabelitz
#ifndef LIBSBX_SCRIPTING_MANAGED_FWD_HPP_
#define LIBSBX_SCRIPTING_MANAGED_FWD_HPP_

namespace sbx::scripting::managed {

// Declared ahead because object and type, and type and field_info, refer to each other, so their headers can't include one another.
class type;
class field_info;
class assembly;
class runtime;

} // namespace sbx::scripting::managed

#endif // LIBSBX_SCRIPTING_MANAGED_FWD_HPP_