/*
 * MinionCLI 0.1.0 — native command-line front-end for the Minion client.
 *
 * Single-file C11, no dependencies beyond the C standard library and
 * POSIX.1-2008 (stat/access/uname/getenv). Target: x86_64 macOS 10.13+
 * (build with -mmacosx-version-min=10.13 on estate CI / rig; the same
 * source builds and tests on Linux). No API newer than macOS 10.13 is
 * used. Handles no credentials; session core is unavailable in v1.
 *
 * Contract (schema minioncli/1): data on stdout, diagnostics on
 * stderr; exit 0 ok, 2 usage, 3 input/check failure,
 * 4 dependency unavailable, 5 internal.
 */
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#else
#define _POSIX_C_SOURCE 200809L
#endif

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#include <sys/sysctl.h>
#endif

#define VERSION "0.1.0"
#define SCHEMA "minioncli/1"
#define MIN_MACOS "10.13"

/* ---------- small utilities ---------- */

static void *xmalloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (!p) { fprintf(stderr, "minioncli: out of memory\n"); exit(5); }
    return p;
}

static void *xrealloc(void *p, size_t n) {
    void *q = realloc(p, n ? n : 1);
    if (!q) { fprintf(stderr, "minioncli: out of memory\n"); exit(5); }
    return q;
}

static char *xstrdup(const char *s) {
    size_t n = strlen(s) + 1;
    char *p = xmalloc(n);
    memcpy(p, s, n);
    return p;
}

static bool has_flag(int argc, char **argv, const char *flag) {
    for (int i = 0; i < argc; i++)
        if (strcmp(argv[i], flag) == 0) return true;
    return false;
}

static const char *flag_value(int argc, char **argv, const char *flag) {
    for (int i = 0; i + 1 < argc; i++)
        if (strcmp(argv[i], flag) == 0) return argv[i + 1];
    return NULL;
}

static void json_escape(FILE *out, const char *s) {
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        switch (*p) {
            case '"':  fputs("\\\"", out); break;
            case '\\': fputs("\\\\", out); break;
            case '\n': fputs("\\n", out); break;
            case '\r': fputs("\\r", out); break;
            case '\t': fputs("\\t", out); break;
            default:
                if (*p < 0x20) fprintf(out, "\\u%04x", *p);
                else fputc(*p, out);
        }
    }
}

static void usage(FILE *out) {
    fprintf(out,
        "usage: minioncli <command> [options]\n"
        "  --help                        this text\n"
        "  --version [--json]            product version\n"
        "  doctor [--json]               read-only environment report\n"
        "  catalogue list --file <catalog.json> [--json]\n"
        "  catalogue show <id> --file <catalog.json> [--json]\n"
        "  session status [--json]       session-core boundary report (exit 4 in v1)\n"
        "exit codes: 0 ok, 2 usage, 3 input/check failure, 4 dependency unavailable, 5 internal\n");
}

/* ---------- minimal JSON reader (catalogue files only) ---------- */

typedef struct {
    const char *p;
    const char *end;
    bool err;
} Parser;

static void skip_ws(Parser *ps) {
    while (ps->p < ps->end && (*ps->p == ' ' || *ps->p == '\t' ||
                               *ps->p == '\n' || *ps->p == '\r'))
        ps->p++;
}

static bool expect(Parser *ps, char c) {
    skip_ws(ps);
    if (ps->p < ps->end && *ps->p == c) { ps->p++; return true; }
    ps->err = true;
    return false;
}

