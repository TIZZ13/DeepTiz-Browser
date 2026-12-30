#pragma once
#include <QIODevice>
#include <QSaveFile>
#include <algorithm>
#include <array>

namespace dt {
// Stage to a sibling temporary file. Only a complete, verified transfer
// replaces the active list. Each of four simultaneous jobs has a bounded buffer.
class FilterStream {
public:
    static constexpr qint64 chunkSize = 64 * 1024;
    static constexpr qint64 maximumBytes = 64LL * 1024 * 1024;
    explicit FilterStream(const QString& path, qint64 limit = maximumBytes)
        : file(path), maximum(limit), healthy(file.open(QIODevice::WriteOnly)) {}
    bool drain(QIODevice& input)
    {
        if (!healthy) return false;
        std::array<char, size_t(chunkSize)> buf;
        while (input.bytesAvailable() > 0) {
            const qint64 n = input.read(buf.data(), chunkSize);
            if (n <= 0 || count > maximum - n || file.write(buf.data(), n) != n) {
                healthy = false;
                file.cancelWriting();
                return false;
            }
            count += n;
        }
        return true;
    }
    bool finish(bool networkOk)
    {
        if (!healthy || !networkOk || count <= 512 || count > maximum) {
            if (healthy) file.cancelWriting();
            healthy = false;
            return false;
        }
        healthy = false;
        return file.commit();
    }
private:
    QSaveFile file;
    qint64 maximum;
    qint64 count = 0;
    bool healthy;
};
}
