// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include "card_limit.h"

using namespace woc;

static int failures;

static void ok(const char *label, bool pass)
{
    std::printf("%-4s %s\n", pass ? "ok" : "FAIL", label);
    if (!pass)
        ++failures;
}

int main()
{
    char dir[] = "/tmp/woc-card-limit-XXXXXX";
    if (!mkdtemp(dir))
        return 2;
    const std::string root = dir, scene = root + "/scene.json", sample = root + "/carplay-limit.json";
    const std::string yes = "{\"showSpeedLimit\":true,\"showETA\":true}";
    auto save = [](const std::string &path, const std::string &data) {
        std::ofstream out(path);
        out << data << '\n';
        out.close();
        return out.good() && chmod(path.c_str(), 0600) == 0;
    };
    constexpr int64_t start = 1800000000000;
    auto frame = [&](int64_t when, int kmh) {
        return save(sample, "{\"source\": \"yandex-carplay\", \"kmh\": " + std::to_string(kmh) +
                            ", \"observedAt\": " + std::to_string(start + when) + "}");
    };
    CardLimit limit(scene, root + "/alt.h264");
    auto state = [&](bool active, int64_t ms, unsigned value, const char *why, bool change) {
        return limit.update(active, ms, start + ms) == change && limit.value() == value && limit.reason() == std::string(why);
    };
    ok("no preference: off", state(true, 0, 0, "off", false));
    ok("no sign from a scene request", save(scene, yes) && state(true, 1000, 0, "absent", false));
    ok("no sample from before route", frame(999, 60) && state(true, 1250, 0, "old_route", false));
    ok("fresh 60", frame(1300, 60) && state(true, 1500, 60, "observed", true));
    ok("same sample unchanged", state(true, 1750, 60, "observed", false));
    ok("fresh 110", frame(1950, 110) && state(true, 2000, 110, "observed", true));
    ok("one ms before expiry", state(true, 4949, 110, "observed", false));
    ok("expires at capture + 3 s even between polls", state(true, 4950, 0, "expired", true));
    ok("expired sample does not redraw", state(true, 5250, 0, "expired", false));
    ok("future sample rejected", frame(8000, 60) && state(true, 5500, 0, "future", false));
    ok("camera value rejected", save(sample, "{\"source\":\"camera\",\"kmh\":60,\"observedAt\":1800000005750}") &&
       state(true, 5750, 0, "wrong_source", false));
    ok("wrong speed rejected", frame(6000, 255) && state(true, 6000, 0, "invalid_sample", false));
    ok("out-of-order sample rejected", frame(1950 - 1, 50) && state(true, 6250, 0, "old_route", false));
    ok("another fresh value", frame(6400, 50) && state(true, 6500, 50, "observed", true));
    ok("malformed file removes stale sign", save(sample, "{bad") && state(true, 6750, 0, "malformed", true));
    ok("duplicated field rejected", save(sample, "{\"source\":\"yandex-carplay\",\"kmh\":50,\"kmh\":60,\"observedAt\":1800000006900}") &&
       state(true, 7000, 0, "malformed", false));
    ok("fresh after bad input", frame(7200, 80) && state(true, 7250, 80, "observed", true));
    ok("inactive, frozen or provider changed: immediately clear", state(false, 7260, 0, "inactive", true));
    ok("old route still in file", state(true, 7290, 0, "old_route", false));
    ok("fresh after route change", frame(7550, 60) && state(true, 7550, 60, "observed", true));
    ok("switch off removes sign", save(scene, "{}") && state(true, 8550, 0, "off", true));
    ok("switch on needs fresh input", save(scene, yes) && state(true, 9550, 0, "old_route", false));
    ok("no sign from another user's writable file", frame(9800, 80) && chmod(sample.c_str(), 0666) == 0 &&
       state(true, 9800, 0, "unsafe_file", false));
    ok("recover from permissions", frame(10000, 50) && state(true, 10050, 50, "observed", true));
    ok("removing sample removes sign", unlink(sample.c_str()) == 0 && state(true, 10300, 0, "absent", true));
    ok("symlink not followed", symlink(scene.c_str(), sample.c_str()) == 0 &&
       state(true, 10550, 0, "unreadable", false));
    ok("FIFO nonblocking and ignored", unlink(sample.c_str()) == 0 && mkfifo(sample.c_str(), 0600) == 0 &&
       state(true, 10800, 0, "unsafe_file", false));
    ok("oversized ignored", unlink(sample.c_str()) == 0 && save(sample, std::string(4096, '0')) &&
       state(true, 11050, 0, "unsafe_file", false));
    ok("fresh after rejection", frame(11300, 70) && state(true, 11300, 70, "observed", true));
    ok("monotonic TTL even when wall clock stops", limit.update(true, 14300, start + 11300) && !limit.value());
    ok("cannot revive same sample", !limit.update(true, 14550, start + 11300) && !limit.value());
    ok("future sample arriving during a clock correction", frame(15100, 50) && state(true, 14800, 0, "future", false));
    ok("future sample never becomes live by waiting", state(true, 15100, 0, "future", false));
    ok("quoted speeds are not numbers", save(sample, "{\"source\":\"yandex-carplay\",\"kmh\":\"60\",\"observedAt\":1800000015300}") &&
       state(true, 15400, 0, "malformed", false));
    ok("quoted true is not opt-in", save(scene, "{\"showSpeedLimit\":\"true\"}") &&
       state(true, 16400, 0, "scene_error", false));
    ok("malformed opt-in cannot be used", save(scene, "{\"showSpeedLimit\":true,}") &&
       state(true, 17400, 0, "scene_error", false));
    ok("scene keys may have line breaks and any order", save(scene, "{\r\n\"showETA\":true,\n\"showCompass\":true, "
       "\"maneuverLayout\":true, \"showSpeedLimit\":true\n}") && frame(18400, 60) &&
       state(true, 18400, 60, "observed", true));
    ok("new sample already in file at expiry", frame(21398, 90) && state(true, 21400, 90, "observed", true));
    ok("one observation may not change its number", frame(21398, 50) && state(true, 21650, 0, "replaced", true));
    ok("malformed record with trailing bytes", save(sample, "{}garbage") && state(true, 21900, 0, "malformed", false));
    ok("cleanup", unlink(sample.c_str()) == 0 && unlink(scene.c_str()) == 0 && rmdir(dir) == 0);
    return failures ? 1 : 0;
}
