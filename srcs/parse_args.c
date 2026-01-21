#include <arpa/inet.h>
#include <ft_tracetaroute.h>
#include <netdb.h>
#include <netinet/ip.h>

static int register_help(t_options *opt, char *);
static int register_identifier(t_options *opt, char *);
static int register_numeric(t_options *opt, char *);
static int register_tos(t_options *opt, char *);
static int register_ignore_routing(t_options *opt, char *);
static int register_dont_fragment(t_options *opt, char *);
static int register_first_ttl(t_options *opt, char *);
static int register_interface(t_options *opt, char *);
static int register_max_hops(t_options *opt, char *);
static int register_sim_queries(t_options *opt, char *);
static int register_start_seq(t_options *opt, char *);
static int register_nqueries(t_options *opt, char *);
static int register_src(t_options *opt, char *);
static int register_tcp(t_options *opt, char *);
static int register_send_wait(t_options *opt, char *);

int fill_addr_info(const char *hostname, struct addrinfo **rslt);

int NBR_OPTIONS = OPT_NBR;
t_opt_flag options_list[OPT_NBR] = {
    [OPT_HELP] = (t_opt_flag){.arg = ARG_NONE,
                              .handler = &register_help,
                              .short_id = '?',
                              .long_id = "help"},
    [OPT_IDENTIFIER] = (t_opt_flag){.arg = ARG_REQUIRED,
                                    .handler = &register_identifier,
                                    .short_id = 0,
                                    .long_id = "id"},
    [OPT_DONT_FRAGMENT] = (t_opt_flag){.arg = ARG_NONE,
                                       .handler = &register_dont_fragment,
                                       .short_id = 'F',
                                       .long_id = "dont-fragment"},
    [OPT_TTL] = (t_opt_flag){.arg = ARG_REQUIRED,
                             .handler = &register_first_ttl,
                             .short_id = 'f',
                             .long_id = "first"},
    [OPT_INTERFACE] = (t_opt_flag){.arg = ARG_REQUIRED,
                                   .handler = &register_interface,
                                   .short_id = 'i',
                                   .long_id = "interface"},
    [OPT_MAX_HOPS] = (t_opt_flag){.arg = ARG_REQUIRED,
                                  .handler = &register_max_hops,
                                  .short_id = 'm',
                                  .long_id = "max-hops"},
    [OPT_SIM_QUERIES] = (t_opt_flag){.arg = ARG_REQUIRED,
                                     .handler = &register_sim_queries,
                                     .short_id = 'N',
                                     .long_id = "sim-queries"},
    [OPT_NUMERIC] = (t_opt_flag){.arg = ARG_NONE,
                                 .handler = &register_numeric,
                                 .short_id = 'n',
                                 .long_id = "numeric"},
    [OPT_PORT] = (t_opt_flag){.arg = ARG_REQUIRED,
                              .handler = &register_start_seq,
                              .short_id = 'p',
                              .long_id = "port"},
    [OPT_QUERIES] = (t_opt_flag){.arg = ARG_REQUIRED,
                                 .handler = &register_nqueries,
                                 .short_id = 'q',
                                 .long_id = "nqueries"},
    [OPT_DONT_ROUTE] = (t_opt_flag){.arg = ARG_NONE,
                                    .handler = &register_ignore_routing,
                                    .short_id = 'r',
                                    .long_id = "ignore-routing"},
    [OPT_SRC] = (t_opt_flag){.arg = ARG_REQUIRED,
                             .handler = &register_src,
                             .short_id = 's',
                             .long_id = "source"},
    [OPT_TOS] = (t_opt_flag){.arg = ARG_REQUIRED,
                             .handler = &register_tos,
                             .short_id = 't',
                             .long_id = "tos"},
    [OPT_TCP] = (t_opt_flag){.arg = ARG_NONE,
                             .handler = &register_tcp,
                             .short_id = 'T',
                             .long_id = "tcp"},
    [OPT_SEND_WAIT] = (t_opt_flag){.arg = ARG_REQUIRED,
                                   .handler = &register_send_wait,
                                   .short_id = 'z',
                                   .long_id = "sendwait"},
};

t_opt_flag *options_map = &options_list[0];

