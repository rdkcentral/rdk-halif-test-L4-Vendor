# GstValidate scenario files

Each AV test runs one scenario file. The scenario decides what happens on the pipeline: play, pause, seek, wait, and stop.
The C++ test runner reads these files on the device. They are not compiled into the binary.

Which scenario a test uses is set in the AV test configuration:
- `AVModule.L4.<Suite>.scenario` sets the default for every test of the suite.
- `AVModule.L4.<Suite>.<Test>.scenario` overrides the default for one test.
- `AVModule.scenario_dir` sets the folder, relative to the install base. The default is `scenarios`.

## Files

| File | Status | What it does |
|---|---|---|
| `NormalPlayback.scenario` | Placeholder | Plays to the end. |
| `PauseResume.scenario` | Written | Plays, pauses at 30 s for 5 s, resumes at 35 s, plays to EOS. |
| `TrickModes.scenario` | Written | Plays, fast-forwards at 2x, rewinds at 2x, plays at 0.5x, rewinds at 4x, returns to 1x, plays to EOS. |
| `SeekForward.scenario` | Written | Plays, seeks forward to 30 s at 5 s, plays to EOS. |
| `SeekBackward.scenario` | Written | Plays, seeks back to 2 s at 5 s, plays to EOS. |
| `AdaptiveBitrate.scenario` | Placeholder | Plays to the end. The resolution ladder is in the stream; no scenario step forces a switch. |
| `MetadataPropagation.scenario` | Placeholder | Plays to the end. The metadata checks are not implemented. |

Placeholders play the stream to the end, so the result shows only that the stream plays. The operation in the test case is not tested by a placeholder.

## Ending a scenario

Every scenario ends at EOS. Do not add a `stop` action before EOS. The runner passes a run only when it reaches EOS
(`NormalPlaybackChecks::checkCompletion`), and a `stop` sets the pipeline to NULL first, which fails the run with
"Run stopped without reaching EOS".

## Timing

The watchdog allows the stream length plus 120 s of wall-clock time. Trick mode and seek scenarios are written in
media time so they also fit the 60 s streams: all seek and trick positions stay below 60 s. A rate of 2x or 4x
shortens the wall time spent on a media segment; a rate of 0.5x lengthens it.

## Format

These are GstValidate scenario files. Each line is one action with `key=value` parameters. The actions used here are
`description`, `play`, `pause`, `seek`, `wait`, and `stop`. Seek positions are absolute times in seconds. `seek` takes
`rate` for trick modes (negative for reverse).
