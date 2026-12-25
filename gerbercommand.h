#ifndef GERBERCOMMAND_H
#define GERBERCOMMAND_H

#include <string_view>

namespace GerbLens {

struct GerberCommand {
    std::string_view text;
    bool extended;
};

} // namespace GerbLens

#endif // GERBERCOMMAND_H