static void utf8_encode(char **buf, size_t *len, size_t *cap, unsigned cp) {
    char tmp[4];
    int n;
    if (cp < 0x80) { tmp[0] = (char)cp; n = 1; }
    else if (cp < 0x800) {
        tmp[0] = (char)(0xC0 | (cp >> 6));
        tmp[1] = (char)(0x80 | (cp & 0x3F)); n = 2;
    } else if (cp < 0x10000) {
        tmp[0] = (char)(0xE0 | (cp >> 12));
        tmp[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[2] = (char)(0x80 | (cp & 0x3F)); n = 3;
    } else {
        tmp[0] = (char)(0xF0 | (cp >> 18));
        tmp[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        tmp[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[3] = (char)(0x80 | (cp & 0x3F)); n = 4;
    }
    if (*len + (size_t)n + 1 > *cap) {
        *cap = (*cap ? *cap * 2 : 64);
        while (*len + (size_t)n + 1 > *cap) *cap *= 2;
        *buf = xrealloc(*buf, *cap);
    }
    memcpy(*buf + *len, tmp, (size_t)n);
    *len += (size_t)n;
}

/* Parse a JSON string; returns malloc'd decoded text or NULL on error. */
static char *parse_string(Parser *ps) {
    skip_ws(ps);
    if (ps->p >= ps->end || *ps->p != '"') { ps->err = true; return NULL; }
    ps->p++;
    char *buf = NULL;
    size_t len = 0, cap = 0;
    while (ps->p < ps->end && *ps->p != '"') {
        unsigned char c = (unsigned char)*ps->p++;
        if (c == '\\') {
            if (ps->p >= ps->end) { ps->err = true; free(buf); return NULL; }
            char e = *ps->p++;
            switch (e) {
                case '"': utf8_encode(&buf, &len, &cap, '"'); break;
                case '\\': utf8_encode(&buf, &len, &cap, '\\'); break;
                case '/': utf8_encode(&buf, &len, &cap, '/'); break;
                case 'b': utf8_encode(&buf, &len, &cap, '\b'); break;
                case 'f': utf8_encode(&buf, &len, &cap, '\f'); break;
                case 'n': utf8_encode(&buf, &len, &cap, '\n'); break;
                case 'r': utf8_encode(&buf, &len, &cap, '\r'); break;
                case 't': utf8_encode(&buf, &len, &cap, '\t'); break;
                case 'u': {
                    if (ps->end - ps->p < 4) { ps->err = true; free(buf); return NULL; }
                    unsigned cp = 0;
                    for (int i = 0; i < 4; i++) {
                        char h = *ps->p++;
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
                        else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
                        else { ps->err = true; free(buf); return NULL; }
                    }
                    /* Surrogate pair: combine when a low surrogate follows. */
                    if (cp >= 0xD800 && cp <= 0xDBFF &&
                        ps->end - ps->p >= 6 && ps->p[0] == '\\' && ps->p[1] == 'u') {
                        const char *save = ps->p;
                        ps->p += 2;
                        unsigned lo = 0;
                        bool ok = true;
                        for (int i = 0; i < 4; i++) {
                            char h = *ps->p++;
                            lo <<= 4;
                            if (h >= '0' && h <= '9') lo |= (unsigned)(h - '0');
                            else if (h >= 'a' && h <= 'f') lo |= (unsigned)(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') lo |= (unsigned)(h - 'A' + 10);
                            else ok = false;
                        }
                        if (ok && lo >= 0xDC00 && lo <= 0xDFFF)
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        else ps->p = save;
                    }
                    utf8_encode(&buf, &len, &cap, cp);
                    break;
                }
                default: ps->err = true; free(buf); return NULL;
            }
        } else {
            utf8_encode(&buf, &len, &cap, c);
        }
    }
    if (ps->p >= ps->end) { ps->err = true; free(buf); return NULL; }
    ps->p++; /* closing quote */
    if (!buf) buf = xstrdup("");
    else buf[len] = '\0';
    return buf;
}

static void skip_value(Parser *ps);

static void skip_composite(Parser *ps, char open, char close) {
    if (!expect(ps, open)) return;
    skip_ws(ps);
    if (ps->p < ps->end && *ps->p == close) { ps->p++; return; }
    for (;;) {
        if (open == '{') {
            char *key = parse_string(ps);
            if (!key) return;
            free(key);
            if (!expect(ps, ':')) return;
        }
        skip_value(ps);
        if (ps->err) return;
        skip_ws(ps);
        if (ps->p < ps->end && *ps->p == ',') { ps->p++; continue; }
        if (ps->p < ps->end && *ps->p == close) { ps->p++; return; }
        ps->err = true;
        return;
    }
}

static void skip_value(Parser *ps) {
    skip_ws(ps);
    if (ps->p >= ps->end) { ps->err = true; return; }
    char c = *ps->p;
    if (c == '"') { char *s = parse_string(ps); free(s); }
    else if (c == '{') skip_composite(ps, '{', '}');
    else if (c == '[') skip_composite(ps, '[', ']');
    else {
        /* number / true / false / null: consume to a delimiter */
        while (ps->p < ps->end && strchr(",}] \t\n\r", *ps->p) == NULL)
            ps->p++;
    }
}

/* ---------- catalogue model ---------- */

typedef struct {
    char *id, *name, *version, *min_macos, *status;
    char *category, *license, *bundle_id, *tagline;
} App;

typedef struct {
    App *items;
    size_t count, cap;
} AppList;

static void app_set(App *app, const char *key, char *value) {
    char **slot = NULL;
    if (strcmp(key, "id") == 0) slot = &app->id;
    else if (strcmp(key, "name") == 0) slot = &app->name;
    else if (strcmp(key, "version") == 0) slot = &app->version;
    else if (strcmp(key, "minMacOS") == 0) slot = &app->min_macos;
    else if (strcmp(key, "status") == 0) slot = &app->status;
    else if (strcmp(key, "category") == 0) slot = &app->category;
    else if (strcmp(key, "license") == 0) slot = &app->license;
    else if (strcmp(key, "bundleId") == 0) slot = &app->bundle_id;
    else if (strcmp(key, "tagline") == 0) slot = &app->tagline;
    if (slot) { free(*slot); *slot = value; }
    else free(value);
}

static bool parse_app_object(Parser *ps, App *app) {
    memset(app, 0, sizeof *app);
    if (!expect(ps, '{')) return false;
    skip_ws(ps);
    if (ps->p < ps->end && *ps->p == '}') { ps->p++; return true; }
    for (;;) {
        char *key = parse_string(ps);
        if (!key) return false;
        if (!expect(ps, ':')) { free(key); return false; }
        skip_ws(ps);
        if (ps->p < ps->end && *ps->p == '"') {
            char *value = parse_string(ps);
            if (!value) { free(key); return false; }
            app_set(app, key, value);
        } else {
            skip_value(ps);
            if (ps->err) { free(key); return false; }
        }
        free(key);
        skip_ws(ps);
        if (ps->p < ps->end && *ps->p == ',') { ps->p++; continue; }
        if (ps->p < ps->end && *ps->p == '}') { ps->p++; return true; }
        ps->err = true;
        return false;
    }
}

/* Returns 0 ok, 3 on invalid JSON / no apps array. */
static int parse_catalogue(const char *text, size_t len, AppList *out) {
    Parser ps = { text, text + len, false };
    memset(out, 0, sizeof *out);
    bool found_apps = false;
    if (!expect(&ps, '{')) return 3;
    skip_ws(&ps);
    if (ps.p < ps.end && *ps.p == '}') return 3;
    for (;;) {
        char *key = parse_string(&ps);
        if (!key) return 3;
        if (!expect(&ps, ':')) { free(key); return 3; }
        if (strcmp(key, "apps") == 0) {
            found_apps = true;
            if (!expect(&ps, '[')) { free(key); return 3; }
            skip_ws(&ps);
            if (ps.p < ps.end && *ps.p == ']') {
                ps.p++;
            } else {
                for (;;) {
                    if (out->count == out->cap) {
                        out->cap = out->cap ? out->cap * 2 : 16;
                        out->items = xrealloc(out->items, out->cap * sizeof(App));
                    }
                    if (!parse_app_object(&ps, &out->items[out->count])) {
                        free(key);
                        return 3;
                    }
                    out->count++;
                    skip_ws(&ps);
                    if (ps.p < ps.end && *ps.p == ',') { ps.p++; continue; }
                    if (ps.p < ps.end && *ps.p == ']') { ps.p++; break; }
                    free(key);
                    return 3;
                }
            }
        } else {
            skip_value(&ps);
            if (ps.err) { free(key); return 3; }
        }
        free(key);
        skip_ws(&ps);
        if (ps.p < ps.end && *ps.p == ',') { ps.p++; continue; }
        if (ps.p < ps.end && *ps.p == '}') break;
        return 3;
    }
    return found_apps ? 0 : 3;
}

static int app_cmp(const void *a, const void *b) {
    const App *x = a, *y = b;
    return strcmp(x->id ? x->id : "", y->id ? y->id : "");
}

static char *read_file(const char *path, size_t *len_out) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 65536, len = 0;
    char *buf = xmalloc(cap);
    for (;;) {
        if (len + 8192 + 1 > cap) { cap *= 2; buf = xrealloc(buf, cap); }
        size_t n = fread(buf + len, 1, 8192, f);
        len += n;
        if (n < 8192) {
            if (ferror(f)) { fclose(f); free(buf); return NULL; }
            break;
        }
    }
    fclose(f);
    buf[len] = '\0';
    *len_out = len;
    return buf;
}

/* ---------- commands ---------- */

static bool app_present(const char *bundle_name) {
    char path[1024];
    struct stat st;
    snprintf(path, sizeof path, "/Applications/%s", bundle_name);
    if (stat(path, &st) == 0) return true;
    const char *home = getenv("HOME");
    if (home && *home) {
        snprintf(path, sizeof path, "%s/Applications/%s", home, bundle_name);
        if (stat(path, &st) == 0) return true;
    }
    return false;
}

static int cmd_doctor(bool json) {
    struct utsname un;
    const char *sysname = "unknown", *release = "unknown", *machine = "unknown";
    if (uname(&un) == 0) {
        sysname = un.sysname;
        release = un.release;
        machine = un.machine;
    }
    char os_version[128];
    snprintf(os_version, sizeof os_version, "%s", release);
#if defined(__APPLE__)
    /* kern.osproductversion exists since macOS 10.13.4; fall back to
       the Darwin release string when unavailable. */
    char product[64];
    size_t product_len = sizeof product;
    if (sysctlbyname("kern.osproductversion", product, &product_len, NULL, 0) == 0)
        snprintf(os_version, sizeof os_version, "macOS %s (Darwin %s)", product, release);
#endif
    bool minion = app_present("Minion.app");
    bool distro = app_present("JavaDistro.app");
    if (json) {
        printf("{\"schema\":\"%s\",\"command\":\"doctor\",\"version\":\"%s\","
               "\"native\":true,\"minMacOS\":\"%s\",\"osName\":\"",
               SCHEMA, VERSION, MIN_MACOS);
        json_escape(stdout, sysname);
        printf("\",\"osVersion\":\"");
        json_escape(stdout, os_version);
        printf("\",\"arch\":\"");
        json_escape(stdout, machine);
        printf("\",\"minionAppPresent\":%s,\"javaDistroAppPresent\":%s,"
               "\"sessionCore\":\"unavailable-v1\"}\n",
               minion ? "true" : "false", distro ? "true" : "false");
    } else {
        printf("MinionCLI %s doctor (read-only)\n", VERSION);
        printf("runtime: native, no interpreter or Java required (macOS %s+)\n", MIN_MACOS);
        printf("os: %s %s (%s)\n", sysname, os_version, machine);
        printf("Minion.app: %s\n",
               minion ? "present" : "not found in /Applications or ~/Applications");
        printf("JavaDistro.app: %s\n",
               distro ? "present" : "not found in /Applications or ~/Applications");
        printf("session core: unavailable in v1 (auth boundary; no credentials handled)\n");
    }
    /* No required dependency remains to fail: absent optional apps are
       facts, not failures. The report is complete, so exit 0. */
    return 0;
}

static void print_app_json(const App *app) {
    printf("{\"id\":\"");
    json_escape(stdout, app->id ? app->id : "");
    printf("\",\"name\":\"");
    json_escape(stdout, app->name ? app->name : "");
    printf("\",\"version\":\"");
    json_escape(stdout, app->version ? app->version : "");
    printf("\",\"minMacOS\":\"");
    json_escape(stdout, app->min_macos ? app->min_macos : "");
    printf("\",\"status\":\"");
    json_escape(stdout, app->status ? app->status : "");
    printf("\"}");
}

static int cmd_catalogue(int argc, char **argv, bool json) {
    if (argc < 2 || (strcmp(argv[1], "list") != 0 && strcmp(argv[1], "show") != 0)) {
        fprintf(stderr,
                "usage: minioncli catalogue list|show [<id>] --file <catalog.json> [--json]\n");
        return 2;
    }
    bool show = strcmp(argv[1], "show") == 0;
    const char *file = flag_value(argc, argv, "--file");
    if (!file) {
        fprintf(stderr,
                "minioncli: catalogue requires --file <catalog.json> "
                "(v1 reads local files only; no network)\n");
        return 2;
    }
    const char *want_id = NULL;
    if (show) {
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "--file") == 0) { i++; continue; }
            if (strcmp(argv[i], "--json") == 0) continue;
            want_id = argv[i];
            break;
        }
        if (!want_id) {
            fprintf(stderr, "usage: minioncli catalogue show <id> --file <catalog.json> [--json]\n");
            return 2;
        }
    }
    size_t len = 0;
    char *text = read_file(file, &len);
    if (!text) {
        fprintf(stderr, "minioncli: cannot read %s: %s\n", file, strerror(errno));
        return 3;
    }
    AppList apps;
    if (parse_catalogue(text, len, &apps) != 0) {
        fprintf(stderr, "minioncli: no \"apps\" array in %s (invalid catalogue file)\n", file);
        free(text);
        return 3;
    }
    free(text);
    qsort(apps.items, apps.count, sizeof(App), app_cmp);

    if (!show) {
        if (json) {
            printf("{\"schema\":\"%s\",\"command\":\"catalogue list\",\"count\":%zu,\"apps\":[",
                   SCHEMA, apps.count);
            for (size_t i = 0; i < apps.count; i++) {
                if (i) printf(",");
                print_app_json(&apps.items[i]);
            }
            printf("]}\n");
        } else {
            printf("%zu apps\n", apps.count);
            for (size_t i = 0; i < apps.count; i++) {
                const App *a = &apps.items[i];
                printf("%-24s %-28s %-16s minMacOS %s [%s]\n",
                       a->id ? a->id : "", a->name ? a->name : "",
                       a->version ? a->version : "",
                       a->min_macos ? a->min_macos : "",
                       a->status ? a->status : "");
            }
        }
        return 0;
    }

    for (size_t i = 0; i < apps.count; i++) {
        const App *a = &apps.items[i];
        if (a->id && strcmp(a->id, want_id) == 0) {
            if (json) {
                printf("{\"schema\":\"%s\",\"command\":\"catalogue show\",\"app\":", SCHEMA);
                print_app_json(a);
                printf("}\n");
            } else {
                printf("id: %s\n", a->id);
                if (a->name) printf("name: %s\n", a->name);
                if (a->version) printf("version: %s\n", a->version);
                if (a->category) printf("category: %s\n", a->category);
                if (a->license) printf("license: %s\n", a->license);
                if (a->min_macos) printf("minMacOS: %s\n", a->min_macos);
                if (a->status) printf("status: %s\n", a->status);
                if (a->bundle_id) printf("bundleId: %s\n", a->bundle_id);
                if (a->tagline) printf("tagline: %s\n", a->tagline);
            }
            return 0;
        }
    }
    fprintf(stderr, "minioncli: no app with id \"%s\" in %s\n", want_id, file);
    return 3;
}

