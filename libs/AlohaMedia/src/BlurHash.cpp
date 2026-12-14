// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/media/BlurHash.h"

#include <QtMath>

#include <array>

namespace aloha::media {
namespace {

constexpr char kAlphabet[] =
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz#$%*+,-.:;=?@[]^_{|}~";

int decode83(QStringView s)
{
    int value = 0;
    for (const QChar c : s) {
        const char* found = std::strchr(kAlphabet, c.toLatin1());
        if (found == nullptr) {
            return -1;
        }
        value = value * 83 + static_cast<int>(found - kAlphabet);
    }
    return value;
}

double sRgbToLinear(int value)
{
    const double v = value / 255.0;
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

int linearToSrgb(double value)
{
    const double v = std::clamp(value, 0.0, 1.0);
    const double s = v <= 0.0031308 ? v * 12.92
                                    : 1.055 * std::pow(v, 1.0 / 2.4) - 0.055;
    return static_cast<int>(std::lround(s * 255.0));
}

double signPow(double value, double exponent)
{
    return std::copysign(std::pow(std::abs(value), exponent), value);
}

struct Colour {
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
};

Colour decodeDc(int value)
{
    return {sRgbToLinear((value >> 16) & 0xFF),
            sRgbToLinear((value >> 8) & 0xFF),
            sRgbToLinear(value & 0xFF)};
}

Colour decodeAc(int value, double maximum)
{
    const double r = std::floor(value / (19.0 * 19.0));
    const double g = std::fmod(std::floor(value / 19.0), 19.0);
    const double b = std::fmod(value, 19.0);
    return {signPow((r - 9.0) / 9.0, 2.0) * maximum,
            signPow((g - 9.0) / 9.0, 2.0) * maximum,
            signPow((b - 9.0) / 9.0, 2.0) * maximum};
}

}  // namespace

bool BlurHash::isValid(const QString& hash)
{
    if (hash.size() < 6) {
        return false;
    }
    const int sizeFlag = decode83(QStringView{hash}.first(1));
    if (sizeFlag < 0) {
        return false;
    }
    const int componentsX = (sizeFlag % 9) + 1;
    const int componentsY = (sizeFlag / 9) + 1;
    return hash.size() == 4 + 2 * componentsX * componentsY;
}

QImage BlurHash::decode(const QString& hash, int width, int height, double punch)
{
    if (!isValid(hash) || width <= 0 || height <= 0) {
        return {};
    }
    const QStringView view{hash};
    const int sizeFlag   = decode83(view.first(1));
    const int componentsX = (sizeFlag % 9) + 1;
    const int componentsY = (sizeFlag / 9) + 1;

    const int quantisedMax = decode83(view.sliced(1, 1));
    if (quantisedMax < 0) {
        return {};
    }
    const double maximum = ((quantisedMax + 1) / 166.0) * punch;

    std::vector<Colour> colours(static_cast<size_t>(componentsX * componentsY));
    const int dc = decode83(view.sliced(2, 4));
    if (dc < 0) {
        return {};
    }
    colours[0] = decodeDc(dc);

    for (size_t i = 1; i < colours.size(); ++i) {
        const int ac = decode83(view.sliced(4 + static_cast<qsizetype>(i) * 2, 2));
        if (ac < 0) {
            return {};
        }
        colours[i] = decodeAc(ac, maximum);
    }

    QImage image(width, height, QImage::Format_RGB32);

    // Cosines are separable and the component counts are tiny (≤ 9 each), so
    // precomputing them turns an O(w·h·cx·cy) inner loop of std::cos calls
    // into table lookups. At the sizes a timeline asks for this is the
    // difference between a placeholder that is free and one that is not.
    std::vector<double> cosX(static_cast<size_t>(width * componentsX));
    for (int x = 0; x < width; ++x) {
        for (int i = 0; i < componentsX; ++i) {
            cosX[static_cast<size_t>(x * componentsX + i)] =
                std::cos(M_PI * i * x / width);
        }
    }
    std::vector<double> cosY(static_cast<size_t>(height * componentsY));
    for (int y = 0; y < height; ++y) {
        for (int j = 0; j < componentsY; ++j) {
            cosY[static_cast<size_t>(y * componentsY + j)] =
                std::cos(M_PI * j * y / height);
        }
    }

    for (int y = 0; y < height; ++y) {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < width; ++x) {
            Colour sum;
            for (int j = 0; j < componentsY; ++j) {
                const double cy = cosY[static_cast<size_t>(y * componentsY + j)];
                for (int i = 0; i < componentsX; ++i) {
                    const double basis =
                        cosX[static_cast<size_t>(x * componentsX + i)] * cy;
                    const Colour& c =
                        colours[static_cast<size_t>(j * componentsX + i)];
                    sum.r += c.r * basis;
                    sum.g += c.g * basis;
                    sum.b += c.b * basis;
                }
            }
            line[x] = qRgb(linearToSrgb(sum.r), linearToSrgb(sum.g),
                           linearToSrgb(sum.b));
        }
    }
    return image;
}

}  // namespace aloha::media
