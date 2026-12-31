#include "scheduler.h"

void Scheduler::setSchedule(const Schedule& s, uint32_t fetchDay) {
    sched_ = s;
    fetchDay_ = fetchDay;
    hasSchedule_ = true;
}

void Scheduler::setFetchOk(bool ok) { fetchOk_ = ok; }
void Scheduler::setLastStop(uint32_t local) { lastStop_ = local; }

TickResult Scheduler::tick(uint32_t now, uint32_t mono) {
    TickResult r{};
    r.lastStop = lastStop_;

    // Đồng hồ lùi xa (vd. RTC chạy trước vài ngày rồi NTP chỉnh lại): handledUpTo_ chỉ tiến,
    // không kéo về thì mọi mốc bị chặn tới khi đồng hồ đuổi kịp.
    if (now + 86400 < handledUpTo_) handledUpTo_ = now;

    if (running_) {
        if (now >= stopAt_ || (uint32_t)(mono - monoStart_) >= runDur_) {
            return endRun(now, mono, runCapped_ ? Reason::Capped : Reason::Done);
        }
        r.pumpOn = true;
        // Mốc tới giờ khi bơm đang chạy phiên khác ⇒ bỏ, báo "busy" (mỗi tick tối đa 1 event).
        Candidate c;
        if (hasSchedule_ && findDue(now, false, c)) {
            handledUpTo_ = c.start;
            r.hasEvent = true;
            r.event = Event{c.start, EventType::Skipped, c.src, Reason::Busy};
        }
        return r;
    }

    if (!hasSchedule_) return r;

    Candidate c;
    if (!findDue(now, true, c)) return r;

    handledUpTo_ = c.start;
    if (restViolated(now, mono)) {
        r.hasEvent = true;
        r.event = Event{c.start, EventType::Skipped, c.src, Reason::Rest};
    } else {
        running_ = true;
        startActual_ = now;
        stopAt_ = c.start + c.cap;
        runDur_ = stopAt_ - now;
        monoStart_ = mono;
        runSource_ = c.src;
        runCapped_ = c.capped;
        r.pumpOn = true;
        r.hasEvent = true;
        r.event = Event{now, EventType::Start, c.src, Reason::None};
    }
    return r;
}

TickResult Scheduler::abort(uint32_t mono) {
    if (!running_) {
        TickResult r{};
        r.lastStop = lastStop_;
        return r;
    }
    uint32_t ran = mono - monoStart_;
    if (ran > runDur_) ran = runDur_;
    return endRun(startActual_ + ran, mono, Reason::Abort);
}

TickResult Scheduler::toggleManual(uint32_t now, uint32_t mono) {
    if (running_) return endRun(now, mono, Reason::Manual);
    // Mốc đã tới giờ trước lúc bật tay đều đã được tick (mỗi giây) xử lý; đánh dấu để kiểm tra
    // "busy" không quét lại mốc cũ (vd. ngay sau boot handledUpTo_ = 0 ⇒ mốc hôm qua).
    if (handledUpTo_ < now) handledUpTo_ = now;
    running_ = true;
    startActual_ = now;
    stopAt_ = now + kHardCap;
    runDur_ = kHardCap;
    monoStart_ = mono;
    runSource_ = Source::Manual;
    runCapped_ = true;  // phiên tay không có duration ⇒ hết kHardCap là bị cắt
    TickResult r{};
    r.lastStop = lastStop_;
    r.pumpOn = true;
    r.hasEvent = true;
    r.event = Event{now, EventType::Start, Source::Manual, Reason::None};
    return r;
}

TickResult Scheduler::endRun(uint32_t stop, uint32_t mono, Reason reason) {
    running_ = false;
    lastStop_ = stop;
    haveRunStop_ = true;
    monoLastStop_ = mono;
    TickResult r{};
    r.hasEvent = true;
    r.event = Event{stop, EventType::Stop, runSource_, reason};
    r.lastStopChanged = true;
    r.lastStop = stop;
    return r;
}

bool Scheduler::findDue(uint32_t now, bool requireOpen, Candidate& best) const {
    const uint32_t today = now / 86400;
    bool found = false;
    // Hôm qua (mốc qua 0h) và hôm nay; chọn absStart nhỏ nhất trong (handledUpTo_, now].
    for (int back = 1; back >= 0; back--) {
        if (back == 1 && today == 0) continue;
        const uint32_t day = today - back;
        Source src;
        const Line* line = lineForDay(day, src);
        if (!line) continue;
        for (uint8_t i = 0; i < line->n; i++) {
            const Entry& e = line->e[i];
            const uint32_t absStart = day * 86400 + e.start;
            const uint32_t capDur = e.duration > kHardCap ? kHardCap : e.duration;
            if (absStart > now || absStart <= handledUpTo_) continue;
            if (requireOpen && now >= absStart + capDur) continue;
            if (found && absStart >= best.start) continue;
            found = true;
            best.start = absStart;
            best.cap = capDur;
            best.src = src;
            best.capped = e.duration > kHardCap;
        }
    }
    return found;
}

const Line* Scheduler::lineForDay(uint32_t day, Source& src) const {
    src = Source::Normal;
    const Line* line = &sched_.line1;
    if (fetchDay_ == day) {
        if (sched_.l2 == Line2State::Present) {
            line = &sched_.line2;
            src = Source::Today;
        } else if (sched_.l2 == Line2State::Empty) {
            return nullptr;
        }
    }
    if (!fetchOk_) src = Source::Failsafe;
    return line;
}

bool Scheduler::restViolated(uint32_t now, uint32_t mono) const {
    if (haveRunStop_) return (uint32_t)(mono - monoLastStop_) < kMinRest;
    if (lastStop_ == 0) return false;
    const uint32_t diff = now >= lastStop_ ? now - lastStop_ : lastStop_ - now;
    return diff < kMinRest;
}
