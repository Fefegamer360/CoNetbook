#pragma once

#include <cstdint>
#include <unordered_set>
#include <vector>
#include "../protocol/Protocol.h"

namespace conetbook {
namespace input {

// Tracks active pressed keys & mouse buttons to prevent stuck keys on disconnect/focus loss.
class InputStateTracker {
public:
    void onKeyDown(uint32_t keyCode) { pressedKeys_.insert(keyCode); }
    void onKeyUp(uint32_t keyCode) { pressedKeys_.erase(keyCode); }
    void onMouseDown(uint8_t btn) { pressedButtons_.insert(btn); }
    void onMouseUp(uint8_t btn) { pressedButtons_.erase(btn); }

    bool isKeyPressed(uint32_t keyCode) const {
        return pressedKeys_.find(keyCode) != pressedKeys_.end();
    }

    size_t pressedCount() const { return pressedKeys_.size() + pressedButtons_.size(); }

    // Generates release events for every currently held key/button and clears state.
    std::vector<protocol::InputEventPayload> releaseAll() {
        std::vector<protocol::InputEventPayload> events;
        events.reserve(pressedKeys_.size() + pressedButtons_.size());
        for (uint32_t vk : pressedKeys_) {
            protocol::InputEventPayload ev{};
            ev.eventType = protocol::INPUT_KEY_UP;
            ev.keyCode = vk;
            events.push_back(ev);
        }
        for (uint8_t btn : pressedButtons_) {
            protocol::InputEventPayload ev{};
            ev.eventType = protocol::INPUT_MOUSE_UP;
            ev.button = btn;
            events.push_back(ev);
        }
        pressedKeys_.clear();
        pressedButtons_.clear();
        return events;
    }

private:
    std::unordered_set<uint32_t> pressedKeys_;
    std::unordered_set<uint8_t> pressedButtons_;
};

} // namespace input
} // namespace conetbook
