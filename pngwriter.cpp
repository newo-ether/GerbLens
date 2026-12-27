#include "pngwriter.h"

#include <QtEndian>
#include <cmath>

namespace GerbLens {

PngWriter::~PngWriter() {
    if (initialized) {
        deflateEnd(&stream);
    }
}

bool PngWriter::chunk(const char *type, const char *data, int length) {
    const auto size = qToBigEndian<quint32>(length);
    auto crc = crc32(0, reinterpret_cast<const Bytef *>(type), 4);
    if (length > 0) {
        crc = crc32(crc, reinterpret_cast<const Bytef *>(data), length);
    }
    const auto checksum = qToBigEndian<quint32>(crc);
    return output.write(reinterpret_cast<const char *>(&size), 4) == 4 &&
           output.write(type, 4) == 4 &&
           (!length || output.write(data, length) == length) &&
           output.write(reinterpret_cast<const char *>(&checksum), 4) == 4;
}

bool PngWriter::begin(QSize size, int dpi, bool transparent, bool monochrome) {
    if (initialized || size.isEmpty() || dpi <= 0 ||
        deflateInit(&stream, Z_BEST_SPEED) != Z_OK) {
        return false;
    }
    initialized = true;
    const int width = size.width();
    remaining = size.height();
    stride = 1 + (monochrome ? (width + 7) / 8 : width * (transparent ? 2 : 1));
    stream.next_out = compressed.data();
    stream.avail_out = compressed.size();

    char header[13]{};
    qToBigEndian<quint32>(width, header);
    qToBigEndian<quint32>(remaining, header + 4);
    header[8] = monochrome ? 1 : 8;
    header[9] = transparent ? 4 : 0;
    char density[9]{};
    const auto pixelsPerMetre = static_cast<quint32>(std::round(dpi / 0.0254));
    qToBigEndian(pixelsPerMetre, density);
    qToBigEndian(pixelsPerMetre, density + 4);
    density[8] = 1;
    return output.write("\x89PNG\r\n\x1a\n", 8) == 8 &&
           chunk("IHDR", header, sizeof header) && chunk("pHYs", density, sizeof density);
}

bool PngWriter::compress(int flush) {
    do {
        const int result = deflate(&stream, flush);
        if (result != Z_OK && result != Z_STREAM_END) {
            return false;
        }
        if (!stream.avail_out || result == Z_STREAM_END) {
            const auto length = compressed.size() - stream.avail_out;
            if (length && !chunk("IDAT", reinterpret_cast<const char *>(compressed.data()), length)) {
                return false;
            }
            stream.next_out = compressed.data();
            stream.avail_out = compressed.size();
        }
        if (result == Z_STREAM_END) {
            return true;
        }
    } while (stream.avail_in || flush == Z_FINISH);
    return true;
}

bool PngWriter::writeRow(QByteArray &row) {
    if (!initialized || remaining <= 0 || row.size() != stride) {
        return false;
    }
    --remaining;
    stream.next_in = reinterpret_cast<Bytef *>(row.data());
    stream.avail_in = row.size();
    return compress(Z_NO_FLUSH);
}

bool PngWriter::finish() {
    return initialized && remaining == 0 && compress(Z_FINISH) && chunk("IEND", nullptr, 0);
}

} // namespace GerbLens
