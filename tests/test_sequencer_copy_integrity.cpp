TEST(sequencer_pattern_copy_preserves_all_steps_and_settings) {
  linn::reset();
  SequencerPattern& source = Project.sequencer[LEFT].patterns[0];
  SequencerPattern& target = Project.sequencer[LEFT].patterns[1];
  for (byte step = 0; step < MAX_SEQUENCER_STEPS; ++step) {
    for (byte event = 0; event < MAX_SEQUENCER_STEP_EVENTS; ++event) {
      source.steps[step].events[event].setNewEvent(36 + (step % 36), 20 + event, 24 + step, 64, 1 + (event % 7));
      target.steps[step].events[event].clear();
    }
  }
  source.stepSize = (SequencerStepSize)1; source.sequencerDirection = (SequencerDirection)1;
  source.loopScreen = true; source.swing = true; source.length = 13;
  target.loopScreen = false; target.swing = false; target.length = 1;
  cell(SEQ_COPY_COLUMN, SEQ_COPY_ROW).touched = touchedCell;
  linn::select(SEQ_PATTERN_SELECTOR_LEFT, SEQ_PATTERN_SELECTOR_TOP); handleSequencerPatternTouch();
  linn::select(SEQ_PATTERN_SELECTOR_LEFT + 1, SEQ_PATTERN_SELECTOR_TOP); handleSequencerPatternTouch();
  CHECK_EQ(target.stepSize, source.stepSize); CHECK_EQ(target.sequencerDirection, source.sequencerDirection);
  CHECK_EQ(target.loopScreen, source.loopScreen); CHECK_EQ(target.swing, source.swing); CHECK_EQ(target.length, source.length);
  for (byte step = 0; step < MAX_SEQUENCER_STEPS; ++step)
    for (byte event = 0; event < MAX_SEQUENCER_STEP_EVENTS; ++event)
      for (byte octet = 0; octet < 6; ++octet) {
        // The renderer recalculates the three cached row bits after a copy.
        byte mask = octet == 4 ? 0xfe : octet == 5 ? 0x3f : 0xff;
        CHECK_EQ(target.steps[step].events[event].data[octet] & mask,
                 source.steps[step].events[event].data[octet] & mask);
      }
  // Off-screen steps are not redrawn, so their stored row bits must copy too.
  for (byte step = SEQ_EVENTS_WIDTH; step < MAX_SEQUENCER_STEPS; ++step)
    for (byte event = 0; event < MAX_SEQUENCER_STEP_EVENTS; ++event) {
      CHECK_EQ(target.steps[step].events[event].data[4] & 1, source.steps[step].events[event].data[4] & 1);
      CHECK_EQ(target.steps[step].events[event].data[5] & 0xc0, source.steps[step].events[event].data[5] & 0xc0);
    }
  cell(SEQ_COPY_COLUMN, SEQ_COPY_ROW).touched = untouchedCell;
}
