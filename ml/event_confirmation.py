"""Confirm clip events from adjacent positive windows without crossing gaps."""


def _confirmed_clips(records, positive, clips, minimum_positive_run):
    if len(records) != len(positive):
        raise ValueError("Prediction/record count mismatch")
    if minimum_positive_run < 1:
        raise ValueError("Minimum positive run must be at least one window")

    events = {record["filename"]: 0 for record in clips}
    seen = set()
    previous_name, previous_start, run = None, None, 0
    ordered = sorted(
        zip(records, positive),
        key=lambda pair: (pair[0]["filename"], pair[0]["start_sample"]),
    )
    for record, value in ordered:
        name, start = record["filename"], record["start_sample"]
        if (name, start) in seen or name not in events:
            raise ValueError("Duplicate window or unknown clip")
        seen.add((name, start))
        if name != previous_name or start != previous_start + 8000:
            run = 0
        run = run + 1 if value else 0
        if run == minimum_positive_run:
            events[name] += 1
        previous_name, previous_start = name, start
    return events


def confirmed_clips(records, positive, clips):
    """Apply the active adjacent-two-positive-window cry confirmation rule.

    For each three-window segment this is equivalent to
    ``(window1 and window2) or (window2 and window3)``. Only consecutive
    8,000-sample-hop windows in the same recording can form a positive pair.
    Missing/discarded windows and recording boundaries reset adjacency. Each
    uninterrupted positive run emits one event.
    """
    return _confirmed_clips(records, positive, clips, minimum_positive_run=2)


def confirmed_clips_three_consecutive(records, positive, clips):
    """Reproduce the historical evaluation rule requiring three positives."""
    return _confirmed_clips(records, positive, clips, minimum_positive_run=3)
