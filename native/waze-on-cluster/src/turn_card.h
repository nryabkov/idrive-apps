// SPDX-License-Identifier: GPL-3.0-or-later
/* The turn card: the next manoeuvre (an arrow, the distance to it and the
 * road it leads to) as a small RGBA picture drawn over the cluster map
 * (MapFeed::set_card), below the phone's own UI or over the top of it, as
 * turn_card_setting.h says.
 *
 * The card is turn_card_width(m) x kTurnCardH, straight alpha: a dark plate,
 * the arrow in its left square, the distance on the first line and the road
 * on the second. With an arrival time, a segment of its own at the right,
 * after a thin grey divider: the time in the distance's bold over the time
 * left in grey; the text left of it ends before the divider. Below the
 * arrow it is compact, kTurnCardCompactH high: the arrow smaller and the
 * distance and road side by side on one line, the segment at its end (the
 * time left after the time only where some of the road still fits). The
 * arrows are drawn as BMW's own are: a heavy white way to go, the roads not
 * taken grey, a right-hand kind the mirror of its left-hand one. The text
 * is antialiased Roboto (card_font.h), accents and all; a line that does
 * not fit ends in an ellipsis. */
#ifndef WOC_TURN_CARD_H
#define WOC_TURN_CARD_H

#include <stdint.h>
#include <string>
#include <vector>

namespace woc {

const unsigned kTurnCardW = 360, kTurnCardH = 56, kTurnCardCompactH = 34;
/* Where the card goes in the 1088x480 map, by its top-left corner: centred
 * on the part the cluster shows in full (x 306-782). On photos of a car's
 * cluster (iDrive 7, Google Maps over CarPlay, 2026-11-21) the map shows
 * from its top row down to about y 453 in the middle, the phone's position
 * arrow's circle spans about y 336-386 and the street name the phone writes
 * under it about y 389-415. Bottom is the compact card, between that name
 * and where the cluster's frame ends the map: a two-line card there (at
 * 392) covered the name, and at 344 the arrow. Top is near the map's top
 * edge: at the top of the phone's safe area (y 72) some 70 rows of map
 * showed above the card. */
const int kTurnCardX = 364, kTurnCardBottomY = 418, kTurnCardTopY = 16;

struct Maneuver {
    enum Kind {
        None,   /* no manoeuvre: no card */
        Straight,
        SlightLeft,
        Left,
        SharpLeft,
        SlightRight,
        Right,
        SharpRight,
        UTurn,        /* back over the left, as where traffic keeps right */
        UTurnRight,   /* back over the right, as where traffic keeps left */
        KeepLeft,     /* a fork's left branch, the right one grey */
        KeepRight,
        ExitLeft,     /* off a motorway to the left, the motorway grey */
        ExitRight,
        Roundabout,   /* the ring, and its exit at exit_deg */
        Arrive,       /* the destination: a flag */
        ArriveLeft,   /* the destination on the left of the road */
        ArriveRight,
        Other,  /* a manoeuvre whose arrow is not known (route_box.h): a plain mark */
    };
    Kind kind = None;
    /* Roundabout: where its exit leads, in degrees clockwise from straight
     * ahead (-90 left, 0 straight on, 90 right, 180 back), driven round
     * anticlockwise as where traffic keeps right */
    int exit_deg = 0;
    std::string distance;   /* as shown: "200 m" */
    std::string road;       /* the road after the manoeuvre, or its description */
    std::string arrival;    /* the arrival time at the destination, "HH:MM"; "" none */
    std::string remaining;  /* the time left to it, "12 min", "1 h 05"; only with arrival */

    std::string trip_distance; /* formatted distance to the final destination, separate from the turn */
    unsigned limit_kmh = 0;    /* a current observed road sign only, 0 when unknown */

    bool operator==(const Maneuver &o) const
    {
        return kind == o.kind && exit_deg == o.exit_deg && distance == o.distance && road == o.road &&
               arrival == o.arrival && remaining == o.remaining && trip_distance == o.trip_distance &&
               limit_kmh == o.limit_kmh;
    }
    bool operator!=(const Maneuver &o) const { return !(*this == o); }
};

/* The kind by its name on the control socket ("straight", "slight_left",
 * "left", "sharp_left", "slight_right", "right", "sharp_right", "uturn",
 * "uturn_right", "keep_left", "keep_right", "exit_left", "exit_right",
 * "roundabout", "arrive", "arrive_left", "arrive_right", "other", "none");
 * false for another name. */
bool maneuver_kind(const std::string &name, Maneuver::Kind *out);

/* Keep the original frame without trip details. Extra width stays inside
 * x 306..782, centred at 544, at the same height and clear of the street
 * label. A changing number alone never resizes the layer. */
inline bool has_limit(const Maneuver &m) { return m.limit_kmh >= 5 && m.limit_kmh <= 200; }
inline unsigned turn_card_width(const Maneuver &m)
{
    return !m.trip_distance.empty() || has_limit(m) ? 448u : kTurnCardW;
}
inline int turn_card_x(const Maneuver &m)
{
    return kTurnCardX - (int)(turn_card_width(m) - kTurnCardW) / 2;
}

/* Straight RGBA, turn_card_width(m) columns and kTurnCardH rows, or
 * kTurnCardCompactH rows in compact mode. */
void render_turn_card(const Maneuver &m, std::vector<uint8_t> *rgba, bool compact = false);

}  // namespace woc

#endif
