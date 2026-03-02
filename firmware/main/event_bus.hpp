#pragma once

#include <functional>
#include <type_traits>
#include <vector>

// Generic synchronous event bus.
//
// IdT    — enum or integer type used as the event identifier.
// EventT — the event struct; must have a public field `id` of type IdT so that
//          post() can dispatch to the right subscribers.
//
// Usage:
//   using MyBus = EventBus<MyEventId, MyEvent>;
template<typename IdT, typename EventT>
class EventBus {
    static_assert(std::is_same_v<decltype(EventT::id), IdT>,
                  "EventT must have a public member 'id' of type IdT");
public:
    using Handler = std::function<void(const EventT &)>;

    void subscribe(IdT id, Handler h) {
        for (auto &s : subs_) {
            if (s.id == id) {
                s.handlers.push_back(std::move(h));
                return;
            }
        }
        subs_.push_back({id, {std::move(h)}});
    }

    void post(const EventT &e) {
        for (auto &s : subs_) {
            if (s.id == e.id) {
                for (auto &h : s.handlers) h(e);
            }
        }
    }

private:
    struct Slot {
        IdT                  id;
        std::vector<Handler> handlers;
    };
    std::vector<Slot> subs_;
};
