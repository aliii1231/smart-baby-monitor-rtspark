"""Three overlapping positive windows; gaps and recording boundaries reset state."""


def confirmed_clips(records, positive, clips):
    if len(records) != len(positive):
        raise ValueError("Prediction/record count mismatch")
    events = {r["filename"]: 0 for r in clips}
    seen = set()
    previous_name, previous_start, run = None, None, 0
    ordered = sorted(zip(records, positive), key=lambda pair: (pair[0]["filename"], pair[0]["start_sample"]))
    for record, value in ordered:
        name, start = record["filename"], record["start_sample"]
        if (name, start) in seen or name not in events:
            raise ValueError("Duplicate window or unknown clip")
        seen.add((name, start))
        if name != previous_name or start != previous_start + 8000:
            run = 0
        run = run + 1 if value else 0
        if run == 3:
            events[name] += 1
        previous_name, previous_start = name, start
    return events
