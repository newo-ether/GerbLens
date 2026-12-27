#ifndef PNGWRITER_H
#define PNGWRITER_H

#include <QIODevice>
#include <QSize>
#include <array>
#include <zlib.h>

namespace GerbLens {

// One zlib stream per image. Keep only a scanline and a compressed chunk.
class PngWriter {
public:
    explicit PngWriter(QIODevice &output):
        output(output) {}
    ~PngWriter();
    PngWriter(const PngWriter &) = delete;
    PngWriter &operator=(const PngWriter &) = delete;

    bool begin(QSize size, int dpi, bool transparent, bool monochrome);
    bool writeRow(QByteArray &filteredRow);
    bool finish();

private:
    bool chunk(const char *type, const char *data, int length);
    bool compress(int flush);

    QIODevice &output;
    z_stream stream{};
    std::array<Bytef, 65536> compressed;
    int stride = 0;
    int remaining = 0;
    bool initialized = false;
};

} // namespace GerbLens

#endif // PNGWRITER_H
