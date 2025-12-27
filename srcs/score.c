#include <ft_tracetaroute.h>
#include <math.h>

float compute_rtt(struct timeval start, struct timeval end) {
    if (start.tv_sec == 0 || end.tv_sec == 0)
        return (0.f);
    return ((float)(end.tv_sec - start.tv_sec) * 1000.f +
            ((end.tv_usec / 1000.f) - (start.tv_usec / 1000.f)));
}
