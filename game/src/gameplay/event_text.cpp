#include "gameplay/event_text.h"

#include <utility>
#include <vector>

#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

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
    return ui::fill_placeholders(registry.text("even.desc." + event.type, ""),
                                 {event.names.begin(), event.names.end()});
}

std::string event_message(const data::DataRegistry& registry, const sim::EventNotice& notice,
                          const std::string& episode_id) {
    const sim::ActiveEvent& event = notice.event;
    const std::string kind = notice.started ? "even.desc." : "even.fini.";
    std::vector<std::string> names(event.names.begin(), event.names.end());
    // A shortage's end names the good before the region.
    if (!notice.started && event.type == "shor") std::swap(names[0], names[1]);
    const std::string body = ui::fill_placeholders(registry.text(kind + event.type, ""), names);
    if (body.empty()) return "";
    return ui::fill_placeholders(registry.text(kind + "_bcm", "[1] - [2]"),
                                 {title(registry, event, episode_id), body});
}

}  // namespace opente::gameplay
