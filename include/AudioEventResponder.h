#ifndef SIMPLE_PLAYBACK_AUDIO_EVENT_RESPONDER_H
#define SIMPLE_PLAYBACK_AUDIO_EVENT_RESPONDER_H

#include <EventResponder.h>

namespace newdigate {

class AudioEventResponder : public EventResponder
{
    static uint8_t active_flags_copy;
    static int disableCount;
    static bool forceResponse;
    bool _isPolled = 0;
    AudioEventResponder* _aprev = nullptr;
    AudioEventResponder* _anext = nullptr;

    struct triggeredList { AudioEventResponder* first, *last; };
    static triggeredList pollList;

    void addToList(void)
    {
        triggeredList& list = pollList;
        if (list.first == nullptr) {
            list.first = this;
            _aprev = nullptr;
        } else {
            _aprev = list.last;
            _aprev->_anext = this;
        }
        list.last = this;
        _anext = nullptr;
    }

    void removeFromList(void)
    {
        triggeredList& list = pollList;
        // Safety: check we're actually in the list
        if (list.first != this && _aprev == nullptr && _anext == nullptr)
            return;

        if (list.first == this)
            list.first = _anext;
        if (list.last == this)
            list.last = _aprev;
        if (nullptr != _anext)
            _anext->_aprev = _aprev;
        if (nullptr != _aprev)
            _aprev->_anext = _anext;
        _aprev = nullptr;
        _anext = nullptr;
    }

public:
    static void disableResponse(void)
    {
        if (0 == disableCount) {
            active_flags_copy = yield_active_check_flags;
            if (!forceResponse)
                yield_active_check_flags &= ~YIELD_CHECK_EVENT_RESPONDER;
        }
        disableCount++;
    }

    static void enableResponse(void)
    {
        disableCount--;
        if (disableCount <= 0) {
            if (!forceResponse)
                yield_active_check_flags |= active_flags_copy;
            disableCount = 0;
        }
    }

    static void updateResponse(void)
    {
        active_flags_copy |= yield_active_check_flags & YIELD_CHECK_EVENT_RESPONDER;
        if (disableCount > 0 && !forceResponse)
            yield_active_check_flags &= ~YIELD_CHECK_EVENT_RESPONDER;
    }

    static void setForceResponse(bool force) { forceResponse = force; }
    static bool getForceResponse(void) { return forceResponse; }

    void attachPolled(EventResponderFunction function)
    {
        detach();
        bool irq = disableInterrupts();
        _function = function;
        _type = EventTypeImmediate;
        _isPolled = true;
        enableInterrupts(irq);
    }

    void detach(void)
    {
        if (_isPolled) {
            _isPolled = false;
            _type = EventTypeDetached;
            bool irq = disableInterrupts();
            removeFromList();
            _triggered = false;
            enableInterrupts(irq);
        } else {
            EventResponder::detach();
        }
    }

    void triggerEvent(int status = 0, void *data = nullptr)
    {
        if (_isPolled) {
            bool irq = disableInterrupts();
            _status = status;
            _data = data;
            if (!_triggered) {
                addToList();
                _triggered = true;
            }
            enableInterrupts(irq);
        } else {
            EventResponder::triggerEvent(status, data);
        }
        if (EventTypeDetached == _type)
            _triggered = false;
    }

    void _runPolled(void)
    {
        bool irq = disableInterrupts();
        removeFromList();
        _triggered = false;
        enableInterrupts(irq);
        if (_function)
            (*(_function))(*((EventResponder*) this));
    }

    static int runPolled(void)
    {
        int result = -1;
        AudioEventResponder* toRun = (AudioEventResponder*) pollList.first;
        if (toRun != nullptr) {
            toRun->_runPolled();
            result = 0;
        }
        return pollList.first == nullptr ? result : 1;
    }

protected:
    static bool disableInterrupts() {
#if !defined(BUILD_FOR_LINUX)
        uint32_t primask;
        __asm__ volatile("mrs %0, primask\n" : "=r" (primask)::);
        __disable_irq();
        return (primask == 0) ? true : false;
#else
        return false;
#endif
    }
    static void enableInterrupts(bool doit) {
        if (doit) __enable_irq();
    }
};

// Static member definitions
inline uint8_t AudioEventResponder::active_flags_copy;
inline int AudioEventResponder::disableCount;
inline AudioEventResponder::triggeredList AudioEventResponder::pollList;
inline bool AudioEventResponder::forceResponse;

} // namespace newdigate

#endif
