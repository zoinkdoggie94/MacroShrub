#pragma once
// Snapshot only persistence fields; never copy or replace live player physics.
#define SHRUB_PROGRESS_FIELDS(X) \
 X(m_isVerified) X(m_isVerifiedRaw) X(m_isCompletionLegitimate) \
 X(m_normalPercent) X(m_newNormalPercent2) X(m_orbCompletion) X(m_practicePercent) \
 X(m_bestTime) X(m_ticksTime) X(m_clicksTime) X(m_coinsTime) X(m_inputsTime) \
 X(m_bestPoints) X(m_ticksPoints) X(m_clicksPoints) X(m_coinsPoints) X(m_inputsPoints) \
 X(m_localBestTimes) X(m_personalBests) X(m_attempts) X(m_jumps) X(m_clicks) X(m_attemptTime)
namespace shrub {
struct ProgressSnapshot {
    Ref<GJGameLevel> level;
#define DECLARE(field) decltype(GJGameLevel::field) field{};
    SHRUB_PROGRESS_FIELDS(DECLARE)
#undef DECLARE
    explicit ProgressSnapshot(GJGameLevel* source):level(source) {
#define CAPTURE(field) field=source->field;
        SHRUB_PROGRESS_FIELDS(CAPTURE)
#undef CAPTURE
    }
    void restore() const {
        if(!level)return;
#define RESTORE(field) level->field=field;
        SHRUB_PROGRESS_FIELDS(RESTORE)
#undef RESTORE
    }
};
}
#undef SHRUB_PROGRESS_FIELDS
