// SPDX-License-Identifier: GPL-3.0-or-later
/* Optional observation of a current Yandex road sign. WOCG's manoeuvre
 * and Guidance.finalDestinationInfo do not supply it. The scene switch
 * opts in. A desired scene URL alone is never evidence of a limit. */
#ifndef WOC_CARD_LIMIT_H
#define WOC_CARD_LIMIT_H

#include <stdint.h>
#include <string>

namespace woc {

class CardLimit {
public:
    CardLimit(const std::string &scene, const std::string &fifo);
    /* Monotonic time for expiry, wall clock only for comparing the
     * producer's capture time. True on a change to the visible number. */
    bool update(bool eligible, int64_t now_ms, int64_t wall_ms);
    unsigned value() const { return kmh_; }
    const char *reason() const { return reason_; }

private:
    bool show(unsigned value, const char *reason);
    std::string scene_, file_;
    const char *reason_ = "inactive";
    unsigned kmh_ = 0;
    bool active_ = false, enabled_ = false;
    int64_t next_ = 0, check_scene_ = 0, since_ = 0, deadline_ = 0, last_ = 0, future_ = 0;
};

}  // namespace woc

#endif
