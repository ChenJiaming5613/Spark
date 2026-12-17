#pragma once

#include <cstdint>

typedef union SDL_Event SDL_Event;

namespace spark::event {
class InputTracker;
}

namespace spark::application {

// Translates one native SDL3 event into normalized spark::event events and
// feeds them to the tracker. Window/focus/resize/close are delivered too.
// Returns false only for a quit/close request.
bool TranslateSdlEvent(const SDL_Event& event, event::InputTracker& tracker, uint32_t width, uint32_t height, uint32_t ourWindowId);

}  // namespace spark::application