static int cmd_session(int argc, char **argv, bool json) {
    if (argc < 2 || strcmp(argv[1], "status") != 0) {
        fprintf(stderr, "usage: minioncli session status [--json]\n");
        return 2;
    }
    if (json) {
        printf("{\"schema\":\"%s\",\"command\":\"session status\","
               "\"sessionCore\":\"unavailable-v1\"}\n", SCHEMA);
    } else {
        printf("session core: unavailable in v1\n");
        printf("MinionCLI handles no credentials. Sign-in belongs to the Minion client\n"
               "and the shared session core; this command reports that boundary, nothing more.\n");
    }
    return 4;
}

#if defined(__APPLE__)
/* GUI launch route (Fleet Audit CLI native-launcher pattern, adapted:
 * here the CLI binary itself is the bundle executable). Finder /
 * JavaDistro Launch starts the app under launchd with no terminal;
 * output would go nowhere, so open Terminal running this same binary
 * (doctor when no arguments, exact arguments otherwise). Shell
 * invocation — parent is a shell, or stdout is a terminal — never
 * takes this route. MINIONCLI_SIMULATE_GUI=1 forces the decision for
 * the CI gate; MINIONCLI_DRYRUN=1 prints the chosen exec instead of
 * performing it (rig diagnosis). */
