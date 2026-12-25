#ifndef GERBERCOMMANDREADER_H
#define GERBERCOMMANDREADER_H

#include "gerbercommand.h"

#include <cstddef>
#include <optional>
#include <string_view>

namespace GerbLens {

class GerberCommandReader {
public:
    explicit GerberCommandReader(std::string_view source):
        source(source) {}

    std::optional<GerberCommand> next();

private:
    std::string_view source;
    std::size_t position = 0;
};

} // namespace GerbLens

#endif // GERBERCOMMANDREADER_H
