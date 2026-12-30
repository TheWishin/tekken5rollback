#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace ps2::state {

// Zeroes the bytes and bits of *v that belong to no member. A compiler that cannot do it makes states that differ from PC to PC:
// rollback::init() then refuses.
#ifdef __has_builtin
#if __has_builtin(__builtin_clear_padding)
#define PS2_CLEAR_PADDING(p) __builtin_clear_padding(p)
#elif __has_builtin(__builtin_zero_non_value_bits)
#define PS2_CLEAR_PADDING(p) __builtin_zero_non_value_bits(p)
#endif
#endif
#ifdef PS2_CLEAR_PADDING
inline constexpr bool kClearsPadding = true;
template <typename T>
void clear_padding(T *v) { PS2_CLEAR_PADDING(v); }
#undef PS2_CLEAR_PADDING
#else
inline constexpr bool kClearsPadding = false;
template <typename T>
void clear_padding(T *) {}
#endif

class Stream {
public:
    explicit Stream(bool saving) : saving_(saving) {}
    virtual ~Stream() = default;
    bool saving() const { return saving_; }
    bool loading() const { return !saving_; }
    void set_version(std::uint32_t v) { version_ = v; }
    std::uint32_t version() const { return version_; }
    // A rollback snapshot (rollback.hpp): what the emulation thread owns, without the three big memories (their pages are copied apart)
    // and without VU1 and the renderer, which only receive and are never put back.
    void set_rollback(bool on) { rollback_ = on; }
    bool rollback() const { return rollback_; }
    virtual void bytes(void *data, std::size_t size) = 0;

    // A state is compared by its bytes (the hash two PCs exchange), so the bytes between a struct's members, which hold whatever
    // was on the stack, are written as zero.
    template <typename T>
    void pod(T &v) {
        static_assert(std::is_trivially_copyable_v<T>);
        if constexpr (!std::has_unique_object_representations_v<T> && !std::is_floating_point_v<T>) {
            if (saving()) {
                alignas(T) unsigned char copy[sizeof(T)];
                std::memcpy(copy, &v, sizeof v);
                clear_padding(reinterpret_cast<T *>(copy));
                return bytes(copy, sizeof copy);
            }
        }
        bytes(&v, sizeof v);
    }

    void size(std::size_t &v) {
        std::uint64_t wide = v;
        pod(wide);
        v = static_cast<std::size_t>(wide);
    }

    virtual void section(const char *) {}  // a named part of the machine starts here

    void tag(const char *name) {
        section(name);
        char text[8] = {};
        std::strncpy(text, name, sizeof text);
        char got[8];
        std::memcpy(got, text, sizeof got);
        bytes(got, sizeof got);
        if (loading() && std::memcmp(got, text, sizeof got) != 0) throw std::runtime_error(std::string("state section mismatch at ") + name);
    }

    std::uint32_t count(std::size_t n) {
        std::uint32_t v = static_cast<std::uint32_t>(n);
        pod(v);
        return v;
    }

    void str(std::string &s) {
        const std::uint32_t n = count(s.size());
        if (loading()) s.resize(n);
        bytes(s.data(), n);
    }

    template <typename T>
    void vec(std::vector<T> &v) {
        static_assert(std::is_trivially_copyable_v<T>);
        static_assert(std::has_unique_object_representations_v<T> || std::is_floating_point_v<T>, "padding: use vec(v, each)");
        const std::uint32_t n = count(v.size());
        if (loading()) v.resize(n);
        bytes(v.data(), static_cast<std::size_t>(n) * sizeof(T));
    }

    template <typename T, typename F>
    void vec(std::vector<T> &v, F each) {
        const std::uint32_t n = count(v.size());
        if (loading()) v.assign(n, T{});
        for (T &item : v) each(item);
    }

    template <typename T>
    void deque(std::deque<T> &d) {
        static_assert(std::is_trivially_copyable_v<T>);
        const std::uint32_t n = count(d.size());
        if (loading()) d.assign(n, T{});
        for (T &item : d) pod(item);
    }

