#ifndef BYTESKEY_H
#define BYTESKEY_H

#include <QHashFunctions>

#include <cstring>

// A key compared and hashed by the bytes: the derived struct T has no padding, its unused bytes
// are zeroes
template<typename T>
struct BytesKey
{
    friend bool operator==(const T &a, const T &b) { return std::memcmp(&a, &b, sizeof(T)) == 0; }

    friend size_t qHash(const T &key, size_t seed = 0) { return qHashBits(&key, sizeof(T), seed); }
};

#endif // BYTESKEY_H
