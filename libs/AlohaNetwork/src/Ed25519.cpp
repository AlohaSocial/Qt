// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/Ed25519.h"

// The arithmetic follows TweetNaCl (Bernstein, van Gastel, Janssen, Lange,
// Schwabe, Smetsers), which is in the public domain. A field element is
// sixteen limbs of sixteen bits, least significant first.

#include <QCryptographicHash>

#include <array>
#include <cstdint>

namespace aloha::network {
namespace {

using Field = std::array<std::int64_t, 16>;
using Bytes32 = std::array<std::uint8_t, 32>;
/// Extended coordinates X, Y, Z, T.
using Point = std::array<Field, 4>;

constexpr Field kZero{};
constexpr Field kOne{1};
constexpr Field kD{0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070,
                   0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203};
constexpr Field kTwoD{0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0,
                      0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406};
constexpr Field kBaseX{0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c,
                       0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169};
constexpr Field kBaseY{0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
                       0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666};
/// The square root of -1.
constexpr Field kI{0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43,
                   0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83};
/// The order of the base point, little endian.
constexpr std::array<std::int64_t, 32> kOrder{
    0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7,
    0xa2, 0xde, 0xf9, 0xde, 0x14, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10};

void carry(Field& o)
{
    for (std::size_t i = 0; i < 16; ++i) {
        o[i] += 1LL << 16;
        const std::int64_t c = o[i] >> 16;
        o[(i + 1) % 16] += (c - 1) * (i == 15 ? 38 : 1);
        o[i] -= c * 65536;
    }
}

Field add(const Field& a, const Field& b)
{
    Field o{};
    for (std::size_t i = 0; i < 16; ++i) {
        o[i] = a[i] + b[i];
    }
    return o;
}

Field subtract(const Field& a, const Field& b)
{
    Field o{};
    for (std::size_t i = 0; i < 16; ++i) {
        o[i] = a[i] - b[i];
    }
    return o;
}

Field multiply(const Field& a, const Field& b)
{
    std::array<std::int64_t, 31> t{};
    for (std::size_t i = 0; i < 16; ++i) {
        for (std::size_t j = 0; j < 16; ++j) {
            t[i + j] += a[i] * b[j];
        }
    }
    for (std::size_t i = 0; i < 15; ++i) {
        t[i] += 38 * t[i + 16];
    }
    Field o{};
    for (std::size_t i = 0; i < 16; ++i) {
        o[i] = t[i];
    }
    carry(o);
    carry(o);
    return o;
}

Field square(const Field& a)
{
    return multiply(a, a);
}

/// The one encoding of a value: fully reduced.
Bytes32 pack(const Field& n)
{
    Field t = n;
    carry(t);
    carry(t);
    carry(t);
    for (int round = 0; round < 2; ++round) {
        Field m{};
        m[0] = t[0] - 0xffed;
        for (std::size_t i = 1; i < 15; ++i) {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        const bool negative = ((m[15] >> 16) & 1) != 0;
        m[14] &= 0xffff;
        if (!negative) {
            t = m;
        }
    }
    Bytes32 o{};
    for (std::size_t i = 0; i < 16; ++i) {
        o[2 * i] = static_cast<std::uint8_t>(t[i] & 0xff);
        o[2 * i + 1] = static_cast<std::uint8_t>((t[i] >> 8) & 0xff);
    }
    return o;
}

bool isOdd(const Field& a)
{
    return (pack(a)[0] & 1) != 0;
}

Field unpack(const Bytes32& n)
{
    Field o{};
    for (std::size_t i = 0; i < 16; ++i) {
        o[i] = n[2 * i] + (std::int64_t{n[2 * i + 1]} << 8);
    }
    o[15] &= 0x7fff;
    return o;
}

Field invert(const Field& in)
{
    Field c = in;
    for (int a = 253; a >= 0; --a) {
        c = square(c);
        if (a != 2 && a != 4) {
            c = multiply(c, in);
        }
    }
    return c;
}

/// in ^ ((p - 5) / 8), the step towards a square root.
Field power2523(const Field& in)
{
    Field c = in;
    for (int a = 250; a >= 0; --a) {
        c = square(c);
        if (a != 1) {
            c = multiply(c, in);
        }
    }
    return c;
}

Point add(const Point& p, const Point& q)
{
    const Field a = multiply(subtract(p[1], p[0]), subtract(q[1], q[0]));
    const Field b = multiply(add(p[0], p[1]), add(q[0], q[1]));
    const Field c = multiply(multiply(p[3], q[3]), kTwoD);
    const Field zz = multiply(p[2], q[2]);
    const Field d = add(zz, zz);
    const Field e = subtract(b, a);
    const Field f = subtract(d, c);
    const Field g = add(d, c);
    const Field h = add(b, a);
    return {multiply(e, f), multiply(h, g), multiply(g, f), multiply(e, h)};
}

Point multiply(const Point& p, const Bytes32& scalar)
{
    Point r{kZero, kOne, kOne, kZero};
    for (std::size_t i = 256; i-- > 0;) {
        r = add(r, r);
        if (((scalar[i / 8] >> (i % 8)) & 1) != 0) {
            r = add(r, p);
        }
    }
    return r;
}

Bytes32 pack(const Point& p)
{
    const Field zi = invert(p[2]);
    Bytes32 r = pack(multiply(p[1], zi));
    if (isOdd(multiply(p[0], zi))) {
        r[31] ^= 0x80;
    }
    return r;
}

/// The point -P for an encoded P, or false when it is not on the curve.
bool unpackNegative(Point& r, const Bytes32& encoded)
{
    r[2] = kOne;
    r[1] = unpack(encoded);
    const Field yy = square(r[1]);
    const Field numerator = subtract(yy, r[2]);
    const Field denominator = add(r[2], multiply(yy, kD));

    const Field den2 = square(denominator);
    const Field den6 = multiply(square(den2), den2);
    Field t = multiply(multiply(den6, numerator), denominator);
    t = power2523(t);
    t = multiply(multiply(multiply(t, numerator), denominator), denominator);
    r[0] = multiply(t, denominator);

    if (pack(multiply(square(r[0]), denominator)) != pack(numerator)) {
        r[0] = multiply(r[0], kI);
    }
    if (pack(multiply(square(r[0]), denominator)) != pack(numerator)) {
        return false;
    }
    if (isOdd(r[0]) == ((encoded[31] >> 7) != 0)) {
        r[0] = subtract(kZero, r[0]);
    }
    r[3] = multiply(r[0], r[1]);
    return true;
}

/// A SHA-512 value modulo the order of the base point.
Bytes32 reduce(const QByteArray& hash)
{
    std::array<std::int64_t, 64> x{};
    for (std::size_t i = 0; i < 64; ++i) {
        x[i] = static_cast<std::uint8_t>(hash[static_cast<qsizetype>(i)]);
    }
    for (std::size_t i = 63; i >= 32; --i) {
        std::int64_t c = 0;
        std::size_t j = i - 32;
        for (; j < i - 12; ++j) {
            x[j] += c - 16 * x[i] * kOrder[j - (i - 32)];
            c = (x[j] + 128) >> 8;
            x[j] -= c * 256;
        }
        x[j] += c;
        x[i] = 0;
    }
    std::int64_t c = 0;
    for (std::size_t j = 0; j < 32; ++j) {
        x[j] += c - (x[31] >> 4) * kOrder[j];
        c = x[j] >> 8;
        x[j] &= 255;
    }
    for (std::size_t j = 0; j < 32; ++j) {
        x[j] -= c * kOrder[j];
    }
    Bytes32 r{};
    for (std::size_t i = 0; i < 32; ++i) {
        x[i + 1] += x[i] >> 8;
        r[i] = static_cast<std::uint8_t>(x[i] & 255);
    }
    return r;
}

Bytes32 bytes(QByteArrayView from)
{
    Bytes32 r{};
    for (std::size_t i = 0; i < 32; ++i) {
        r[i] = static_cast<std::uint8_t>(from[static_cast<qsizetype>(i)]);
    }
    return r;
}

/// RFC 8032 §5.1.7 — a second half at or above the order would let anybody
/// turn one valid signature into another.
bool belowOrder(const Bytes32& s)
{
    for (std::size_t i = 32; i-- > 0;) {
        if (s[i] != kOrder[i]) {
            return s[i] < kOrder[i];
        }
    }
    return false;
}

}  // namespace

bool verifyEd25519(QByteArrayView publicKey, QByteArrayView message, QByteArrayView signature)
{
    if (publicKey.size() != 32 || signature.size() != 64) {
        return false;
    }
    const Bytes32 r = bytes(signature.first(32));
    const Bytes32 s = bytes(signature.last(32));
    Point negativeKey{};
    if (!belowOrder(s) || !unpackNegative(negativeKey, bytes(publicKey))) {
        return false;
    }
    QCryptographicHash hash(QCryptographicHash::Sha512);
    hash.addData(signature.first(32));
    hash.addData(publicKey);
    hash.addData(message);
    const Bytes32 h = reduce(hash.result());

    const Point base{kBaseX, kBaseY, kOne, multiply(kBaseX, kBaseY)};
    return pack(add(multiply(negativeKey, h), multiply(base, s))) == r;
}

}  // namespace aloha::network