    template <typename T, typename F>
    void deque(std::deque<T> &d, F each) {
        const std::uint32_t n = count(d.size());
        if (loading()) d.assign(n, T{});
        for (T &item : d) each(item);
    }

    template <typename T>
    void set(std::set<T> &s) {
        static_assert(std::is_trivially_copyable_v<T>);
        const std::uint32_t n = count(s.size());
        if (saving()) {
            for (T item : s) pod(item);
            return;
        }
        s.clear();
        for (std::uint32_t i = 0; i < n; ++i) {
            T item{};
            pod(item);
            s.insert(item);
        }
    }

    template <typename K, typename V, typename F>
    void map(std::map<K, V> &m, F each) {
        static_assert(std::is_trivially_copyable_v<K>);
        const std::uint32_t n = count(m.size());
        if (saving()) {
            for (auto &[k, v] : m) {
                K key = k;
                pod(key);
                each(v);
            }
            return;
        }
        if (rollback()) return restore_map(m, n, each, [this](K &k) { pod(k); });
        m.clear();
        for (std::uint32_t i = 0; i < n; ++i) {
            K key{};
            pod(key);
            each(m[key]);
        }
    }

    template <typename K, typename V>
    void map(std::map<K, V> &m) {
        map(m, [this](V &v) { pod(v); });
    }

    template <typename V, typename F>
    void string_map(std::map<std::string, V> &m, F each) {
        const std::uint32_t n = count(m.size());
        if (saving()) {
            for (auto &[k, v] : m) {
                const auto length = count(k.size());
                bytes(const_cast<char *>(k.data()), length);  // writers only read the key
                each(v);
            }
            return;
        }
        if (rollback()) return restore_map(m, n, each, [this](std::string &k) { str(k); });
        m.clear();
        for (std::uint32_t i = 0; i < n; ++i) {
            std::string key;
            str(key);
            each(m[key]);
        }
    }

private:
    // Snapshots are written in key order. Reuse nodes and nested buffers for unchanged keys.
    template <typename K, typename V, typename F, typename Read>
    void restore_map(std::map<K, V> &m, std::uint32_t n, F each, Read read) {
        auto at = m.begin();
        K key{};
        while (n--) {
            read(key);
            while (at != m.end() && m.key_comp()(at->first, key)) at = m.erase(at);
            if (at == m.end() || m.key_comp()(key, at->first)) at = m.try_emplace(at, key);
            each(at->second);
            ++at;
        }
        m.erase(at, m.end());
    }

    bool saving_;
    bool rollback_ = false;
    std::uint32_t version_{};
};

class Writer : public Stream {
public:
    Writer() : Stream(true) {}
    void bytes(void *data, std::size_t size) override {
        if (!size) return; // Empty containers may have a null data() pointer.
        const auto *p = static_cast<const std::uint8_t *>(data);
        out.insert(out.end(), p, p + size);
    }
    std::vector<std::uint8_t> out;
};

// Into a buffer that is kept: once it has grown to the state's size, a save allocates nothing.
class BufferWriter : public Stream {
public:
    explicit BufferWriter(std::vector<std::uint8_t> &out) : Stream(true), out_(out) { out_.clear(); }
    void bytes(void *data, std::size_t size) override {
        if (!size) return;
        const std::size_t at = out_.size();
        out_.resize(at + size);
        std::memcpy(out_.data() + at, data, size);
    }

private:
    std::vector<std::uint8_t> &out_;
};

class Reader : public Stream {
public:
    Reader(const std::uint8_t *data, std::size_t size) : Stream(false), at_(data), end_(data + size) {}
    void bytes(void *data, std::size_t size) override {
        if (!size) return;
        if (static_cast<std::size_t>(end_ - at_) < size) throw std::runtime_error("state file is truncated");
        std::memcpy(data, at_, size);
        at_ += size;
    }

private:
    const std::uint8_t *at_;
    const std::uint8_t *end_;
};

}
