#include "gerbercommandreader.h"

#include <stdexcept>

namespace GerbLens {

std::optional<GerberCommand> GerberCommandReader::next() {
    while (position < source.size() &&
           (source[position] == '\r' || source[position] == '\n' ||
            source[position] == ' ' || source[position] == '\t')) {
        ++position;
    }

    if (position == source.size()) {
        return std::nullopt;
    }

    if (source[position] != '%') {
        const auto start = position;
        const auto end = source.find('*', start);

        if (end == std::string_view::npos) {
            throw std::runtime_error("Unterminated Gerber command.");
        }

        position = end + 1;

        return GerberCommand{
            source.substr(start, end - start),
            false
        };
    }

    const auto start = position + 1;
    const auto end = source.find('%', start);

    if (end == std::string_view::npos) {
        throw std::runtime_error("Unterminated extended command.");
    }

    auto text = source.substr(start, end - start);

    while (text.ends_with('\r') || text.ends_with('\n')) {
        text.remove_suffix(1);
    }

    if (!text.ends_with('*')) {
        throw std::runtime_error("Missing extended command terminator.");
    }

    text.remove_suffix(1);

    position = end + 1;

    return GerberCommand{text, true};
}

} // namespace GerbLens
