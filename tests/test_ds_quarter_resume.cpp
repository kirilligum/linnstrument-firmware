/* LinnStrument Dreamsequence integration tests, GPL-3.0. See licenses/README.md. */

struct DsQuarterResumeTestAction { byte calls, resumes, accepted; uint32_t time; };
static DsTimelineDispatch dsQuarterResumeTestAction(void* raw, byte source, uint32_t timestamp,
                                                    uint64_t, boolean resume) {
  DsQuarterResumeTestAction& action = *(DsQuarterResumeTestAction*)raw;
  if (!source) return DS_TIMELINE_ACCEPTED;
  if (source != 1) return DS_TIMELINE_DISPATCH_ERROR;
  ++action.calls; if (resume) ++action.resumes;
  if (!resume) { action.time = timestamp; return DS_TIMELINE_PENDING; }
  if (timestamp != action.time) return DS_TIMELINE_DISPATCH_ERROR;
  ++action.accepted; return DS_TIMELINE_ACCEPTED;
}

TEST(ds_quarter_resume_retimes_on_tempo_change_and_commits_once) {
  linn::reset();
  DsInternalClock clock = {}; DsPulseTimeInterval slots[1] = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, owner, 0));
  DsQuarterResume resume = {}; CHECK(dsQuarterResumeInit(resume, beat));
  CHECK(!dsSystemBeatClose(beat)); CHECK(!dsQuarterResumeSchedule(resume, 1));
  CHECK(dsQuarterResumeSchedule(resume, 0)); CHECK(!dsQuarterResumeSchedule(resume, 0));
  uint32_t deadline = 0; uint64_t token = 0;
  CHECK_EQ(dsQuarterResumePeek(&resume, deadline, token), DS_TIMELINE_ITEM); CHECK_EQ(deadline, 125000u);
  CHECK(!dsQuarterResumeCancel(resume)); CHECK(!dsQuarterResumeRelease(&resume, token + 1));
  CHECK(dsQuarterResumeRelease(&resume, token)); CHECK(!dsQuarterResumeCommit(&resume, token));
  DsTimelineSource sources[] = {
    {&owner, dsTimedClockTimelinePeek, dsTimedClockTimelineCommit, 0},
    {&resume, dsQuarterResumePeek, dsQuarterResumeCommit, 1, dsQuarterResumeRelease}
  };
  DsQuarterResumeTestAction action = {}; DsTimeline timeline = {};
  CHECK(dsTimelineInit(timeline, sources, 2, dsQuarterResumeTestAction, &action, 0));
  DsTimelineClockRun run = {}; CHECK(dsTimelineClockRunBegin(run, timeline, owner, 100000));
  DsTimelineResult result = DS_TIMELINE_MORE;
  for (int i = 0; i < 300 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(action.calls, 0); CHECK(resume.scheduled);
  CHECK_EQ(dsTimedClockSetTempo(owner, 100000, 240), DS_TIMED_CLOCK_READY);
  CHECK_EQ(dsQuarterResumePeek(&resume, deadline, token), DS_TIMELINE_ITEM);
  CHECK(deadline >= 112500u && deadline <= 112501u);
  CHECK(dsQuarterResumeRelease(&resume, token));
  CHECK(dsTimelineClockRunBegin(run, timeline, owner, 130000)); result = DS_TIMELINE_MORE;
  for (int i = 0; i < 300 && (result == DS_TIMELINE_MORE || result == DS_TIMELINE_WAIT); ++i)
    result = dsTimelineClockRunService(run);
  CHECK_EQ(result, DS_TIMELINE_READY); CHECK_EQ(action.calls, 2); CHECK_EQ(action.resumes, 1);
  CHECK_EQ(action.accepted, 1); CHECK(action.time >= 112500u && action.time <= 112501u);
  CHECK(!resume.scheduled); CHECK(!resume.held);
  CHECK(dsTimelineClose(timeline)); CHECK(dsQuarterResumeClose(resume));
  CHECK(dsSystemBeatClose(beat)); CHECK(dsTimedClockAbort(owner));
}

TEST(ds_quarter_resume_requires_release_and_cancels_without_replay) {
  linn::reset();
  DsInternalClock clock = {}; DsPulseTimeInterval slots[1] = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0xfffffff0u, 120, 1));
  DsSystemBeat beat = {}; CHECK(dsSystemBeatInit(beat, owner, 0.25));
  DsQuarterResume resume = {}; CHECK(dsQuarterResumeInit(resume, beat));
  CHECK(dsQuarterResumeSchedule(resume, 0xfffffff0u));
  uint32_t deadline = 0; uint64_t token = 0;
  CHECK_EQ(dsQuarterResumePeek(&resume, resume.deadline, token), DS_TIMELINE_SOURCE_ERROR);
  CHECK(!resume.held); CHECK_EQ(resume.deadline, 0u);
  CHECK_EQ(dsQuarterResumePeek(&resume, deadline, owner.queue.serial), DS_TIMELINE_SOURCE_ERROR);
  CHECK(!resume.held); CHECK_EQ(owner.queue.serial, 0u);
  CHECK_EQ(dsQuarterResumePeek(&resume, deadline, token), DS_TIMELINE_ITEM);
  CHECK_EQ(deadline, (uint32_t)(0xfffffff0u + 125000u));
  CHECK(!dsQuarterResumeClose(resume)); CHECK(!dsQuarterResumeCancel(resume));
  CHECK(dsQuarterResumeRelease(&resume, token)); CHECK(dsQuarterResumeCancel(resume));
  CHECK_EQ(dsQuarterResumePeek(&resume, deadline, token), DS_TIMELINE_EMPTY);
  CHECK(dsQuarterResumeClose(resume)); CHECK(dsSystemBeatClose(beat)); CHECK(dsTimedClockAbort(owner));
}

TEST(ds_quarter_resume_uses_norns_epsilon_at_beat_boundaries) {
  linn::reset();
  DsInternalClock clock = {}; DsPulseTimeInterval slots[1] = {}; DsTimedClock owner = {};
  CHECK(dsTimedClockInit(owner, clock, slots, 1, 0, 120, 1));
  DsSystemBeat beat = {}; DsQuarterResume resume = {};
  CHECK(dsSystemBeatInit(beat, owner, 0.2499999));
  CHECK(dsQuarterResumeInit(resume, beat)); CHECK(dsQuarterResumeSchedule(resume, 0));
  uint32_t deadline = 0; uint64_t token = 0;
  CHECK_EQ(dsQuarterResumePeek(&resume, deadline, token), DS_TIMELINE_ITEM);
  CHECK_EQ(deadline, 125001u);
  CHECK(dsQuarterResumeRelease(&resume, token)); CHECK(dsQuarterResumeCancel(resume));
  CHECK(dsQuarterResumeClose(resume)); CHECK(dsSystemBeatClose(beat));
  // At this magnitude Norns' FLT_EPSILON addition rounds away.
  CHECK(dsSystemBeatInit(beat, owner, 1.0e12));
  CHECK(dsQuarterResumeInit(resume, beat)); CHECK(dsQuarterResumeSchedule(resume, 0));
  CHECK_EQ(dsQuarterResumePeek(&resume, deadline, token), DS_TIMELINE_ITEM);
  CHECK_EQ(deadline, 0u);
  CHECK(dsQuarterResumeCommit(&resume, token)); CHECK(dsQuarterResumeClose(resume));
  CHECK(dsSystemBeatClose(beat)); CHECK(dsTimedClockAbort(owner));
}
