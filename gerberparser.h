#ifndef GERBERPARSER_H
#define GERBERPARSER_H

#include "gerberdocument.h"

#include <string_view>

namespace GerbLens {

GerberDocument parseGerber(std::string_view source);

} // namespace GerbLens

#endif // GERBERPARSER_H
