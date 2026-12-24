#pragma once

#include "levels/Level.h"
#include "shaders/lettering.h"
#include "shaders/shared.h"

#include <array>
#include <string_view>

namespace terminal {
// The sector sign supplies the first heading. The second page is the operator's side of the report.
struct Report {
    std::string_view status, detail, heading, note, end;

    consteval Report(std::string_view a, std::string_view b, std::string_view c, std::string_view d, std::string_view e)
        : status(a), detail(b), heading(c), note(d), end(e) {
        for (auto line : {a, b, c, d, e}) {
            if (line.empty() || line.size() > gpu::kTerminalColumns)
                throw "Terminal line does not fit";
            for (unsigned char ch : line) {
                if (ch < ' ' || ch > 'Z')
                    throw "Invalid terminal character";
                auto bits = lettering::glyphs[ch - ' '];
                if (ch != ' ' && !(bits.x | bits.y))
                    throw "Missing terminal glyph";
            }
        }
    }
};

inline Report report(int id, unsigned station) {
    const Sector &room = sectors[id];
    // The first desk has a report on what the room is for, as on its sign.
    if (station == 0) {
        const auto name = room.name;
        if (name == "VENTILATION")
            return {"INTAKE FAN STOPPED", "AIRFLOW REVERSED", "SERVICE LOG", "SOMETHING IS MOVING", "UP THE DUCT."};
        if (name == "WATCH HALL")
            return {"PATROL 04 OVERDUE", "LAST CALL  02:16", "RADIO LOG  02:19", "THEY CALLED AGAIN.", "ALL IN ONE VOICE."};
        if (name == "FREIGHT LOFT" || name == "CARGO DEPOT")
            return {"CRATE 17 ON HOLD", "WEIGHT UP 38 KG", "DOCK LOG", "SEAL IS INTACT.", "WEIGH IT AGAIN."};
        if (name == "STRONGROOM")
            return {"INNER SEAL INTACT", "MOTION INSIDE", "SECURITY LOG", "WE EMPTIED THE ROOM", "BEFORE WE SEALED IT."};
        if (name == "TRANSFER DOCK")
            return {"LAST FERRY  03:10", "CREW ABOARD  0", "DOCK LOG  03:12", "SOMEONE ON BOARD", "RANG THE BELL."};
        if (name == "WORKSHOP")
            return {"TOOL CHECK  18/19", "HAND DRILL MISSING", "NIGHT SHIFT", "LISTEN FOR IT WHEN", "THE MOTORS STOP."};
        if (name == "WATER TREATMENT" || name == "CISTERN")
            return {"FILTER 2 BLOCKED", "SAMPLE REJECTED", "LAB REPORT", "THOSE ARE TEETH.", "CHECK THE INTAKE."};
        if (name == "STACKS")
            return {"SHELF 6 / BOX 14", "RETURNED UNOPENED", "CLERK NOTE", "THE BOX WAS EMPTY", "WHEN I SENT IT."};
        if (name == "CROSS GALLERY")
            return {"BEAM 3 TRIPPED", "NO IMAGE ON TAPE", "CAMERA TEST", "I WALKED THROUGH.", "IT RECORDED ME."};
    }

    // Additional desks carry dispatches from elsewhere on the same level.
    static constexpr Report dispatches[][3] = {
        {{"LAB FEED LOST", "LAST FRAME  02:16", "SECURITY LOG", "THE GLASS BROKE", "FROM THE INSIDE."},
         {"KEYCARD SCAN  02:17", "BADGE B-14 ACCEPTED", "DUTY LOG", "I STILL HAVE B-14", "IN MY POCKET."},
         {"INTAKE ALERT", "GRATE 4 DISLODGED", "DIVE LOG", "THE POOL GOES DEEPER", "THAN THE PLANS SHOW."}},
        {{"FURNACE 2 AT HEAT", "FUEL VALVE CLOSED", "FOREMAN LOG", "IT HAS BEEN BURNING", "FOR SIX DAYS."},
         {"CASTING RUN  41", "MOULD SPLIT OPEN", "POUR LOG", "THE IRON SET BEFORE", "IT HIT THE FLOOR."},
         {"MINE BELL  3 RINGS", "CAGE AT BOTTOM", "PIT LOG", "THE LAST CREW CAME", "UP AN HOUR AGO."}},
        {{"TOMB SEAL BROKEN", "NO TOOLS RECOVERED", "FIELD NOTE", "THE CHISEL MARKS", "ARE ON THE INSIDE."},
         {"RUBBING  12 OF 12", "NEW GLYPH FOUND", "SURVEY LOG", "THE LAST GLYPH IS", "OUR CAMP SIGN."},
         {"SANCTUM SURVEY", "13 PILLARS COUNTED", "FIELD NOTE", "THE PLAN SHOWS 12.", "COUNT THEM IN PAIRS."}},
        {{"DRILL DEPTH  804 M", "OPEN CAVITY BELOW", "DRILL LOG  04:10", "WE STOPPED AT 804.", "THE BIT KEPT GOING."},
         {"ICE CORE  07", "AIR POCKET FOUND", "SAMPLE LOG", "THE AIR INSIDE WAS", "STILL WARM."},
         {"RADIO CHECK  04:12", "ECHO DELAY  9 SEC", "RADIO LOG  04:13", "THE ECHO ANSWERED", "BEFORE I SPOKE."}},
        {{"CRYO BAY ALERT", "5 PODS OFFLINE", "MEDICAL LOG", "WE FOUND FIVE SETS", "OF WET FOOTPRINTS."},
         {"AIRLOCK CYCLE  31", "OUTER HATCH SHUT", "SUIT CHECK", "ALL SUITS ON RACKS.", "KNOCKING OUTSIDE."},
         {"ORBITAL TRACKING", "SECOND BEACON FOUND", "FLIGHT LOG", "IT FLIES OUR ORBIT", "ONE MINUTE AHEAD."}},
        {{"ASH SAMPLE  09", "HUMAN BONE FOUND", "FIELD LOG", "THE ASH IS FALLING", "UP FROM THE PITS."},
         {"FORGE AT REST", "HAMMER COUNT  0", "AUDIO LOG", "THE BEAT WE HEARD", "WAS A HEART."},
         {"THRONE SURVEY", "NO HEAT SIGNATURE", "FIELD LOG", "THE SEAT WAS WARM", "WHEN WE GOT THERE."}},
        {{"SPILLWAY GAUGE", "HIGH WATER MARK +3M", "FLOOD LOG", "THE MARK IS ABOVE", "THE TOP OF THE DAM."},
         {"PUMP 2 / VIBRATION", "3 KNOCKS PER CYCLE", "SERVICE LOG", "WE KNOCKED TWICE.", "IT KNOCKED TWICE."},
         {"INTAKE SAMPLE", "SALT WATER FOUND", "LAB NOTE", "THE NEAREST SEA IS", "600 KM FROM HERE."}},
        {{"FILE 08 MISSING", "LAST LOAN  1911", "LOAN RECORD", "THE SIGNATURE IS", "MINE."},
         {"INDEX ERROR", "ONE ENTRY TOO MANY", "CLERK NOTE", "MY NAME IS IN THE", "BOOK OF THE DEAD."},
         {"COPY 2 COMPLETE", "ORIGINAL FADED", "COPY ROOM", "THE INK MOVED FROM", "ONE PAGE TO ANOTHER."}},
        {{"BELL TOWER REPORT", "13 STROKES AT NOON", "WATCH LOG", "WE REMOVED THE ROPE", "LAST WINTER."},
         {"OUTER WARD", "NO BREACH IN WALL", "SENTRY LOG", "THE TRACKS BEGIN", "AT THE WALL."},
         {"WAR COUNCIL", "VOTE RECORDED  7-0", "COUNCIL MINUTES", "ONLY SIX OF US", "WERE PRESENT."}},
    };
    static_assert(std::size(dispatches) == kLevels);
    const auto &reports = dispatches[room.level];
    return reports[(id + station) % std::size(reports)];
}
} // namespace terminal