static bool gui_launch(int argc, char **argv) {
    if (getenv("MINIONCLI_SIMULATE_GUI")) return true;
    if (isatty(STDOUT_FILENO)) return false;
    if (getppid() == 1) return true;
    for (int i = 1; i < argc; i++)
        if (strncmp(argv[i], "-psn_", 5) == 0) return true;
    return false;
}

static int gui_open_terminal(int argc, char **argv) {
    char exe[4096];
    uint32_t size = sizeof exe;
    if (_NSGetExecutablePath(exe, &size) != 0) {
        fprintf(stderr, "minioncli: cannot locate own executable\n");
        return 5;
    }
    char real[4096];
    const char *self = realpath(exe, real) ? real : exe;
    /* Build: '<self>' [args...|doctor]; printf ...; read */
    char shell[8192];
    size_t len = 0;
    shell[0] = '\0';
    #define APPEND(str) do { size_t _n = strlen(str); \
        if (len + _n + 1 >= sizeof shell) { \
            fprintf(stderr, "minioncli: arguments too long\n"); return 5; } \
        memcpy(shell + len, str, _n + 1); len += _n; } while (0)
    #define APPEND_QUOTED(str) do { APPEND("'"); \
        for (const char *q = (str); *q; q++) { \
            if (*q == '\'') APPEND("'\\''"); \
            else { char _c[2] = { *q, '\0' }; APPEND(_c); } } \
        APPEND("'"); } while (0)
    APPEND_QUOTED(self);
    int nargs = 0;
    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "-psn_", 5) == 0) continue;
        APPEND(" ");
        APPEND_QUOTED(argv[i]);
        nargs++;
    }
    if (nargs == 0) APPEND(" doctor");
    APPEND("; printf '\\nPress Return to close this window. '; read _minioncli_x");
    char script[16384];
    size_t slen = 0;
    script[0] = '\0';
    const char *pre = "tell application \"Terminal\"\nactivate\ndo script \"";
    const char *post = "\"\nend tell";
    if (strlen(pre) + strlen(shell) * 2 + strlen(post) + 1 >= sizeof script) {
        fprintf(stderr, "minioncli: arguments too long\n");
        return 5;
    }
    memcpy(script, pre, strlen(pre) + 1); slen = strlen(pre);
    for (const char *q = shell; *q; q++) {
        if (*q == '"' || *q == '\\') script[slen++] = '\\';
        script[slen++] = *q;
    }
    memcpy(script + slen, post, strlen(post) + 1);
    if (getenv("MINIONCLI_DRYRUN")) {
        printf("gui-launch: /usr/bin/osascript -e %s\n", script);
        return 0;
    }
    char *exec_argv[] = { "/usr/bin/osascript", "-e", script, NULL };
    execv("/usr/bin/osascript", exec_argv);
    fprintf(stderr, "minioncli: cannot exec /usr/bin/osascript: %s\n",
            strerror(errno));
    return 5;
    #undef APPEND
    #undef APPEND_QUOTED
}
#endif

