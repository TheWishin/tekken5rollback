// SPDX-License-Identifier: GPL-3.0-or-later
#include "control.hpp"

#include <charconv>
#include <fstream>
#include <map>
#include <string_view>
#include <utility>

namespace net {
namespace {

// Accept the launcher's scalar fields and its optional flat env object.
// Extract only rematch metadata, never apply arbitrary environment overrides.
class Reader {
    using Fields = std::map<std::string, std::string>;
    Fields top, env;
    std::string_view s;
    bool quit = false;

    bool consume(char c) {
        while (!s.empty() && (s.front() == ' ' || s.front() == '\r' || s.front() == '\n' || s.front() == '\t'))
            s.remove_prefix(1);
        if (s.empty() || s.front() != c) return false;
        s.remove_prefix(1);
        return true;
    }

    bool hex4(unsigned &n) {
        if (s.size() < 4) return false;
        auto r = std::from_chars(s.data(), s.data() + 4, n, 16);
        if (r.ec != std::errc{} || r.ptr != s.data() + 4 || !n) return false;
        s.remove_prefix(4);
        return true;
    }

    bool string_body(std::string &out) {
        while (!s.empty()) {
            const auto c = s.front();
            s.remove_prefix(1);
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20) return false;
            if (c != '\\') {
                out += c;
                continue;
            }
            if (s.empty()) return false;
            const auto esc = s.front();
            s.remove_prefix(1);
            if (esc != 'u') {
                const auto i = std::string_view("\"\\/bfnrt").find(esc);
                if (i == std::string_view::npos) return false;
                out += "\"\\/\b\f\n\r\t"[i];
                continue;
            }
            unsigned n;
            if (!hex4(n)) return false;
            if (n >= 0xd800 && n <= 0xdfff) {
                if (n > 0xdbff || !s.starts_with("\\u")) return false;
                s.remove_prefix(2);
                unsigned lo;
                if (!hex4(lo) || lo < 0xdc00 || lo > 0xdfff) return false;
                n = 0x10000 + ((n - 0xd800) << 10) + lo - 0xdc00;
            }
            if (n < 128) out += static_cast<char>(n);
            else {
                const int extra = n < 0x800 ? 1 : n < 0x10000 ? 2 : 3;
                out += static_cast<char>((extra == 1 ? 0xc0 : extra == 2 ? 0xe0 : 0xf0) | (n >> (6 * extra)));
                for (int i = extra - 1; i >= 0; --i) out += static_cast<char>(0x80 | ((n >> (6 * i)) & 63));
            }
        }
        return false;
    }

    bool object(Fields &fields) {
        if (!consume('{')) return false;
        if (consume('}')) return true;
        do {
            std::string key, value;
            if (!consume('"') || !string_body(key) || !consume(':')) return false;
            const bool root = &fields == &top;
            if (root && key == "env") {
                if (!object(env)) return false;
            } else if (consume('"')) {
                if (root && (key == "seq" || key == "quit")) return false;
                if (!string_body(value)) return false;
            } else {
                const auto n = s.find_first_of(" \t\r\n,}");
                if (!n || n == s.npos) return false;
                const auto token = s.substr(0, n);
                if (root && key == "quit") {
                    if (token != "true" && token != "false") return false;
                    quit = token == "true";
                } else if ((root && (key == "cmd" || key == "fight" || key == "session" || key == "match" || key == "result_file"))
                           || (!root && (key == "PS2G_FIGHT" || key == "PS2G_NET_MATCH" || key == "PS2G_RESULT_FILE"))) {
                    return false;
                } else if (token != "true" && token != "false" && token != "null") {
                    if (token.find_first_not_of("-0123456789.eE+") != token.npos) return false;
                    double v;
                    const auto r = std::from_chars(token.data(), token.data() + n, v);
                    if (r.ec != std::errc{} || r.ptr != token.data() + n) return false;
                    value = token;
                }
                s.remove_prefix(n);
            }
            if (!fields.emplace(std::move(key), std::move(value)).second) return false;
        } while (consume(','));
        return consume('}');
    }

public:
    explicit Reader(std::string_view input) : s(input) {}
    bool parse(Command &cmd) {
        if (!object(top) || s.find_first_not_of(" \t\r\n") != s.npos) return false;
        const auto &seq = top["seq"];
        const auto r = std::from_chars(seq.data(), seq.data() + seq.size(), cmd.seq);
        if (r.ec != std::errc{} || r.ptr != seq.data() + seq.size() || !cmd.seq) return false;
        // The player calls the match id "session". Reject contradictory ids
        // instead of sending a result to another match.
        const auto merge = [](std::string &dst, const std::string &value) {
            if (value.empty()) return true;
            if (!dst.empty() && dst != value) return false;
            dst = value;
            return true;
        };
        if (!merge(cmd.match, top["match"]) || !merge(cmd.match, top["session"]) ||
            !merge(cmd.match, env["PS2G_NET_MATCH"]) || !merge(cmd.fight, top["fight"]) ||
            !merge(cmd.fight, env["PS2G_FIGHT"]) || !merge(cmd.result_path, top["result_file"]) ||
            !merge(cmd.result_path, env["PS2G_RESULT_FILE"])) return false;
        if (cmd.match.size() > 128 || cmd.match.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.:-") != std::string::npos) return false;
        if (cmd.fight.size() > 256) return false;
        for (unsigned char c : cmd.fight) if (c < 32 || c > 126) return false;
        cmd.session = cmd.match;
        cmd.cmd = top["cmd"];
        if (quit && cmd.cmd.empty()) cmd.cmd = "quit";
        if (quit && cmd.cmd != "quit") return false;
        if (cmd.cmd == "session" || cmd.cmd == "rematch" || (cmd.cmd.empty() && !cmd.fight.empty())) cmd.cmd = "fight";
        if (cmd.cmd != "fight" && (!cmd.fight.empty() || !cmd.result_path.empty())) return false;
        return cmd.cmd == "fight" || cmd.cmd == "idle" || cmd.cmd == "quit";
    }
};

std::string quote(const std::string &text) {
    std::string out = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\') out += '\\';
        out += static_cast<unsigned char>(c) < 0x20 ? ' ' : c;
    }
    return out + "\"";
}

bool replace_file(const std::filesystem::path &path, const std::string &text) {
    auto tmp = path;
    tmp += ".tmp";
    std::ofstream out(tmp, std::ios::binary);
    out << text;
    out.close();
    if (!out) return false;
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    return !ec;
}

}

