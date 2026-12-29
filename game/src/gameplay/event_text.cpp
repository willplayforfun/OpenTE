#include "gameplay/event_text.h"

#include <array>
#include <utility>

namespace opente::gameplay {

namespace {

/// Puts `values[N - 1]` in place of each `[N:what it is]` in `text`.
std::string filled(const std::string& text, const std::array<std::string, 3>& values) {
    std::string out;
    std::size_t from = 0;
    while (from < text.size()) {
        const std::size_t open = text.find('[', from);
        const std::size_t close =
            open == std::string::npos ? std::string::npos : text.find(']', open);
        if (close == std::string::npos) break;
        const int number = text[open + 1] - '1';
        out.append(text, from, open - from);
        if (number >= 0 && number < static_cast<int>(values.size()))
            out += values[static_cast<std::size_t>(number)];
        else
            out.append(text, open, close - open + 1);
        from = close + 1;
    }
    out.append(text, from, std::string::npos);
    return out;
}

std::string title(const data::DataRegistry& registry, const sim::ActiveEvent& event,
                  const std::string& episode_id) {
    if (!event.record.empty())
        for (const data::HistoricalEvent& record :
             registry.episode(episode_id).historical_events)
            if (record.id == event.record) return record.name;
    return registry.event(event.type).name;
}

}  // namespace

std::string event_icon(const std::string& type) { return "ui.d_ui.even." + type; }

std::string small_event_icon(const std::string& type) { return "ui.d_ui.even.half." + type; }

std::string event_description(const data::DataRegistry& registry,
                              const sim::ActiveEvent& event) {
    return filled(registry.text("even.desc." + event.type, ""), event.names);
}

std::string event_message(const data::DataRegistry& registry, const sim::EventNotice& notice,
                          const std::string& episode_id) {
    const sim::ActiveEvent& event = notice.event;
    const std::string kind = notice.started ? "even.desc." : "even.fini.";
    std::array<std::string, 3> names = event.names;
    // A shortage's end names the good before the region.
    if (!notice.started && event.type == "shor") std::swap(names[0], names[1]);
    const std::string body = filled(registry.text(kind + event.type, ""), names);
    if (body.empty()) return "";
    return filled(registry.text(kind + "_bcm", "[1] - [2]"),
                  {title(registry, event, episode_id), body, ""});
}

}  // namespace opente::gameplay
