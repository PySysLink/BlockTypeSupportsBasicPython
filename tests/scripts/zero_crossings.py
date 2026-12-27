def compute_outputs(sample_time, current_time, is_minor_step, u):
    return max(u, current_time)


def zero_crossings(sample_time, current_time, u):
    return u - current_time