bool Control::open(const std::string &directory) {
    *this = {};
    if (directory.empty()) return true;
    std::error_code ec;
    auto dir = std::filesystem::path(std::u8string(directory.begin(), directory.end()));
    std::filesystem::create_directories(dir, ec);
    if (ec) return false;
    dir_ = std::move(dir);
    return true;
}

void Control::read_command() {
    if (!enabled() || quit_) return;
    const auto now = std::chrono::steady_clock::now();
    if (now < next_read_) return;
    next_read_ = now + std::chrono::milliseconds(30);
    // Claim the command first so reading it never blocks the launcher's next
    // atomic replace on Windows. A previous process's claim is never replayed.
    const auto file = dir_ / "cmd.reading";
    std::error_code ec;
    if (!claimed_) {
        std::filesystem::rename(dir_ / "cmd.json", file, ec);
        if (ec) {
            if (ec != std::errc::no_such_file_or_directory) input_error_ = "cannot claim cmd.json";
            return;
        }
        claimed_ = true;
    }
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) {
        if (!std::filesystem::exists(file, ec) && !ec) claimed_ = false;
        input_error_ = "cannot read cmd.json";
        return;
    }
    const auto size = static_cast<std::streamoff>(in.tellg());
    std::string text;
    if (size > 0 && size <= 65536) {
        text.resize(static_cast<std::size_t>(size));
        if (!in.seekg(0).read(text.data(), size)) text.clear();
    }
    in.close();
    std::filesystem::remove(file, ec);
    claimed_ = false;
    Command cmd;
    if (!Reader(text).parse(cmd)) {
        input_error_ = "invalid cmd.json";
        return;
    }
    if (cmd.seq <= seq_ || cmd.seq <= pending_.seq) return;
    input_error_.clear();
    if (cmd.cmd == "quit") {
        quit_ = true;
        seq_ = cmd.seq;
    }
    pending_ = std::move(cmd);
}

bool Control::closing() {
    read_command();
    return quit_;
}

bool Control::poll(Command &cmd) {
    read_command();
    if (!pending_.seq) return false;
    cmd = std::exchange(pending_, Command{});
    seq_ = cmd.seq;
    return true;
}

void Control::status(const std::string &phase, std::uint64_t frame, int wins1, int wins2, int ping,
                     const std::string &error, const std::string &match, const std::string &netcode, int delay) {
    if (!enabled()) return;
    const auto now = std::chrono::steady_clock::now();
    const auto head = "{\"ctl\":1,\"seq\":" + std::to_string(seq_) + ",\"phase\":" + quote(phase)
        + ",\"state\":" + quote(phase) + ",\"match\":" + quote(match) + ",\"session\":" + quote(match)
        + ",\"error\":" + quote(error.empty() ? input_error_ : error)
        + ",\"wins\":[" + std::to_string(wins1) + "," + std::to_string(wins2) + "]"
        + (netcode.empty() ? std::string{} : ",\"netcode\":" + quote(netcode) + ",\"delay\":" + std::to_string(delay))
        + (graphics_.empty() ? std::string{} : ",\"graphics\":" + quote(graphics_));
    if (head == last_status_ && now < next_write_) return;
    const auto body = head + ",\"frame\":" + std::to_string(frame) + ",\"ping\":" + std::to_string(ping) + "}\n";
    // Windows readers can briefly prevent replacement. Retry on the next poll.
    const bool status_ok = replace_file(dir_ / "status.json", body);
    const bool state_ok = replace_file(dir_ / "state.json", body);
    if (status_ok && state_ok) {
        last_status_ = head;
        next_write_ = now + std::chrono::milliseconds(250);
    }
}

}