static int register_dont_fragment(t_options *opt, char *arg) {
    (void)arg;
    opt->dont_fragment = true;
    return (0);
}
static int register_help(t_options *opt, char *arg) {
    (void)arg;
    opt->help = true;
    return (0);
}
static int register_first_ttl(t_options *opt, char *arg) {
    unsigned long rslt = 0;
    int ret = 0;

    ret = ft_strtoul_base(arg, &rslt, NULL, "0123456789");
    if (rslt > UINT8_MAX || rslt == 0)
        ret = 1;
    if (ret != 0)
        ft_options_err_invalid_argument("first", arg, NULL);
    else {
        opt->first_ttl = (uint8_t)rslt;
        return (0);
    }
    return (2);
}
static int register_max_hops(t_options *opt, char *arg) {
    unsigned long rslt = 0;
    int ret = 0;

    ret = ft_strtoul_base(arg, &rslt, NULL, "0123456789");
    if (rslt > UINT8_MAX || rslt == 0)
        ret = 1;
    if (ret != 0)
        ft_options_err_invalid_argument("max-hops", arg, NULL);
    else {
        opt->max_ttl = (uint8_t)rslt;
        return (0);
    }
    return (2);
}
static int register_interface(t_options *opt, char *arg) {
    opt->interface = arg;
    return (0);
}
static int register_src(t_options *opt, char *arg) {
    struct addrinfo *addrinfo;
    if (fill_addr_info(arg, &addrinfo))
        return (2);
    opt->src = *(struct sockaddr_in *)addrinfo->ai_addr;
    freeaddrinfo(addrinfo);
    return (0);
}
static int register_sim_queries(t_options *opt, char *arg) {
    unsigned long rslt = 0;
    int ret = 0;

    ret = ft_strtoul_base(arg, &rslt, NULL, "0123456789");
    if (rslt > UINT32_MAX)
        ret = 1;
    if (ret != 0 || rslt == 0)
        ft_options_err_invalid_argument("sim-queries", arg, NULL);
    else {
        opt->sim_queries = (unsigned int)rslt;
        return (0);
    }
    return (2);
}
static int register_identifier(t_options *opt, char *arg) {
    unsigned long rslt = 0;
    int ret = 0;

    ret = ft_strtoul_base(arg, &rslt, NULL, "0123456789");
    if (rslt > INT_MAX)
        ret = 1;
    if (ret != 0)
        ft_options_err_invalid_argument("identifier", arg, NULL);
    else {
        opt->identifier = (unsigned int)rslt;
        return (0);
    }
    return (2);
}
static int register_numeric(t_options *opt, char *arg) {
    (void)arg;
    opt->numeric = true;
    return (0);
}
static int register_tos(t_options *opt, char *arg) {
    unsigned long rslt = 0;
    int ret = 0;

    ret = ft_strtoul_base(arg, &rslt, NULL, "0123456789");
    if (rslt > UINT8_MAX)
        ret = 1;
    if (ret != 0)
        ft_options_err_invalid_argument("type-of-service", arg, NULL);
    else {
        opt->tos = (uint8_t)rslt;
        return (0);
    }
    return (2);
}
static int register_start_seq(t_options *opt, char *arg) {
    unsigned long rslt = 0;
    int ret = 0;

    ret = ft_strtoul_base(arg, &rslt, NULL, "0123456789");
    if (rslt > UINT16_MAX)
        ret = 1;
    if (ret != 0)
        ft_options_err_invalid_argument("port", arg, NULL);
    else {
        opt->start_seq = (uint16_t)rslt;
        return (0);
    }
    return (2);
}
static int register_ignore_routing(t_options *opt, char *arg) {
    (void)arg;
    opt->dont_route = true;
    return (0);
}
static int register_send_wait(t_options *opt, char *arg) {
    float rslt = 0;
    int ret = 0;

    ret = ft_strtof(arg, &rslt, NULL);
    if (ret < 0.f)
        ft_options_err_invalid_argument("sendwait", arg, NULL);
    else {
        opt->send_wait = rslt;
        return (0);
    }
    return (2);
}

static int register_nqueries(t_options *opt, char *arg) {
    unsigned long rslt = 0;
    int ret = 0;

    ret = ft_strtoul_base(arg, &rslt, NULL, "0123456789");
    if (rslt > UINT32_MAX || rslt == 0)
        ret = 1;
    if (ret != 0)
        ft_options_err_invalid_argument("preload", arg, NULL);
    else {
        opt->nqueries = (unsigned long)rslt;
        return (0);
    }
    return (2);
}
static int register_tcp(t_options *opt, char *arg) {
    (void)arg;
    opt->method = METHOD_TCP;
    return (0);
}

int check_options(t_options *options) {
    if (options->first_ttl > options->max_ttl) {
        ft_options_err_incompatible_options("first", "max-hops");
        return (1);
    }
    if (options->method == METHOD_TCP) {
        if (options->start_seq != 1)
            options->dest_port = options->start_seq;
        options->start_seq =
            10000 + (((uint16_t)rand()) %
                     (UINT16_MAX - 10000)); // Random port between [10000-65535]
    }
    return (0);
}