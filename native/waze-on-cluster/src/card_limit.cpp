// SPDX-License-Identifier: GPL-3.0-or-later
#include "card_limit.h"

#include <cerrno>
#include <fcntl.h>
#include <map>
#include <sys/stat.h>
#include <unistd.h>

namespace woc {
namespace {

const int64_t kMaxAgeMs = 3000;

/* These producers write two tiny, flat JSON objects. The socket command
 * decoder intentionally accepts quoted numbers and uses LF as a frame
 * delimiter. Both files end in LF and their value types must be exact. */
bool record(const std::string &text, bool scene, std::map<std::string, std::string> *fields)
{
    size_t i = 0;
    auto space = [&]() {
        while (i < text.size() && (text[i] == ' ' || text[i] == '\t' || text[i] == '\r' || text[i] == '\n'))
            ++i;
    };
    auto token = [&](char ch) {
        space();
        if (i >= text.size() || text[i] != ch)
            return false;
        ++i;
        return true;
    };
    auto word = [&](std::string &s) {
        if (!token('"'))
            return false;
        const size_t start = i;
        while (i < text.size() && ((text[i] >= 'a' && text[i] <= 'z') ||
                                   (text[i] >= 'A' && text[i] <= 'Z') || text[i] == '-'))
            ++i;
        if (i == start || i >= text.size() || text[i] != '"')
            return false;
        s = text.substr(start, i - start);
        ++i;
        return true;
    };
    fields->clear();
    if (!token('{'))
        return false;
    if (!token('}')) {
        do {
            std::string key, value;
            if (!word(key) || !token(':') || fields->count(key))
                return false;
            space();
            if (scene) {
                if ((key != "showSpeedLimit" && key != "showCompass" && key != "showETA" &&
                     key != "maneuverLayout" && key != "fullCluster") ||
                    text.compare(i, 4, "true") != 0)
                    return false;
                i += 4;
                value = "true";
            } else if (key == "source") {
                if (!word(value))
                    return false;
            } else {
                if (key != "kmh" && key != "observedAt")
                    return false;
                const size_t start = i;
                while (i < text.size() && text[i] >= '0' && text[i] <= '9')
                    ++i;
                if (i == start)
                    return false;
                value = text.substr(start, i - start);
            }
            fields->emplace(key, value);
        } while (token(','));
        if (!token('}'))
            return false;
    }
    space();
    // Match cluster_scene.js. Full is a layout, never an independent opt-in.
    // The four hints and the layout must all be present, unique and true.
    if (scene && fields->count("fullCluster") && fields->size() != 5)
        return false;
    return i == text.size();
}

/* Only a small regular file from the service or root. Do not follow a
 * symlink, block on a FIFO, read a profile, or log the payload. */
const char *read_fields(const std::string &path, bool scene, std::map<std::string, std::string> *fields)
{
    const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0)
        return errno == ENOENT ? "absent" : "unreadable";
    struct stat st;
    char data[256];
    const bool safe = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && (st.st_uid == geteuid() || st.st_uid == 0) &&
                      !(st.st_mode & 0022) && st.st_size > 0 && st.st_size < (off_t)sizeof data;
    const ssize_t len = safe ? read(fd, data, sizeof data) : -1;
    close(fd);
    if (!safe)
        return "unsafe_file";
    if (len != st.st_size)
        return "read_failed";
    return record(std::string(data, (size_t)len), scene, fields) ? nullptr : "malformed";
}

int64_t decimal(const std::string &s)
{
    if (s.empty() || s.size() > 15 || s[0] == '0')
        return 0;
    int64_t result = 0;
    for (char c : s) {
        if (c < '0' || c > '9')
            return 0;
        result = result * 10 + c - '0';
    }
    return result;
}

}  // namespace

CardLimit::CardLimit(const std::string &scene, const std::string &fifo) : scene_(scene)
{
    const size_t slash = fifo.find_last_of('/');
    if (slash != std::string::npos && slash > 0 && fifo[0] == '/')
        file_ = fifo.substr(0, slash + 1) + "carplay-limit.json";
}

bool CardLimit::show(unsigned value, const char *reason)
{
    const bool changed = value != kmh_;
    kmh_ = value;
    reason_ = reason;
    return changed;
}

bool CardLimit::update(bool eligible, int64_t now, int64_t wall)
{
    if (!eligible || file_.empty() || wall <= 0) {
        active_ = enabled_ = false;
        return show(0, "inactive");
    }
    if (!active_) {
        active_ = true;
        last_ = deadline_ = 0;
        check_scene_ = next_ = now;
    }
    /* A repeated read of the same sample cannot extend its deadline.
     * Never hold a sign through a clock jump, even between file reads. */
    if (kmh_ && (now >= deadline_ || wall < last_ || wall - last_ >= kMaxAgeMs)) {
        if (wall < last_) {
            future_ = last_;
            return show(0, "expired");
        }
        /* Read a replacement now, so a newer valid observation already
         * in the file is not blanked for a frame at the old deadline. */
        next_ = now;
    }
    if (now < next_)
        return false;
    next_ = now + 250;
    std::map<std::string, std::string> fields;
    if (now >= check_scene_) {
        check_scene_ = now + 1000;
        const char *err = read_fields(scene_, true, &fields);
        if (err || fields["showSpeedLimit"] != "true") {
            enabled_ = false;
            return show(0, err && std::string(err) != "absent" ? "scene_error" : "off");
        }
        if (!enabled_)
            since_ = wall;
        enabled_ = true;
    }
    if (!enabled_)
        return false;

    const char *err = read_fields(file_, false, &fields);
    if (err)
        return show(0, err);
    if (fields.size() != 3 || fields["source"] != "yandex-carplay")
        return show(0, "wrong_source");
    const int64_t value = decimal(fields["kmh"]), at = decimal(fields["observedAt"]);
    if (value < 5 || value > 200 || !at)
        return show(0, "invalid_sample");
    if (at > wall || at == future_) {
        /* Do not start showing this same observation when time catches up. */
        future_ = at;
        return show(0, "future");
    }
    if (at < since_ || at < last_)
        return show(0, "old_route");
    if (wall - at >= kMaxAgeMs || (at == last_ && now >= deadline_))
        return show(0, "expired");
    if (at == last_ && (unsigned)value != kmh_)
        return show(0, "replaced");
    if (at != last_) {
        last_ = at;
        deadline_ = now + (kMaxAgeMs - (wall - at));
    }
    return show((unsigned)value, "observed");
}

}  // namespace woc
