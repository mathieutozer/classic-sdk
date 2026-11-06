#pragma once

/*
 * JSONSerializer - JSON serialization
 *
 * Converts Value trees back to JSON strings with proper escaping.
 * Supports both compact and pretty-printed output.
 */

#include "JSONValue.h"
#include <string>

namespace JSON {

// Serialize a Value to a JSON string
std::string serialize(const Value& value, bool formatted = false);

// Serialize with custom indentation
std::string serialize(const Value& value, const std::string& indent);

} // namespace JSON
