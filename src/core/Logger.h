#pragma once

#include <QString>

namespace opendeck::core {

// Installs a thread-safe rotating file message handler writing to
// <logDirectory>/open-deck-export.log while preserving stderr output.
void installLogger(const QString& logDirectory);

} // namespace opendeck::core