int main(int argc, char **argv) {
#if defined(__APPLE__)
    if (gui_launch(argc, argv)) return gui_open_terminal(argc, argv);
#endif
    bool json = has_flag(argc, argv, "--json");
    if (argc < 2) {
        usage(stderr);
        return 2;
    }
    const char *cmd = argv[1];
    if (strcmp(cmd, "--help") == 0 || strcmp(cmd, "help") == 0 || strcmp(cmd, "-h") == 0) {
        usage(stdout);
        return 0;
    }
    if (strcmp(cmd, "--version") == 0 || strcmp(cmd, "version") == 0) {
        if (json)
            printf("{\"schema\":\"%s\",\"name\":\"MinionCLI\",\"version\":\"%s\"}\n",
                   SCHEMA, VERSION);
        else
            printf("MinionCLI %s\n", VERSION);
        return 0;
    }
    if (strcmp(cmd, "doctor") == 0) return cmd_doctor(json);
    if (strcmp(cmd, "catalogue") == 0 || strcmp(cmd, "catalog") == 0)
        return cmd_catalogue(argc - 1, argv + 1, json);
    if (strcmp(cmd, "session") == 0)
        return cmd_session(argc - 1, argv + 1, json);
    fprintf(stderr, "minioncli: unknown command: %s\n", cmd);
    usage(stderr);
    return 2;
}
